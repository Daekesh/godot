// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "editor/kesh_editor_verbs.h"

#include "core/gameplay/kesh_action_scope.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_action.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_consumer.h"
#include "core/input/kesh_keys.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/kesh_weak_ptr.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"

namespace {

// One chrome verb and its default chord (R5 names, defaults from the census
// and the retired override's registrations). Key::NONE = no default: the verb
// waits for a user binding, exactly as the menu-only codes did.
struct ChromeVerb
{
	const char *name;
	Key key;                   // Key::NONE = no default chord
	KeyModifierMask modifiers; // CMD_OR_CTRL resolves at seed time
};

const ChromeVerb kChromeVerbs[] = {
	{ "project/save", Key::S, KeyModifierMask::CMD_OR_CTRL },
	{ "editor/command_palette", Key::P, KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT },
	{ "editor/filter_files", Key::P, KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT },
	{ "editor/toggle_last_opened_bottom_panel", Key::NONE, static_cast<KeyModifierMask>(0) },
	{ "editor/toggle_selected_nodes_visibility", Key::H, static_cast<KeyModifierMask>(0) },
	// Dock toggles are host-page codes: the census name rides verbatim.
	{ "bottom_panels/toggle_audio_bottom_panel", Key::A, KeyModifierMask::ALT },
};

constexpr int kChromeVerbCount = (int)(sizeof(kChromeVerbs) / sizeof(kChromeVerbs[0]));

// The generic ui_* family (owner ruling: "Help, next, prev, duplicate are generic ui
// operations, not editor-only"): always-present builtins whose bodies may be chrome
// (EditorNode) or a reacting widget chain. Seeded on EVERY boot, list on file or not.
const char *const kGenericFamilyActions[] = {
	"ui_delete",
	"ui_duplicate",
	"ui_next",
	"ui_prev",
	"ui_help",
};

constexpr int kGenericFamilyCount = (int)(sizeof(kGenericFamilyActions) / sizeof(kGenericFamilyActions[0]));

// Retired names the family collapse folded into a different action (R5): the
// old row carries its chord to the collapsed action under a new name.
struct LegacyAlias
{
	const char *legacy_name;
	const char *verb_name;
};

const LegacyAlias kLegacyAliases[] = {
	{ "audio_bus_editor/duplicate_selected_bus", "ui_duplicate" },
	{ "audio_bus_editor/delete_selected_bus", "ui_delete" },
};

constexpr int kLegacyAliasCount = (int)(sizeof(kLegacyAliases) / sizeof(kLegacyAliases[0]));

const char *alias_verb_for(const StringName &p_legacy_name)
{
	for (const LegacyAlias &alias : kLegacyAliases) {
		if (p_legacy_name == StringName(alias.legacy_name)) {
			return alias.verb_name;
		}
	}
	return nullptr;
}

// KeyModifierMask is enum-classed in this fork: bit tests ride plain unsigned arithmetic.
constexpr bool mask_has(KeyModifierMask p_mask, KeyModifierMask p_bit)
{
	return (static_cast<uint32_t>(p_mask) & static_cast<uint32_t>(p_bit)) != 0;
}

// The chrome Consumer: the Resolution Table answered a chrome verb, and this
// seat asks EditorNode to run its body. The fresh press answers once -
// retirements and echo repeats never rerun a command.
class KeshEditorChromeConsumer : public KeshRefCountedConsumer
{
public:
	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (p_action_event.is_null() || !p_action_event->is_pressed() || p_action_event->is_repeat()) {
			return false;
		}
		EditorNode *editor_node = EditorNode::get_singleton();
		return editor_node != nullptr && editor_node->kesh_run_chrome_verb(p_action_event->get_action_name());
	}
};

// The area door's adapter (interface law: widgets reach Consumers through
// adapters, never a second vtable base). Fresh presses answer once -
// retirements and echo repeats never rerun a command.
class KeshAreaDoorConsumer : public KeshRefCountedConsumer
{
public:
	Callable door;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (p_action_event.is_null() || !p_action_event->is_pressed() || p_action_event->is_repeat()) {
			return false;
		}
		if (!door.is_valid()) {
			return false; // a dead target reads as no door: the event belongs downstream
		}
		return door.call(p_action_event->get_action_name()).booleanize();
	}
};

// The chrome seats, alive between seat() and retire(); ~EditorNode retires
// them before the Input singletons die. The host list is NAMED weakly, never
// held: the bindings object owns the list's life, and a static Ref outliving
// the teardown crashes the process exit (a freed Resource in the static's
// destructor - the shutdown AV this earned).
KeshWeakPtr<KeshActionList> host_list;
Ref<KeshActionScope> host_scope;
Ref<KeshEditorChromeConsumer> chrome_consumer;
Ref<KeshInputRegistration> chrome_seat;

// One default row in the canonical config shape (the load_builtin law: codes,
// never mask arithmetic, for the modifiers).
Dictionary make_default_row(Key p_key, KeyModifierMask p_modifiers)
{
	// R6: CMD_OR_CTRL resolves at default-apply, by the engine's own law.
	uint32_t bits = static_cast<uint32_t>(p_modifiers);
	if (mask_has(p_modifiers, KeyModifierMask::CMD_OR_CTRL)) {
		bits &= ~static_cast<uint32_t>(KeyModifierMask::CMD_OR_CTRL);
		bits |= static_cast<uint32_t>(OS::prefer_meta_over_ctrl() ? KeyModifierMask::META : KeyModifierMask::CTRL);
	}

	KeshBindingConfig config;
	config.set_player_index(0);
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(p_key) });
	Vector<KeshInputSource> modifiers;
	auto add_modifier = [&modifiers](bool p_held, Key p_code) {
		if (p_held) {
			modifiers.push_back(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(p_code) });
		}
	};
	add_modifier((bits & static_cast<uint32_t>(KeyModifierMask::SHIFT)) != 0, Key::SHIFT);
	add_modifier((bits & static_cast<uint32_t>(KeyModifierMask::ALT)) != 0, Key::ALT);
	add_modifier((bits & static_cast<uint32_t>(KeyModifierMask::CTRL)) != 0, Key::CTRL);
	add_modifier((bits & static_cast<uint32_t>(KeyModifierMask::META)) != 0, Key::META);
	config.set_required_modifiers(modifiers);
	return KeshInputBindings::config_to_dict(config);
}

// One retired Shortcut event into a BindingConfig (the migration's one parse).
bool legacy_event_to_config(const Ref<InputEvent> &p_event, KeshBindingConfig &r_config)
{
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || key->get_keycode() == Key::NONE) {
		return false; // mouse and gamepad chords join when the retired surface's remaining kinds are ported
	}
	const Key physical = key->get_physical_keycode();
	r_config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(physical != Key::NONE ? physical : key->get_keycode()) });
	r_config.set_player_index(0);
	Vector<KeshInputSource> modifiers;
	auto add_modifier = [&modifiers](bool p_held, Key p_code) {
		if (p_held) {
			modifiers.push_back(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(p_code) });
		}
	};
	add_modifier(key->is_ctrl_pressed(), Key::CTRL);
	add_modifier(key->is_alt_pressed(), Key::ALT);
	add_modifier(key->is_shift_pressed(), Key::SHIFT);
	add_modifier(key->is_meta_pressed(), Key::META);
	r_config.set_required_modifiers(modifiers);
	return true;
}

} // namespace

namespace KeshEditorVerbs {

void register_verbs(KeshActionRegistry &p_registry, KeshInputBindings &p_bindings)
{
	// The generic family's assets, every boot: the builtin load has already registered
	// them from the InputMap's name set, so this is the once-told-twice law - identical
	// data lands as a clean no-op; a project asset contradicting one conflicts loudly.
	for (const char *const action : kGenericFamilyActions) {
		Ref<KeshInputAction> asset;
		asset.instantiate();
		asset->set_action_name(action);
		asset->set_filter(KeshInputAction::Filter::UI); // the family answers in the UI loop's seats and widget chains
		String action_error;
		const KeshActionRegistry::RegisterResult result = p_registry.register_action(asset, "generic ui family", &action_error);
		ERR_FAIL_COND_MSG(result == KeshActionRegistry::RegisterResult::CONFLICT, vformat("Generic ui action '%s' conflicts: %s", action, action_error));
	}

	const Ref<KeshActionList> on_file = p_bindings.find_list_by_name(StringName(LIST_PATH));
	if (on_file.is_valid()) {
		host_list = KeshWeakPtr<KeshActionList>::for_object(on_file.ptr()); // the store's home already carries this identity
		return;
	}

	Ref<KeshActionList> list;
	list.instantiate();
	host_list = KeshWeakPtr<KeshActionList>(); // drop any dead boot's seat before claiming the identity: a live list under this path elsewhere is a real conflict, and the set_path refusal says so
	list->set_path(LIST_PATH); // the identity BEFORE registering: it names the store section
	list->set_display_name("Editor");

	for (const ChromeVerb &verb : kChromeVerbs) {
		Ref<KeshInputAction> asset;
		asset.instantiate();
		asset->set_action_name(verb.name);
		asset->set_filter(KeshInputAction::Filter::UI); // chrome answers in the UI loop's hook seats
		String action_error;
		const KeshActionRegistry::RegisterResult result = p_registry.register_action(asset, "editor chrome verbs", &action_error);
		ERR_FAIL_COND_MSG(result == KeshActionRegistry::RegisterResult::CONFLICT, vformat("Chrome verb '%s' conflicts: %s", verb.name, action_error));

		Array defaults;
		if (verb.key != Key::NONE) {
			defaults.push_back(make_default_row(verb.key, verb.modifiers));
		}
		ERR_FAIL_COND_MSG(!list->add_entry(verb.name, defaults), vformat("Chrome verb '%s' could not join the host list.", verb.name));
	}

	String error;
	ERR_FAIL_COND_MSG(!p_bindings.register_list(list, error), vformat("The editor chrome verb list failed to register: %s", error));
	host_list = KeshWeakPtr<KeshActionList>::for_object(list.ptr());
	print_line(vformat("Kesh: %d editor chrome verbs seeded on list '%s'", kChromeVerbCount, String(LIST_PATH)));
}

Ref<KeshActionList> get_host_list()
{
	KeshActionList *list = host_list; // operator T*: the fetch-compare's typed view, null once the owning bindings died
	return Ref<KeshActionList>(list);
}

void seat(const Ref<KeshPlayer> &p_player)
{
	ERR_FAIL_COND(p_player.is_null());
	if (chrome_seat.is_valid()) {
		return; // the editor has one Player and one chrome seat
	}
	const Ref<KeshActionList> list = get_host_list();
	if (list.is_null()) {
		print_line("Kesh: no chrome verbs are seeded, so nothing rides the editor Player");
		return; // no seed, no verbs: by law the Player hears no chrome
	}
	host_scope = KeshActionScope::open(p_player, list, 0);
	ERR_FAIL_NULL_MSG(host_scope, "Kesh: the chrome verb list could not open on the editor Player.");
	chrome_consumer = Ref<KeshEditorChromeConsumer>(memnew(KeshEditorChromeConsumer));
	chrome_seat = Input::get_singleton()->get_input_bindings().add_post_ui_hook(chrome_consumer.ptr(), 0);
	ERR_FAIL_NULL_MSG(chrome_seat, "Kesh: the chrome Consumer could not take its POST_UI seat.");
	print_line("Kesh: editor chrome verbs riding the seated Player");
}

void retire()
{
	chrome_seat = Ref<KeshInputRegistration>(); // the handle IS the seat: dropping retires it
	chrome_consumer = Ref<KeshEditorChromeConsumer>();
	host_scope = Ref<KeshActionScope>();        // closes: the pop drains or dies with the Player
}

Ref<KeshEditorAreaSeat> seat_area_door(KeshInputBindings &p_bindings, const Callable &p_door)
{
	ERR_FAIL_COND_V_MSG(!p_door.is_valid(), Ref<KeshEditorAreaSeat>(), "Kesh: the area door arrived without a Callable.");
	Ref<KeshAreaDoorConsumer> consumer;
	consumer.instantiate();
	consumer->door = p_door;

	Ref<KeshEditorAreaSeat> area_seat;
	area_seat.instantiate();
	area_seat->consumer = consumer; // the seat holds the Consumer's life: a dropped consumer would only make the weak handle read silent
	area_seat->registration = p_bindings.add_post_ui_hook(consumer.ptr(), 0);
	ERR_FAIL_NULL_V_MSG(area_seat->registration, Ref<KeshEditorAreaSeat>(), "Kesh: the area door could not take its POST_UI seat.");
	return area_seat;
}

int migrate_legacy_shortcuts(KeshInputBindings &p_bindings, const Array &p_legacy_entries)
{
	const Ref<KeshActionList> list = p_bindings.find_list_by_name(StringName(LIST_PATH));
	if (list.is_null()) {
		return 0; // no seeded identity to migrate into
	}

	int migrated = 0;
	for (int i = 0; i < p_legacy_entries.size(); i++) {
		const Variant entry_variant = p_legacy_entries[i];
		if (entry_variant.get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary entry = entry_variant;
		const StringName legacy_name = entry.get("name", StringName());
		// The family collapse renamed some verbs (R5): an aliased row's chord
		// travels to the collapsed action that carries the family - and since the
		// generic-family ruling, those actions ride the implicit "ui" list.
		const char *alias = alias_verb_for(legacy_name);
		const Ref<KeshActionList> row_list = alias != nullptr ? p_bindings.get_ui_list() : list;
		if (row_list.is_null()) {
			continue; // no ui list on this store (a bare fixture): the aliased row stays put
		}
		const StringName action = alias != nullptr ? StringName(alias) : legacy_name;
		if (!row_list->has_action(action)) {
			continue; // the verb joins a later wave: its old row stays put
		}
		const Array events = entry.get("shortcuts", Array());

		Vector<KeshBindingConfig> converted;
		for (int e = 0; e < events.size(); e++) {
			const Ref<InputEvent> event = events[e];
			KeshBindingConfig config;
			if (!legacy_event_to_config(event, config)) {
				continue;
			}
			String error;
			if (!p_bindings.check_binding_unique(row_list, action, config, error)) {
				// The add door would ERR_PRINT and set the exit code: a migrated
				// collision is expected data, so it is refused here with a warning.
				WARN_PRINT(vformat("Legacy shortcut for '%s' refused: %s", String(action), error));
				continue;
			}
			converted.push_back(config);
		}
		if (converted.is_empty()) {
			continue; // empty, unreadable, or all-collision row: the verb keeps its defaults
		}

		// The migrated set replaces the effective rows, as it replaced them in the
		// retired system - and the replaces is idempotent, because the retired
		// section lives until P4 and re-migrates every boot. add_binding pushes
		// duplicates (same-Action re-use of a chord is not a collision) and
		// materializes the defaults under the pair, so: rows already on file as a
		// value are skipped, genuinely new rows are added, then the old rows are
		// removed by value - except those whose value a migrated row carries, which
		// ARE the same stored row.
		const Vector<KeshBindingConfig> before = p_bindings.get_bindings(row_list, action, 0);
		for (const KeshBindingConfig &config : converted) {
			bool on_file = false;
			for (const KeshBindingConfig &old : before) {
				if (config == old) {
					on_file = true;
					break;
				}
			}
			if (!on_file) {
				p_bindings.add_binding(row_list, action, config);
			}
		}
		for (const KeshBindingConfig &old : before) {
			bool reclaimed = false;
			for (const KeshBindingConfig &config : converted) {
				if (config == old) {
					reclaimed = true;
					break;
				}
			}
			if (!reclaimed) {
				p_bindings.remove_binding(row_list, action, old);
			}
		}
		migrated++;
	}
	return migrated;
}

void migrate_from_settings()
{
	EditorSettings *settings = EditorSettings::get_singleton();
	ERR_FAIL_NULL(settings);
	if (get_host_list().is_null()) {
		return; // Project Manager boot: no seed ran and nothing can receive a migration
	}

	const Array legacy = settings->get_setting("shortcuts");
	if (legacy.is_empty()) {
		return;
	}
	const int migrated = migrate_legacy_shortcuts(Input::get_singleton()->get_input_bindings(), legacy);
	if (migrated > 0) {
		print_line(vformat("Kesh: %d legacy shortcut entries migrated into the bindings store", migrated));
	}
	if (migrated < legacy.size()) {
		print_line(vformat("Kesh: %d shortcut entries stay in the retired settings until their verbs land (seeded verbs and aliases carry %d names)",
				legacy.size() - migrated, kChromeVerbCount + kLegacyAliasCount)); // the section dies when the census port is complete (P4)
	}
}

String chord_label(KeshInputBindings &p_bindings, const StringName &p_action, int p_player_index)
{
	// The row lives on whichever list carries the action: the host list, or the implicit
	// "ui" list for the generic family actions (the generic-family ruling).
	const Ref<KeshActionList> host = p_bindings.find_list_by_name(StringName(LIST_PATH));
	const Ref<KeshActionList> ui = p_bindings.get_ui_list();
	Ref<KeshActionList> row_list = host;
	Vector<KeshBindingConfig> rows = row_list.is_valid() ? p_bindings.get_bindings(row_list, p_action, p_player_index) : Vector<KeshBindingConfig>();
	if (rows.is_empty() && ui.is_valid()) {
		row_list = ui;
		rows = p_bindings.get_bindings(row_list, p_action, p_player_index);
	}
	if (rows.is_empty()) {
		return String(); // unbound: the screen shows no chord, never a stale one
	}

	const KeshInputSource &source = rows[0].get_source();
	auto label_for = [](KeshInputSource p_source) -> String {
		const KeshKeys *keys = KeshKeys::get_singleton();
		if (keys == nullptr) {
			return String();
		}
		const KeshKeyDevice device = p_source.type == KeshDeviceType::GAMEPAD ? KeshKeyDevice::GAMEPAD : KeshKeyDevice::KEYBOARD;
		return keys->get_key_label((int)device, kesh_strip_source_axis_extent(p_source.code));
	};

	Vector<String> parts;
	const Vector<KeshInputSource> &modifiers = rows[0].get_required_modifiers();
	auto add_part = [&parts, &label_for, &modifiers](Key p_code) {
		for (const KeshInputSource &modifier : modifiers) {
			if (modifier.code == static_cast<int64_t>(p_code)) {
				const String text = label_for(modifier);
				if (!text.is_empty()) {
					parts.push_back(text);
				}
				return;
			}
		}
	};
	add_part(Key::CTRL);
	add_part(Key::ALT);
	add_part(Key::SHIFT);
	add_part(Key::META);

	const String source_label = label_for(source);
	if (!source_label.is_empty()) {
		parts.push_back(source_label);
	}
	return String("+").join(parts); // the R7 display shape: "Ctrl+Shift+S"
}

} // namespace KeshEditorVerbs
