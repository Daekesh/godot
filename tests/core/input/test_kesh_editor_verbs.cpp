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
		bindings.set_registry(&registry);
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
	CHECK(list->get_action_names().size() == 11);

	static const char *const verbs[] = {
		"project/save",
		"editor/command_palette",
		"editor/filter_files",
		"editor/editor_next",
		"editor/editor_prev",
		"editor/editor_help",
		"editor/toggle_last_opened_bottom_panel",
		"editor/toggle_selected_nodes_visibility",
		"editor/duplicate",
		"editor/delete_selection",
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

	// The collapsed families carry one shared default each (R5), the dock
	// toggle its census chord.
	const Vector<KeshBindingConfig> duplicate_rows = bindings.get_bindings(list, "editor/duplicate", 0);
	CHECK(duplicate_rows.size() == 1);
	if (duplicate_rows.size() == 1) {
		CHECK(duplicate_rows[0].get_source().code == static_cast<int64_t>(Key::D));
		CHECK(carries_modifier(duplicate_rows[0], Key::CTRL));
	}
	const Vector<KeshBindingConfig> delete_rows = bindings.get_bindings(list, "editor/delete_selection", 0);
	CHECK(delete_rows.size() == 1);
	if (delete_rows.size() == 1) {
		CHECK(delete_rows[0].get_source().code == static_cast<int64_t>(Key::KEY_DELETE));
		CHECK(delete_rows[0].get_required_modifiers().is_empty()); // the bare Delete chord of the retired family
	}
	CHECK(KeshEditorVerbs::chord_label(bindings, "bottom_panels/toggle_audio_bottom_panel") == "Alt+A");

	// Idempotent per bindings object: the second call returns the list on file.
	KeshEditorVerbs::register_verbs(registry, bindings);
	CHECK(bindings.find_list_by_name(StringName(KeshEditorVerbs::LIST_PATH)) == list);
	CHECK(list->get_action_names().size() == 11);
}

TEST_CASE("[Kesh][EditorVerbs] legacy shortcuts migrate into the store; unseeded verbs stay put") {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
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
		aliased["name"] = "audio_bus_editor/duplicate_selected_bus"; // the family collapse renamed it (R5): the chord travels to editor/duplicate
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

	// The aliased row landed on the collapsed family verb, replacing its default.
	const Vector<KeshBindingConfig> moved_family_rows = bindings.get_bindings(list, "editor/duplicate", 0);
	CHECK(moved_family_rows.size() == 1);
	if (moved_family_rows.size() == 1) {
		CHECK(moved_family_rows[0].get_source().code == static_cast<int64_t>(Key::D));
		CHECK(carries_modifier(moved_family_rows[0], Key::SHIFT));
	}
	CHECK(KeshEditorVerbs::chord_label(bindings, "editor/duplicate") == "Ctrl+Shift+D");

	// R7 display: the chord text derives from the live rows, post-migration honest.
	CHECK(KeshEditorVerbs::chord_label(bindings, "project/save") == "Ctrl+Alt+S");
	CHECK(KeshEditorVerbs::chord_label(bindings, "editor/command_palette") == "Ctrl+Shift+P");
	CHECK(KeshEditorVerbs::chord_label(bindings, "editor/toggle_last_opened_bottom_panel") == "");

	// Re-migration law (the P4-closed tail): the retired section lives until P4 and
	// re-migrates every boot - the entry recounts, but the replace is idempotent
	// and the store never grows duplicate rows.
	CHECK(KeshEditorVerbs::migrate_legacy_shortcuts(bindings, legacy) == 2);
	CHECK(bindings.get_bindings(list, "project/save", 0).size() == 1);
	CHECK(bindings.get_bindings(list, "editor/duplicate", 0).size() == 1);

	// The mutators saved through the default path: hand the store back untouched.
	bindings.restore_list_defaults(list);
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
	const Ref<KeshActionList> list = seat.bindings.find_list_by_name(StringName(KeshEditorVerbs::LIST_PATH));
	REQUIRE(list.is_valid());

	Ref<KeshActionScope> scope = KeshActionScope::open(seat.player, list, 0);
	REQUIRE(scope.is_valid());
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
		CHECK(probe->seen_verbs[0] == "editor/duplicate"); // the door is handed the collapsed family verb, not the chord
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

	scope = Ref<KeshActionScope>();
}

} // namespace TestKeshEditorVerbs
