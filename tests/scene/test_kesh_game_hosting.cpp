// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_game_hosting)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_game_director.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_device_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "editor/kesh_editor_game.h"
#include "scene/gui/line_edit.h"
#include "scene/main/kesh_viewport_widget.h"
#include "scene/main/kesh_window_widget.h"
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
// the holder surface the routing pass drives.
class SeatProbe : public KeshRefCountedConsumer
{
public:
	int id = 0;
	bool halt_action = false;
	bool halt_raw = false;
	bool halt_state = false;
	Vector<String> *log = nullptr;
	Ref<KeshActionEvent> last_event; // the routing test inspects what the seat received
	bool source_answers_action = false; // the in-pass answer, sampled during the broadcast
	const char *facade_action = nullptr; // when set, the seat polls the Input facade mid-pass
	double facade_value = NAN;
	bool raw_from_device = true; // the raw step samples the Injection provenance of the event it answered
	// Provenance samples: when d4_song names a GAME-filtered Action, the seat asks the
	// legacy singleton and memberless event copies mid-pass. The answers must come
	// from the pass context; the global map is never a game-side source.
	const char *d4_song = nullptr; // GAME-filtered: answers singleton polls, never the GUI path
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
	bool d4_clone_leg = false; // the clone audit sampled mid-pass on the live routed event
	bool d4_clone_had_member = false;
	bool d4_clone_member_null = true;
	bool d4_clone_answers = false;
	bool d4_trio_pressed = false; // the scripted presence trio sampled mid-pass, same breath as the singleton poll
	bool d4_trio_just = false;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (log != nullptr) {
			log->push_back(vformat("action:%d", id));
		}
		if (facade_action != nullptr) {
			facade_value = Input::get_singleton()->get_action_value(StringName(facade_action)); // the mid-pass facade sample
		}
		if (d4_song != nullptr) {
			Input *input = Input::get_singleton();
			d4_song_pressed = input->is_action_pressed(StringName(d4_song), false);
			d4_tap_pressed = d4_tap != nullptr && input->is_action_pressed(StringName(d4_tap), false);
			d4_song_just = input->is_action_just_pressed(StringName(d4_song), false);
			d4_song_strength = input->get_action_strength(StringName(d4_song), false);
			d4_song_raw = input->get_action_raw_strength(StringName(d4_song), false);
			d4_temp_tap_pressed = key_event(d4_tap_code, true)->is_action_pressed(StringName(d4_tap)); // memberless copy: the open pass answers
			d4_temp_song_pressed = key_event(d4_song_code, true)->is_action_pressed(StringName(d4_song)); // the GAME filter never answers the GUI path
			if (p_action_event.is_valid() && p_action_event->get_player().is_valid()) {
				const Ref<KeshPlayer> announcer = p_action_event->get_player();
				d4_trio_pressed = announcer->is_action_pressed(p_action_event->get_action_name()); // the trio is the same read at the same breath
				d4_trio_just = announcer->is_action_just_pressed(p_action_event->get_action_name());
			}
			input->action_press(StringName(d4_tap)); // the mid-pass write must drop; the test reads the untouched global map after the pass
			if (d4_clone_leg && p_action_event.is_valid() && p_action_event->get_source_event().is_valid()) {
				const Ref<InputEvent> routed = p_action_event->get_source_event();
				d4_clone_had_member = routed->get_routing_player() != nullptr; // the pass stamped the member: the leg is not vacuous
				const Ref<InputEvent> clone = routed->duplicate(); // the widget clone idiom (LineEdit's cursor-motion path does this)
				d4_clone_member_null = clone->get_routing_player() == nullptr; // the clone sheds the member
				d4_clone_answers = clone->is_action_pressed(p_action_event->get_action_name()); // and the open pass adopts it (the mid-pass lane)
			}
		}
		last_event = p_action_event;
		source_answers_action = p_action_event.is_valid() && p_action_event->get_source_event().is_valid() &&
				p_action_event->get_source_event()->is_action_pressed(p_action_event->get_action_name());
		return halt_action;
	}

	virtual bool consume_raw(const Ref<InputEvent> &p_event, Window *p_window) override {
		if (log != nullptr) {
			log->push_back(vformat("raw:%d", id));
		}
		raw_from_device = p_event.is_valid() && p_event->is_from_device(); // the provenance sample
		return halt_raw;
	}

	virtual bool consume_input(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("state:%d", id));
		}
		if (facade_action != nullptr) {
			facade_value = Input::get_singleton()->get_action_value(StringName(facade_action)); // the mid-pass facade sample, Barrier leg
		}
		return halt_state;
	}
};

static Ref<SeatProbe> make_seat_probe(int p_id, Vector<String> *p_log) {
	Ref<SeatProbe> probe;
	probe.instantiate();
	probe->id = p_id;
	probe->log = p_log;
	return probe;
}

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
	first->drain_pending_player_mutations();

	Ref<KeshGame> second;
	second.instantiate();
	tree->set_current_game(second); // the swap law: the old Game's Players retire, its Users do not
	CHECK(first->get_players().size() == 0);
	CHECK(player->get_user().is_null()); // the seat is gone; the person is not
	CHECK(player->get_player_index() == 4);
	CHECK(tree->get_current_game() == second);
	CHECK(Engine::get_singleton()->get_users().size() == users_seated);
	CHECK(user.is_valid());

	second->drain_pending_player_mutations();
	tree->set_current_game(Ref<KeshGame>());
	CHECK(tree->get_current_game().is_null());
}

TEST_CASE("[SceneTree][KeshGame] the view slot is a free Director pairing; the Index law bites at the User link") {
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *root = tree->get_root().ptr();
	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);

	Ref<KeshGameDirector> director;
	director.instantiate();

	Ref<KeshPlayer> a = game->create_player(0);
	Ref<KeshPlayer> b = game->create_player(0); // same Index: legal data until BOTH are seated

	a->set_viewport(root);
	CHECK(a->get_viewport() == nullptr); // queued like every other mutation

	b->set_viewport(root); // the slot is a free pairing: two Players may pair one Window - shared-screen layout
	game->drain_pending_player_mutations();
	CHECK(a->get_viewport() == root);
	CHECK(b->get_viewport() == root);

	// The Director's door writes the same slot and reads the APPLIED value.
	director->set_player_view_slot(a, nullptr);
	CHECK(director->get_player_view_slot(a) == root); // queued: the read stays applied-only
	game->drain_pending_player_mutations();
	CHECK(director->get_player_view_slot(a) == nullptr);
	director->set_player_view_slot(a, root);
	game->drain_pending_player_mutations();
	CHECK(director->get_player_view_slot(a) == root);

	// The Index law is GENERAL: it strikes at the User link, and the
	// pairing says nothing either way - no Window qualifier survives.
	Ref<KeshUser> user_a = Engine::get_singleton()->create_user();
	a->set_user(user_a); // the first seat at Index 0 links freely
	CHECK(a->get_user() == user_a);

	Ref<KeshUser> user_b = Engine::get_singleton()->create_user();
	b->set_user(user_b); // refused: two seated Players cannot share Player Index 0
	CHECK(b->get_user().is_null());

	b->set_player_index(1); // standing at another Index, the link opens
	game->drain_pending_player_mutations();
	b->set_user(user_b);
	CHECK(b->get_user() == user_b);

	Ref<KeshPlayer> c = game->create_player(1); // created unseated beside b's Index: legal until it seats
	Ref<KeshUser> user_c = Engine::get_singleton()->create_user();
	c->set_user(user_c); // refused: Index 1 belongs to seated b
	CHECK(c->get_user().is_null());

	a->set_user(Ref<KeshUser>()); // a seat leaving only frees the law up...
	b->set_user(Ref<KeshUser>());
	b->set_player_index(0); // ...and the same Index may seat the other Player after the drain
	game->drain_pending_player_mutations();
	b->set_user(user_b);
	CHECK(b->get_user() == user_b);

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
	game->drain_pending_player_mutations();
	REQUIRE(player->get_binding_table().get_winner_count() == 1);

	bindings.add_binding(list, "kesh_gh_watch", make_config(42)); // materializes the pair: default [41] copied, joined by [42]
	bindings.remove_binding(list, "kesh_gh_watch", make_config(41)); // direct C++ edit: no wrapper signal, so the tables must stay frozen
	game->drain_pending_player_mutations();
	CHECK(player->get_binding_table().find(chord_for(41)) != nullptr);

	Input::get_singleton()->emit_signal(KeshInputSignal::input_bindings_changed()); // what the Input mutator wrappers emit on every stored change
	game->drain_pending_player_mutations();
	CHECK(player->get_binding_table().find(chord_for(41)) == nullptr); // the wake reached the hosted Game and the rebuild ran
	CHECK(player->get_binding_table().find(chord_for(42)) != nullptr);

	tree->set_current_game(Ref<KeshGame>());
}

TEST_CASE("[SceneTree][KeshGame] the tower declarations are stored per Viewport: stamped game-ness, pinned Game") {
	// The tree-derived game role is retired: a tower declares itself and declarations never
	// propagate - stamping a Window moves nothing for its child towers, and a lone Viewport is simply an unstamped one.
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *root = tree->get_root().ptr();
	const bool boot_stamp = root->is_game_viewport(); // whatever an earlier case left standing, this case restores it

	SubViewport *fresh = memnew(SubViewport);
	CHECK_FALSE(fresh->is_game_viewport()); // a fresh tower is a plain one: the declaration defaults false
	memdelete(fresh);

	root->set_game_viewport(true);
	CHECK(root->is_game_viewport());
	root->set_game_viewport(false);
	CHECK_FALSE(root->is_game_viewport()); // the stamp round-trips

	SubViewport *child = memnew(SubViewport);
	root->add_child(child);
	root->set_game_viewport(true);
	CHECK_FALSE(child->is_game_viewport()); // no inheritance: a stamped parent makes no child a game-owned tower
	child->set_game_viewport(true);
	CHECK(child->is_game_viewport()); // a non-Window tower may declare itself too
	root->set_game_viewport(false);
	CHECK(child->is_game_viewport()); // and un-stamping the parent leaves the child's own declaration intact
	root->remove_child(child);
	memdelete(child);

	SubViewport *loose = memnew(SubViewport);
	CHECK_FALSE(loose->is_game_viewport()); // outside a tree there is no law but the tower's own stamp
	loose->set_game_viewport(true);
	CHECK(loose->is_game_viewport());
	memdelete(loose);

	Ref<KeshGame> pinned;
	pinned.instantiate();
	CHECK(root->get_host_game().is_null()); // by default a tower answers the process Current Game
	root->set_host_game(pinned);
	CHECK(root->get_host_game() == pinned); // the slot pins
	root->set_host_game(Ref<KeshGame>());
	CHECK(root->get_host_game().is_null()); // and release returns it to the process law

	root->set_game_viewport(boot_stamp);
}

TEST_CASE("[SceneTree][KeshGame] the game's viewport declaration: unset is primary, set names the tower") {
	// The mirror of the tower's pin: the declaration is data on the Game, and tower resolution climbs
	// to the carrier Window - the only branch of push_input where a pass opens. Setting it never touches the tower.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();

	Ref<KeshGame> game;
	game.instantiate();
	CHECK(game->get_viewport() == nullptr); // a fresh Game is the primary Game by default
	CHECK(game->get_input_tower() == nullptr); // primary means no tower names it: injection is global

	SubViewport *inner = memnew(SubViewport);
	root->add_child(inner);
	game->set_viewport(inner);
	CHECK(game->get_viewport() == inner); // the declaration round-trips
	CHECK(game->get_input_tower() == root); // resolution climbs to the carrier Window, never the SubViewport itself
	CHECK_FALSE(inner->is_game_viewport()); // setting declared nothing on the tower: stamping stays the carrier's own law
	CHECK(inner->get_host_game().is_null()); // and pinning stays the carrier's own law too

	Window *extra = memnew(Window);
	root->add_child(extra); // in-tree law: the climb needs a tree, and a parented Window still answers its own tower
	game->set_viewport(extra);
	CHECK(game->get_input_tower() == extra);
	root->remove_child(extra);
	memdelete(extra);

	SubViewport *loose = memnew(SubViewport); // declared but unparented: no carrier exists yet, so no tower resolves
	game->set_viewport(loose);
	CHECK(game->get_input_tower() == nullptr);
	root->add_child(loose); // the carrier arrives with the parentage: the same declaration now names the root Window
	CHECK(game->get_input_tower() == root);
	root->remove_child(loose);
	game->set_viewport(nullptr);
	CHECK(game->get_input_tower() == nullptr); // release returns the Game to the primary law

	SubViewport *dead = memnew(SubViewport);
	root->add_child(dead);
	game->set_viewport(dead);
	root->remove_child(dead);
	memdelete(dead); // the carrier dies while still declared
	CHECK(game->get_viewport() == nullptr); // a spent declaration reads as unset: the Game never touches freed memory
	CHECK(game->get_input_tower() == nullptr);

	root->remove_child(inner);
	memdelete(inner);
}

TEST_CASE("[SceneTree][KeshGame] the editor Game is the one-Player door: the second creation refuses while a seat exists") {
	// Creation's only door is the Game's own: boot's Player is the FIRST creation and stands; a request made while
	// one exists is refused, so the editor never gains a sibling seat.
	Ref<KeshEditorGame> game;
	game.instantiate();

	const Ref<KeshPlayer> first = game->create_player(0);
	CHECK(first.is_valid());

	const Ref<KeshPlayer> second = game->create_player(1); // the refusal logs its own reason
	CHECK(second.is_null());
	CHECK(game->get_players().size() == 1);
}

TEST_CASE("[SceneTree][KeshGame] host_from_settings: empty names are law, invalid names refuse, valid names host") {
	SceneTree *tree = SceneTree::get_singleton();
	tree->set_current_game(Ref<KeshGame>()); // deterministic start: no Game stands

	String error;
	const Ref<KeshGame> silence = KeshGame::host_from_settings("", "", error);
	CHECK(silence.is_null()); // the by-law silence: no Game class hosts nothing
	CHECK(error.is_empty()); // and silence has nothing to report

	const Ref<KeshGame> ghost = KeshGame::host_from_settings("NoSuchGameClass", "", error);
	CHECK(ghost.is_null());
	CHECK_FALSE(error.is_empty()); // an unhostable name fails with its reason on record

	error = String();
	const Ref<KeshGame> stranger = KeshGame::host_from_settings("Node", "", error); // a class that exists but is no Game
	CHECK(stranger.is_null());
	CHECK_FALSE(error.is_empty());
	CHECK(KeshGame::get_current().is_null()); // and nothing was hosted on the way

	error = String();
	const Ref<KeshGame> misplaced = KeshGame::host_from_settings("KeshEditorGame", "", error); // an editor-API class with the editor hint down: ClassDB refuses it
	CHECK(misplaced.is_null());
	CHECK_FALSE(error.is_empty()); // and the refusal speaks, so a boot that asked for it fails loudly instead of running gameless

	error = String();
	const Ref<KeshGame> plain = KeshGame::host_from_settings("KeshGame", "KeshGameDirector", error);
	CHECK(plain.is_valid());
	CHECK(error.is_empty());
	CHECK(KeshGame::get_current() == plain); // the boot lever hosts while the slot stands empty
	CHECK(plain->get_director().is_valid());
	CHECK(plain->get_director()->is_class("KeshGameDirector")); // the configured governance rode in with the Game

	const Ref<KeshGame> challenger = KeshGame::host_from_settings("KeshGame", "", error);
	CHECK(challenger == plain); // the lever never replaces a standing Game: it answers with what stands
	CHECK(KeshGame::get_current() == plain);

	tree->set_current_game(Ref<KeshGame>()); // leave no hosted Game for the neighbours
}

TEST_CASE("[SceneTree][Editor][KeshGame] with the editor hint raised, the editor Game pair hosts") {
	// The PM/editor boot has the hint up, where ClassDB opens its editor-API classes: this is that boot's lever call.
	SceneTree *tree = SceneTree::get_singleton();
	tree->set_current_game(Ref<KeshGame>()); // deterministic start: no Game stands

	String error;
	const Ref<KeshGame> editor_game = KeshGame::host_from_settings("KeshEditorGame", "KeshEditorGameDirector", error);
	CHECK(editor_game.is_valid()); // the hint raised is the pair's door: both classes instantiate
	CHECK(error.is_empty());
	CHECK(KeshGame::get_current() == editor_game);
	CHECK(editor_game->get_director().is_valid());
	CHECK(editor_game->get_director()->is_class("KeshEditorGameDirector"));

	const Ref<KeshPlayer> first = editor_game->create_player(0);
	CHECK(first.is_valid());
	const Ref<KeshPlayer> second = editor_game->create_player(1); // the one-Player door answers on the hosted instance too
	CHECK(second.is_null());

	tree->set_current_game(Ref<KeshGame>()); // leave no hosted Game for the neighbours
}

TEST_CASE("[SceneTree][KeshGame] the UI input mode defaults Enabled and round-trips") {
	// the game input mode retired with the Viewport - disabling the
	// game loop is a KeshPlayer property now, so the Viewport answers one
	// mode only.
	Viewport *root = SceneTree::get_singleton()->get_root().ptr();
	CHECK(root->get_ui_input_mode() == Viewport::UI_INPUT_MODE_ENABLED);
	CHECK_FALSE(ClassDB::has_method("Viewport", "get_game_input_mode")); // retired, not hidden
	CHECK_FALSE(ClassDB::has_property("Viewport", "game_input_mode"));
	CHECK_FALSE(ClassDB::has_integer_constant("Viewport", "GAME_INPUT_MODE_ENABLED"));

	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_PASSTHROUGH);
	CHECK(root->get_ui_input_mode() == Viewport::UI_INPUT_MODE_PASSTHROUGH);

	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED); // leave the shared root as found
}

TEST_CASE("[SceneTree][KeshGame] Device Hearing follows the User link: no Viewport opens or closes it") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("hear_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("hear_jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	Ref<KeshPlayer> player = game->create_player(0); // no view slot at all: the pairing is in no way the Player's purpose
	player->add_action_list(list, 0);
	const Ref<KeshDeviceInstance> composite = Input::get_singleton()->get_keyboard_mouse_instance();

	root->push_input(key_event(41, false), true); // the warm-up release
	root->push_input(key_event(41, true), true);
	CHECK_FALSE(player->is_state_pressed("hear_jump")); // an unseated seat is input-inert at any tower

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(composite);
	player->set_user(user); // the link IS the seat: the sweep filters by the seated Player's User, windowless
	root->push_input(key_event(41, false), true); // the fresh-press round trip still restarts from a release
	root->push_input(key_event(41, true), true);
	CHECK(player->is_state_pressed("hear_jump")); // hearing arrived with the link, with no Viewport in sight

	root->push_input(key_event(41, false), true); // the held press retires while the seat still hears
	CHECK_FALSE(player->is_state_pressed("hear_jump"));

	player->set_user(Ref<KeshUser>()); // the link leaving ends the hearing: fresh presses reach nobody (state retirement at unseat is the Deactivation law's territory, T6a)
	root->push_input(key_event(41, true), true);
	CHECK_FALSE(player->is_state_pressed("hear_jump"));

	player->set_viewport(root); // pairing the tower changes nothing: an unseated seat stays silent
	game->drain_pending_player_mutations();
	root->push_input(key_event(41, false), true);
	root->push_input(key_event(41, true), true);
	CHECK_FALSE(player->is_state_pressed("hear_jump"));

	root->push_input(key_event(41, false), true); // settle the tower for the tests that follow
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the global hook seats hold Consumers and each dispatch verb has its seat") {
	KeshInputBindings center; // the hook seats are the dispatcher's own table, not the Viewport's

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> post_game = make_seat_probe(3, &log);

	Ref<KeshInputRegistration> h_pre = center.add_pre_ui_hook(pre.ptr(), 10);
	Ref<KeshInputRegistration> h_post = center.add_post_ui_hook(post.ptr(), 0);
	Ref<KeshInputRegistration> h_game = center.add_post_game_hook(post_game.ptr(), 0);
	CHECK(h_pre->get_seat() == KeshInputSeat::PRE_UI_HOOK);
	CHECK(h_post->get_seat() == KeshInputSeat::POST_UI_HOOK);
	CHECK(h_game->get_seat() == KeshInputSeat::POST_GAME_HOOK);

	KeshInputBindingHolder &hooks = center.get_input_registrations();
	CHECK(hooks.get_registration_count(KeshInputSeat::PRE_UI_HOOK) == 1);
	CHECK(hooks.get_registration_count(KeshInputSeat::POST_UI_HOOK) == 1);
	CHECK(hooks.get_registration_count(KeshInputSeat::POST_GAME_HOOK) == 1);
	CHECK(hooks.has_registrations());

	Ref<InputEventKey> event; // InputEvent itself is abstract in C++
	event.instantiate();

	pre->halt_raw = true;
	CHECK(hooks.dispatch_raw(KeshInputSeat::PRE_UI_HOOK, event, nullptr)); // the raw step halts at the pre hook; null window = no carrier yet
	CHECK(log == Vector<String>({ "raw:1" }));
	log.clear();

	CHECK_FALSE(hooks.dispatch_raw(KeshInputSeat::POST_UI_HOOK, event, nullptr)); // the post seat answers false: the step proceeds
	CHECK(log == Vector<String>({ "raw:2" }));
	log.clear();

	post_game->halt_state = true;
	CHECK(hooks.dispatch_state(KeshInputSeat::POST_GAME_HOOK, event)); // the sole discard seat speaks consume_input
	CHECK(log == Vector<String>({ "state:3" }));
	log.clear();

	// The UI action loop reaches the same seats through consume_action:
	Ref<KeshActionEvent> action_event = KeshActionEvent::create(StringName("ui_ok"), Ref<KeshPlayer>(), Ref<InputEvent>(), KeshBinding());
	pre->halt_action = true;
	const Ref<KeshActionContext> ui_context = KeshActionContext::create(action_event->get_action_name(), action_event->get_player());
	CHECK(hooks.dispatch_action(KeshInputSeat::PRE_UI_HOOK, action_event, ui_context)); // every leg carries a context; the registration list is only its first member
	CHECK(action_event->is_processed()); // the dispatch marks the answered event: the game loop will skip it
	CHECK(log == Vector<String>({ "action:1" }));

	hooks.clear_all(); // the retirement shape: seats empty, held handles simply stop routing
	CHECK_FALSE(hooks.has_registrations());
	CHECK_FALSE(hooks.dispatch_raw(KeshInputSeat::PRE_UI_HOOK, event, nullptr));
}

TEST_CASE("[KeshGame] Seat constants are script-visible words pinned to their values") {
	struct Pin { const char *name; int64_t value; };
	const Pin expected[] = {
		{ "PRE_UI_HOOK", 0 }, { "POST_UI_HOOK", 1 }, // the declaration order IS the pass order: the seats read hooks, then the widget chain, then the game
		{ "GAME_BROADCAST", 2 }, { "POST_GAME_HOOK", 3 }, // there is no UI focus-chain seat: the widget chain IS the Focus Path, asked between them
		{ "COUNT", 4 }, // the exposure law (owner, 2026-12-21): an exposed family is exposed whole, COUNT included
	};
	for (const Pin &pin : expected) {
		bool ok = false;
		const int64_t bound = ClassDB::get_integer_constant("KeshInputRegistration", pin.name, &ok);
		CHECK(ok);
		CHECK(bound == pin.value); // the wire ints behind get_seat(): stable across the rename
		CHECK(ClassDB::get_integer_constant_enum("KeshInputRegistration", pin.name) == "KeshInputSeat");
	}
}

TEST_CASE("[SceneTree][KeshGame] mid-pass polls answer each event's Player, not the last swept one") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	announcing->set_user(user);
	sibling->set_user(user); // the sibling holds no list: it sweeps, pins, and resolves nothing
	announcing->add_action_list(list, 0);
	announcing->set_viewport(root);
	sibling->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> hook = make_seat_probe(1, &log); // the UI loop sample
	hook->facade_action = "tap";
	Ref<SeatProbe> listener = make_seat_probe(2, &log); // the broadcast sample
	listener->facade_action = "jump";
	Ref<KeshInputRegistration> h_hook = bindings.add_pre_ui_hook(hook.ptr(), 0);
	Ref<KeshInputRegistration> h_listen = announcing->add_game_notify_consumer(listener.ptr(), 0);

	root->push_input(key_event(44, false), true); // the warm-up releases, spent silently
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
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> listener = make_seat_probe(3, &log);
	Ref<KeshInputRegistration> h_pre = bindings.add_pre_ui_hook(pre.ptr(), 0);
	Ref<KeshInputRegistration> h_post = bindings.add_post_ui_hook(post.ptr(), 0);
	Ref<KeshInputRegistration> h_listen = player->add_game_notify_consumer(listener.ptr(), 0);

	// A freshly built tower waits for one seen release before it answers (the fresh-press guard); the spend is silent:
	// no Action Event rides the pass - the hooks still see the event as raw input, but no seat is answered and nothing
	// is consumed.
	root->push_input(key_event(41, false), true);
	CHECK_FALSE(root->is_input_handled()); // an unactivated row's round trip answers no seats
	CHECK(log == Vector<String>({ "raw:1", "raw:2" })); // the hooks see input; no Action Event exists
	CHECK_FALSE(player->is_state_pressed("jump")); // retiring an unpressed Action changes nothing
	log.clear();

	// A device no Player holds still speaks the global seats: hearing is gone, the sweep simply finds no holder, and
	// the hooks live above it.
	Ref<InputEventKey> stranger = key_event(41, true);
	stranger->set_device(7);
	root->push_input(stranger, true);
	CHECK_FALSE(root->is_input_handled()); // the sweep answered nothing: unconsumed at the carrier
	CHECK(log == Vector<String>({ "raw:1", "raw:2" })); // the sheet spoke once for the unheard event (the seat listener never heard: no Action Event exists)
	log.clear();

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
	// Inside the pass the source event answered from the routed Player's table.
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

	// Disabling the Player's game input silences the broadcast only:
	// Resolution, commit and consuming all stand - and it rides the queue,
	// landing at the pass head.
	player->set_game_input_disabled(true);
	root->push_input(key_event(41, true), true);
	CHECK(root->is_input_handled()); // resolved events consume even while the game loop is disabled
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2" })); // the UI loop still ran; no broadcast did
	CHECK(player->is_state_pressed("jump")); // the commit ran regardless
	player->set_game_input_disabled(false);
	root->push_input(key_event(41, false), true); // leave the Action released
	log.clear();

	// A halting PRE hook answers the UI notification loop. Halting there marks
	// the Action Event processed so the game loop skips it, yet the commit still
	// ran: a UI answer is not the discard. The Barrier is never consulted once
	// the UI has responded. The hook seats are the loop's only Consumers.
	Ref<SeatProbe> barrier = make_seat_probe(5, &log);
	Ref<KeshInputRegistration> h_barrier = bindings.add_post_game_hook(barrier.ptr(), 0);

	pre->halt_action = true;
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1" })); // post hook, Barrier and game seat all short-circuited
	CHECK(player->is_state_pressed("jump")); // Activation Commit stands against a UI halt
	CHECK(pre->last_event.is_valid());
	CHECK(pre->last_event->is_processed());
	log.clear();

	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1" })); // the retirement is answered the same way
	CHECK_FALSE(player->is_state_pressed("jump")); // releases stay immediate, halt or not
	log.clear();

	// The Barrier: nobody halted the UI loop (answering is not responding), so the
	// state responders get the raw event. Its halt is the SOLE discard: the event
	// is consumed, but the provisional activation dies uncommitted.
	pre->halt_action = false;
	barrier->halt_state = true;
	root->push_input(key_event(41, true), true);
	CHECK(root->is_input_handled()); // consumed despite the discard
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "state:5" }));
	CHECK_FALSE(player->is_state_pressed("jump")); // the transaction was dropped, never applied

	// Unresolved events reach the Barrier too: no lane answered this chord.
	log.clear();
	root->push_input(key_event(66, true), true);
	CHECK(root->is_input_handled());
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "state:5" }));

	// With the Barrier open the same game chord commits and broadcasts again.
	barrier->halt_state = false;
	log.clear();
	root->push_input(key_event(41, true), true);
	// The Barrier is still asked, it just no longer halts
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "state:5", "action:3" }));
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
	player->add_action_list(pair, 0); // the mid-test table change rebuilds the tower (needs one release first)

	root->push_input(key_event(42, false), true);
	root->push_input(key_event(43, false), true); // warm both fresh presses away
	log.clear();

	root->push_input(key_event(42, true), true); // UI-only: the game seat never hears it
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "state:5" }));
	CHECK(player->is_state_pressed("menu"));
	log.clear();

	root->push_input(key_event(43, true), true); // GAME-only: past the UI action loop, the Barrier is still asked, then the broadcast
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("fire"));
	root->push_input(key_event(42, false), true);
	root->push_input(key_event(43, false), true); // leave everything released

	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the UI mode matrix consults exactly the lanes round #7 leaves") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> listener = make_seat_probe(3, &log);
	Ref<SeatProbe> barrier = make_seat_probe(5, &log);
	Ref<KeshInputRegistration> h_pre = bindings.add_pre_ui_hook(pre.ptr(), 0);
	Ref<KeshInputRegistration> h_post = bindings.add_post_ui_hook(post.ptr(), 0);
	Ref<KeshInputRegistration> h_listen = player->add_game_notify_consumer(listener.ptr(), 0);
	Ref<KeshInputRegistration> h_barrier = bindings.add_post_game_hook(barrier.ptr(), 0);

	// The focus owner is a Control now: the descent's halt is the typing lane's - the widget
	// chain's deeper descents are proven by the Viewport-Widget case.
	LineEdit *edit = memnew(LineEdit);
	root->add_child(edit);
	edit->grab_focus();

	root->push_input(key_event(41, false), true); // the warm-up release
	log.clear();

	// Enabled asks every lane, in the sequence's order: raw hooks bracket the
	// focus path, the Action loop follows Resolution, the Barrier sits last.
	// Key 41 is not printable: the focus owner leaks it onward.
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true);
	log.clear();

	// A focus-path halt precedes Resolution entirely: the post hook never sees
	// the event, nothing resolves, and no state is touched - yet it consumes.
	Ref<InputEventKey> typed = key_event(65, true);
	typed->set_unicode('a'); // the typing lane answers text, and the text is the proof
	root->push_input(typed, true);
	CHECK(root->is_input_handled());
	CHECK(edit->get_text() == String("a"));
	CHECK(log == Vector<String>({ "raw:1" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	root->push_input(key_event(65, false), true); // the release is held the same way
	edit->set_text(String());
	log.clear();

	// PassThrough closes this Viewport's own lanes - the Action legs and the
	// focus owner - while the GLOBAL sheet speaks: raw hooks bracket the
	// descent, the Barrier is consulted (no UI answered), and Resolution,
	// Commit and the game loop all run (the sheet is no lane to gate).
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_PASSTHROUGH);
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	CHECK(root->is_input_handled()); // resolved events consume in every mode
	root->push_input(key_event(41, false), true);
	log.clear();

	root->push_input(Object::cast_to<InputEvent>(typed->duplicate().ptr()), true); // the own typing lane sleeps: the same typed key leaks past the shut lane, unbound and unconsumed above the sheet
	CHECK(edit->get_text() == String());
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "state:5" }));
	root->push_input(key_event(65, false), true);
	log.clear();

	// Disabled severs the descent and the own lane - the chain hears nothing -
	// yet the global sheet, Resolution and the game lanes are untouched.
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_DISABLED);
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "state:5", "action:3" }));
	CHECK(player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true);

	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED);
	root->remove_child(edit);
	memdelete(edit);
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the child-chain law: seats ride the global sweep, the chain rides the widget") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	parent_user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	parent_player->set_user(parent_user);
	parent_player->add_action_list(jump_list, 0);
	parent_player->set_viewport(root);

	SubViewport *child = memnew(SubViewport);
	root->add_child(child);
	Ref<KeshPlayer> child_player = game->create_player(1); // its own Index, its own tower
	Ref<KeshUser> child_user = Engine::get_singleton()->create_user();
	child_user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	child_player->set_user(child_user);
	child_player->add_action_list(fire_list, 0);
	child_player->set_viewport(child);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> parent_seat = make_seat_probe(3, &log);
	Ref<SeatProbe> child_seat = make_seat_probe(4, &log);
	Ref<KeshInputRegistration> h_parent = parent_player->add_game_notify_consumer(parent_seat.ptr(), 0);
	Ref<KeshInputRegistration> h_child = child_player->add_game_notify_consumer(child_seat.ptr(), 0);

	// The sweep is global: the child's seated Player acts from its own
	// chord whether or not any chain reaches its tower - the pass belongs to no
	// tower, and a child Viewport holds no dispatch of its own.
	root->push_input(key_event(42, true), true); // the fresh-press wait holds: silence, unconsumed
	CHECK_FALSE(root->is_input_handled());
	CHECK(log.is_empty());
	CHECK_FALSE(child_player->is_state_pressed("fire"));

	root->push_input(key_event(42, false), true); // the warm-up release
	root->push_input(key_event(42, true), true);
	CHECK(root->is_input_handled());
	CHECK(child_player->is_state_pressed("fire"));
	CHECK(log == Vector<String>({ "action:4" })); // only the child's game seat heard
	log.clear();

	root->push_input(key_event(42, false), true);
	CHECK(log == Vector<String>({ "action:4" })); // the retirement answers the child seat
	CHECK_FALSE(child_player->is_state_pressed("fire"));
	log.clear();

	// The parent's own chord rides the same pass: the child's chain never claims it.
	root->push_input(key_event(41, false), true); // the parent's fresh-press warm-up too
	log.clear();
	root->push_input(key_event(41, true), true);
	CHECK(log == Vector<String>({ "action:3" }));
	CHECK(parent_player->is_state_pressed("jump"));
	root->push_input(key_event(41, false), true);
	log.clear();

	// The child's CHAIN is reached through the widget: seated focus hands
	// the descent to the widget's world view, where its own focus owner types -
	// halted above Resolution, while the parent's own typing lane never sees it.
	// Raw hooks join now so the earlier seats-only logs stand as written.
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<KeshInputRegistration> h_pre = bindings.add_pre_ui_hook(pre.ptr(), 0);
	Ref<KeshInputRegistration> h_post = bindings.add_post_ui_hook(post.ptr(), 0);

	LineEdit *inner = memnew(LineEdit);
	child->add_child(inner);
	KeshViewWidget *view = memnew(KeshViewWidget);
	root->add_child(view);
	view->set_held_viewport(child);
	view->grab_focus(); // the root's focus owner: the Focus Path's road into the child chain
	inner->grab_focus(); // the world view holds its OWN focus owner

	Ref<InputEventKey> typed = key_event(65, true);
	typed->set_unicode('a');
	root->push_input(typed, true);
	CHECK(inner->get_text() == String("a"));
	CHECK(log == Vector<String>({ "raw:1" })); // the pre hook brackets the descent; Resolution never ran
	CHECK_FALSE(child_player->is_state_pressed("fire"));
	CHECK_FALSE(parent_player->is_state_pressed("jump"));
	root->push_input(key_event(65, false), true);
	log.clear();

	// Disabled on the parent severs the CHAIN (a UI law): the world view never
	// hears the typed key, and the leak takes the global sheet and leaves. The
	// GAME lane is Player-side property, not tower-side: the central
	// sweep resolves the child seat's chord whatever the parent's UI mode says.
	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_DISABLED);
	root->push_input(Object::cast_to<InputEvent>(typed->duplicate().ptr()), true);
	CHECK(inner->get_text() == String("a")); // the sever held: nothing typed
	CHECK(log == Vector<String>({ "raw:1", "raw:2" })); // unbound, unconsumed above the sheet
	root->push_input(key_event(65, false), true);
	log.clear();

	root->push_input(key_event(42, true), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:4" })); // the child's game seat heard its own seat's press: no Viewport UI mode gates the sweep
	CHECK(child_player->is_state_pressed("fire")); // the sweep committed while the chain slept
	CHECK(root->is_input_handled()); // an Action Event exists: the event is consumed
	log.clear();
	root->push_input(key_event(42, false), true); // leave everything released

	root->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED);
	root->remove_child(view);
	memdelete(view);
	child->remove_child(inner);
	memdelete(inner);
	parent_player->set_viewport(nullptr);
	child_player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
	memdelete(child);
}

TEST_CASE("[SceneTree][KeshGame] Nothing can swallow a release: halts retire state above themselves") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> pre = make_seat_probe(1, &log);
	Ref<SeatProbe> post = make_seat_probe(2, &log);
	Ref<SeatProbe> listener = make_seat_probe(4, &log);
	Ref<KeshInputRegistration> h_pre = bindings.add_pre_ui_hook(pre.ptr(), 0);
	Ref<KeshInputRegistration> h_post = bindings.add_post_ui_hook(post.ptr(), 0);
	Ref<KeshInputRegistration> h_listen = player->add_game_notify_consumer(listener.ptr(), 0);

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

	// Nor can the post hook.
	root->push_input(key_event(41, true), true);
	REQUIRE(player->is_state_pressed("jump"));
	log.clear();
	post->halt_raw = true;
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	log.clear();
	post->halt_raw = false;

	// With nobody halting, the release's notification runs the full sequence.
	root->push_input(key_event(41, true), true);
	REQUIRE(player->is_state_pressed("jump"));
	log.clear();
	root->push_input(key_event(41, false), true);
	CHECK(log == Vector<String>({ "raw:1", "raw:2", "action:1", "action:2", "action:4" }));
	CHECK_FALSE(player->is_state_pressed("jump"));
	CHECK(listener->last_event != pressed_notice);
	CHECK_FALSE(listener->last_event->is_pressed());

	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

// One pump frame exactly as SceneTree's once-per-frame pass runs it: collect,
// then push each tick at the central dispatcher, the null-window rule.
static void run_pump_frame(const Ref<KeshPlayer> &p_player) {
	Vector<Ref<InputEvent>> ticks;
	p_player->collect_pump_ticks(ticks);
	for (const Ref<InputEvent> &tick : ticks) {
		Input::get_singleton()->dispatch_routing_pass(tick, nullptr);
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
	tree->get_root()->set_game_viewport(true);

	const int pad_id = 9; // a pad slot no real hardware occupies; set_joy_axis needs no live device
	Ref<KeshDeviceInstance> pad = Input::get_singleton()->get_device_registry().connect_device(pad_id, KeshDeviceType::GAMEPAD, "doctest pad");
	REQUIRE(pad.is_valid());

	KeshActionRegistry registry;
	Ref<KeshInputAction> move = make_action("pump_move"); // the responder re-fires on still ticks
	move->set_responder(true);
	move->set_type(KeshInputAction::Type::AXIS_1D); // shape law: Logical Axis rows bind only Axis-shaped Actions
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
	user->activate(pad);
	player->set_user(user);
	player->add_action_list(move_list, 0);
	player->add_action_list(slow_list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> listener = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> h_listen = player->add_game_notify_consumer(listener.ptr(), 0);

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
	// axis value is the value layer's story, not a second "down".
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

	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
	Input::get_singleton()->get_device_registry().disconnect_device(pad_id);
}

TEST_CASE("[SceneTree][KeshGame] the Input facade answers mid-pass polls through the resolving Player") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();
	CHECK(player->has_method("get_action_value")); // the Player mirror is the context-less poll's legitimate home

	// Outside any pass the facade has no Player to answer from: a logged
	// developer error returning NAN, never a fabricated rest.
	CHECK(std::isnan(Input::get_singleton()->get_action_value("jump")));

	root->push_input(key_event(41, false), true); // the warm-up release

	// The UI action loop runs inside the transaction: mid-pass, the facade reads
	// the provisional union while Commit has not yet run.
	Ref<SeatProbe> ui_seat = make_seat_probe(1, nullptr);
	ui_seat->facade_action = "jump";
	Ref<SeatProbe> barrier = make_seat_probe(2, nullptr);
	barrier->facade_action = "jump";
	Ref<KeshInputRegistration> h_ui = bindings.add_pre_ui_hook(ui_seat.ptr(), 0);
	Ref<KeshInputRegistration> h_barrier = bindings.add_post_game_hook(barrier.ptr(), 0);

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

	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the D4 pass context answers the legacy action queries") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	// Resolution rides the Game's local registry; the mid-pass lanes read filters and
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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Ref<SeatProbe> seat = make_seat_probe(9, nullptr);
	seat->d4_song = "s12_song";
	seat->d4_tap = "s12_tap";
	seat->d4_song_code = 41;
	seat->d4_tap_code = 42;
	seat->d4_clone_leg = true; // the clone audit rides this route
	Ref<KeshInputRegistration> hook = bindings.add_pre_ui_hook(seat.ptr(), 0);

	root->push_input(key_event(41, false), true); // the warm-up: one seen release per fresh tower
	root->push_input(key_event(42, false), true);
	root->push_input(key_event(41, true), true); // the GAME Action presses (committing this pass)

	// The next pass opens the context the seat's samples ride.
	root->push_input(key_event(42, true), true);
	CHECK(seat->d4_song_pressed); // the GAME Action answers the singleton poll from the pass Player, InputMap absent or not
	CHECK(seat->d4_tap_pressed); // the UI Action likewise, provisioned read as pressed
	CHECK(seat->d4_song_just); // the press committed this same frame stamps "just"
	CHECK(seat->d4_song_strength == doctest::Approx(1.0));
	CHECK(seat->d4_song_raw == doctest::Approx(1.0)); // Kesh composes once: raw and composed share the answer
	CHECK(seat->d4_temp_tap_pressed); // the memberless copy answers through the open pass
	CHECK_FALSE(seat->d4_temp_song_pressed); // the GAME-only Action never answers the GUI path, chord or no chord
	CHECK(seat->d4_clone_had_member); // the pass had stamped the live event's routing member
	CHECK(seat->d4_clone_member_null); // duplicate() sheds it: the stamps survive no clone
	CHECK(seat->d4_clone_answers); // and the open pass still answers for the clone (the query context lane)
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
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] clones shed every Kesh stamp") {
	SceneTree *tree = SceneTree::get_singleton();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);
	Ref<KeshPlayer> player = game->create_player(0);

	// The stamp law: the three Kesh stamps ride no
	// clone - Resource::duplicate copies exported properties, and the stamps are
	// private, never-exported members. The payload properties do ride.
	const Ref<InputEventKey> key = key_event(42, true);
	key->set_routing_player(player.ptr());
	key->set_pump_repeat(true);
	key->set_from_device(false);

	const Ref<InputEventKey> clone = key->duplicate(); // the line_edit.cpp:1044 idiom
	CHECK(clone->get_keycode() == key->get_keycode()); // the payload rides
	CHECK(clone->is_pressed());
	CHECK(clone->get_device() == key->get_device());
	CHECK(clone->get_routing_player() == nullptr);
	CHECK_FALSE(clone->is_pump_repeat());
	CHECK(clone->is_from_device()); // the clone sheds the door's stamp: device-born is the reset default

	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_device(48);
	button->set_button_index(MouseButton::LEFT);
	button->set_pressed(true);
	button->set_routing_player(player.ptr());
	button->set_pump_repeat(true);
	button->set_from_device(false);

	Ref<InputEventMouseButton> moved = button->xformed_by(Transform2D()); // the Viewport's own transform clone
	CHECK(moved->get_routing_player() == nullptr);
	CHECK_FALSE(moved->is_pump_repeat());
	CHECK(moved->is_from_device());

	// Only the clone sheds: the stamped original keeps its provenance until it dies.
	CHECK_FALSE(key->is_from_device());

	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the Index law is GENERAL: disjoint pairings share nothing") {
	// The Viewport queries retired with the
	// Player links, and the Index law lost its Window qualifier - pairing at
	// disjoint surfaces neither exempts a clash nor provokes one. The implicit
	// Player's surviving law (the ui_* rows ride Index 0) lives on in the
	// binding suite; the query itself retired with the Player-ignorant Viewport.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);

	Ref<KeshPlayer> first = game->create_player(0);
	Ref<KeshPlayer> second = game->create_player(0); // the same Index twice: legal data only while both stand unseated

	SubViewport *surface = memnew(SubViewport);
	root->add_child(surface);

	first->set_viewport(root);
	second->set_viewport(surface); // two different pairings: the law never consults the slots
	game->drain_pending_player_mutations();

	Ref<KeshUser> user_first = Engine::get_singleton()->create_user();
	first->set_user(user_first); // the first seat at Index 0 links freely
	CHECK(first->get_user() == user_first);

	Ref<KeshUser> user_second = Engine::get_singleton()->create_user();
	second->set_user(user_second); // refused: one Player Index, two Users - no Window qualifier survives
	CHECK(second->get_user().is_null());

	second->set_player_index(1); // a different Index seats freely, at any pairing
	game->drain_pending_player_mutations();
	second->set_user(user_second);
	CHECK(second->get_user() == user_second);

	first->set_user(Ref<KeshUser>());
	second->set_user(Ref<KeshUser>());
	first->set_viewport(nullptr);
	second->set_viewport(nullptr);
	game->drain_pending_player_mutations();
	root->remove_child(surface);
	memdelete(surface);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the sheet is one and global: a halt aborts the pass and the unheard speaks it") {
	// Fan-Out is out of input, and the hook
	// seats are ONE table on the Game's KeshInputBindings - ordered, once per
	// event, whoever registered where.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("sheet_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list;
	list.instantiate();
	Array rows;
	rows.push_back(KeshInputBindings::config_to_dict(make_config(41, 0))); // one chord, two Index rows: one dispatch, two seats
	rows.push_back(KeshInputBindings::config_to_dict(make_config(41, 1)));
	list->add_entry("sheet_jump", rows);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	// Two seated Players, distinct Indices, one device between them: the
	// sweep visits BOTH for the one event, whatever pairings they hold (none).
	const Ref<KeshDeviceInstance> composite = Input::get_singleton()->get_keyboard_mouse_instance();
	Ref<KeshPlayer> first = game->create_player(0);
	Ref<KeshPlayer> second = game->create_player(1);
	Ref<KeshUser> first_user = Engine::get_singleton()->create_user();
	first_user->activate(composite);
	first->set_user(first_user);
	Ref<KeshUser> second_user = Engine::get_singleton()->create_user();
	second_user->activate(composite);
	second->set_user(second_user);
	first->add_action_list(list, 0);
	second->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> sheet_a = make_seat_probe(1, &log);
	Ref<SeatProbe> sheet_b = make_seat_probe(2, &log);
	Ref<KeshInputRegistration> h_a = bindings.add_pre_ui_hook(sheet_a.ptr(), 0);
	Ref<KeshInputRegistration> h_b = bindings.add_pre_ui_hook(sheet_b.ptr(), 0);

	// The warm-up release: the one sheet speaks in registration order - the
	// sibling ambiguity of the Fan-Out days is a single table now.
	CHECK_FALSE(root->dispatch_input(key_event(41, false)));
	CHECK(log == Vector<String>({ "raw:1", "raw:2" }));
	log.clear();

	// One dispatch presses BOTH seats: the sweep is global.
	CHECK(root->dispatch_input(key_event(41, true)));
	CHECK(first->is_state_pressed("sheet_jump"));
	CHECK(second->is_state_pressed("sheet_jump"));
	CHECK(root->dispatch_input(key_event(41, false)));
	CHECK_FALSE(first->is_state_pressed("sheet_jump"));
	CHECK_FALSE(second->is_state_pressed("sheet_jump"));
	log.clear();

	// A halting Consumer stops the sheet at its first utterance, and the abort
	// is the WHOLE pass: Resolution sits below the sheet, so nothing
	// resolves anywhere and the sibling never hears. Only the release lane
	// stands above this step (Releases law).
	sheet_a->halt_raw = true;
	CHECK(root->dispatch_input(key_event(41, true))); // the halt itself consumes
	CHECK_FALSE(first->is_state_pressed("sheet_jump"));
	CHECK_FALSE(second->is_state_pressed("sheet_jump"));
	CHECK(log == Vector<String>({ "raw:1" })); // one utterance, then the abort - the sibling never heard
	sheet_a->halt_raw = false;
	CHECK_FALSE(root->dispatch_input(key_event(41, false))); // nothing resolved, so nothing retires: unconsumed
	log.clear();

	// An event no Player hears still speaks the sheet: there is no hearing gate
	// any more, so the table is consulted before anyone could refuse the
	// device. False at Window level - the sweep found no holder - once per event.
	Ref<InputEventKey> stranger = key_event(42, true);
	stranger->set_device(7);
	CHECK_FALSE(root->dispatch_input(stranger));
	CHECK(log == Vector<String>({ "raw:1", "raw:2" })); // the sheet spoke once for the unheard event too

	first->set_user(Ref<KeshUser>());
	second->set_user(Ref<KeshUser>());
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] game input disabled is a Player property: one seat's game legs sleep, its sibling stands") {
	// disabling the game loop belongs to the Player, not to any Viewport.
	// A disabled seat's broadcast legs are skipped while its state commits
	// like everyone else's and the hooks never notice - GameInputMode is retired.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("disable_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list;
	list.instantiate();
	Array rows;
	rows.push_back(KeshInputBindings::config_to_dict(make_config(41, 0)));
	rows.push_back(KeshInputBindings::config_to_dict(make_config(41, 1)));
	list->add_entry("disable_jump", rows);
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
	second_user->activate(composite);
	second->set_user(second_user);
	first->add_action_list(list, 0);
	second->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> seat_a = make_seat_probe(1, &log);
	Ref<SeatProbe> seat_b = make_seat_probe(2, &log);
	Ref<KeshInputRegistration> ha = first->add_game_notify_consumer(seat_a.ptr(), 0);
	Ref<KeshInputRegistration> hb = second->add_game_notify_consumer(seat_b.ptr(), 0);
	Ref<SeatProbe> witness = make_seat_probe(9, &log); // a hook: raw legs the disabling must never touch
	Ref<KeshInputRegistration> hw = bindings.add_pre_ui_hook(witness.ptr(), 0);

	CHECK_FALSE(root->dispatch_input(key_event(41, false))); // the tower's wait, spent
	log.clear();

	// Baseline: one dispatch, both game legs hear; the UI action leg speaks
	// for every swept event (disable_jump is Both, so the hook seats hear too).
	CHECK(root->dispatch_input(key_event(41, true)));
	CHECK(log == Vector<String>({ "raw:9", "action:9", "action:9", "action:1", "action:2" }));
	CHECK(root->dispatch_input(key_event(41, false)));
	log.clear();

	// DISABLE the game input of ONE seat (queued; the pass head lands it):
	// its broadcast leg sleeps, its state commits like everyone else's, and
	// the raw step AND the UI action leg still speak for both seats - only the
	// game leg notices.
	first->set_game_input_disabled(true);
	CHECK(first->is_game_input_disabled() == false); // the read answers the APPLIED value: the queue has not run yet
	CHECK(root->dispatch_input(key_event(41, true)));
	CHECK(log == Vector<String>({ "raw:9", "action:9", "action:9", "action:2" })); // the disabled seat announced to no game seat; the UI leg never noticed
	CHECK(first->is_state_pressed("disable_jump")); // Resolution and Commit are laws that never look at the disabling
	CHECK(second->is_state_pressed("disable_jump"));
	log.clear();
	CHECK(first->is_game_input_disabled()); // applied at that pass's head
	CHECK(root->dispatch_input(key_event(41, false))); // the disabled release retires and stays silent exactly alike
	CHECK(log == Vector<String>({ "raw:9", "action:9", "action:9", "action:2" }));
	CHECK_FALSE(first->is_state_pressed("disable_jump"));
	log.clear();

	// Re-enable: the seat hears the very next press.
	first->set_game_input_disabled(false);
	CHECK(root->dispatch_input(key_event(41, true)));
	CHECK(log == Vector<String>({ "raw:9", "action:9", "action:9", "action:1", "action:2" }));
	CHECK(root->dispatch_input(key_event(41, false)));
	log.clear();

	// The injection door mirrors the route's tail: disabled, it commits state
	// at its own boundary and notifies nobody.
	first->set_game_input_disabled(true);
	game->drain_pending_player_mutations(); // the inject door drains no queue of its own
	first->inject_input_event(key_event(41, true));
	CHECK(first->is_state_pressed("disable_jump"));
	CHECK(log.is_empty()); // no leg spoke: not the sibling's, certainly not the disabled seat's
	first->inject_input_event(key_event(41, false));
	CHECK_FALSE(first->is_state_pressed("disable_jump"));

	// The surface: the Player's property stands, the Viewport's is gone.
	CHECK(ClassDB::has_method("KeshPlayer", "set_game_input_disabled"));
	CHECK(ClassDB::has_method("KeshPlayer", "is_game_input_disabled"));

	first->set_user(Ref<KeshUser>());
	second->set_user(Ref<KeshUser>());
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] focus-out hands the game pipeline its held input") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> seat = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> h_seat = player->add_game_notify_consumer(seat.ptr(), 0);

	root->push_input(key_event(41, false), true); // the tower's wait, spent
	root->push_input(key_event(41, true), true);  // pressed the normal way, commit and all
	REQUIRE(player->is_state_pressed("focus_jump"));
	log.clear();

	tree->notification(Node::NOTIFICATION_APPLICATION_FOCUS_IN); // return brings no release law
	CHECK(player->is_state_pressed("focus_jump"));
	CHECK(log.is_empty());

	// Focus-out: the OS will never deliver this release, so the tree's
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

	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the focus path is the Barrier's default occupant") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("type_song"), "test"); // BOTH: the UI loop offers it, so the lockout leg can speak
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("type_song", 65); // 'A': printable and bound - the printable-key collision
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

	LineEdit *edit = memnew(LineEdit);
	root->add_child(edit);
	edit->grab_focus();

	Vector<String> log;
	Ref<SeatProbe> ui_seat = make_seat_probe(1, &log);      // a PRE hook: raw first verb, Action Events at the UI loop
	Ref<SeatProbe> barrier_seat = make_seat_probe(2, &log); // authored Consumer on the Barrier's own seat
	Ref<KeshInputRegistration> h_ui = bindings.add_pre_ui_hook(ui_seat.ptr(), 0);
	Ref<KeshInputRegistration> h_barrier = bindings.add_post_game_hook(barrier_seat.ptr(), 0);

	Ref<InputEventKey> typed = key_event(65, true);
	typed->set_unicode('a'); // LineEdit reads text from the payload the OS carries

	root->push_input(key_event(65, false), true); // the warm-up release: unaccepted, silent
	log.clear();

	// The default occupant: the focus path sits ABOVE Resolution,
	// so a typed key never resolves at all - no Action Event exists for any leg
	// or the Barrier to touch, and no provisional activation exists to discard
	// (split-brain impossible: the halt is structural, not a discard).
	root->push_input(typed, true);
	CHECK(edit->get_text() == String("a"));
	CHECK_FALSE(player->is_state_pressed("type_song"));
	CHECK(log == Vector<String>({ "raw:1" })); // only the raw pre hook stands above the focus path
	log.clear();
	root->push_input(key_event(65, false), true); // a release retires nothing that never resolved
	CHECK_FALSE(player->is_state_pressed("type_song"));
	log.clear();

	// The Barrier claims only what the focus path LEAKS: a key the focus owner
	// types is never offered to its seat - the default occupant claims first,
	// by position, not by contest.
	edit->set_text(String());
	barrier_seat->halt_state = true;
	root->push_input(Object::cast_to<InputEvent>(typed->duplicate().ptr()), true); // duplicate: event-object identity carries the pass stamps, so each logical press is its own event
	CHECK(edit->get_text() == String("a"));            // the typed key stopped at the focus path
	CHECK_FALSE(player->is_state_pressed("type_song")); // and the halt above Resolution provisions nothing
	CHECK(log == Vector<String>({ "raw:1" }));          // the Barrier seat was never consulted
	log.clear();
	root->push_input(key_event(65, false), true); // the release is claimed by the Barrier's halt: consumed, retiring nothing
	log.clear();
	barrier_seat->halt_state = false;

	// A processed UI response locks the Barrier out - on a key the
	// focus path leaks: with no focus owner the press resolves, the UI seat
	// answers its Action Event, and the commit still runs; a UI answer is not
	// a discard.
	edit->release_focus();
	ui_seat->halt_action = true;
	root->push_input(Object::cast_to<InputEvent>(typed->duplicate().ptr()), true);
	CHECK(edit->get_text() == String("a")); // no focus owner: nothing types
	CHECK(player->is_state_pressed("type_song"));
	CHECK(log == Vector<String>({ "raw:1", "action:1" })); // the Barrier seat was never consulted
	log.clear();
	root->push_input(key_event(65, false), true); // the release retires at once (releases law)
	CHECK_FALSE(player->is_state_pressed("type_song"));
	log.clear();
	ui_seat->halt_action = false;

	// An unclaimed key is a game key: with no focus owner, the same press commits.
	edit->release_focus();
	root->push_input(Object::cast_to<InputEvent>(typed->duplicate().ptr()), true);
	CHECK(edit->get_text() == String("a"));
	CHECK(player->is_state_pressed("type_song"));
	CHECK(log == Vector<String>({ "raw:1", "action:1", "state:2" })); // every seat still spoke - sovereignty covers the owned key only
	log.clear();
	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("type_song"));

	root->remove_child(edit);
	memdelete(edit);
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the Viewport-Widget hand-off: the focus path descends into widget-owned world views") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

	KeshActionRegistry registry;
	registry.register_action(make_action("type_song"), "test"); // BOTH filter: the key is UI-offered and game-bound alike
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("type_song", 65); // 'A': printable and bound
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

	// The world view: a SubViewport owned by a KeshViewWidget seated in the
	// root tower; the transform keeps the held view's size in step with the widget.
	SubViewport *world = memnew(SubViewport);
	root->add_child(world);
	LineEdit *inner = memnew(LineEdit);
	world->add_child(inner);

	KeshViewWidget *view = memnew(KeshViewWidget);
	root->add_child(view);
	view->set_size(Vector2i(64, 64));
	view->set_held_viewport(world);
	CHECK(world->get_size() == Vector2i(64, 64)); // the transform's base duty
	view->grab_focus(); // the root's focus owner: the Focus Path's road into the child chain
	inner->grab_focus(); // the world view holds its OWN focus owner - one per Viewport
	CHECK(root->gui_get_focus_owner() == view);
	CHECK(world->gui_get_focus_owner() == inner);

	root->push_input(key_event(65, false), true); // the warm-up release: spends the Fresh Press wait

	const auto typed_key = []() -> Ref<InputEvent> {
		Ref<InputEventKey> key = key_event(65, true);
		key->set_unicode('a'); // each logical press is its own event object (identity law)
		return Object::cast_to<InputEvent>(key->duplicate().ptr());
	};

	// The hand-off: root chain -> focused widget -> world chain -> its focus owner.
	// The typed key stops at the child's focus path: nothing presses (the printable-key law,
	// now proven one level down).
	root->push_input(typed_key(), true);
	CHECK(inner->get_text() == String("a"));
	CHECK_FALSE(player->is_state_pressed("type_song"));

	// An unfocused widget's world view hears nothing: reachability lives in the
	// focus position, and a leaked key takes the parent's lanes (child-chain law).
	Control *rival = memnew(Control);
	rival->set_focus_mode(Control::FOCUS_ALL);
	root->add_child(rival);
	rival->grab_focus();
	root->push_input(typed_key(), true);
	CHECK(inner->get_text() == String("a"));             // the world view never heard it
	CHECK(player->is_state_pressed("type_song"));        // the leak resolved and committed up here
	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("type_song"));
	root->remove_child(rival);
	memdelete(rival);

	// The pass-through gate: with the gate shut the widget is a boundary - the key
	// its world view refused does not leak upward; with the gate open (default)
	// the same refused key leaks and presses.
	view->grab_focus();
	inner->release_focus();
	view->set_input_pass_through(false);
	root->push_input(typed_key(), true);
	CHECK_FALSE(player->is_state_pressed("type_song")); // consumed at the boundary: no press above
	view->set_input_pass_through(true);
	root->push_input(typed_key(), true);
	CHECK(player->is_state_pressed("type_song")); // refusal with the gate open leaks by law
	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("type_song"));

	// The Window Widget: once seated, the finder hands the ui input to it
	// and it answers its own canvas - the whole recursive chain still lands.
	KeshWindowWidget *window_widget = memnew(KeshWindowWidget);
	root->add_child(window_widget);
	window_widget->set_held_viewport(root);
	REQUIRE(KeshWindowWidget::find_for(root) == window_widget);
	REQUIRE(KeshWindowWidget::find_for(nullptr) == nullptr);

	inner->set_text(String());
	inner->grab_focus(); // root's focus owner is still the view widget: the chain runs through BOTH widgets
	root->push_input(typed_key(), true);
	CHECK(inner->get_text() == String("a"));
	CHECK_FALSE(player->is_state_pressed("type_song"));

	root->remove_child(window_widget);
	memdelete(window_widget);
	root->remove_child(view);
	memdelete(view);
	root->remove_child(world);
	memdelete(world);
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

TEST_CASE("[SceneTree][KeshGame] the Injection doors stamp and the hardware lanes never do") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->get_root()->set_game_viewport(true);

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
	user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
	player->set_user(user);
	player->add_action_list(list, 0);
	player->set_viewport(root);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<SeatProbe> hook = make_seat_probe(1, &log);
	Ref<KeshInputRegistration> h_hook = bindings.add_pre_ui_hook(hook.ptr(), 0);

	root->push_input(key_event(65, false), true); // the warm-up release: spent, silent
	log.clear();

	// push_input is the transport OS arrival rides: through the same route, unstamped.
	root->push_input(key_event(65, true), true);
	CHECK(player->is_state_pressed("stamp_song"));
	CHECK(hook->raw_from_device); // hardware transport: the event answers the device
	root->push_input(key_event(65, false), true);
	CHECK_FALSE(player->is_state_pressed("stamp_song"));

	// dispatch_input is the script's door: the pass carries the stamp, the caller's object never does.
	Ref<InputEventKey> mine = key_event(65, true);
	root->dispatch_input(mine);
	CHECK(player->is_state_pressed("stamp_song")); // the stamp changed nothing: resolution is identical to hardware
	CHECK_FALSE(hook->raw_from_device); // the script door's pass answers no device
	CHECK(mine->is_from_device()); // and the caller's object still answers the device
	root->dispatch_input(key_event(65, false));
	CHECK_FALSE(player->is_state_pressed("stamp_song"));

	// The stamp has no script-side setter to forge it (the inject door's own
	// stamped-notice leg lives in the player suite, beside the door itself).
	CHECK_FALSE(mine->has_method("set_from_device"));
	CHECK_FALSE(mine->has_method("set_synthetic"));

	h_hook = Ref<KeshInputRegistration>();
	player->set_viewport(nullptr);
	tree->set_current_game(Ref<KeshGame>());
	tree->get_root()->set_game_viewport(false);
}

} // namespace TestKeshGameHosting
