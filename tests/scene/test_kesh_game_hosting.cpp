// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_game_hosting)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_device_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_consumer.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "scene/gui/line_edit.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshGameHosting {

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

static Ref<InputEventKey> key_event(int p_code, bool p_pressed); // defined below with the other fixture helpers

// Seat-answering probe (same shape as the Player suite's): logs which method
// answered and halts where told. The Viewport's seats are exercised through
// the holder surface the routing pass will drive from S7c onward.
class SeatProbe : public KeshInputConsumer
{
public:
	int id = 0;
	bool halt_action = false;
	bool halt_raw = false;
	bool halt_state = false;
	bool halt_propagation = false;
	Vector<String> *log = nullptr;
	Ref<KeshActionEvent> last_event; // the routing test inspects what the seat received
	bool source_answers_action = false; // the D4-minimal in-pass answer, sampled during the broadcast
	const char *facade_action = nullptr; // S8d: when set, the seat polls the Input facade mid-pass
	double facade_value = NAN;
	bool raw_synthetic = false; // S11: the raw step samples the Injection provenance of the event it answered
	// S12b D4 samples: when d4_song names a GAME-filtered Action, the seat asks the
	// legacy singleton and memberless event copies mid-pass. The answers must come
	// from the pass context; the global map is never a game-side source.
	const char *d4_song = nullptr; // GAME-filtered: answers singleton polls, never the GUI path (R5)
	const char *d4_tap = nullptr;  // UI-filtered: answers both lanes
	int d4_song_code = 0;
	int d4_tap_code = 0;
	bool d4_song_pressed = false;
	bool d4_tap_pressed = false;
	bool d4_song_just = false;
	double d4_song_strength = 0.0;
	double d4_song_raw = 0.0;
	bool d4_temp_tap_pressed = false;
	bool d4_temp_song_pressed = true;
	bool d4_clone_leg = false; // S12e: the clone audit sampled mid-pass on the live routed event
	bool d4_clone_had_member = false;
	bool d4_clone_member_null = true;
	bool d4_clone_answers = false;
	bool d4_trio_pressed = false; // S13a: the scripted presence trio sampled mid-pass, same breath as the singleton poll
	bool d4_trio_just = false;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event) override {
		if (log != nullptr) {
			log->push_back(vformat("action:%d", id));
		}
		if (facade_action != nullptr) {
			facade_value = Input::get_singleton()->get_action_value(StringName(facade_action)); // the mid-pass facade sample (S8d)
		}
		if (d4_song != nullptr) {
			Input *input = Input::get_singleton();
			d4_song_pressed = input->is_action_pressed(StringName(d4_song), false);
			d4_tap_pressed = d4_tap != nullptr && input->is_action_pressed(StringName(d4_tap), false);
			d4_song_just = input->is_action_just_pressed(StringName(d4_song), false);
			d4_song_strength = input->get_action_strength(StringName(d4_song), false);
			d4_song_raw = input->get_action_raw_strength(StringName(d4_song), false);
			d4_temp_tap_pressed = key_event(d4_tap_code, true)->is_action_pressed(StringName(d4_tap)); // memberless copy: the open pass answers
			d4_temp_song_pressed = key_event(d4_song_code, true)->is_action_pressed(StringName(d4_song)); // R5: the GAME filter never answers the GUI path
			if (p_action_event.is_valid() && p_action_event->get_player().is_valid()) {
				const Ref<KeshPlayer> announcer = p_action_event->get_player();
				d4_trio_pressed = announcer->is_action_pressed(p_action_event->get_action_name()); // S13a: the trio is the same read at the same breath
				d4_trio_just = announcer->is_action_just_pressed(p_action_event->get_action_name());
			}
			input->action_press(StringName(d4_tap)); // the mid-pass write must drop; the test reads the untouched global map after the pass
			if (d4_clone_leg && p_action_event.is_valid() && p_action_event->get_source_event().is_valid()) {
				const Ref<InputEvent> routed = p_action_event->get_source_event();
				d4_clone_had_member = routed->get_routing_player() != nullptr; // the pass stamped the member: the leg is not vacuous
				const Ref<InputEvent> clone = routed->duplicate(); // the widget clone idiom (LineEdit's cursor-motion path does this)
				d4_clone_member_null = clone->get_routing_player() == nullptr; // the clone sheds the member
				d4_clone_answers = clone->is_action_pressed(p_action_event->get_action_name()); // and the open pass adopts it (D4 lane)
			}
		}
		last_event = p_action_event;
		source_answers_action = p_action_event.is_valid() && p_action_event->get_source_event().is_valid() &&
				p_action_event->get_source_event()->is_action_pressed(p_action_event->get_action_name());
		return halt_action;
	}

	virtual bool consume_raw(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("raw:%d", id));
		}
		raw_synthetic = p_event.is_valid() && p_event->is_kesh_synthetic(); // the provenance sample (S11)
		return halt_raw;
	}

	virtual bool consume_input(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("state:%d", id));
		}
		if (facade_action != nullptr) {
			facade_value = Input::get_singleton()->get_action_value(StringName(facade_action)); // the mid-pass facade sample, Barrier leg (S8d)
		}
		return halt_state;
	}

	virtual bool propagate_input(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("propagate:%d", id));
		}
		return halt_propagation;
	}
};

static Ref<SeatProbe> make_seat_probe(int p_id, Vector<String> *p_log) {
	Ref<SeatProbe> probe;
	probe.instantiate();
	probe->id = p_id;
	probe->log = p_log;
	return probe;
}

// Chain-carrier: the archetype of the focus path's later default occupant - it
// feeds the raw event to a child tower's FULL sequence and halts the parent's
// descent when the child consumed. Reachability lives in this Consumer, not
// in the parent: an un-carried child hears nothing (the child-chain law).
class ChainCarrier : public KeshInputConsumer
{
public:
	Viewport *child = nullptr;
	int forwards = 0;

	virtual bool propagate_input(const Ref<InputEvent> &p_event) override {
		child->push_input(p_event, true); // the child's own pass head clears the previous answer before processing
		forwards++;
		return child->is_input_handled();
	}
};

static Ref<KeshActionList> make_list(const String &p_action, int p_code, int p_player_index = 0) {
	Array bindings;
	bindings.push_back(KeshInputBindings::config_to_dict(make_config(p_code, p_player_index)));
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

static Ref<InputEventKey> key_event(int p_code, bool p_pressed) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(static_cast<Key>(p_code));
	key->set_pressed(p_pressed);
	key->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE); // the composite id every kb/mouse event arrives stamped with
	return key;
}

static KeshInputChord chord_for(int p_code) {
	KeshInputChord chord;
	chord.source = KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code };
	return chord;
}

TEST_CASE("[SceneTree][KeshGame] the tree hosts exactly one current Game") {
	SceneTree *tree = SceneTree::get_singleton();
	REQUIRE(tree != nullptr);
	CHECK(tree->get_current_game().is_null());

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);
	CHECK(tree->get_current_game() == game);

	tree->ensure_current_game(); // already hosted: the boot lever never replaces a standing Game
	CHECK(tree->get_current_game() == game);

	tree->set_current_game(Ref<KeshGame>()); // hosting may end (the boot law guarantees a game-mode start, not an inescapable seat)
	CHECK(tree->get_current_game().is_null());
}

TEST_CASE("[SceneTree][KeshGame] the swap retires Players and leaves Users alone") {
	SceneTree *tree = SceneTree::get_singleton();
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	const int users_seated = Engine::get_singleton()->get_users().size();

	Ref<KeshGame> first;
	first.instantiate();
	Ref<KeshPlayer> player = first->create_player(0);
	player->set_user(user);
	player->set_player_index(4);
	tree->set_current_game(first);
	first->drain_pending_mutations();

	Ref<KeshGame> second;
	second.instantiate();
	tree->set_current_game(second); // the swap law: the old Game's Players retire, its Users do not
	CHECK(first->get_players().size() == 0);
	CHECK(player->get_user().is_null()); // the seat is gone; the person is not
	CHECK(player->get_player_index() == 4);
	CHECK(tree->get_current_game() == second);
	CHECK(Engine::get_singleton()->get_users().size() == users_seated);
	CHECK(user.is_valid());

	second->drain_pending_mutations();
	tree->set_current_game(Ref<KeshGame>());
	CHECK(tree->get_current_game().is_null());
}

TEST_CASE("[SceneTree][KeshGame] the Viewport link queues; Index Exclusivity refuses the clash") {
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *root = tree->get_root().ptr();
	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);

	Ref<KeshPlayer> a = game->create_player(0);
	Ref<KeshPlayer> b = game->create_player(0); // same Index: legal data until one Viewport would seat both

	tree->set_player_viewport(a, root);
	CHECK(tree->get_player_viewport(a) == nullptr); // queued like every other mutation

	tree->set_player_viewport(b, root); // refused at the call: a is already seated there at this Index
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(a) == root);
	CHECK(tree->get_player_viewport(b) == nullptr);

	tree->set_player_viewport(a, nullptr); // leaving the seat frees the slot...
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(a) == nullptr);
	tree->set_player_viewport(b, root); // ...and the same Index may now seat the other Player
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(b) == root);

	Ref<KeshPlayer> c = game->create_player(1); // a different Index seats beside them freely
	tree->set_player_viewport(c, root);
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(c) == root);
	CHECK(tree->get_player_viewport(b) == root);

	tree->set_current_game(Ref<KeshGame>());
}

TEST_CASE("[SceneTree][KeshGame] a binding edit wakes the hosted Game") {
	SceneTree *tree = SceneTree::get_singleton();
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_gh_watch"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Array defaults;
	defaults.push_back(KeshInputBindings::config_to_dict(make_config(41)));
	Ref<KeshActionList> list;
	list.instantiate();
	REQUIRE(list->add_entry("kesh_gh_watch", defaults));
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	tree->set_current_game(game);
	game->drain_pending_mutations();
	REQUIRE(player->get_binding_table().get_winner_count() == 1);

	bindings.add_binding(list, "kesh_gh_watch", make_config(42)); // materializes the pair: default [41] copied, joined by [42]
	bindings.remove_binding(list, "kesh_gh_watch", make_config(41)); // direct C++ edit: no wrapper signal, so the tables must stay frozen
	game->drain_pending_mutations();
	CHECK(player->get_binding_table().find(chord_for(41)) != nullptr);

	Input::get_singleton()->emit_signal(SNAME("input_bindings_changed")); // what the Input mutator wrappers emit on every stored change
	game->drain_pending_mutations();
	CHECK(player->get_binding_table().find(chord_for(41)) == nullptr); // the wake reached the hosted Game and the rebuild ran
	CHECK(player->get_binding_table().find(chord_for(42)) != nullptr);

	tree->set_current_game(Ref<KeshGame>());
}

TEST_CASE("[SceneTree][KeshGame] the game-tree flag decides which Viewports are game-role") {
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *root = tree->get_root().ptr();
	CHECK_FALSE(tree->is_game_tree());
	CHECK_FALSE(root->is_game_viewport());

	tree->set_is_game_tree(true); // what Main::start does in game mode
	CHECK(root->is_game_viewport());

	SubViewport *child = memnew(SubViewport);
	root->add_child(child);
	CHECK(child->is_game_viewport()); // child Viewports inherit their Window's role
	root->remove_child(child);
	memdelete(child);

	SubViewport *loose = memnew(SubViewport);
	CHECK_FALSE(loose->is_game_viewport()); // outside a tree there is no role to carry
	memdelete(loose);

	tree->set_is_game_tree(false);
	CHECK_FALSE(root->is_game_viewport());
}

TEST_CASE("[SceneTree][KeshGame] both input modes default Enabled and round-trip") {
	Viewport *root = SceneTree::get_singleton()->get_root().ptr();
	CHECK(root->get_game_input_mode() == Viewport::GAME_INPUT_MODE_ENABLED);
	CHECK(root->get_ui_input_mode() == Viewport::UI_INPUT_MODE_ENABLED);

	root->set_game_input_mode(Viewport::GAME_INPUT_MODE_DISABLED); // game mode has no PassThrough
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_PASSTHROUGH);
	CHECK(root->get_game_input_mode() == Viewport::GAME_INPUT_MODE_DISABLED);
	CHECK(root->get_ui_input_mode() == Viewport::UI_INPUT_MODE_PASSTHROUGH);

	root->set_game_input_mode(Viewport::GAME_INPUT_MODE_ENABLED); // leave the shared root as found
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED);
}

TEST_CASE("[SceneTree][KeshGame] Device Hearing follows the linked Player's User") {
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *root = tree->get_root().ptr();
	const Ref<KeshDeviceInstance> composite = Input::get_singleton()->get_keyboard_mouse_instance();
	const int kb_mouse = composite->get_id();

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);
	CHECK_FALSE(root->has_device(kb_mouse)); // no linked Player: the implicit default Player (User = None) hears nothing

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(composite);
	player->set_user(user);

	CHECK_FALSE(root->has_device(kb_mouse)); // the User holds the device, but the link is not seated yet
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();
	CHECK(root->has_device(kb_mouse)); // hearing arrives with the seated link

	const Vector<KeshPlayer *> linked = root->get_linked_players();
	REQUIRE(linked.size() == 1);
	CHECK(linked[0] == player.ptr());

	player->set_user(Ref<KeshUser>()); // an unseated Player grants no hearing
	CHECK_FALSE(root->has_device(kb_mouse));
	player->set_user(user);
	CHECK(root->has_device(kb_mouse));

	player->set_user(Ref<KeshUser>());
	tree->set_player_viewport(player, nullptr);
	game->drain_pending_mutations(); // an applied link leaves only at the drain
	CHECK(root->get_linked_players().is_empty());

	Ref<KeshPlayer> unlinked = game->create_player(1); // holding the device is not enough...
	unlinked->set_user(user);
	CHECK_FALSE(root->has_device(kb_mouse)); // ...without a link to this Viewport

	CHECK_FALSE(root->has_device(-1)); // unassigned and internal events are heard nowhere
	CHECK_FALSE(root->has_device(-2));

	tree->set_current_game(Ref<KeshGame>());
}

TEST_CASE("[SceneTree][KeshGame] Viewport seats hold hooks, the post-game hook, and the UI focus chain apart") {
	SubViewport *viewport = memnew(SubViewport); // off-tree: the seat API needs no role, only the main thread

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> post_game = make_seat_probe(3, &log);
	Ref<SeatProbe> focus = make_seat_probe(4, &log);

	Ref<KeshInputRegistration> h_pre = viewport->add_pre_ui_hook(pre, 10);
	Ref<KeshInputRegistration> h_post = viewport->add_post_ui_hook(post, 0);
	Ref<KeshInputRegistration> h_game = viewport->add_post_game_hook(post_game, 0);
	Ref<KeshInputRegistration> h_focus = viewport->add_ui_focus_chain_consumer(focus, 0);
	CHECK(h_pre->get_seat() == KeshInputSeat::PRE_UI_HOOK);
	CHECK(h_post->get_seat() == KeshInputSeat::POST_UI_HOOK);
	CHECK(h_game->get_seat() == KeshInputSeat::POST_GAME_HOOK);
	CHECK(h_focus->get_seat() == KeshInputSeat::UI_FOCUS_CHAIN);

	KeshInputBindingHolder &seats = viewport->get_input_registrations();
	CHECK(seats.get_registration_count(KeshInputSeat::PRE_UI_HOOK) == 1);
	CHECK(seats.get_registration_count(KeshInputSeat::POST_UI_HOOK) == 1);
	CHECK(seats.get_registration_count(KeshInputSeat::POST_GAME_HOOK) == 1);
	CHECK(seats.get_registration_count(KeshInputSeat::UI_FOCUS_CHAIN) == 1);
	CHECK(seats.has_registrations());

	Ref<InputEventKey> event; // InputEvent itself is abstract in C++
	event.instantiate();

	pre->halt_raw = true;
	CHECK(seats.dispatch_raw(KeshInputSeat::PRE_UI_HOOK, event)); // the raw step halts at the pre hook
	CHECK(log == Vector<String>({ "raw:1" }));
	log.clear();

	CHECK_FALSE(seats.dispatch_raw(KeshInputSeat::POST_UI_HOOK, event)); // the post seat answers false: the step proceeds
	CHECK(log == Vector<String>({ "raw:2" }));
	log.clear();

	focus->halt_propagation = true;
	CHECK(seats.dispatch_propagation(KeshInputSeat::UI_FOCUS_CHAIN, event)); // the descent step speaks propagate_input
	CHECK(log == Vector<String>({ "propagate:4" }));
	log.clear();

	post_game->halt_state = true;
	CHECK(seats.dispatch_state(KeshInputSeat::POST_GAME_HOOK, event)); // the sole discard seat speaks consume_input
	CHECK(log == Vector<String>({ "state:3" }));
	log.clear();

	// The UI action loop reaches the same seats through consume_action:
	Ref<KeshActionEvent> action_event = KeshActionEvent::create(StringName("ui_ok"), Ref<KeshPlayer>(), Ref<InputEvent>(), KeshBinding());
	pre->halt_action = true;
	CHECK(seats.dispatch_action(KeshInputSeat::PRE_UI_HOOK, action_event));
	CHECK(action_event->is_processed()); // the dispatch marks the answered event: the game loop will skip it
	CHECK(log == Vector<String>({ "action:1" }));

	seats.clear_all(); // the retirement shape: seats empty, held handles simply stop routing
	CHECK_FALSE(seats.has_registrations());
	CHECK_FALSE(seats.dispatch_raw(KeshInputSeat::PRE_UI_HOOK, event));

	memdelete(viewport);
}

TEST_CASE("[KeshGame] Seat constants are script-visible words pinned to their values") {
	struct Pin { const char *name; int64_t value; };
	const Pin expected[] = {
		{ "GAME_BROADCAST", 0 }, { "PRE_UI_HOOK", 1 }, { "POST_UI_HOOK", 2 },
		{ "POST_GAME_HOOK", 3 }, { "UI_FOCUS_CHAIN", 4 },
	};
	for (const Pin &pin : expected) {
		bool ok = false;
		const int64_t bound = ClassDB::get_integer_constant("KeshInputConsumer", pin.name, &ok);
		CHECK(ok);
		CHECK(bound == pin.value); // the wire ints behind get_seat(): stable across the rename
		CHECK(ClassDB::get_integer_constant_enum("KeshInputConsumer", pin.name) == "KeshInputSeat");
	}
	CHECK_FALSE(ClassDB::has_integer_constant("KeshInputConsumer", "COUNT")); // the sentinel stays C++-only
}

TEST_CASE("[SceneTree][KeshGame] mid-pass polls answer each event's Player, not the last swept one") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("tap", KeshInputAction::Filter::UI), "test");
	registry.register_action(make_action("jump", KeshInputAction::Filter::GAME), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("tap", 44); // one Action per chord: each Action rides its own pass
	Array jump_bindings;
	jump_bindings.push_back(KeshInputBindings::config_to_dict(make_config(46)));
	list->add_entry("jump", jump_bindings);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	// One User, one device, two Players: the arriving Index sweeps both, and the
	// sweep ends pinned to the later Player. Every poll below must still answer
	// from the announced event's own Player, never that leftover context.
	Ref<KeshPlayer> announcing = game->create_player(0);
	Ref<KeshPlayer> sibling = game->create_player(1);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	announcing->set_user(user);
	sibling->set_user(user); // the sibling holds no list: it sweeps, pins, and resolves nothing
	announcing->add_action_list(list, 0);
	tree->set_player_viewport(announcing, root);
	tree->set_player_viewport(sibling, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> hook = make_seat_probe(1, &log); // the UI loop sample
	hook->facade_action = "tap";
	Ref<SeatProbe> listener = make_seat_probe(2, &log); // the broadcast sample
	listener->facade_action = "jump";
	Ref<KeshInputRegistration> h_hook = root->add_pre_ui_hook(hook, 0);
	Ref<KeshInputRegistration> h_listen = announcing->add_notify_consumer(listener, 0);

	root->push_input(key_event(44, false), true); // the R19 warm-up releases, spent silently
	root->push_input(key_event(46, false), true);
	log.clear();

	root->push_input(key_event(44, true), true); // the tap pass: the UI loop must re-pin before the offer
	CHECK(root->is_input_handled());
	CHECK(hook->facade_value == doctest::Approx(1.0)); // answered from the announcing Player's table, not the sibling's empty one
	root->push_input(key_event(44, false), true); // settle the tap
	log.clear();

	root->push_input(key_event(46, true), true); // the jump pass: the broadcast must re-pin before the shotgun
	CHECK(listener->facade_value == doctest::Approx(1.0));
	CHECK(announcing->is_state_pressed("jump"));
	log.clear();
	root->push_input(key_event(46, false), true); // settle
	log.clear();
}

TEST_CASE("[SceneTree][KeshGame] the game Window's consume path: hooks, Resolution, commit, broadcast, no-op rule") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> listener = make_seat_probe(3, &log);
	Ref<KeshInputRegistration> h_pre = root->add_pre_ui_hook(pre, 0);
	Ref<KeshInputRegistration> h_post = root->add_post_ui_hook(post, 0);
	Ref<KeshInputRegistration> h_listen = player->add_notify_consumer(listener, 0);

	// A freshly built tower waits for one seen release before it answers (R19
	// guard); the spend is silent: no Action Event rides the pass - the hooks still
	// see the event as raw input, but no seat is answered and nothing is consumed.
	root->push_input(key_event(41, false), true);
	CHECK_FALSE(root->is_input_handled()); // an unactivated row's round trip answers no seats
	CHECK(log == Vector<String>({ "raw:1", "raw:2" })); // the hooks see input; no Action Event exists
	CHECK_FALSE(player->is_state_pressed("jump")); // retiring an unpressed Action changes nothing
	log.clear();

	// A device this Window does not hear falls away before any step runs.
	Ref<InputEventKey> stranger = key_event(41, true);
	stranger->set_device(7);
	root->push_input(stranger, true);
	CHECK_FALSE(root->is_input_handled());
	CHECK(log.is_empty());

	// A pre hook halt stops everything downstream, Resolution included.
	pre->halt_raw = true;
	root->push_input(key_event(41, true), true);
	CHECK(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	log.clear();

	// The post hook sees what the pre hook let through and halts there too.
	pre->halt_raw = false;
	post->halt_raw = true;
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	log.clear();
	post->halt_raw = false;

	// The full pass: resolve, the UI loop answers without halting, commit at the
	// boundary, then the game seat is notified.
	Ref<InputEventKey> press = key_event(41, true);
	root->push_input(press, true);
	CHECK(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "action:3" }));
	CHECK(player->is_state_pressed("jump")); // Activation Commit precedes the game loop, exactly at the boundary
	REQUIRE(listener->last_event.is_valid());
	CHECK(listener->last_event->get_action_name() == "jump");
	CHECK(listener->last_event->is_pressed());
	CHECK(listener->last_event->get_player() == player);
	CHECK(listener->last_event->get_source_event() == press);
	// D4-minimal: inside the pass the source event answered from the routed Player's table.
	CHECK(listener->source_answers_action);
	CHECK_FALSE(listener->last_event->get_source_event()->is_action_pressed("crouch")); // an unknown name is no exception either
	log.clear();

	// Outside the pass the same query falls back to the InputMap, which knows nothing.
	CHECK_FALSE(listener->last_event->get_source_event()->is_action_pressed("jump"));

	// Release retires immediately and notifies exactly like the press did.
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "action:3" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	REQUIRE(listener->last_event.is_valid());
	CHECK_FALSE(listener->last_event->is_pressed());
	log.clear();

	// Nothing resolves, nobody halts: the event consumes nothing and passes on.
	root->push_input(key_event(66, true), true);
	CHECK_FALSE(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1", "raw:2" }));
	log.clear();

	// A halting Consumer marks the Action Event answered; state is untouched.
	listener->halt_action = true;
	root->push_input(key_event(41, true), true);
	CHECK(listener->last_event->is_processed());
	CHECK(player->is_state_pressed("jump"));
	listener->halt_action = false;
	root->push_input(key_event(41, false), true); // release before the gate check
	log.clear();

	// The game mode gate mutes the broadcast only: Resolution, commit and consuming all stand.
	root->set_game_input_mode(Viewport::GAME_INPUT_MODE_DISABLED);
	root->push_input(key_event(41, true), true);
	CHECK(root->is_input_handled()); // resolved events consume even while the game loop is muted
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2" })); // the UI loop still ran; no broadcast did
	CHECK(player->is_state_pressed("jump")); // the commit ran regardless
	root->set_game_input_mode(Viewport::GAME_INPUT_MODE_ENABLED);
	root->push_input(key_event(41, false), true); // leave the Action released
	log.clear();

	// The focus chain seat answers the UI notification loop. Halting there marks
	// the Action Event processed so the game loop skips it, yet the commit still
	// ran: a UI answer is not the discard. The Barrier is never consulted once
	// the UI has responded.
	Ref<SeatProbe> focus = make_seat_probe(4, &log);
	Ref<SeatProbe> barrier = make_seat_probe(5, &log);
	Ref<KeshInputRegistration> h_focus = root->add_ui_focus_chain_consumer(focus, 0);
	Ref<KeshInputRegistration> h_barrier = root->add_post_game_hook(barrier, 0);

	focus->halt_action = true;
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "action:1", "action:4" })); // post hook, Barrier and game seat all short-circuited
	CHECK(player->is_state_pressed("jump")); // Activation Commit stands against a UI halt
	CHECK(focus->last_event.is_valid());
	CHECK(focus->last_event->is_processed());
	log.clear();

	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "action:1", "action:4" })); // the retirement is answered the same way
	CHECK_FALSE(player->is_state_pressed("jump")); // releases stay immediate, halt or not
	log.clear();

	// The Barrier: nobody halted the UI loop (answering is not responding), so the
	// state responders get the raw event. Its halt is the SOLE discard: the event
	// is consumed, but the provisional activation dies uncommitted.
	focus->halt_action = false;
	barrier->halt_state = true;
	root->push_input(key_event(41, true), true);
	CHECK(root->is_input_handled()); // consumed despite the discard
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "action:1", "action:4", "action:2", "state:5" }));
	CHECK_FALSE(player->is_state_pressed("jump")); // the transaction was dropped, never applied

	// Unresolved events reach the Barrier too: the typing lane consumes chords
	// Resolution was never going to answer.
	log.clear();
	root->push_input(key_event(66, true), true);
	CHECK(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "state:5" }));

	// With the Barrier open the same game chord commits and broadcasts again.
	barrier->halt_state = false;
	log.clear();
	root->push_input(key_event(41, true), true);
	// The Barrier is still asked, it just no longer halts
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "action:1", "action:4", "action:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true);
	log.clear();

	// Filter is eligibility across both loops: a UI-only Action is never offered
	// the game seat, a GAME-only one never the UI seats.
	registry.register_action(make_action("menu", KeshInputAction::Filter::UI), "test");
	registry.register_action(make_action("fire", KeshInputAction::Filter::GAME), "test");
	Ref<KeshActionList> pair;
	pair.instantiate();
	Array menu_bindings;
	menu_bindings.push_back(KeshInputBindings::config_to_dict(make_config(42)));
	Array fire_bindings;
	fire_bindings.push_back(KeshInputBindings::config_to_dict(make_config(43)));
	pair->add_entry("menu", menu_bindings);
	pair->add_entry("fire", fire_bindings);
	String pair_error;
	REQUIRE(bindings.register_list(pair, pair_error));
	player->add_action_list(pair, 0); // the mid-test table change rebuilds the tower (R19: needs one release first)

	root->push_input(key_event(42, false), true);
	root->push_input(key_event(43, false), true); // warm both fresh presses away
	log.clear();

	root->push_input(key_event(42, true), true); // UI-only: the game seat never hears it
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "action:1", "action:4", "action:2", "state:5" }));
	CHECK(player->is_state_pressed("menu"));
	log.clear();

	root->push_input(key_event(43, true), true); // GAME-only: past the UI action loop, the Barrier is still asked, then the broadcast
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("fire"));
	root->push_input(key_event(42, false), true);
	root->push_input(key_event(43, false), true); // leave everything released

	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the descent step and the UI mode matrix consult exactly the seated lanes") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> listener = make_seat_probe(3, &log);
	Ref<SeatProbe> focus = make_seat_probe(4, &log);
	Ref<SeatProbe> barrier = make_seat_probe(5, &log);
	Ref<KeshInputRegistration> h_pre = root->add_pre_ui_hook(pre, 0);
	Ref<KeshInputRegistration> h_post = root->add_post_ui_hook(post, 0);
	Ref<KeshInputRegistration> h_listen = player->add_notify_consumer(listener, 0);
	Ref<KeshInputRegistration> h_focus = root->add_ui_focus_chain_consumer(focus, 0);
	Ref<KeshInputRegistration> h_barrier = root->add_post_game_hook(barrier, 0);

	root->push_input(key_event(41, false), true); // the R19 warm-up release
	log.clear();

	// Enabled asks every UI lane, in the sequence's order: raw hooks bracket the
	// descent, the Action loop follows Resolution, the Barrier sits last.
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "propagate:4", "raw:2", "action:1", "action:4", "action:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true);
	log.clear();

	// A descent halt precedes Resolution entirely: post hooks never see the
	// event, nothing resolves, and no state is touched - yet it consumes.
	focus->halt_propagation = true;
	root->push_input(key_event(41, true), true);
	CHECK(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1", "propagate:4" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true); // the release is held the same way
	focus->halt_propagation = false;
	log.clear();

	// PassThrough keeps only the descent open: no raw hooks, no Action loop, no
	// Barrier - while Resolution, the commit and the game loop all run.
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_PASSTHROUGH);
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "propagate:4", "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	CHECK(root->is_input_handled()); // resolved events consume in every mode
	root->push_input(key_event(41, false), true);
	log.clear();

	// Disabled severs the descent too: only the game lane of the pass remains.
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_DISABLED);
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true);

	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED);
	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the child-chain law: a child tower answers only through the descent's Consumers") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("jump"), "test");
	registry.register_action(make_action("fire"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> jump_list = make_list("jump", 41);
	Ref<KeshActionList> fire_list = make_list("fire", 42, 1); // the child Player answers to its own Index
	REQUIRE(bindings.register_list(jump_list, error));
	REQUIRE(bindings.register_list(fire_list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> parent_player = game->create_player(0);
	Ref<KeshUser> parent_user = Engine::get_singleton()->create_user();
	parent_user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	parent_player->set_user(parent_user);
	parent_player->add_action_list(jump_list, 0);
	tree->set_player_viewport(parent_player, root);

	SubViewport *child = memnew(SubViewport);
	root->add_child(child);
	Ref<KeshPlayer> child_player = game->create_player(1); // its own Index, its own tower
	Ref<KeshUser> child_user = Engine::get_singleton()->create_user();
	child_user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	child_player->set_user(child_user);
	child_player->add_action_list(fire_list, 0);
	tree->set_player_viewport(child_player, child);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> parent_seat = make_seat_probe(3, &log);
	Ref<SeatProbe> child_seat = make_seat_probe(4, &log);
	Ref<KeshInputRegistration> h_parent = parent_player->add_notify_consumer(parent_seat, 0);
	Ref<KeshInputRegistration> h_child = child_player->add_notify_consumer(child_seat, 0);

	// Un-carried, the child tower is unreachable: its own chord passes through
	// the parent unresolved and consumes nothing, because nothing pushes in.
	root->push_input(key_event(42, true), true);
	CHECK_FALSE(root->is_input_handled());
	CHECK(log.is_empty());
	CHECK_FALSE(child_player->is_state_pressed("fire"));

	// Carried by the descent's Consumer, the same chord runs the child's FULL
	// sequence - its tower commits and notifies - and the halt shields the
	// parent's Resolution entirely.
	Ref<ChainCarrier> carrier;
	carrier.instantiate();
	carrier->child = child;
	Ref<KeshInputRegistration> h_chain = root->add_ui_focus_chain_consumer(carrier, 0);

	root->push_input(key_event(42, false), true); // the child tower's R19 warm-up, seen through the carrier
	CHECK(carrier->forwards == 1);
	log.clear();

	root->push_input(key_event(42, true), true);
	CHECK(root->is_input_handled()); // the child consumed, and the parent holds the event
	CHECK(child_player->is_state_pressed("fire"));
	CHECK_FALSE(parent_player->is_state_pressed("jump")); // the parent's resolve never ran
	CHECK(log == Vector<String>({ "action:4" })); // only the child's game seat heard
	log.clear();

	root->push_input(key_event(42, false), true);
	CHECK(log == Vector<String>({ "action:4" })); // the retirement answers the child seat
	CHECK_FALSE(child_player->is_state_pressed("fire"));
	log.clear();

	// The parent's own chord rides past the carrier: the child's tower resolves
	// nothing, so no halt, and the parent answers it itself.
	root->push_input(key_event(41, false), true); // the parent tower's R19 warm-up too
	log.clear();
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "action:3" }));
	CHECK(parent_player->is_state_pressed("jump"));
	CHECK(carrier->forwards == 5); // every raw event rode the descent, child-consumed or not
	root->push_input(key_event(41, false), true);
	log.clear();

	// Disabled on the parent severs the chain: the carried child hears nothing,
	// and the reopened chain answers again.
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_DISABLED);
	const int seen = carrier->forwards;
	root->push_input(key_event(42, true), true);
	CHECK(carrier->forwards == seen); // the descent step never ran
	CHECK(log.is_empty());
	CHECK_FALSE(child_player->is_state_pressed("fire"));
	CHECK_FALSE(root->is_input_handled()); // nothing resolved on the parent either
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED);
	root->push_input(key_event(42, true), true);
	CHECK(child_player->is_state_pressed("fire")); // the chain is live again
	CHECK(log == Vector<String>({ "action:4" }));
	root->push_input(key_event(42, false), true); // leave everything released

	tree->set_player_viewport(parent_player, nullptr);
	tree->set_player_viewport(child_player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
	memdelete(child);
}

TEST_CASE("[SceneTree][KeshGame] Nothing can swallow a release: halts retire state above themselves") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> chain = make_seat_probe(3, &log);
	Ref<SeatProbe> listener = make_seat_probe(4, &log);
	Ref<KeshInputRegistration> h_pre = root->add_pre_ui_hook(pre, 0);
	Ref<KeshInputRegistration> h_post = root->add_post_ui_hook(post, 0);
	Ref<KeshInputRegistration> h_chain = root->add_ui_focus_chain_consumer(chain, 0);
	Ref<KeshInputRegistration> h_listen = player->add_notify_consumer(listener, 0);

	root->push_input(key_event(41, false), true); // spend the fresh-build wait
	log.clear();

	root->push_input(key_event(41, true), true);
	REQUIRE(player->is_state_pressed("jump"));
	const Ref<KeshActionEvent> pressed_notice = listener->last_event; // the release must replace this notice to have spoken
	log.clear();

	// A pre hook halt takes the release's notification leg but cannot strand its state.
	pre->halt_raw = true;
	root->push_input(key_event(41, false), true);
	CHECK(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1" })); // notifications are the documented half a halt takes
	CHECK_FALSE(player->is_state_pressed("jump")); // the retirement ran above the halt
	CHECK(listener->last_event == pressed_notice); // the release never reached the game seat
	log.clear();

	// Presses still answer under the hooks: a halt there provisions nothing.
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	log.clear();
	pre->halt_raw = false;

	// The descent step cannot swallow a release either.
	root->push_input(key_event(41, true), true);
	REQUIRE(player->is_state_pressed("jump"));
	log.clear();
	chain->halt_propagation = true;
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "propagate:3" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	log.clear();
	chain->halt_propagation = false;

	// Nor can the post hook.
	root->push_input(key_event(41, true), true);
	REQUIRE(player->is_state_pressed("jump"));
	log.clear();
	post->halt_raw = true;
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "propagate:3", "raw:2" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	log.clear();
	post->halt_raw = false;

	// With nobody halting, the release's notification runs the full sequence.
	root->push_input(key_event(41, true), true);
	REQUIRE(player->is_state_pressed("jump"));
	log.clear();
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "propagate:3", "raw:2", "action:1", "action:3", "action:2", "action:4" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	CHECK(listener->last_event != pressed_notice);
	CHECK_FALSE(listener->last_event->is_pressed());

	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

// One pump frame exactly as SceneTree's once-per-frame pass runs it: collect, then
// push each tick through the Player's seat - the normal consume path.
static void run_pump_frame(const Ref<KeshPlayer> &p_player) {
	Vector<Ref<InputEvent>> ticks;
	p_player->collect_pump_ticks(ticks);
	Viewport *seat = p_player->get_viewport();
	for (const Ref<InputEvent> &tick : ticks) {
		seat->push_input(tick, true);
	}
}

static Ref<KeshActionList> make_axis_list(const String &p_action, JoyAxis p_axis) {
	KeshBindingConfig config;
	KeshLogicalAxis axis;
	axis.add_input(KeshInputSource { KeshDeviceType::GAMEPAD, static_cast<int64_t>(p_axis) }, Vector2(1, 0));
	config.set_axis(axis);
	Array bindings;
	bindings.push_back(KeshInputBindings::config_to_dict(config));
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

static Ref<InputEventJoypadMotion> axis_event(JoyAxis p_axis, float p_value, int p_device) {
	return InputEventJoypadMotion::create_reference(p_axis, p_value, p_device);
}

TEST_CASE("[SceneTree][KeshGame] the Frame Refresh pump ticks covered Axes, still values repeat") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	const int pad_id = 9; // a pad slot no real hardware occupies; set_joy_axis needs no live device
	Ref<KeshDeviceInstance> pad = Input::get_singleton()->get_device_registry().connect_device(pad_id, KeshDeviceType::GAMEPAD, "doctest pad");
	REQUIRE(pad.is_valid());

	KeshActionRegistry registry;
	Ref<KeshInputAction> move = make_action("pump_move"); // the responder re-fires on still ticks
	move->set_responder(true);
	move->set_type(KeshInputAction::Type::AXIS_1D); // R18 shape law (S8e door): Logical Axis rows bind only Axis-shaped Actions
	registry.register_action(move, "test");
	Ref<KeshInputAction> slow = make_action("pump_slow"); // the non-responder never sees still ticks
	slow->set_type(KeshInputAction::Type::AXIS_1D);
	registry.register_action(slow, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> move_list = make_axis_list("pump_move", JoyAxis::LEFT_X);
	Ref<KeshActionList> slow_list = make_axis_list("pump_slow", JoyAxis::RIGHT_X);
	REQUIRE(bindings.register_list(move_list, error));
	REQUIRE(bindings.register_list(slow_list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(pad);
	player->set_user(user);
	player->add_action_list(move_list, 0);
	player->add_action_list(slow_list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> listener = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> h_listen = player->add_notify_consumer(listener, 0);

	// Spend each Axis Action's fresh-build wait with one seen release.
	root->push_input(axis_event(JoyAxis::LEFT_X, 0.0, pad_id), true);
	root->push_input(axis_event(JoyAxis::RIGHT_X, 0.0, pad_id), true);
	log.clear();

	// Frame 1: both Axes move off rest - first sightings are fresh, both establish.
	Input::get_singleton()->set_joy_axis(pad_id, JoyAxis::LEFT_X, 0.8f);
	Input::get_singleton()->set_joy_axis(pad_id, JoyAxis::RIGHT_X, 0.7f);
	run_pump_frame(player);
	CHECK(log == Vector<String>({ "action:1", "action:1" }));
	CHECK(player->is_state_pressed("pump_move"));
	CHECK(player->is_state_pressed("pump_slow"));
	log.clear();

	// Frame 2: still values - the responder re-fires marked, the non-responder stays silent.
	run_pump_frame(player);
	REQUIRE(log.size() == 1); // exactly one re-fire: pump_slow never sees the repeat
	CHECK(listener->last_event->get_action_name() == "pump_move");
	CHECK(listener->last_event->is_pressed());
	CHECK(listener->last_event->is_repeat());
	CHECK(player->is_state_pressed("pump_move")); // the re-fire touches no state
	log.clear();

	// A moved value over an active Action re-establishes silently: the activation
	// never changed, so the state machine has no edge to broadcast - the actual
	// axis value is the value layer's story (S8), not a second "down".
	Input::get_singleton()->set_joy_axis(pad_id, JoyAxis::LEFT_X, 0.5f);
	run_pump_frame(player);
	CHECK(log.is_empty());
	CHECK(player->is_state_pressed("pump_move"));
	log.clear();

	// Crossing back below the deadzone is a moving value: the release retires, unmarked.
	Input::get_singleton()->set_joy_axis(pad_id, JoyAxis::LEFT_X, 0.05f);
	run_pump_frame(player);
	REQUIRE(log.size() == 1);
	CHECK(listener->last_event->get_action_name() == "pump_move");
	CHECK_FALSE(listener->last_event->is_pressed());
	CHECK_FALSE(listener->last_event->is_repeat());
	CHECK_FALSE(player->is_state_pressed("pump_move"));
	log.clear();

	// A frame of universal stillness speaks nothing: the rested Axis's still release tick
	// is silent, and so is every covered Axis' still press.
	Input::get_singleton()->set_joy_axis(pad_id, JoyAxis::RIGHT_X, 0.7f);
	run_pump_frame(player); // RIGHT_X still 0.7 (responder-less Action), LEFT_X still 0.05 (rested)
	CHECK(log.is_empty());
	CHECK_FALSE(root->is_input_handled()); // nothing resolved: the ticks pass on
	CHECK(player->is_state_pressed("pump_slow")); // held across the silent frames

	Input::get_singleton()->set_joy_axis(pad_id, JoyAxis::RIGHT_X, 0.0f); // leave everything at rest
	root->push_input(axis_event(JoyAxis::RIGHT_X, 0.0, pad_id), true);
	CHECK_FALSE(player->is_state_pressed("pump_slow"));

	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
	Input::get_singleton()->get_device_registry().disconnect_device(pad_id);
}

TEST_CASE("[SceneTree][KeshGame] the Input facade answers mid-pass polls through the resolving Player") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	// Both surfaces ship bound for script callers.
	CHECK(Input::get_singleton()->has_method("get_action_value"));
	CHECK(Input::get_singleton()->has_method("get_action_vector"));
	CHECK(Input::get_singleton()->has_method("get_action_axis_value"));

	KeshActionRegistry registry;
	registry.register_action(make_action("jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();
	CHECK(player->has_method("get_action_value")); // the Player mirror is the context-less poll's legitimate home

	// Outside any pass the facade has no Player to answer from: a logged
	// developer error returning NAN, never a fabricated rest (D4).
	CHECK(std::isnan(Input::get_singleton()->get_action_value("jump")));

	root->push_input(key_event(41, false), true); // the R19 warm-up release

	// The UI action loop runs inside the transaction: mid-pass, the facade reads
	// the provisional union while Commit has not yet run.
	Ref<SeatProbe> ui_seat = make_seat_probe(1, nullptr);
	ui_seat->facade_action = "jump";
	Ref<SeatProbe> barrier = make_seat_probe(2, nullptr);
	barrier->facade_action = "jump";
	Ref<KeshInputRegistration> h_ui = root->add_pre_ui_hook(ui_seat, 0);
	Ref<KeshInputRegistration> h_barrier = root->add_post_game_hook(barrier, 0);

	root->push_input(key_event(41, true), true);
	CHECK(ui_seat->facade_value == doctest::Approx(1.0)); // provisional, seen from inside the pass
	CHECK(player->get_action_value("jump") == doctest::Approx(1.0)); // and committed at the boundary the pass still owns

	// The pass's tail clears the context: the same poll is an error again.
	CHECK(std::isnan(Input::get_singleton()->get_action_value("jump")));
	root->push_input(key_event(41, false), true); // release

	// The sole discard clears too: the Barrier halts after Resolution, reads the
	// provisional activation through the facade, and the discard still lands -
	// committed state never activated, context gone.
	barrier->halt_state = true;
	root->push_input(key_event(41, true), true);
	CHECK(barrier->facade_value == doctest::Approx(1.0)); // sampled inside the doomed pass
	CHECK_FALSE(player->is_state_pressed("jump")); // the provisional activation died uncommitted
	CHECK(std::isnan(Input::get_singleton()->get_action_value("jump"))); // no halt path strands the context
	barrier->halt_state = false;

	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the D4 pass context answers the legacy action queries") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	// Resolution rides the Game's local registry; the D4 lanes read filters and
	// types from the singleton's. Both Actions must therefore be registered twice.
	KeshActionRegistry registry;
	registry.register_action(make_action("s12_song", KeshInputAction::Filter::GAME), "test");
	registry.register_action(make_action("s12_tap", KeshInputAction::Filter::UI), "test");
	Input::get_singleton()->get_action_registry().register_action(make_action("s12_song", KeshInputAction::Filter::GAME), "test");
	Input::get_singleton()->get_action_registry().register_action(make_action("s12_tap", KeshInputAction::Filter::UI), "test");

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list;
	list.instantiate();
	Array song_rows;
	song_rows.push_back(KeshInputBindings::config_to_dict(make_config(41)));
	Array tap_rows;
	tap_rows.push_back(KeshInputBindings::config_to_dict(make_config(42)));
	list->add_entry("s12_song", song_rows);
	list->add_entry("s12_tap", tap_rows);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Ref<SeatProbe> seat = make_seat_probe(9, nullptr);
	seat->d4_song = "s12_song";
	seat->d4_tap = "s12_tap";
	seat->d4_song_code = 41;
	seat->d4_tap_code = 42;
	seat->d4_clone_leg = true; // S12e: the clone audit rides this route
	Ref<KeshInputRegistration> hook = root->add_pre_ui_hook(seat, 0);

	root->push_input(key_event(41, false), true); // the R19 warm-up: one seen release per fresh tower
	root->push_input(key_event(42, false), true);
	root->push_input(key_event(41, true), true); // the GAME Action presses (committing this pass)

	// The next pass opens the context the seat's samples ride (D4).
	root->push_input(key_event(42, true), true);
	CHECK(seat->d4_song_pressed); // the GAME Action answers the singleton poll from the pass Player, InputMap absent or not
	CHECK(seat->d4_tap_pressed); // the UI Action likewise, provisioned read as pressed
	CHECK(seat->d4_song_just); // the press committed this same frame stamps "just"
	CHECK(seat->d4_song_strength == doctest::Approx(1.0));
	CHECK(seat->d4_song_raw == doctest::Approx(1.0)); // Kesh composes once: raw and composed share the answer
	CHECK(seat->d4_temp_tap_pressed); // the memberless copy answers through the open pass
	CHECK_FALSE(seat->d4_temp_song_pressed); // R5: the GAME-only Action never answers the GUI path, chord or no chord
	CHECK(seat->d4_clone_had_member); // the pass had stamped the live event's routing member
	CHECK(seat->d4_clone_member_null); // duplicate() sheds it: the stamps survive no clone
	CHECK(seat->d4_clone_answers); // and the open pass still answers for the clone (D4 context lane)
	CHECK(seat->d4_trio_pressed); // the scripted trio answers mid-pass like the singleton poll (scoped-query law)
	CHECK(seat->d4_trio_just); // the trio's "just" reads the same frame stamp
	CHECK(seat->d4_trio_pressed == seat->d4_song_pressed); // one truth: Player-scoped and singleton reads never diverge

	// Past the pass tail the context is gone: the game process answers its default
	// (a logged developer error), never the global map.
	CHECK_FALSE(Input::get_singleton()->is_action_pressed("s12_song", false));
	CHECK(Input::get_singleton()->get_action_strength("s12_song", false) == 0.0);

	// The seat's mid-pass action_press was dropped: open the editor lane and ask
	// the global map - the write would show there had it landed. It shows nothing.
	InputMap::get_singleton()->add_action("s12_tap");
	Engine::get_singleton()->set_editor_hint(true);
	CHECK_FALSE(Input::get_singleton()->is_action_pressed("s12_tap", false)); // the split-brain write left no trace
	Engine::get_singleton()->set_editor_hint(false);
	InputMap::get_singleton()->erase_action("s12_tap");

	root->push_input(key_event(42, false), true); // release both, then tear down like the local-fixture tests
	root->push_input(key_event(41, false), true);
	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] clones shed every Kesh stamp") {
	SceneTree *tree = SceneTree::get_singleton();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);
	Ref<KeshPlayer> player = game->create_player(0);

	// The law the S11 headers state and S12 audits: the three Kesh stamps ride no
	// clone - Resource::duplicate copies exported properties, and the stamps are
	// private, never-exported members. The payload properties do ride.
	const Ref<InputEventKey> key = key_event(42, true);
	key->set_routing_player(player.ptr());
	key->set_kesh_pump_repeat(true);
	key->set_kesh_synthetic(true);

	const Ref<InputEventKey> clone = key->duplicate(); // the line_edit.cpp:1044 idiom
	CHECK(clone->get_keycode() == key->get_keycode()); // the payload rides
	CHECK(clone->is_pressed());
	CHECK(clone->get_device() == key->get_device());
	CHECK(clone->get_routing_player() == nullptr);
	CHECK_FALSE(clone->is_kesh_pump_repeat());
	CHECK_FALSE(clone->is_kesh_synthetic());

	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_device(48);
	button->set_button_index(MouseButton::LEFT);
	button->set_pressed(true);
	button->set_routing_player(player.ptr());
	button->set_kesh_pump_repeat(true);
	button->set_kesh_synthetic(true);

	Ref<InputEventMouseButton> moved = button->xformed_by(Transform2D()); // the Viewport's own transform clone
	CHECK(moved->get_routing_player() == nullptr);
	CHECK_FALSE(moved->is_kesh_pump_repeat());
	CHECK_FALSE(moved->is_kesh_synthetic());

	// Only the clone sheds: the stamped original keeps its provenance until it dies.
	CHECK(key->is_kesh_synthetic());

	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the implicit Player query finds the seat, never makes one") {
	SceneTree *tree = SceneTree::get_singleton();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);
	Viewport *root = tree->get_root().ptr();

	CHECK(root->get_implicit_player().is_null()); // a bare game Window holds silence: the query never creates a Player

	Ref<KeshPlayer> second = game->create_player(1); // Index 1 seats, but the default seat stays empty
	tree->set_player_viewport(second, root);
	game->drain_pending_mutations();
	CHECK(root->get_implicit_player().is_null()); // the Index-0 seat has no occupant yet

	Ref<KeshPlayer> solo = game->create_player(0);
	tree->set_player_viewport(solo, root);
	game->drain_pending_mutations();
	CHECK(root->get_implicit_player() == solo); // whoever fills Index 0 IS the implicit Player: the same object, never a copy

	tree->set_player_viewport(second, nullptr);
	tree->set_player_viewport(solo, nullptr);
	game->drain_pending_mutations();
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] has_player_at_index speaks for its surface; sibling surfaces may share an Index") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);

	Ref<KeshPlayer> first = game->create_player(0);
	Ref<KeshPlayer> second = game->create_player(0); // the same Index twice: legal only while the seats differ

	SubViewport *surface = memnew(SubViewport);
	root->add_child(surface);

	tree->set_player_viewport(first, root);
	game->drain_pending_mutations();
	CHECK(root->has_player_at_index(0));
	CHECK_FALSE(root->has_player_at_index(1));
	CHECK_FALSE(surface->has_player_at_index(0)); // the seat belongs to one surface, not to its siblings

	tree->set_player_viewport(second, surface); // Index Exclusivity stays silent: the Viewport link differs
	game->drain_pending_mutations();
	CHECK(surface->has_player_at_index(0));
	CHECK(root->has_player_at_index(0)); // parallel seats, parallel Indices: siblings unaffected

	tree->set_player_viewport(first, nullptr);
	tree->set_player_viewport(second, nullptr);
	game->drain_pending_mutations();
	CHECK_FALSE(root->has_player_at_index(0)); // a released seat leaves the query too
	CHECK_FALSE(surface->has_player_at_index(0));

	root->remove_child(surface);
	memdelete(surface);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the dispatch roster runs one consume pass per member and a halt stays local") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("roster_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("roster_jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	// Two Players, one Index, two surfaces (R35 siblings): each User holds the
	// composite keyboard, so both surfaces hear the same device.
	Ref<KeshPlayer> on_root = game->create_player(0);
	Ref<KeshPlayer> on_surface = game->create_player(0);
	const Ref<KeshDeviceInstance> composite = Input::get_singleton()->get_keyboard_mouse_instance();
	Ref<KeshUser> first_user = Engine::get_singleton()->create_user();
	first_user->set_input_device(composite);
	on_root->set_user(first_user);
	Ref<KeshUser> second_user = Engine::get_singleton()->create_user();
	second_user->set_input_device(composite);
	on_surface->set_user(second_user);
	on_root->add_action_list(list, 0);
	on_surface->add_action_list(list, 0);

	SubViewport *surface = memnew(SubViewport);
	root->add_child(surface);
	tree->set_player_viewport(on_root, root);
	tree->set_player_viewport(on_surface, surface);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> root_pre = make_seat_probe(1, &log);
	Ref<SeatProbe> surface_pre = make_seat_probe(2, &log);
	Ref<KeshInputRegistration> h_root = root->add_pre_ui_hook(root_pre, 0);
	Ref<KeshInputRegistration> h_surface = surface->add_pre_ui_hook(surface_pre, 0);

	Array roster;
	roster.push_back(root);
	roster.push_back(surface);
	root->set_viewports(roster);
	CHECK(root->get_viewports().size() == 2);

	// Warm-ups spend both towers' Fresh Press wait: both raw hooks hear the one
	// event (order among siblings is unspecified), and nobody acts - an event
	// unconsumed everywhere says false at Window level (R35).
	CHECK_FALSE(root->dispatch_input(key_event(41, false)));
	Vector<String> spoken = log;
	spoken.sort(); // siblings are parallel: their hooks may answer in either order
	CHECK(spoken == Vector<String>({ "raw:1", "raw:2" }));
	log.clear();

	// One dispatch presses BOTH siblings: each surface takes its own pass.
	CHECK(root->dispatch_input(key_event(41, true)));
	CHECK(on_root->is_state_pressed("roster_jump"));
	CHECK(on_surface->is_state_pressed("roster_jump"));
	CHECK(root->dispatch_input(key_event(41, false)));
	CHECK_FALSE(on_root->is_state_pressed("roster_jump"));
	CHECK_FALSE(on_surface->is_state_pressed("roster_jump"));
	log.clear();

	// A halt is local: the root member halts its own pass, the sibling still
	// hears and lands its Action - roster order grants no privilege.
	root_pre->halt_raw = true;
	CHECK(root->dispatch_input(key_event(41, true)));
	CHECK_FALSE(on_root->is_state_pressed("roster_jump")); // its own halt ended only its pass
	CHECK(on_surface->is_state_pressed("roster_jump")); // the sibling is unaffected
	Vector<String> halting = log;
	halting.sort(); // the halting member spoke its raw hook and nothing after; the sibling answered the Action too
	CHECK(halting == Vector<String>({ "action:2", "raw:1", "raw:2" }));
	root_pre->halt_raw = false;
	CHECK(root->dispatch_input(key_event(41, false))); // leave everything released
	log.clear();

	// An event no member hears dies quietly: false, and no hook even runs.
	Ref<InputEventKey> stranger = key_event(42, true);
	stranger->set_device(7);
	CHECK_FALSE(root->dispatch_input(stranger));
	CHECK(log.is_empty());

	// A bad entry refuses the whole call: the roster stands as it was, and a
	// member listed twice still takes exactly one pass.
	Array mixed;
	mixed.push_back(root);
	mixed.push_back(String("not a viewport"));
	root->set_viewports(mixed); // the error print is the expected other half of this check
	CHECK(root->get_viewports().size() == 2);
	Array doubled;
	doubled.push_back(root);
	doubled.push_back(root);
	doubled.push_back(surface);
	root->set_viewports(doubled);
	CHECK(root->get_viewports().size() == 2); // dedup: one consume pass per member

	// The default roster is {root}: a cleared list leaves only this Window.
	root->set_viewports(Array());
	CHECK(root->get_viewports().is_empty());
	CHECK_FALSE(root->dispatch_input(key_event(41, false)));
	CHECK(log == Vector<String>({ "raw:1" })); // the surface is off the roster: silent

	tree->set_player_viewport(on_root, nullptr);
	tree->set_player_viewport(on_surface, nullptr);
	game->drain_pending_mutations();
	root->remove_child(surface);
	memdelete(surface);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] focus-out hands the game pipeline its held input") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("focus_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("focus_jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> seat = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> h_seat = player->add_notify_consumer(seat, 0);

	root->push_input(key_event(41, false), true); // the tower's wait, spent
	root->push_input(key_event(41, true), true);  // pressed the normal way, commit and all
	REQUIRE(player->is_state_pressed("focus_jump"));
	log.clear();

	tree->notification(Node::NOTIFICATION_APPLICATION_FOCUS_IN); // return brings no release law
	CHECK(player->is_state_pressed("focus_jump"));
	CHECK(log.is_empty());

	// Focus-out (R11): the OS will never deliver this release, so the tree's
	// notice sends the Game's roll call - the held contribution retires now.
	tree->notification(Node::NOTIFICATION_APPLICATION_FOCUS_OUT);
	CHECK_FALSE(player->is_state_pressed("focus_jump")); // immediate: releases never wait for a commit
	REQUIRE(seat->last_event.is_valid());                 // and the seat hears the deactivation
	CHECK_FALSE(seat->last_event->is_pressed());
	CHECK(seat->last_event->get_source_event().is_null()); // the focus loss is the cause: no event to blame
	CHECK(log == Vector<String>({ "action:1" }));
	CHECK(player->is_awaiting_fresh_press("focus_jump")); // the round trip must restart from a release

	root->push_input(key_event(41, true), true); // the key that never lifted speaks on return, and is not heard
	CHECK_FALSE(player->is_state_pressed("focus_jump"));

	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the focus path is the Barrier's default occupant") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("type_song"), "test"); // BOTH: the UI loop offers it, so the lockout leg can speak
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("type_song", 65); // 'A': printable and bound - the R2 collision
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	LineEdit *edit = memnew(LineEdit);
	root->add_child(edit);
	edit->grab_focus();

	Vector<String> log;
	Ref<SeatProbe> ui_seat = make_seat_probe(1, &log);      // a PRE hook: raw first verb, Action Events at the UI loop
	Ref<SeatProbe> barrier_seat = make_seat_probe(2, &log); // authored Consumer on the Barrier's own seat
	Ref<KeshInputRegistration> h_ui = root->add_pre_ui_hook(ui_seat, 0);
	Ref<KeshInputRegistration> h_barrier = root->add_post_game_hook(barrier_seat, 0);

	Ref<InputEventKey> typed = key_event(65, true);
	typed->set_unicode('a'); // LineEdit reads text from the payload the OS carries

	root->push_input(key_event(65, false), true); // the warm-up release: unaccepted, silent
	log.clear();

	// The default occupant: the key types, and the same halt discards its provisional
	// activation - a key that types cannot also press (R2, split-brain impossible).
	root->push_input(typed, true);
	CHECK(edit->get_text() == String("a"));
	CHECK_FALSE(player->is_state_pressed("type_song"));
	CHECK(log == Vector<String>({ "raw:1", "action:1", "state:2" })); // every seat spoke and claimed nothing; the focus owner took
	log.clear();
	root->push_input(key_event(65, false), true); // a release retires nothing that never committed
	CHECK_FALSE(player->is_state_pressed("type_song"));
	log.clear();

	// An authored Consumer claims what its seat is offered, before the default is reached.
	barrier_seat->halt_state = true;
	root->push_input(typed, true);
	CHECK(edit->get_text() == String("a"));           // the claim came before the offer
	CHECK_FALSE(player->is_state_pressed("type_song")); // and it is the same sole discard
	log.clear();
	root->push_input(key_event(65, false), true);
	log.clear();
	barrier_seat->halt_state = false;

	// A processed UI response locks the Barrier out (R37 tail): the key reaches neither
	// the LineEdit nor the seat - and the commit still runs; a UI answer is not a discard.
	ui_seat->halt_action = true;
	root->push_input(typed, true);
	CHECK(edit->get_text() == String("a"));
	CHECK(player->is_state_pressed("type_song"));
	CHECK(log == Vector<String>({ "raw:1", "action:1" })); // the Barrier seat was never consulted
	log.clear();
	root->push_input(key_event(65, false), true); // the release retires at once (releases law)
	CHECK_FALSE(player->is_state_pressed("type_song"));
	log.clear();
	ui_seat->halt_action = false;

	// An unclaimed key is a game key: with no focus owner, the same press commits.
	edit->release_focus();
	root->push_input(typed, true);
	CHECK(edit->get_text() == String("a"));
	CHECK(player->is_state_pressed("type_song"));
	CHECK(log == Vector<String>({ "raw:1", "action:1", "state:2" })); // every seat still spoke - sovereignty covers the owned key only
	log.clear();
	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("type_song"));

	root->remove_child(edit);
	memdelete(edit);
	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the Injection doors stamp and the hardware lanes never do") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("stamp_song"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("stamp_song", 65);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	tree->set_player_viewport(player, root);
	game->drain_pending_mutations();

	Vector<String> log;
	Ref<SeatProbe> hook = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> h_hook = root->add_pre_ui_hook(hook, 0);

	root->push_input(key_event(65, false), true); // the warm-up release: spent, silent
	log.clear();

	// push_input is the transport OS arrival rides: through the same route, unstamped (R21).
	root->push_input(key_event(65, true), true);
	CHECK(player->is_state_pressed("stamp_song"));
	CHECK_FALSE(hook->raw_synthetic);
	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("stamp_song"));

	// dispatch_input is the script's door: the pass carries the stamp, the caller's object never does.
	Ref<InputEventKey> mine = key_event(65, true);
	root->dispatch_input(mine);
	CHECK(player->is_state_pressed("stamp_song")); // the stamp changed nothing: resolution is identical to hardware (R21)
	CHECK(hook->raw_synthetic);
	CHECK_FALSE(mine->is_kesh_synthetic());
	root->dispatch_input(key_event(65, false));
	CHECK_FALSE(player->is_state_pressed("stamp_song"));

	// The stamp has no script-side setter to forge it (R21; the inject door's own
	// stamped-notice leg lives in the player suite, beside the door itself).
	CHECK_FALSE(mine->has_method("set_kesh_synthetic"));
	CHECK_FALSE(mine->has_method("set_synthetic"));

	h_hook = Ref<KeshInputRegistration>();
	tree->set_player_viewport(player, nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

} // namespace TestKeshGameHosting
