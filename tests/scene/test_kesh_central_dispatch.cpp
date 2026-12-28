// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_central_dispatch)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_action.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "scene/gui/line_edit.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshCentralDispatch {

static Ref<KeshInputAction> make_action(const String &p_name, KeshInputAction::Filter p_filter = KeshInputAction::Filter::BOTH) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(p_filter);
	return asset;
}

static KeshBindingConfig make_config(int p_code, int p_player_index = 0) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(p_player_index);
	return config;
}

static Ref<InputEventKey> key_event(int p_code, bool p_pressed) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(static_cast<Key>(p_code));
	key->set_pressed(p_pressed);
	key->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE); // the composite id every kb/mouse event arrives stamped with
	return key;
}

static Ref<KeshActionList> make_list(const String &p_action, int p_code, int p_player_index = 0) {
	Array bindings;
	bindings.push_back(KeshInputBindings::config_to_dict(make_config(p_code, p_player_index)));
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

// The logging seat this suite needs: which verb answered, nothing sampled.
class SeatProbe : public KeshRefCountedConsumer {
public:
	int id = 0;
	Vector<String> *log = nullptr;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (log != nullptr) {
			log->push_back(vformat("action:%d", id));
		}
		return false;
	}

	virtual bool consume_raw(const Ref<InputEvent> &p_event, Window *p_window) override {
		if (log != nullptr) {
			log->push_back(vformat("raw:%d", id));
		}
		return false;
	}

	virtual bool consume_input(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("state:%d", id));
		}
		return false;
	}
};

static Ref<SeatProbe> make_seat_probe(int p_id, Vector<String> *p_log) {
	Ref<SeatProbe> probe;
	probe.instantiate();
	probe->id = p_id;
	probe->log = p_log;
	return probe;
}

TEST_CASE("[SceneTree][KeshGame] one event one pass: the stamped object rings the seats exactly once") {
	// every door funnels into ONE pass per event object, and the head stamp
	// makes a second arrival of the same object answer nothing at its own carrier.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("pass_song", KeshInputAction::Filter::GAME), "test"); // GAME: the UI loop stays out of the count
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("pass_song", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> barrier = make_seat_probe(3, &log);
	Ref<KeshInputRegistration> h_pre = bindings.add_pre_ui_hook(pre.ptr(), 0);
	Ref<KeshInputRegistration> h_post = bindings.add_post_ui_hook(post.ptr(), 0);
	Ref<KeshInputRegistration> h_barrier = bindings.add_post_game_hook(barrier.ptr(), 0);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	root->push_input(key_event(41, false), true); // the warm-up release: spends the Fresh Press wait
	log.clear(); // the warm-up's own rings are not part of the count

	const Ref<InputEventKey> press = key_event(41, true);
	root->push_input(press, true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "state:3" })); // each step exactly once: pre, post (the UI loop answered nothing), Barrier
	CHECK(player->is_state_pressed("pass_song"));
	CHECK(root->is_input_handled()); // the resolved game leg consumes at the tower

	root->push_input(press, true); // identity law: this object already ran its one pass
	CHECK(log.size() == 3); // the stamped arrival at the carrier itself answers nothing - no second ring anywhere
	CHECK_FALSE(root->is_input_handled()); // and it is not even marked: silent drop
	CHECK(player->is_state_pressed("pass_song")); // the first pass's commit stands, un-double-processed

	root->push_input(key_event(41, false), true); // a fresh object IS its own event: the release runs a full pass
	CHECK(log.size() == 6);
	CHECK_FALSE(player->is_state_pressed("pass_song"));

	h_pre = Ref<KeshInputRegistration>();
	h_post = Ref<KeshInputRegistration>();
	h_barrier = Ref<KeshInputRegistration>();
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] a Player with no Viewport is swept, commits and broadcasts like every seat") {
	// the sweep knows one thing - seated Players and their devices. The
	// Viewport slot is a free pairing the game legs never consult, and a Player
	// that never paired one is still visited exactly once per event.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("hear_jump", KeshInputAction::Filter::GAME), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list; // the sheet the game-mute suite uses: one Action, one row per seated Index
	list.instantiate();
	Array rows;
	rows.push_back(KeshInputBindings::config_to_dict(make_config(41, 0)));
	rows.push_back(KeshInputBindings::config_to_dict(make_config(41, 1)));
	list->add_entry("hear_jump", rows);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	const Ref<KeshDeviceInstance> composite = Input::get_singleton()->get_keyboard_mouse_instance();
	Ref<KeshPlayer> first = game->create_player(0);
	Ref<KeshPlayer> second = game->create_player(1);
	Ref<KeshUser> first_user = Engine::get_singleton()->create_user();
	first_user->activate(composite);
	first->set_user(first_user);
	Ref<KeshUser> second_user = Engine::get_singleton()->create_user();
	second_user->activate(composite); // both seats hold the composite: the chord resolves at both
	second->set_user(second_user);
	first->add_action_list(list, 0);
	second->add_action_list(list, 0);
	game->drain_pending_player_mutations();
	CHECK(first->get_viewport() == nullptr); // never paired: no slot was ever set
	CHECK(second->get_viewport() == nullptr);

	Vector<String> log;
	Ref<SeatProbe> seat_a = make_seat_probe(10, &log);
	Ref<SeatProbe> seat_b = make_seat_probe(11, &log);
	Ref<KeshInputRegistration> ha = first->add_game_notify_consumer(seat_a.ptr(), 0);
	Ref<KeshInputRegistration> hb = second->add_game_notify_consumer(seat_b.ptr(), 0);

	root->push_input(key_event(41, false), true); // the tower's wait, spent
	log.clear();

	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "action:10", "action:11" })); // one visit per seat, in Index order - no Viewport, no difference
	CHECK(first->is_state_pressed("hear_jump"));
	CHECK(second->is_state_pressed("hear_jump"));
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "action:10", "action:11", "action:10", "action:11" }));
	CHECK_FALSE(first->is_state_pressed("hear_jump"));
	CHECK_FALSE(second->is_state_pressed("hear_jump"));

	first->set_user(Ref<KeshUser>());
	second->set_user(Ref<KeshUser>());
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the null window opens a pass that never touches the focus path") {
	// a null carrier skips ONLY the focus path. Door, hooks, sweep, commit
	// and broadcast all run; what the provided Window's chain would have typed
	// stays untyped - and the pass still stamps the event it ran.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("type_song"), "test"); // BOTH: with a carrier this key would type instead of pressing
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("type_song", 65);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	LineEdit *line = memnew(LineEdit);
	root->add_child(line);
	line->grab_focus(); // the canvas focus owner: a carrier pass would hand this key to it

	root->push_input(key_event(65, false), true); // the warm-up release

	const Ref<InputEventKey> press = key_event(65, true);
	CHECK(Input::get_singleton()->dispatch_routing_pass(press, nullptr)); // the game leg ran: resolution and broadcast stand with no carrier
	CHECK(line->get_text() == String()); // the focus path alone was skipped - nothing typed
	CHECK(player->is_state_pressed("type_song"));

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(press, root)); // the same object is spent: a carrier cannot re-open its pass
	CHECK(line->get_text() == String());

	const Ref<InputEventKey> fresh = key_event(65, true);
	fresh->set_unicode('a'); // the contrast: WITH a carrier, the same printable key stops at the focus owner
	root->push_input(fresh, true);
	CHECK(line->get_text() == String("a")); // typed: sovereignty above Resolution - the sweep provisioned nothing further

	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("type_song"));

	root->remove_child(line);
	memdelete(line);
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] a stamped arrival answers only the receiving tower's focus path") {
	// a fresh event opens the pass on its own Window and no other
	// tower's chain hears it; that same stamped object arriving at a sibling
	// Window is the chain-fed law answering - its focus path responds, and no
	// second pass runs anywhere.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("hear_song", KeshInputAction::Filter::GAME), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("hear_song", 65);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Vector<String> log;
	Ref<SeatProbe> witness = make_seat_probe(7, &log);
	Ref<KeshInputRegistration> h_witness = bindings.add_pre_ui_hook(witness.ptr(), 0);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	// No upstream interference: while the root embeds sub-windows, an embedded
	// Window takes window focus and _sub_windows_forward_input then diverts EVERY
	// event (keys included) to it. With embedding off the towers stay independent,
	// which is the situation this law speaks about.
	const bool was_embedding = root->is_embedding_subwindows();
	root->set_embedding_subwindows(false); // allowed while no child window is displayed

	Window *tower = memnew(Window);
	tower->set_visible(true);
	root->add_child(tower);
	LineEdit *inner = memnew(LineEdit);
	tower->add_child(inner);
	inner->grab_focus(); // the sibling's own focus owner - one per Viewport

	root->push_input(key_event(65, false), true); // the warm-up release
	log.clear(); // the warm-up's own ring is not part of the count

	const Ref<InputEventKey> press = key_event(65, true);
	press->set_unicode('a');
	root->push_input(press, true);
	CHECK(player->is_state_pressed("hear_song")); // root's pass ran the game legs
	CHECK(inner->get_text() == String()); // the sibling Window's chain was NOT heard: ui input rides the provided Window only
	CHECK(log.size() == 1);

	tower->push_input(press, true); // the same stamped object arriving at the sibling tower
	CHECK(inner->get_text() == String("a")); // the receiving tower's focus path answers: the chain-feed law
	CHECK(log.size() == 1); // and no second pass: the hooks stayed silent, the seats were swept once
	CHECK(player->is_state_pressed("hear_song")); // the first pass's commit stands

	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("hear_song"));

	tower->remove_child(inner);
	memdelete(inner);
	root->remove_child(tower);
	memdelete(tower);
	root->set_embedding_subwindows(was_embedding);
	h_witness = Ref<KeshInputRegistration>();
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the Input door seats hooks on the center's own tables") {
	// The script surface: the doors are the script face of the central binding
	// layer. A Game with no bindings seam consults exactly the tables they seat -
	// and the handle law unseats with the handle, not with a verb.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	CHECK(Input::get_singleton()->has_method("add_pre_ui_hook")); // script-visible doors
	CHECK(Input::get_singleton()->has_method("add_post_ui_hook"));
	CHECK(Input::get_singleton()->has_method("add_post_game_hook"));

	// The exposure law (owner, 2026-12-21): a constant family scripts speak is
	// a family scripts may name WHOLE - COUNT and MAX members included.
	CHECK(ClassDB::has_integer_constant("InputEvent", "DEVICE_ID_KEYBOARD_AND_MOUSE")); // authored events name the composite a game Window stamps
	CHECK(ClassDB::has_integer_constant("InputEvent", "DEVICE_ID_INTERNAL"));
	CHECK(ClassDB::has_integer_constant("KeshInputRegistration", "COUNT")); // the seat family rides the handle that names a seat
	CHECK(ClassDB::has_integer_constant("KeshKeys", "MAX"));
	CHECK(ClassDB::has_integer_constant("KeshDeviceInstance", "GAMEPAD")); // no device-type literals for scripts
	CHECK(ClassDB::get_integer_constant("KeshInputRegistration", "POST_GAME_HOOK") == static_cast<int64_t>(KeshInputSeat::POST_GAME_HOOK)); // and the names answer the real values

	Input::get_singleton()->get_action_registry().register_action(make_action("cd_door_song", KeshInputAction::Filter::GAME), "test");
	Ref<KeshActionList> list = make_list("cd_door_song", 8801); // anonymous: the rows never reach the config file
	String error;
	REQUIRE(Input::get_singleton()->get_input_bindings().register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate(); // no seams: this Game reads the center's tables - the very ones the doors seat
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> hook = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> handle = Input::get_singleton()->add_pre_ui_hook(hook.ptr(), 0);

	root->push_input(key_event(8801, false), true); // the warm-up release
	log.clear(); // the warm-up's own ring is not part of the count

	root->push_input(key_event(8801, true), true);
	CHECK(log == Vector<String>({ "raw:1" })); // the pass dispatches the seat the door made
	CHECK(player->is_state_pressed("cd_door_song"));

	root->push_input(key_event(8801, false), true);
	log.clear();
	handle = Ref<KeshInputRegistration>(); // the handle law: dropping it unseats
	root->push_input(key_event(8801, true), true);
	CHECK(log.is_empty()); // the seat is gone: registration spent with the handle
	CHECK(player->is_state_pressed("cd_door_song")); // the sweep never knew the hook existed
	root->push_input(key_event(8801, false), true);

	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][Editor][KeshGame] the editor-hinted tower routes: the focused Control hears the push") {
	// The bug's pin (Spec S10): the rip made the consume gate refuse editor-hinted towers, so the editor GUI heard
	// nothing. Every tower routes now - with the editor hint RAISED, a raw push into the root Window reaches the
	// focused Control's lane. On the unfixed code both CHECKs below ring zero.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();

	class EditorProbe : public Control {
	public:
		int calls = 0;

		virtual void gui_input(const Ref<InputEvent> &p_event) override {
			calls++;
		}
	};

	EditorProbe *probe = memnew(EditorProbe);
	root->add_child(probe);
	probe->set_focus_mode(Control::FOCUS_ALL); // the typing lane answers the focus owner: an unfocusable Control could never hear
	probe->grab_focus();

	root->push_input(key_event('A', true), true); // no Game is hosted: the focus-path leg answers regardless of the game legs' silence
	CHECK(probe->calls == 1);
	root->push_input(key_event('A', false), true); // and its release rides the same live lane
	CHECK(probe->calls == 2);

	root->remove_child(probe);
	memdelete(probe);
}

} // namespace TestKeshCentralDispatch
