// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_editor_verbs)

#include "core/config/engine.h"
#include "core/gameplay/kesh_action_scope.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_value.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/callable_mp.h"
#include "core/object/ref_counted.h"
#include "core/os/keyboard.h"
#include "core/user/kesh_user.h"
#include "editor/kesh_editor_verbs.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

namespace TestKeshEditorVerbs {

// The chrome verb law: the seed puts every verb asset in the registry and one
// named list in the store, the legacy shortcuts section migrates in and
// unseeded names stay put, and a seeded chord resolves on the seated Player
// to the POST_UI chrome seat.

struct Seat {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	Ref<KeshUser> user;

	void build() {
		registry.load_builtin(); // the boot law: the ui_* family exists before anything seats
		bindings.set_registry(&registry);
		bindings.load_builtin();
		game.instantiate();
		SceneTree::get_singleton()->set_current_game(game);
		game->set_input_bindings(&bindings);
		game->set_action_registry(&registry);
		player = game->create_player(0);
		user = Engine::get_singleton()->create_user();
		user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
		player->set_user(user);
	}

	~Seat() {
		if (user.is_valid()) {
			player->set_user(Ref<KeshUser>());
			user->deactivate();
		}
		SceneTree::get_singleton()->set_current_game(Ref<KeshGame>());
	}
};

// Answers like the chrome consumer: records every Action Event, runs its body
// only for a fresh press, and its answer halts the event.
class ChromeWitness : public KeshRefCountedConsumer {
public:
	Vector<StringName> seen_names;
	int ran = 0;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (p_action_event.is_null()) {
			return false;
		}
		seen_names.push_back(p_action_event->get_action_name());
		if (!p_action_event->is_pressed() || p_action_event->is_repeat()) {
			return false; // retirements and echo never rerun a command
		}
		ran++;
		return true;
	}
};

// Answers like a widget's area door: its Callable runs through the door's
// adapter Consumer and records the verb names it is handed.
class AreaProbe : public RefCounted {
public:
	Vector<StringName> seen_verbs;
	int ran = 0;

	bool run(const StringName &p_verb) {
		seen_verbs.push_back(p_verb);
		ran++;
		return true;
	}
};

static Ref<InputEventKey> legacy_key(Key p_key, KeyModifierMask p_modifiers) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	const uint32_t bits = static_cast<uint32_t>(p_modifiers); // KeyModifierMask is enum-classed: bits ride plain unsigned arithmetic
	ev->set_ctrl_pressed((bits & static_cast<uint32_t>(KeyModifierMask::CTRL)) != 0);
	ev->set_alt_pressed((bits & static_cast<uint32_t>(KeyModifierMask::ALT)) != 0);
	ev->set_shift_pressed((bits & static_cast<uint32_t>(KeyModifierMask::SHIFT)) != 0);
	ev->set_meta_pressed((bits & static_cast<uint32_t>(KeyModifierMask::META)) != 0);
	return ev;
}

static Array legacy_entry(const String &p_name, const Array &p_events) {
	Dictionary row;
	row["name"] = p_name;
	row["shortcuts"] = p_events;
	Array entries;
	entries.push_back(row);
	return entries;
}

static bool carries_modifier(const KeshBindingConfig &p_config, Key p_code) {
	for (const KeshInputSource &modifier : p_config.get_required_modifiers()) {
		if (modifier.code == static_cast<int64_t>(p_code)) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[Kesh][EditorVerbs] the seed registers every chrome verb on one named list") {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);

	KeshEditorVerbs::register_verbs(registry, bindings);

	const Ref<KeshActionList> list = bindings.find_list_by_name(StringName(KeshEditorVerbs::LIST_PATH));
	REQUIRE(list.is_valid());
	CHECK(list->get_display_name() == "Editor"); // R3: the list carries its page title
	CHECK(list->get_action_names().size() == 6);

	static const char *const verbs[] = {
		"project/save",
		"editor/command_palette",
		"editor/filter_files",
		"editor/toggle_last_opened_bottom_panel",
		"editor/toggle_selected_nodes_visibility",
		"bottom_panels/toggle_audio_bottom_panel",
	};
	for (const char *verb : verbs) {
		CHECK(registry.find_action(verb).is_valid());
		CHECK(list->has_action(verb));
		CHECK(registry.find_action(verb)->get_filter() == KeshInputAction::Filter::UI); // chrome answers in the UI loop's seats
	}

	// project/save defaults to Ctrl+S, its CMD_OR_CTRL resolved at seed time.
	const Vector<KeshBindingConfig> save_rows = bindings.get_bindings(list, "project/save", 0);
	CHECK(save_rows.size() == 1);
	if (save_rows.size() == 1) {
		CHECK(save_rows[0].get_source().code == static_cast<int64_t>(Key::S));
		CHECK(carries_modifier(save_rows[0], Key::CTRL));
	}

	// A menu-only verb carries no default row: it waits for a user binding.
	CHECK(bindings.get_bindings(list, "editor/toggle_last_opened_bottom_panel", 0).is_empty());
	CHECK(KeshEditorVerbs::chord_label(bindings, "bottom_panels/toggle_audio_bottom_panel") == "Alt+A");

	// The generic families left the host list (owner ruling): the chrome table carries
	// no duplicate/delete/next/prev/help rows anymore.
	CHECK(!list->has_action("editor/duplicate"));
	CHECK(!list->has_action("editor/delete_selection"));
	CHECK(!list->has_action("editor/editor_next"));

	// Idempotent per bindings object: the second call returns the list on file.
	KeshEditorVerbs::register_verbs(registry, bindings);
	CHECK(bindings.find_list_by_name(StringName(KeshEditorVerbs::LIST_PATH)) == list);
	CHECK(list->get_action_names().size() == 6);
}

TEST_CASE("[Kesh][SceneTree][EditorVerbs] the generic ui family seeds on every boot, twice clean") {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);

	KeshEditorVerbs::register_verbs(registry, bindings);
	KeshEditorVerbs::register_verbs(registry, bindings); // the list-on-file return still re-seeds the family: identical data, clean no-op

	static const char *const family[] = { "ui_delete", "ui_duplicate", "ui_next", "ui_prev", "ui_help" };
	for (const char *action : family) {
		CHECK(registry.find_action(action).is_valid());
		CHECK(registry.find_action(action)->get_filter() == KeshInputAction::Filter::UI); // the family answers in the UI loop's seats
	}
	CHECK(registry.get_action_names().count("ui_delete") == 1); // once-told-twice: the second seed never duplicates

	// The family's chords stand on the InputMap's builtin table, which the builtin
	// load materializes into the implicit "ui" list (the always-present law).
	KeshActionRegistry full_registry;
	KeshInputBindings full_bindings;
	full_bindings.set_registry(&full_registry);
	full_registry.load_builtin(); // the boot law: builtins first, from the InputMap's name set
	full_bindings.load_builtin();
	KeshEditorVerbs::register_verbs(full_registry, full_bindings);
	const Ref<KeshActionList> ui_list = full_bindings.get_ui_list();
	CHECK(ui_list.is_valid());
	if (ui_list.is_null()) {
		return; // a missing fixture reads as no rows: the checks below would index a dead Ref
	}
	for (const char *action : family) {
		CHECK(ui_list->has_action(action));
	}

	const Vector<KeshBindingConfig> delete_rows = full_bindings.get_bindings(ui_list, "ui_delete", 0);
	CHECK(delete_rows.size() == 2); // one Delete key row and one pad-X row: every reacting body hears both legs
	bool delete_key = false;
	bool delete_pad = false;
	for (const KeshBindingConfig &row : delete_rows) {
		delete_key = delete_key || (row.get_source().type == KeshDeviceType::KEYBOARD_MOUSE && row.get_source().code == static_cast<int64_t>(Key::KEY_DELETE));
		delete_pad = delete_pad || (row.get_source().type == KeshDeviceType::GAMEPAD &&
				row.get_source().code == kesh_encode_source_code(KeshInputDeviceSet::BUTTON, static_cast<int64_t>(JoyButton::X)));
	}
	CHECK(delete_key);
	CHECK(delete_pad);

	const Vector<KeshBindingConfig> duplicate_rows = full_bindings.get_bindings(ui_list, "ui_duplicate", 0);
	CHECK(duplicate_rows.size() == 1);
	if (duplicate_rows.size() == 1) {
		CHECK(duplicate_rows[0].get_source().code == static_cast<int64_t>(Key::D));
		CHECK(carries_modifier(duplicate_rows[0], Key::CTRL));
	}

	// The H murder is closed: Show Hidden ships unbound, its name still displayed.
	CHECK(full_bindings.get_bindings(ui_list, "ui_filedialog_show_hidden", 0).is_empty());

	// The retired per-widget rows are gone wholesale.
	CHECK(!full_registry.find_action("ui_graph_duplicate").is_valid());
	CHECK(!full_registry.find_action("ui_graph_delete").is_valid());
	CHECK(!full_registry.find_action("ui_filedialog_delete").is_valid());
	CHECK(!full_registry.find_action("ui_colorpicker_delete_preset").is_valid());
}

TEST_CASE("[Kesh][SceneTree][EditorVerbs] legacy shortcuts migrate into the store; unseeded verbs stay put") {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	registry.load_builtin(); // the boot law: the implicit "ui" list exists when migration runs
	bindings.load_builtin();
	KeshEditorVerbs::register_verbs(registry, bindings);
	const Ref<KeshActionList> list = bindings.find_list_by_name(StringName(KeshEditorVerbs::LIST_PATH));
	REQUIRE(list.is_valid());

	Array legacy;
	{ // the retired section's row shape: { name, shortcuts[InputEvent] }
		Dictionary moved;
		moved["name"] = "project/save";
		Array moved_events;
		moved_events.push_back(legacy_key(Key::S, KeyModifierMask::CTRL | KeyModifierMask::ALT));
		moved["shortcuts"] = moved_events;
		legacy.push_back(moved);

		Dictionary unseeded;
		unseeded["name"] = "sprite_frames/copy"; // its verb joins a later wave: the old row must survive untouched
		Array unseeded_events;
		unseeded_events.push_back(legacy_key(Key::C, KeyModifierMask::CTRL));
		unseeded["shortcuts"] = unseeded_events;
		legacy.push_back(unseeded);

		Dictionary cleared;
		cleared["name"] = "editor/command_palette"; // an empty row migrates nothing: the defaults stand
		cleared["shortcuts"] = Array();
		legacy.push_back(cleared);

		Dictionary aliased;
		aliased["name"] = "audio_bus_editor/duplicate_selected_bus"; // the family collapse renamed it (R5): the chord travels to the generic ui_duplicate row
		Array aliased_events;
		aliased_events.push_back(legacy_key(Key::D, KeyModifierMask::CTRL | KeyModifierMask::SHIFT));
		aliased["shortcuts"] = aliased_events;
		legacy.push_back(aliased);
	}

	CHECK(KeshEditorVerbs::migrate_legacy_shortcuts(bindings, legacy) == 2);

	const Vector<KeshBindingConfig> rows = bindings.get_bindings(list, "project/save", 0);
	CHECK(rows.size() == 1); // the migrated set replaced the defaults, as it replaced them in the retired system
	if (rows.size() == 1) {
		CHECK(rows[0].get_source().code == static_cast<int64_t>(Key::S));
		CHECK(carries_modifier(rows[0], Key::CTRL));
		CHECK(carries_modifier(rows[0], Key::ALT));
	}

	// The aliased row landed on the generic family action - on the implicit "ui"
	// list, not the host list - replacing its default (the generic-family ruling).
	const Ref<KeshActionList> ui_list = bindings.get_ui_list();
	CHECK(ui_list.is_valid());
	if (ui_list.is_null()) {
		return; // a missing fixture reads as no rows: indexing a dead Ref would abort the whole run
	}
	const Vector<KeshBindingConfig> moved_family_rows = bindings.get_bindings(ui_list, "ui_duplicate", 0);
	CHECK(moved_family_rows.size() == 1);
	if (moved_family_rows.size() == 1) {
		CHECK(moved_family_rows[0].get_source().code == static_cast<int64_t>(Key::D));
		CHECK(carries_modifier(moved_family_rows[0], Key::SHIFT));
	}
	CHECK(KeshEditorVerbs::chord_label(bindings, "ui_duplicate") == "Ctrl+Shift+D");

	// R7 display: the chord text derives from the live rows, post-migration honest.
	CHECK(KeshEditorVerbs::chord_label(bindings, "project/save") == "Ctrl+Alt+S");
	CHECK(KeshEditorVerbs::chord_label(bindings, "editor/command_palette") == "Ctrl+Shift+P");
	CHECK(KeshEditorVerbs::chord_label(bindings, "editor/toggle_last_opened_bottom_panel") == "");

	// Re-migration law (the P4-closed tail): the retired section lives until P4 and
	// re-migrates every boot - the entry recounts, but the replace is idempotent
	// and the store never grows duplicate rows.
	CHECK(KeshEditorVerbs::migrate_legacy_shortcuts(bindings, legacy) == 2);
	CHECK(bindings.get_bindings(list, "project/save", 0).size() == 1);
	CHECK(bindings.get_bindings(ui_list, "ui_duplicate", 0).size() == 1);

	// The mutators saved through the default path: hand the store back untouched.
	bindings.restore_list_defaults(list);
	bindings.restore_list_defaults(ui_list);
}

TEST_CASE("[Kesh][SceneTree][EditorVerbs] a chrome verb resolves on the seated Player and answers at the POST_UI seat") {
	Seat seat;
	seat.build();
	KeshEditorVerbs::register_verbs(seat.registry, seat.bindings);
	const Ref<KeshActionList> list = seat.bindings.find_list_by_name(StringName(KeshEditorVerbs::LIST_PATH));
	REQUIRE(list.is_valid());

	// The host case (R4): the editor opens its list explicitly, no focus transition involved.
	Ref<KeshActionScope> scope = KeshActionScope::open(seat.player, list, 0);
	REQUIRE(scope.is_valid());
	seat.game->drain_pending_player_mutations(); // the push lands at the drain

	Ref<ChromeWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> hook = seat.bindings.add_post_ui_hook(witness.ptr(), 0);
	REQUIRE(hook.is_valid());

	Window *root = SceneTree::get_singleton()->get_root();

	// Fresh Press law: a just-arrived chord waits for a seen release before it
	// answers (the scope open marked its chord) - the seen release spends the wait.
	Ref<InputEventKey> warm_release;
	warm_release.instantiate();
	warm_release->set_keycode(Key::S);
	warm_release->set_ctrl_pressed(true);
	warm_release->set_pressed(false);
	warm_release->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	Input::get_singleton()->dispatch_routing_pass(warm_release, root);
	CHECK(witness->ran == 0); // the wait is spent in silence

	Ref<InputEventKey> save_press;
	save_press.instantiate();
	save_press->set_keycode(Key::S);
	save_press->set_ctrl_pressed(true);
	save_press->set_pressed(true);
	save_press->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	CHECK(Input::get_singleton()->dispatch_routing_pass(save_press, root));

	CHECK(witness->ran == 1);
	CHECK(witness->seen_names.size() == 1);
	if (witness->seen_names.size() == 1) {
		CHECK(witness->seen_names[0] == "project/save");
	}

	// The release carries the retirement to the seat: the command never reruns.
	Ref<InputEventKey> save_release;
	save_release.instantiate(); // a fresh event object: the carrier law drops a re-pushed pass
	save_release->set_keycode(Key::S);
	save_release->set_ctrl_pressed(true);
	save_release->set_pressed(false);
	save_release->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	Input::get_singleton()->dispatch_routing_pass(save_release, root);
	CHECK(witness->ran == 1);

	hook = Ref<KeshInputRegistration>(); // the chrome seat dies with the handle
	scope = Ref<KeshActionScope>();      // and the scope closes with its holder
}

TEST_CASE("[Kesh][SceneTree][EditorVerbs] an area door answers its verb while seated and falls silent when retired") {
	Seat seat;
	seat.build();
	KeshEditorVerbs::register_verbs(seat.registry, seat.bindings);

	// The duplicate family rides the always-present "ui" list (generic-family ruling):
	// the host case opens it like the editor's boot does, alongside the host list.
	Ref<KeshActionScope> ui_scope = KeshActionScope::open(seat.player, seat.bindings.get_ui_list(), 0);
	REQUIRE(ui_scope.is_valid());
	seat.game->drain_pending_player_mutations();

	// The widget seats its own door on the game's bindings: the Callable runs through the door Consumer.
	Ref<AreaProbe> probe;
	probe.instantiate();
	Ref<KeshEditorVerbs::KeshEditorAreaSeat> door = KeshEditorVerbs::seat_area_door(seat.bindings, callable_mp(probe.ptr(), &AreaProbe::run));
	REQUIRE(door.is_valid());

	Window *root = SceneTree::get_singleton()->get_root();

	// Spend the Fresh Press wait for the family chord (Ctrl+D -> editor/duplicate).
	Ref<InputEventKey> warm_release;
	warm_release.instantiate();
	warm_release->set_keycode(Key::D);
	warm_release->set_ctrl_pressed(true);
	warm_release->set_pressed(false);
	warm_release->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	Input::get_singleton()->dispatch_routing_pass(warm_release, root);
	CHECK(probe->ran == 0);

	Ref<InputEventKey> dup_press;
	dup_press.instantiate();
	dup_press->set_keycode(Key::D);
	dup_press->set_ctrl_pressed(true);
	dup_press->set_pressed(true);
	dup_press->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	CHECK(Input::get_singleton()->dispatch_routing_pass(dup_press, root));
	CHECK(probe->ran == 1);
	CHECK(probe->seen_verbs.size() == 1);
	if (probe->seen_verbs.size() == 1) {
		CHECK(probe->seen_verbs[0] == "ui_duplicate"); // the door is handed the generic family action, not the chord
	}

	// Retirement is the handle's drop: the door dies, and the next press finds no body.
	door = Ref<KeshEditorVerbs::KeshEditorAreaSeat>();
	Ref<InputEventKey> dup_release;
	dup_release.instantiate();
	dup_release->set_keycode(Key::D);
	dup_release->set_ctrl_pressed(true);
	dup_release->set_pressed(false);
	dup_release->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	Input::get_singleton()->dispatch_routing_pass(dup_release, root);

	Ref<InputEventKey> dup_press_2; // a fresh event object, and the wait is already spent
	dup_press_2.instantiate();
	dup_press_2->set_keycode(Key::D);
	dup_press_2->set_ctrl_pressed(true);
	dup_press_2->set_pressed(true);
	dup_press_2->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	Input::get_singleton()->dispatch_routing_pass(dup_press_2, root);
	CHECK(probe->ran == 1); // the retired door answers nothing: the event fell on

	// The case ends on a release: a chord left pressed into the bindings teardown crashes the run.
	Ref<InputEventKey> dup_release_2;
	dup_release_2.instantiate();
	dup_release_2->set_keycode(Key::D);
	dup_release_2->set_ctrl_pressed(true);
	dup_release_2->set_pressed(false);
	dup_release_2->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	Input::get_singleton()->dispatch_routing_pass(dup_release_2, root);

	ui_scope = Ref<KeshActionScope>();
}

} // namespace TestKeshEditorVerbs
