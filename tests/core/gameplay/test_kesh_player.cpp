// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_player)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/user/kesh_user.h"

namespace TestKeshPlayer {

static Ref<KeshInputAction> make_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	return asset;
}

static KeshBindingConfig make_config(int p_code, int p_player_index = 0) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(p_player_index);
	return config;
}

static KeshBindingConfig modified_config(int p_code, Key p_modifier) {
	KeshBindingConfig config = make_config(p_code);
	config.set_required_modifiers(Vector<KeshInputSource> { KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(p_modifier) } });
	return config;
}

static Ref<KeshActionList> make_list(const String &p_action, int p_code) {
	Array bindings;
	bindings.push_back(KeshInputBindings::config_to_dict(make_config(p_code)));
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

static KeshInputChord chord_for(int p_code) {
	KeshInputChord chord;
	chord.source = KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code };
	return chord;
}

static Ref<InputEventKey> key_event(int p_code, bool p_pressed, bool p_ctrl = false) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(static_cast<Key>(p_code));
	key->set_pressed(p_pressed);
	if (p_ctrl) {
		key->set_ctrl_pressed(true);
	}
	key->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE); // the composite id kb/mouse events arrive stamped with
	return key;
}

static Ref<InputEventKey> echo_event(int p_code) {
	Ref<InputEventKey> key = key_event(p_code, true);
	key->set_echo(true); // the OS auto-repeat leg of a held key
	return key;
}

// One C++ consumer covering every seat: logs which method answered, halts
// where told, and can register a neighbour mid-pass to prove deferral.
class RoutingProbe : public KeshRefCountedConsumer
{
public:
	int id = 0;
	bool halt_action = false;
	bool halt_raw = false;
	bool halt_state = false;
	Vector<String> *log = nullptr;

	KeshPlayer *mid_pass_register = nullptr;  // set to register from inside consume_action
	Ref<KeshRefCountedConsumer> mid_pass_neighbor; // the Consumer registered mid-pass
	Ref<KeshInputRegistration> kept_handle;   // held like any real owner would
	Ref<KeshActionEvent> last_event;          // the newest Action Event this seat answered
	Vector<Ref<KeshActionEvent>> *events = nullptr; // the full notice feed, when someone is recording

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (log != nullptr) {
			log->push_back(vformat("action:%d", id));
		}
		last_event = p_action_event;
		if (events != nullptr) {
			events->push_back(p_action_event);
		}
		if (mid_pass_register != nullptr) {
			kept_handle = mid_pass_register->add_game_notify_consumer(mid_pass_neighbor.ptr(), 5);
		}
		return halt_action;
	}

	virtual bool consume_raw(const Ref<InputEvent> &p_event, Window *p_window) override {
		if (log != nullptr) {
			log->push_back(vformat("raw:%d", id));
		}
		return halt_raw;
	}

	virtual bool consume_input(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("state:%d", id));
		}
		return halt_state;
	}
};

static Ref<RoutingProbe> make_probe(int p_id, Vector<String> *p_log, bool p_halt_action = false) {
	Ref<RoutingProbe> probe;
	probe.instantiate();
	probe->id = p_id;
	probe->log = p_log;
	probe->halt_action = p_halt_action;
	return probe;
}

static Ref<KeshActionEvent> make_event(const Ref<KeshPlayer> &p_player, const String &p_name = "jump") {
	return KeshActionEvent::create(StringName(p_name), p_player, Ref<InputEvent>(), KeshBinding());
}

TEST_CASE("[Kesh][Player] the Player Index queues; the seat only moves at the drain") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	player->set_player_index(3);
	CHECK(player->get_player_index() == 0); // one pass sees one tower
	game->drain_pending_player_mutations();
	CHECK(player->get_player_index() == 3);

	player->set_player_index(-1); // refused at the call: an Index is never negative
	game->drain_pending_player_mutations();
	CHECK(player->get_player_index() == 3);
}

TEST_CASE("[Kesh][Player] unseated by default; a User swap wakes the whole Game") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	CHECK(player->get_user().is_null()); // null User: unseated, input-inert

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	player->set_user(user);
	CHECK(player->get_user() == user);

	player->set_user(Ref<KeshUser>()); // the person survives on the Engine list; the seat just empties
	CHECK(player->get_user().is_null());
}

TEST_CASE("[Kesh][ActionStateTransaction] provisional until commit; a discard was never applied") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	KeshActionStateTransaction txn;
	CHECK(txn.is_empty());
	txn.provision_activation(player.ptr(), "kesh_pj_txn");
	CHECK_FALSE(txn.is_empty());
	CHECK(txn.queries_activation(player.ptr(), "kesh_pj_txn")); // in-pass reads see the provisional union
	CHECK_FALSE(player->is_state_pressed("kesh_pj_txn"));       // committed state stays untouched until commit

	txn.discard();
	CHECK(txn.is_empty());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_txn")); // nothing was applied, so nothing rolls back

	txn.provision_activation(player.ptr(), "kesh_pj_txn");
	txn.provision_activation(player.ptr(), "kesh_pj_txn"); // one provisional activation per (Player, action)
	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	txn.commit(frame);
	CHECK(txn.is_empty());
	CHECK(player->is_state_pressed("kesh_pj_txn"));
	const KeshActionState *state = player->find_action_state("kesh_pj_txn");
	REQUIRE(state != nullptr);
	CHECK(state->is_just_pressed(frame));
	CHECK_FALSE(state->is_just_pressed(frame + 1));
}

TEST_CASE("[Kesh][Player] Reconciliation carries live states and kills the chordless") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_a"), "test");
	registry.register_action(make_action("kesh_pj_b"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list_a = make_list("kesh_pj_a", 21);
	Ref<KeshActionList> list_b = make_list("kesh_pj_b", 22);
	REQUIRE(bindings.register_list(list_a, error));
	REQUIRE(bindings.register_list(list_b, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list_a, 0);
	player->add_action_list(list_b, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction txn;
	txn.provision_activation(player.ptr(), "kesh_pj_a");
	txn.provision_activation(player.ptr(), "kesh_pj_b");
	txn.commit(Engine::get_singleton()->get_frames_drawn());

	player->remove_action_list(list_a); // the drain retires A's chord: its state dies, B carries across
	game->drain_pending_player_mutations();
	CHECK(player->find_action_state("kesh_pj_a") == nullptr);
	CHECK(player->is_state_pressed("kesh_pj_b"));
	CHECK(player->is_awaiting_fresh_press("kesh_pj_a")); // lost a chord: waits for a fresh Press
	CHECK(player->is_awaiting_fresh_press("kesh_pj_b")); // every first-build chord win marks its Action: held input never free-fires onto a fresh tower
	CHECK_FALSE(player->is_awaiting_fresh_press("kesh_pj_never")); // a name the tower never carried is marked by nothing

	txn.provision_activation(player.ptr(), "kesh_pj_b");
	txn.commit(Engine::get_singleton()->get_frames_drawn());
	CHECK(player->is_state_pressed("kesh_pj_b")); // a carried state keeps answering
}

TEST_CASE("[Kesh][Player] a re-target marks both sides of the moved chord") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_old"), "test");
	registry.register_action(make_action("kesh_pj_new"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> old_list = make_list("kesh_pj_old", 23);
	Ref<KeshActionList> new_list = make_list("kesh_pj_new", 23); // same chord, different list: Uniqueness is per (list, Index)
	REQUIRE(bindings.register_list(old_list, error));
	REQUIRE(bindings.register_list(new_list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(old_list, 0);
	game->drain_pending_player_mutations();
	REQUIRE(player->get_binding_table().find(chord_for(23)) != nullptr);

	player->add_action_list(new_list, 1); // the chord changes hands at the next rebuild
	game->drain_pending_player_mutations();
	const KeshBinding *winner = player->get_binding_table().find(chord_for(23));
	REQUIRE(winner != nullptr);
	CHECK(winner->action->get_action_name() == "kesh_pj_new");
	CHECK(player->is_awaiting_fresh_press("kesh_pj_old")); // held input never auto-activates onto the moved chord
	CHECK(player->is_awaiting_fresh_press("kesh_pj_new"));
}

TEST_CASE("[Kesh][Game] create, retire, and the inert ex-Player") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> first = game->create_player(0);
	Ref<KeshPlayer> second = game->create_player(0); // one Index is fine across different Windows; Exclusivity bites at the link
	REQUIRE(game->get_players().size() == 2);
	CHECK(game->get_players()[0] == first);
	CHECK(game->get_players()[1] == second);

	Ref<KeshActionList> list;
	CHECK(first->add_action_list(list, 0).is_null()); // null lists are refused
	CHECK(game->get_players().size() == 2);

	first->set_player_index(2);
	game->drain_pending_player_mutations();
	game->retire_player(first);
	CHECK(game->get_players().size() == 1);
	CHECK(first->get_player_index() == 2); // fields survive on the detached shell, inertly: nothing queues or drains again
	CHECK(first->add_action_list(make_list("kesh_pj_x", 99), 0).is_null());
	CHECK(first->get_viewport() == nullptr);
	game->drain_pending_player_mutations(); // the drain skips the departed: no crash, no resurrection
	CHECK(game->get_players().size() == 1);

	game->retire_player(first); // not seated anymore: warned, harmless
	CHECK(game->get_players().size() == 1);

	Ref<KeshGame> other;
	other.instantiate();
	other->retire_player(second); // seated elsewhere: refused, the seat survives here
	CHECK(game->get_players().size() == 1);
}

TEST_CASE("[Kesh][Player] the notify broadcast dispatches in Priority order and the first halt stops the rest") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	Vector<String> log;
	Ref<RoutingProbe> first = make_probe(1, &log);             // Priority 0
	Ref<RoutingProbe> stopper = make_probe(2, &log, true);     // Priority 10, halts
	Ref<RoutingProbe> middle = make_probe(3, &log);            // Priority 5

	Ref<KeshInputRegistration> h_first = player->add_game_notify_consumer(first.ptr(), 0);
	Ref<KeshInputRegistration> h_stopper = player->add_game_notify_consumer(stopper.ptr(), 10);
	Ref<KeshInputRegistration> h_middle = player->add_game_notify_consumer(middle.ptr(), 5);
	CHECK(player->get_notify_consumer_count() == 3);
	CHECK(h_stopper->get_seat() == KeshInputSeat::GAME_BROADCAST);
	CHECK(h_first->get_priority() == 0);
	CHECK(h_first->is_active());

	player->broadcast_notify(make_event(player));
	CHECK(log == Vector<String>({ "action:2" })); // the top seat halted: nothing downstream ran

	Ref<RoutingProbe> tie = make_probe(4, &log); // same Priority as middle, later registered: dispatches after it
	Ref<KeshInputRegistration> h_tie = player->add_game_notify_consumer(tie.ptr(), 5);
	stopper->halt_action = false;
	log.clear();

	Ref<KeshActionEvent> unanswered = make_event(player);
	CHECK_FALSE(player->broadcast_notify(unanswered)); // nobody halts: the shotgun walks every seat
	CHECK(log == Vector<String>({ "action:2", "action:3", "action:4", "action:1" }));
	CHECK_FALSE(unanswered->is_processed());

	h_middle->set_priority(20); // the handle is the lever: live from the next pass start
	log.clear();
	player->broadcast_notify(make_event(player));
	CHECK(log[0] == "action:3");
}

TEST_CASE("[Kesh][Player] a dropped handle retires routing; a dead Consumer takes its registration with it") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	Vector<String> log;
	Ref<RoutingProbe> stopper = make_probe(1, &log, true);

	{
		Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(stopper.ptr(), 0);
		CHECK(player->broadcast_notify(make_event(player)));
		CHECK(log.size() == 1);
	} // the handle drops here: explicit unregistration IS the drop

	Ref<KeshActionEvent> after_drop = make_event(player);
	CHECK_FALSE(player->broadcast_notify(after_drop)); // dead entry skipped during the pass
	CHECK_FALSE(after_drop->is_processed());           // reachability changed, state never
	CHECK(player->get_notify_consumer_count() == 0);   // compacted after the pass, never mid-iteration

	Ref<KeshInputRegistration> kept = player->add_game_notify_consumer(stopper.ptr(), 0);
	CHECK(kept->is_active());
	stopper = Ref<RoutingProbe>(); // the Consumer dies while the handle survives

	Ref<KeshActionEvent> dead_consumer = make_event(player);
	CHECK_FALSE(player->broadcast_notify(dead_consumer)); // skipped exactly like a dropped handle
	CHECK_FALSE(kept->is_active());
	CHECK(player->get_notify_consumer_count() == 0); // the dead Consumer's entry compacts too
}

TEST_CASE("[Kesh][Player] a mid-pass registration joins the sequence at the next drain") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	Vector<String> log;
	Ref<RoutingProbe> registrar = make_probe(1, &log);
	Ref<RoutingProbe> late = make_probe(2, &log);
	registrar->mid_pass_register = player.ptr();
	registrar->mid_pass_neighbor = late;
	// The handle is the registration's sole life support: dropping it here would deregister at once
	Ref<KeshInputRegistration> h_registrar = player->add_game_notify_consumer(registrar.ptr(), 0);

	player->broadcast_notify(make_event(player));
	CHECK(log == Vector<String>({ "action:1" })); // the new seat never saw the running pass
	CHECK(player->get_notify_consumer_count() == 1);

	player->apply_pending_and_reconcile(); // the Game drain applies pending seats

	CHECK(player->get_notify_consumer_count() == 2);
	log.clear();
	player->broadcast_notify(make_event(player));
	CHECK(log == Vector<String>({ "action:2", "action:1" })); // late holds Priority 5 over registrar's 0
}

TEST_CASE("[Kesh][Player] retirement drops notify registrations") {
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	Vector<String> log;
	Ref<RoutingProbe> stopper = make_probe(1, &log, true);
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(stopper.ptr(), 0);
	CHECK(player->broadcast_notify(make_event(player)));

	game->retire_player(player);
	CHECK(player->get_notify_consumer_count() == 0); // reachability dies with the seat; the handle goes inert
	CHECK_FALSE(player->broadcast_notify(make_event(player)));
	CHECK(log.size() == 2); // press, then the ledger's detach drain: the held span retires CANCELLED through the seats while they still live. Nothing routes after that.
}

TEST_CASE("[Kesh][Player] Resolution answers chords: presses provision, releases retire at once") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("kesh_pj_jump", 41);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	// A freshly built tower waits for one seen release before it answers (fresh-press guard);
	// the release spends that wait in silence - nothing was active, so the state
	// machine has no deactivation edge to broadcast.
	KeshActionStateTransaction warm_up;
	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(key_event(41, false), warm_up);
	REQUIRE(retired.is_empty()); // the row's round trip retires nothing and notifies nothing
	CHECK(warm_up.is_empty()); // releases never enter the transaction
	CHECK_FALSE(player->is_state_pressed("kesh_pj_jump"));

	Ref<InputEventKey> press = key_event(41, true);
	KeshActionStateTransaction txn;
	Vector<Ref<KeshActionEvent>> resolved = player->resolve_event(press, txn);
	REQUIRE(resolved.size() == 1);
	CHECK(resolved[0]->get_action_name() == "kesh_pj_jump");
	CHECK(resolved[0]->is_pressed());
	CHECK(resolved[0]->get_player() == player);
	CHECK(resolved[0]->get_source_event() == press);
	CHECK_FALSE(player->is_state_pressed("kesh_pj_jump"));                    // provisional until the commit boundary
	CHECK(txn.queries_activation(player.ptr(), "kesh_pj_jump"));              // in-pass reads see the provisional

	txn.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_jump")); // the one commit is what lands the provisional activation

	Ref<InputEventKey> release = key_event(41, false);
	KeshActionStateTransaction second;
	resolved = player->resolve_event(release, second);
	REQUIRE(resolved.size() == 1);
	CHECK_FALSE(resolved[0]->is_pressed());          // retirement notifies exactly like the activation did
	CHECK_FALSE(player->is_state_pressed("kesh_pj_jump")); // the deactivation lane skips the transaction
	CHECK(second.is_empty());

	// A chord nobody answers resolves to nothing, and provisions nothing.
	Ref<InputEventKey> unrelated = key_event(66, true);
	KeshActionStateTransaction third;
	CHECK(player->resolve_event(unrelated, third).is_empty());
	CHECK(third.is_empty());
}

TEST_CASE("[Kesh][Player] a returning chord stays mute until released and pressed again") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_jump"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshActionList> list = make_list("kesh_pj_jump", 41);
	REQUIRE(bindings.register_list(list, error));
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm_up;
	player->resolve_event(key_event(41, false), warm_up); // one seen release satisfies the tower's wait

	KeshActionStateTransaction txn;
	player->resolve_event(key_event(41, true), txn);
	txn.commit(Engine::get_singleton()->get_frames_drawn());
	CHECK(player->is_state_pressed("kesh_pj_jump"));

	player->remove_action_list(list); // the chord evaporates under a held Action
	game->drain_pending_player_mutations();
	CHECK(player->is_awaiting_fresh_press("kesh_pj_jump"));

	player->add_action_list(list, 0); // the chord is back, but the key never left the down position
	game->drain_pending_player_mutations();

	KeshActionStateTransaction muted;
	CHECK(player->resolve_event(key_event(41, true), muted).is_empty()); // the returning chord stays mute
	CHECK(muted.is_empty());

	KeshActionStateTransaction release_pass;
	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(key_event(41, false), release_pass);
	REQUIRE(retired.is_empty()); // the wait is spent in silence: the sweep already deactivated the Action

	KeshActionStateTransaction fresh;
	CHECK(player->resolve_event(key_event(41, true), fresh).size() == 1); // the fresh press is heard again
	CHECK_FALSE(fresh.is_empty());
}

TEST_CASE("[Kesh][Player] the exact modifier set decides: plain presses never impersonate modified rows") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_plain"), "test");
	registry.register_action(make_action("kesh_pj_ctrl"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> plain_list = make_list("kesh_pj_plain", 65); // bare A, like the p14 probe's authored row
	KeshBindingConfig ctrl_config;
	ctrl_config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 65 }); // the same source, modified
	ctrl_config.set_required_modifiers(Vector<KeshInputSource> { KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(Key::CTRL) } });
	Array ctrl_bindings;
	ctrl_bindings.push_back(KeshInputBindings::config_to_dict(ctrl_config));
	Ref<KeshActionList> ctrl_list;
	ctrl_list.instantiate();
	ctrl_list->add_entry("kesh_pj_ctrl", ctrl_bindings);
	REQUIRE(bindings.register_list(plain_list, error));
	REQUIRE(bindings.register_list(ctrl_list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(plain_list, 0);
	player->add_action_list(ctrl_list, 0);
	game->drain_pending_player_mutations();

	// Each Action's fresh-build wait is satisfied by its own release.
	KeshActionStateTransaction warm;
	player->resolve_event(key_event(65, false), warm); // bare release: only the plain row retires
	player->resolve_event(key_event(65, false, true), warm); // Ctrl held: only the modified row retires

	KeshActionStateTransaction plain_pass;
	Vector<Ref<KeshActionEvent>> resolved = player->resolve_event(key_event(65, true), plain_pass);
	REQUIRE(resolved.size() == 1);
	CHECK(resolved[0]->get_action_name() == "kesh_pj_plain"); // a plain press never answers a Ctrl row (the ui_text_select_all bug)
	plain_pass.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_plain"));
	CHECK_FALSE(player->is_state_pressed("kesh_pj_ctrl"));

	player->resolve_event(key_event(65, false), warm); // retire the plain press

	KeshActionStateTransaction ctrl_pass;
	resolved = player->resolve_event(key_event(65, true, true), ctrl_pass);
	REQUIRE(resolved.size() == 1);
	CHECK(resolved[0]->get_action_name() == "kesh_pj_ctrl"); // the modifier press wins the modified row
	ctrl_pass.commit(200);
	CHECK(player->is_state_pressed("kesh_pj_ctrl"));
	CHECK_FALSE(player->is_state_pressed("kesh_pj_plain"));
}

TEST_CASE("[Kesh][Player] R8's ledger: late modifiers convert nothing, member release retires, members coexist") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_plain"), "test");  // bare A
	registry.register_action(make_action("kesh_pj_combo"), "test");   // A while Ctrl held
	registry.register_action(make_action("kesh_pj_toggle"), "test");  // Ctrl itself
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_plain", Array { KeshInputBindings::config_to_dict(make_config(65)) });
	list->add_entry("kesh_pj_combo", Array { KeshInputBindings::config_to_dict(modified_config(65, Key::CTRL)) });
	list->add_entry("kesh_pj_toggle", Array { KeshInputBindings::config_to_dict(make_config(static_cast<int>(Key::CTRL))) });
	REQUIRE(bindings.register_list(list, error)); // three distinct Chords in one List: Communal coexistence

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	// The fresh-build wait is spent per Chord, one seen release each.
	KeshActionStateTransaction warm;
	player->resolve_event(key_event(65, false), warm);
	player->resolve_event(key_event(65, false, true), warm);
	player->resolve_event(key_event(static_cast<int>(Key::CTRL), false), warm);

	// A late modifier converts nothing and fires nothing: bare A establishes first.
	KeshActionStateTransaction hold;
	REQUIRE(player->resolve_event(key_event(65, true), hold).size() == 1);
	hold.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_plain"));

	KeshActionStateTransaction late;
	player->resolve_event(key_event(static_cast<int>(Key::CTRL), true), late); // Ctrl arrives after A was established
	late.commit(101);
	CHECK(player->is_state_pressed("kesh_pj_toggle"));             // its own fresh Chord answers
	CHECK_FALSE(player->is_state_pressed("kesh_pj_combo"));        // the held combo never retro-activates
	CHECK(player->is_state_pressed("kesh_pj_plain"));              // still answering bare A: no conversion

	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(key_event(65, false, true), hold); // A leaves while Ctrl stays down
	REQUIRE(retired.size() == 1);                                   // the pre-e1 code stranded this press
	CHECK(retired[0]->get_action_name() == "kesh_pj_plain");       // ledger membership decided, not the event's shifted chord
	CHECK_FALSE(retired[0]->is_pressed());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_plain"));
	CHECK(player->is_state_pressed("kesh_pj_toggle"));              // A was never a member of the bare-Ctrl Chord

	player->resolve_event(key_event(static_cast<int>(Key::CTRL), false), hold); // Ctrl leaves: its own chord retires
	CHECK_FALSE(player->is_state_pressed("kesh_pj_toggle"));

	// Communal coexistence: Ctrl+A and Ctrl establish separate contributions; the base's
	// release retires only the composite.
	KeshActionStateTransaction combo_hold;
	player->resolve_event(key_event(static_cast<int>(Key::CTRL), true), combo_hold);
	player->resolve_event(key_event(65, true, true), combo_hold);
	combo_hold.commit(200);
	CHECK(player->is_state_pressed("kesh_pj_toggle"));
	CHECK(player->is_state_pressed("kesh_pj_combo"));

	retired = player->resolve_event(key_event(65, false, true), hold);
	REQUIRE(retired.size() == 1);
	CHECK(retired[0]->get_action_name() == "kesh_pj_combo");
	CHECK_FALSE(player->is_state_pressed("kesh_pj_combo"));
	CHECK(player->is_state_pressed("kesh_pj_toggle")); // the Ctrl row outlives its co-member

	player->resolve_event(key_event(static_cast<int>(Key::CTRL), false), hold);
	CHECK_FALSE(player->is_state_pressed("kesh_pj_toggle"));

	// Releasing the modifier retires every composite contribution requiring it, even
	// with the base key still physically down.
	KeshActionStateTransaction both_hold;
	player->resolve_event(key_event(static_cast<int>(Key::CTRL), true), both_hold);
	player->resolve_event(key_event(65, true, true), both_hold);
	both_hold.commit(300);
	CHECK(player->is_state_pressed("kesh_pj_combo"));

	retired = player->resolve_event(key_event(static_cast<int>(Key::CTRL), false), hold); // Ctrl leaves, A still down
	int combo_retires = 0;
	int toggle_retires = 0;
	for (const Ref<KeshActionEvent> &event : retired) {
		CHECK_FALSE(event->is_pressed());
		combo_retires += (event->get_action_name() == "kesh_pj_combo");
		toggle_retires += (event->get_action_name() == "kesh_pj_toggle");
	}
	CHECK(combo_retires == 1); // composite: Ctrl was a required member
	CHECK(toggle_retires == 1); // the bare-Ctrl row retires on the same event
	CHECK_FALSE(player->is_state_pressed("kesh_pj_combo"));
	CHECK_FALSE(player->is_state_pressed("kesh_pj_toggle"));

	Vector<Ref<KeshActionEvent>> stranded = player->resolve_event(key_event(65, false), hold); // the stranded base key finally leaves
	CHECK(stranded.is_empty());  // the bare row was never active: its state machine has no deactivation edge
	CHECK_FALSE(player->is_state_pressed("kesh_pj_combo"));
	CHECK_FALSE(player->is_state_pressed("kesh_pj_plain")); // nothing was pressed, so nothing retires
}

TEST_CASE("[Kesh][Player] one Action, two Chords: active while any contribution lives") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_dual"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_dual", Array { KeshInputBindings::config_to_dict(make_config(65)), KeshInputBindings::config_to_dict(make_config(66)) });
	REQUIRE(bindings.register_list(list, error)); // A and B are one Action's two InputChords

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	Vector<String> log;
	Ref<RoutingProbe> listener;
	listener.instantiate();
	listener->id = 9;
	listener->log = &log;
	Ref<KeshInputRegistration> held = player->add_game_notify_consumer(listener.ptr(), 0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(key_event(65, false), warm); // both Chords' waits spend in silence
	player->resolve_event(key_event(66, false), warm);
	CHECK(log.is_empty()); // a round trip that activates nothing announces nothing

	KeshActionStateTransaction hold;
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(key_event(65, true), hold);
	REQUIRE(answered.size() == 1); // the first Chord's press owns the activation edge
	hold.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_dual"));

	answered = player->resolve_event(key_event(66, true), hold);
	CHECK(answered.is_empty()); // the second Chord is adopted in silence: no second "down" exists
	hold.commit(101);

	answered = player->resolve_event(key_event(65, false), hold);
	CHECK(answered.is_empty()); // one Chord lost a member: the other contribution holds the Action active
	CHECK(player->is_state_pressed("kesh_pj_dual"));

	answered = player->resolve_event(key_event(66, false), hold);
	REQUIRE(answered.size() == 1); // the LAST contribution retired: the state machine speaks
	CHECK_FALSE(answered[0]->is_pressed());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_dual"));

	// Rebuilt under a held key: the sweep deactivates and announces before any
	// new object takes effect - a vanished Binding's Action still says its "up".
	answered = player->resolve_event(key_event(65, true), hold);
	hold.commit(102);
	REQUIRE(player->is_state_pressed("kesh_pj_dual"));
	log.clear();
	player->remove_action_list(list);
	game->drain_pending_player_mutations(); // the Reconciliation pass: sweep first, announce, mark
	REQUIRE(log.size() == 1);
	CHECK(listener->last_event.is_valid());
	CHECK_FALSE(listener->last_event->is_pressed());
	CHECK(listener->last_event->get_source_event().is_null()); // no hardware event caused it: the rebuild did
	CHECK_FALSE(player->is_state_pressed("kesh_pj_dual"));
}

TEST_CASE("[Kesh][Player] repeats re-fire responders and nothing else: Fresh Press is repeat-immune") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> drum = make_action("kesh_pj_drum"); // the responder re-fires on echo
	drum->set_responder(true);
	registry.register_action(drum, "test");
	registry.register_action(make_action("kesh_pj_stone"), "test"); // the non-responder never sees a repeat
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> drum_list = make_list("kesh_pj_drum", 41);
	Ref<KeshActionList> stone_list = make_list("kesh_pj_stone", 42);
	REQUIRE(bindings.register_list(drum_list, error));
	REQUIRE(bindings.register_list(stone_list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(drum_list, 0);
	player->add_action_list(stone_list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(key_event(41, false), warm);
	player->resolve_event(key_event(42, false), warm);

	KeshActionStateTransaction press;
	REQUIRE(player->resolve_event(key_event(41, true), press).size() == 1);
	press.commit(100);

	// Echo of the held key: the responder re-fires, marked, and state is untouched.
	Vector<Ref<KeshActionEvent>> fired = player->resolve_event(echo_event(41), press);
	REQUIRE(fired.size() == 1);
	CHECK(fired[0]->is_pressed());
	CHECK(fired[0]->is_repeat());
	CHECK(player->is_state_pressed("kesh_pj_drum"));
	CHECK(player->resolve_event(echo_event(41), press).size() == 1); // every echo re-fires (policy on yields >1 activation)

	// Echo establishes nothing: an unpressed chord answers empty.
	KeshActionStateTransaction untouched;
	CHECK(player->resolve_event(echo_event(42), untouched).is_empty());
	CHECK(untouched.is_empty());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_stone"));

	// The non-responder, though active, never sees its echo.
	KeshActionStateTransaction stone_press;
	REQUIRE(player->resolve_event(key_event(42, true), stone_press).size() == 1);
	stone_press.commit(101);
	CHECK(player->resolve_event(echo_event(42), stone_press).is_empty());
	CHECK(player->is_state_pressed("kesh_pj_stone")); // still held, just never repeated

	// A chord that lost and regained its Binding stays mute to echoes too.
	player->remove_action_list(drum_list);
	game->drain_pending_player_mutations();
	player->add_action_list(drum_list, 0);
	game->drain_pending_player_mutations();
	CHECK(player->resolve_event(echo_event(41), press).is_empty()); // no establishment through the repeat door

	player->resolve_event(key_event(41, false), warm); // release spends the wait
	KeshActionStateTransaction fresh;
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(key_event(41, true), fresh);
	REQUIRE(answered.size() == 1);
	CHECK_FALSE(answered[0]->is_repeat()); // the fresh press is classified fresh
	fresh.commit(102);
	player->resolve_event(key_event(41, false), warm);
	player->resolve_event(key_event(42, false), warm);
}

// --- The value layer: the ledger stamps each contribution's value and
// compose_action_value folds extremes. Helpers local to these cases.

static Ref<KeshInputAction> make_axis_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_type(KeshInputAction::Type::AXIS_2D);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	return asset;
}

static Ref<InputEventJoypadMotion> motion_event(int p_axis, float p_value) {
	Ref<InputEventJoypadMotion> motion;
	motion.instantiate();
	motion->set_axis(static_cast<JoyAxis>(p_axis));
	motion->set_axis_value(p_value);
	return motion;
}

static KeshBindingConfig stick_config(int p_axis, real_t p_deadzone, real_t p_sensitivity) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, p_axis });
	KeshBindingSettings settings;
	settings.deadzone = p_deadzone;
	settings.sensitivity = p_sensitivity;
	config.set_settings(settings);
	return config;
}

static KeshBindingConfig key_axis_config(int p_code, const Vector2 &p_vector) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	KeshLogicalAxis legs;
	legs.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code }, p_vector);
	config.set_axis(legs);
	return config;
}

static Ref<InputEventMouseButton> mouse_button_event(int p_button, bool p_pressed) {
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_button_index(static_cast<MouseButton>(p_button));
	button->set_pressed(p_pressed);
	return button;
}

TEST_CASE("[Kesh][Player] the ledger carries values and composes them by extremes") {
	KeshActionRegistry registry;
	registry.register_action(make_axis_action("kesh_pj_move"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_move", Array {
			KeshInputBindings::config_to_dict(stick_config(0, KeshBindingSettings::DEFAULT_DEADZONE, 1.0)), // left stick X, authored feel
			KeshInputBindings::config_to_dict(key_axis_config(43, Vector2(-1.0, 0.0))), // A answers the Axis at -1
			KeshInputBindings::config_to_dict(key_axis_config(44, Vector2(1.0, 0.0))), // D at +1
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(0, 0.0f), warm); // the stick at rest reads as a release: the wait is spent

	const Vector2 rest = player->compose_action_value("kesh_pj_move"); // nothing established: no answer, no value
	CHECK(rest.x == doctest::Approx(0.0));
	CHECK(rest.y == doctest::Approx(0.0));

	KeshActionStateTransaction push;
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(motion_event(0, 0.8f), push);
	REQUIRE(answered.size() == 1);
	push.commit(100);
	CHECK(player->compose_action_value("kesh_pj_move").x == doctest::Approx(0.8)); // the analog answer rides the ledger

	answered = player->resolve_event(key_event(44, true), push); // D joins, same sign
	CHECK(answered.is_empty()); // already active: adopted in silence
	CHECK(player->compose_action_value("kesh_pj_move").x == doctest::Approx(1.0)); // +1 represents the riding stick too - never 1.8

	answered = player->resolve_event(key_event(43, true), push); // A joins, opposite sign: the press cancels the composition
	REQUIRE(answered.size() == 1);
	CHECK_FALSE(answered[0]->is_pressed()); // the cross-edge: deactivation ON press - licensed only because >= 2 contributions compose zero
	CHECK(answered[0]->get_value().x == doctest::Approx(0.0));
	CHECK_FALSE(player->is_state_pressed("kesh_pj_move")); // composed zero is inactive on a signed Axis

	answered = player->resolve_event(key_event(43, false), push); // A out: the release un-cancels
	REQUIRE(answered.size() == 1);
	CHECK(answered[0]->is_pressed()); // the re-activation cross-edge...
	CHECK_FALSE(player->is_state_pressed("kesh_pj_move")); // ...provisional until the commit boundary (the transaction rules activations, however derived)
	push.commit(101);
	CHECK(player->is_state_pressed("kesh_pj_move"));
	CHECK(player->compose_action_value("kesh_pj_move").x == doctest::Approx(1.0));

	answered = player->resolve_event(key_event(44, false), push); // D out: the stick alone
	CHECK(answered.is_empty());
	CHECK(player->compose_action_value("kesh_pj_move").x == doctest::Approx(0.8));

	answered = player->resolve_event(motion_event(0, 0.5f), push); // a moving delivery refreshes the stored value
	CHECK(answered.is_empty()); // the same contribution with a new value says nothing new
	CHECK(player->compose_action_value("kesh_pj_move").x == doctest::Approx(0.5));

	// Crossing back inside the deadzone arrives as a release chord: the last
	// contribution retires and the deactivation speaks (the presence law intact).
	answered = player->resolve_event(motion_event(0, 0.1f), push);
	REQUIRE(answered.size() == 1);
	CHECK_FALSE(answered[0]->is_pressed());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_move"));
	CHECK(player->compose_action_value("kesh_pj_move").x == doctest::Approx(0.0));
}

TEST_CASE("[Kesh][Player] each contributor row shapes its own value: walk stick and sneak stick") {
	KeshActionRegistry registry;
	registry.register_action(make_axis_action("kesh_pj_walk"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_walk", Array {
			KeshInputBindings::config_to_dict(stick_config(0, KeshBindingSettings::DEFAULT_DEADZONE, 1.0)), // walk: left stick at authored feel
			KeshInputBindings::config_to_dict(stick_config(1, 0.5, 0.25)), // sneak: right stick, own tighter gate and quarter gain
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(1, 0.0f), warm);

	KeshActionStateTransaction push;
	CHECK(player->resolve_event(motion_event(1, 0.4f), push).is_empty()); // the chord-level gate admits the press, but the
	CHECK_FALSE(player->is_state_pressed("kesh_pj_walk")); // row's own deadzone 0.5 filters the answer: composed zero never activates
	CHECK(player->compose_action_value("kesh_pj_walk").x == doctest::Approx(0.0));

	REQUIRE(player->resolve_event(motion_event(0, 0.6f), push).size() == 1); // the walk stick's row answers: the activation edge is its own
	push.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_walk"));
	CHECK(player->compose_action_value("kesh_pj_walk").x == doctest::Approx(0.6));

	player->resolve_event(motion_event(1, 0.8f), push); // the sneak stick crosses its own gate: 0.8 x 0.25 = 0.2
	CHECK(player->compose_action_value("kesh_pj_walk").x == doctest::Approx(0.6)); // the quieter row never overrides the extreme

	player->resolve_event(motion_event(0, 0.3f), push); // the walk stick softens to 0.3
	CHECK(player->compose_action_value("kesh_pj_walk").x == doctest::Approx(0.3)); // still the furthest-positive live answer
}

TEST_CASE("[Kesh][Player] active_if_any_contribution keeps a summed-zero Action active") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> hold_asset = make_axis_action("kesh_pj_hold");
	hold_asset->set_active_if_any_contribution(true); // the opt-out: active if ANY contribution is active
	registry.register_action(hold_asset, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_hold", Array {
			KeshInputBindings::config_to_dict(key_axis_config(45, Vector2(1.0, 0.0))),
			KeshInputBindings::config_to_dict(key_axis_config(46, Vector2(-1.0, 0.0))),
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(key_event(45, false), warm);

	KeshActionStateTransaction push;
	REQUIRE(player->resolve_event(key_event(45, true), push).size() == 1);
	push.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_hold"));

	CHECK(player->resolve_event(key_event(46, true), push).is_empty()); // composed zero, yet no deactivation edge: the flag holds it active
	CHECK(player->is_state_pressed("kesh_pj_hold"));
	CHECK(player->compose_action_value("kesh_pj_hold").x == doctest::Approx(0.0)); // the value still reads the truth: summed zero

	CHECK(player->resolve_event(key_event(46, false), push).is_empty()); // one contribution left, still active, still silent

	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(key_event(45, false), push); // the last one out
	REQUIRE(retired.size() == 1);
	CHECK_FALSE(retired[0]->is_pressed());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_hold"));
}

TEST_CASE("[Kesh][Player] value motion is silent and never re-stamps the edge frame") {
	KeshActionRegistry registry;
	registry.register_action(make_axis_action("kesh_pj_steady"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_steady", Array { KeshInputBindings::config_to_dict(stick_config(0, KeshBindingSettings::DEFAULT_DEADZONE, 1.0)) });
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(0, 0.0f), warm);

	KeshActionStateTransaction push;
	REQUIRE(player->resolve_event(motion_event(0, 0.8f), push).size() == 1);
	push.commit(1234);

	const KeshActionState *state = player->find_action_state("kesh_pj_steady");
	REQUIRE(state != nullptr);
	CHECK(state->last_change_frame == 1234); // the activation edge owns the stamp
	CHECK(state->value.x == doctest::Approx(0.8)); // commit re-read the fold

	CHECK(player->resolve_event(motion_event(0, 0.5f), push).is_empty()); // a move: value motion stays silent (e6)
	CHECK(state->value.x == doctest::Approx(0.5)); // yet the state carries the new answer
	CHECK(state->last_change_frame == 1234); // and the edge stamp is untouched - motion is no edge
	CHECK(player->is_state_pressed("kesh_pj_steady"));
}

TEST_CASE("[Kesh][Player] Bool Actions keep the presence law and carry no value") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_bool"), "test"); // the plain Bool asset
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_bool", Array { KeshInputBindings::config_to_dict(stick_config(0, KeshBindingSettings::DEFAULT_DEADZONE, 1.0)) });
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(0, 0.0f), warm);

	KeshActionStateTransaction push;
	REQUIRE(player->resolve_event(motion_event(0, 0.8f), push).size() == 1);
	push.commit(1234);
	const KeshActionState *state = player->find_action_state("kesh_pj_bool");
	REQUIRE(state != nullptr);
	CHECK(state->value == Vector2()); // presence carries no value

	CHECK(player->resolve_event(motion_event(0, 0.5f), push).is_empty()); // presence: a held answer says nothing new

	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(motion_event(0, 0.1f), push); // back inside the deadzone reads as a release
	REQUIRE(retired.size() == 1);
	CHECK_FALSE(retired[0]->is_pressed());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_bool"));
	CHECK(state->value == Vector2());
}

TEST_CASE("[Kesh][Player] unsigned Axis keeps the presence law and clamps the fold") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> throttle = make_axis_action("kesh_pj_throttle");
	throttle->set_axis_range(KeshInputAction::AxisRange::UNSIGNED); // the presence-law range
	registry.register_action(throttle, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_throttle", Array {
			KeshInputBindings::config_to_dict(stick_config(0, KeshBindingSettings::DEFAULT_DEADZONE, 1.0)),
			KeshInputBindings::config_to_dict(key_axis_config(47, Vector2(1.0, 0.0))),
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(0, 0.0f), warm);

	KeshActionStateTransaction push;
	REQUIRE(player->resolve_event(motion_event(0, -0.8f), push).size() == 1); // past the chord gate the press activates...
	push.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_throttle"));
	CHECK(player->compose_action_value("kesh_pj_throttle").x == doctest::Approx(0.0)); // ...while the UNSIGNED clamp floors the bipolar raw at zero

	CHECK(player->resolve_event(key_event(47, true), push).is_empty()); // a second row joins in silence
	CHECK(player->compose_action_value("kesh_pj_throttle").x == doctest::Approx(0.2)); // extremes: -0.8 + 1.0

	CHECK(player->resolve_event(motion_event(0, 0.0f), push).is_empty()); // releasing a held row: presence law, never the reverse
	CHECK(player->is_state_pressed("kesh_pj_throttle"));

	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(key_event(47, false), push); // the last row out deactivates
	REQUIRE(retired.size() == 1);
	CHECK_FALSE(retired[0]->is_pressed());
	CHECK(retired[0]->get_value().x == doctest::Approx(1.0)); // e6: the deactivation carries the RETIRING contribution's value
	CHECK_FALSE(player->is_state_pressed("kesh_pj_throttle"));
}

TEST_CASE("[Kesh][Player] the declared magnitude caps the composed answer") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> capped = make_axis_action("kesh_pj_cap");
	capped->set_axis_magnitude(2.0); // the Action declares its full-deflection amount
	registry.register_action(capped, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_cap", Array { KeshInputBindings::config_to_dict(key_axis_config(48, Vector2(3.0, 0.0))) });
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(key_event(48, false), warm);

	KeshActionStateTransaction push;
	REQUIRE(player->resolve_event(key_event(48, true), push).size() == 1);
	push.commit(100);
	CHECK(player->compose_action_value("kesh_pj_cap").x == doctest::Approx(2.0)); // Multiplier 3.0 overshoots; the range caps it
	const KeshActionState *state = player->find_action_state("kesh_pj_cap");
	REQUIRE(state != nullptr);
	CHECK(state->value.x == doctest::Approx(2.0)); // the state stores the capped answer too

	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(key_event(48, false), push);
	REQUIRE(retired.size() == 1);
	CHECK(retired[0]->get_value().x == doctest::Approx(2.0)); // event payloads live inside the declared range as well
}

TEST_CASE("[Kesh][Player] the wheel tick is a pulse: activated, never retained") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> scroll;
	scroll.instantiate();
	scroll->set_action_name("kesh_pj_scroll");
	scroll->set_type(KeshInputAction::Type::STATELESS); // the instantaneous shape
	scroll->set_filter(KeshInputAction::Filter::BOTH);
	registry.register_action(scroll, "test");
	Ref<KeshInputAction> rate = make_axis_action("kesh_pj_scroll_rate");
	registry.register_action(rate, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_scroll", Array { KeshInputBindings::config_to_dict(make_config((int)(int64_t)MouseButton::WHEEL_UP)) });
	list->add_entry("kesh_pj_scroll_rate",
			Array { KeshInputBindings::config_to_dict(key_axis_config((int)(int64_t)MouseButton::WHEEL_DOWN, Vector2(1.0, 0.0))) });
	REQUIRE(bindings.register_list(list, error)); // distinct wheel codes: Binding Uniqueness holds

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	const int up = (int)(int64_t)MouseButton::WHEEL_UP;
	const int down = (int)(int64_t)MouseButton::WHEEL_DOWN;

	// A discarded pulse leaves literally nothing: no ledger row existed to undo.
	KeshActionStateTransaction halted;
	REQUIRE(player->resolve_event(mouse_button_event(up, true), halted).size() == 1);
	halted.discard();
	CHECK_FALSE(player->is_state_pressed("kesh_pj_scroll"));

	KeshActionStateTransaction tick;
	REQUIRE(player->resolve_event(mouse_button_event(up, true), tick).size() == 1);
	CHECK(player->resolve_event(mouse_button_event(up, true), tick).is_empty()); // a second tick on an active Action is redelivered state: silent
	tick.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_scroll"));

	// The tail retires the pulse through the round-trip lane
	Vector<Ref<KeshActionEvent>> retired = player->resolve_event(mouse_button_event(up, false), tick);
	REQUIRE(retired.size() == 1);
	CHECK_FALSE(retired[0]->is_pressed());
	CHECK_FALSE(player->is_state_pressed("kesh_pj_scroll"));

	Vector<Ref<KeshActionEvent>> alone = player->resolve_event(mouse_button_event(up, false), tick); // a tail without a tick says nothing
	CHECK(alone.is_empty());

	// On an Axis Action the pulse carries its value, and the fold never holds it.
	Vector<Ref<KeshActionEvent>> fired = player->resolve_event(mouse_button_event(down, true), tick);
	REQUIRE(fired.size() == 1);
	CHECK(fired[0]->get_value().x == doctest::Approx(1.0)); // the tick's own value
	CHECK(player->compose_action_value("kesh_pj_scroll_rate").is_zero_approx()); // nothing was retained
	tick.commit(100);

	Vector<Ref<KeshActionEvent>> faded = player->resolve_event(mouse_button_event(down, false), tick);
	REQUIRE(faded.size() == 1);
	CHECK_FALSE(faded[0]->is_pressed());
	CHECK(faded[0]->get_value().x == doctest::Approx(1.0)); // the tail says what the tick said (e6 over a contribution never kept)
}

// --- The poll mirrors. Mirrors are pure reads: a counting game seat makes
// that an observable fact, and every illegal read is an error - never a lie.

class CountingSeat : public KeshRefCountedConsumer {
public:
	int notices = 0;
	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		notices++;
		return false;
	}
};

TEST_CASE("[Kesh][Player] the Bool mirror answers the edge, two-phase") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_mirror_bool"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("kesh_pj_mirror_bool", 48);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(key_event(48, false), warm);

	KeshActionStateTransaction pass;
	player->resolve_event(key_event(48, true), pass);
	CHECK(player->get_action_value("kesh_pj_mirror_bool") == doctest::Approx(0.0)); // committed mirror: the provisional edge is not yet the Answer
	CHECK(player->get_pass_action_value("kesh_pj_mirror_bool", pass) == doctest::Approx(1.0)); // the mid-pass query lane reads the provisional union
	pass.commit(100);
	CHECK(player->get_action_value("kesh_pj_mirror_bool") == doctest::Approx(1.0)); // Commit lands it
	player->resolve_event(key_event(48, false), pass);
	CHECK(player->get_action_value("kesh_pj_mirror_bool") == doctest::Approx(0.0)); // releases are immediate: no second transaction to wait on
}

TEST_CASE("[Kesh][Player] the Axis mirrors read the raw composed answer") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> move = make_axis_action("kesh_pj_mirror_2d");
	move->set_axis_magnitude(2.0); // room for the raw legs to stay raw
	registry.register_action(move, "test");
	Ref<KeshInputAction> throttle;
	throttle.instantiate();
	throttle->set_action_name("kesh_pj_mirror_1d");
	throttle->set_type(KeshInputAction::Type::AXIS_1D);
	throttle->set_filter(KeshInputAction::Filter::BOTH);
	registry.register_action(throttle, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_mirror_2d", Array { KeshInputBindings::config_to_dict(key_axis_config(48, Vector2(0.6, 0.0))),
			KeshInputBindings::config_to_dict(key_axis_config(49, Vector2(0.0, 0.6))) });
	list->add_entry("kesh_pj_mirror_1d", Array { KeshInputBindings::config_to_dict(key_axis_config(50, Vector2(0.5, 0.0))) });
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(key_event(48, false), warm);
	player->resolve_event(key_event(49, false), warm);
	player->resolve_event(key_event(50, false), warm);

	KeshActionStateTransaction pass;
	player->resolve_event(key_event(48, true), pass);
	player->resolve_event(key_event(49, true), pass);
	player->resolve_event(key_event(50, true), pass);
	pass.commit(100);

	const Vector2 composed = player->get_action_vector("kesh_pj_mirror_2d");
	CHECK(composed.x == doctest::Approx(0.6)); // RAW: the extremes fold, nothing normalizes
	CHECK(composed.y == doctest::Approx(0.6));
	CHECK(player->get_action_axis_value("kesh_pj_mirror_2d", 0) == doctest::Approx(0.6));
	CHECK(player->get_action_axis_value("kesh_pj_mirror_2d", 1) == doctest::Approx(0.6));
	CHECK(std::isnan(player->get_action_value("kesh_pj_mirror_2d"))); // the scalar reader does not answer Axis2D (print expected)

	CHECK(player->get_action_value("kesh_pj_mirror_1d") == doctest::Approx(0.5));
	CHECK(player->get_action_axis_value("kesh_pj_mirror_1d", 0) == doctest::Approx(0.5));
	CHECK(std::isnan(player->get_action_axis_value("kesh_pj_mirror_1d", 1))); // a one-component Action has no y (print expected)
	CHECK(std::isnan(player->get_action_vector("kesh_pj_mirror_1d").x)); // the vector reader answers Axis2D only (print expected)
}

TEST_CASE("[Kesh][Player] the poll mirrors never broadcast") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_mirror_seat"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("kesh_pj_mirror_seat", 48);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	Ref<CountingSeat> seat;
	seat.instantiate();
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(seat.ptr(), 0);

	// Direct-at-Player passes: the activation notice IS resolve_event's return -
	// the game broadcast is the Viewport's leg to run (the hosting suite drives
	// that one). Either way the mirrors emit nothing: no seat ever hears.
	KeshActionStateTransaction warm;
	player->resolve_event(key_event(48, false), warm); // spend the fresh-build wait

	KeshActionStateTransaction pass;
	REQUIRE(player->resolve_event(key_event(48, true), pass).size() == 1); // the down edge, carried on the return
	pass.commit(100);
	CHECK(seat->notices == 0); // no player-level broadcast exists to count

	const double before = player->get_action_value("kesh_pj_mirror_seat");
	for (int i = 0; i < 8; i++) { // error-bearing reads included: an ERR_PRINT is not a broadcast either
		player->get_action_value("kesh_pj_mirror_seat");
		player->get_action_vector("kesh_pj_mirror_seat");      // wrong type (print expected)
		player->get_action_axis_value("kesh_pj_mirror_seat", 0); // wrong type (print expected)
		player->get_action_value("kesh_pj_mirror_absent");       // unregistered (print expected)
	}
	CHECK(seat->notices == 0); // pure reads: the seat heard nothing from any of them
	CHECK(player->get_action_value("kesh_pj_mirror_seat") == before); // and the Answer itself is untouched
	CHECK(player->is_state_pressed("kesh_pj_mirror_seat"));
}

TEST_CASE("[Kesh][Player] every illegal mirror read is an error, never a lie") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> pulse;
	pulse.instantiate();
	pulse->set_action_name("kesh_pj_err_pulse");
	pulse->set_type(KeshInputAction::Type::STATELESS);
	pulse->set_filter(KeshInputAction::Filter::BOTH);
	registry.register_action(pulse, "test");
	registry.register_action(make_action("kesh_pj_err_bool"), "test");
	registry.register_action(make_axis_action("kesh_pj_err_2d"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	game->drain_pending_player_mutations();

	// A STATELESS Action retains nothing to poll: every reader refuses it.
	CHECK(std::isnan(player->get_action_value("kesh_pj_err_pulse")));
	CHECK(std::isnan(player->get_action_vector("kesh_pj_err_pulse").x));
	CHECK(std::isnan(player->get_action_axis_value("kesh_pj_err_pulse", 0)));

	// An unregistered name is an error, never false (spec:109-110).
	CHECK(std::isnan(player->get_action_value("kesh_pj_err_absent")));
	CHECK(std::isnan(player->get_action_vector("kesh_pj_err_absent").y));
	CHECK(std::isnan(player->get_action_axis_value("kesh_pj_err_absent", 0)));

	// Axis bounds: Axis2D speaks 0 and 1 and nothing else.
	CHECK(std::isnan(player->get_action_axis_value("kesh_pj_err_2d", 2)));
	CHECK(std::isnan(player->get_action_axis_value("kesh_pj_err_2d", -1)));

	// The law's truthful side: a registered name at rest answers rest - zero, not NAN.
	CHECK(player->get_action_value("kesh_pj_err_bool") == doctest::Approx(0.0));
	CHECK(player->get_action_vector("kesh_pj_err_2d").is_zero_approx());
}

TEST_CASE("[Kesh][Player] focus-out release_all_actions retires every held contribution") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_focus_jump"), "test");
	registry.register_action(make_action("kesh_pj_focus_crouch"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshActionList> jump = make_list("kesh_pj_focus_jump", 41);
	Ref<KeshActionList> crouch = make_list("kesh_pj_focus_crouch", 42);
	REQUIRE(bindings.register_list(jump, error));
	REQUIRE(bindings.register_list(crouch, error));
	player->add_action_list(jump, 0);
	player->add_action_list(crouch, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm_up;
	player->resolve_event(key_event(41, false), warm_up); // the towers' wait, spent in silence
	player->resolve_event(key_event(42, false), warm_up); // (releases never enter a transaction)
	CHECK(warm_up.is_empty());

	KeshActionStateTransaction held;
	player->resolve_event(key_event(41, true), held);
	player->resolve_event(key_event(42, true), held);
	held.commit(Engine::get_singleton()->get_frames_drawn());
	REQUIRE(player->is_state_pressed("kesh_pj_focus_jump")); // two contributions ride the ledger
	REQUIRE(player->is_state_pressed("kesh_pj_focus_crouch"));

	Vector<String> log;
	Vector<Ref<KeshActionEvent>> notices;
	Ref<RoutingProbe> seat = make_probe(1, &log);
	seat->events = &notices;
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(seat.ptr(), 0);

	// Focus-out: the OS never delivers these releases, so the ledger retires
	// everything at once - deactivations immediate, notices per the dissolve law.
	game->release_all_actions();
	CHECK_FALSE(player->is_state_pressed("kesh_pj_focus_jump")); // no commit boundary on a release
	CHECK_FALSE(player->is_state_pressed("kesh_pj_focus_crouch"));
	REQUIRE(notices.size() == 2); // one deactivation per Action, and exactly one
	for (const Ref<KeshActionEvent> &event : notices) {
		CHECK_FALSE(event->is_pressed());
		CHECK(event->get_source_event().is_null()); // the focus loss is the cause: no event to blame
		CHECK(event->get_player() == player);
		CHECK(event->get_binding().action.is_valid()); // the ledger's row rides along as the carrier
	}

	// Every dropped Action awaits a Fresh Press: the return held the key down
	// stays silent until the round trip restarts it.
	CHECK(player->is_awaiting_fresh_press("kesh_pj_focus_jump"));
	CHECK(player->is_awaiting_fresh_press("kesh_pj_focus_crouch"));

	KeshActionStateTransaction muted;
	CHECK(player->resolve_event(key_event(41, true), muted).is_empty()); // the still-down key speaks, and is not heard
	CHECK(muted.is_empty());
	KeshActionStateTransaction round_trip;
	CHECK(player->resolve_event(key_event(41, false), round_trip).is_empty()); // the wait spends in silence
	KeshActionStateTransaction fresh;
	CHECK(player->resolve_event(key_event(41, true), fresh).size() == 1); // released and pressed again: heard
	CHECK_FALSE(fresh.is_empty());
}

TEST_CASE("[Kesh][Player] focus-out with nothing held is a quiet no-op") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_focus_rest"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshActionList> list = make_list("kesh_pj_focus_rest", 41);
	REQUIRE(bindings.register_list(list, error));
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm_up;
	player->resolve_event(key_event(41, false), warm_up);

	KeshActionStateTransaction held;
	player->resolve_event(key_event(41, true), held);
	held.commit(Engine::get_singleton()->get_frames_drawn());
	REQUIRE(player->is_state_pressed("kesh_pj_focus_rest"));

	KeshActionStateTransaction released;
	player->resolve_event(key_event(41, false), released); // the ledger drains the honest way first
	CHECK_FALSE(player->is_state_pressed("kesh_pj_focus_rest")); // the release lane answered as usual

	Vector<String> log;
	Vector<Ref<KeshActionEvent>> notices;
	Ref<RoutingProbe> seat = make_probe(1, &log);
	seat->events = &notices;
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(seat.ptr(), 0);

	game->release_all_actions(); // nothing left to retire
	CHECK(log.is_empty());  // and the quiet must stay quiet: no notices
	CHECK(notices.is_empty());
	CHECK_FALSE(player->is_awaiting_fresh_press("kesh_pj_focus_rest")); // no phantom wait arms
}

TEST_CASE("[Kesh][Player] the inject door runs the identical pipeline") {
	Ref<KeshGame> game;
	game.instantiate();
	KeshActionRegistry registry;
	registry.register_action(make_action("inj_song"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("inj_song", 65);
	REQUIRE(bindings.register_list(list, error));
	game->set_action_registry(&registry);
	game->set_input_bindings(&bindings);

	Ref<KeshPlayer> player = game->create_player(0); // no User, no Viewport: the remote/AI door needs neither
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	Vector<String> log;
	Ref<RoutingProbe> seat = make_probe(1, &log);
	Ref<KeshInputRegistration> h_seat = player->add_game_notify_consumer(seat.ptr(), 0);

	player->inject_input_event(key_event(65, false)); // the freshly built tower's Fresh Press wait: one seen release, spent in silence
	player->inject_input_event(key_event(65, true)); // the door is no special case: the press establishes like hardware's
	CHECK(player->is_state_pressed("inj_song"));
	CHECK(log == Vector<String>({ "action:1" }));
	REQUIRE(seat->last_event.is_valid());
	CHECK(seat->last_event->get_source_event().is_valid()); // the notice carries the injected event - the provenance window
	CHECK_FALSE(seat->last_event->get_source_event()->is_from_device());

	player->inject_input_event(key_event(65, true)); // a second press on an active state is no edge: identical to hardware
	CHECK(log == Vector<String>({ "action:1" }));
	CHECK(player->is_state_pressed("inj_song"));

	log.clear();
	player->inject_input_event(key_event(65, false)); // the release retires through the same door
	CHECK_FALSE(player->is_state_pressed("inj_song"));
	CHECK(log == Vector<String>({ "action:1" }));
	CHECK_FALSE(seat->last_event->get_source_event()->is_from_device());

	// The negative law: Action Events and Action State are no door's fare,
	// and the Synthetic stamp has no script-side forgery path.
	CHECK_FALSE(player->has_method("inject_action_event"));
	CHECK_FALSE(player->has_method("inject_action"));
	CHECK_FALSE(player->has_method("set_state_pressed"));
	CHECK_FALSE(player->has_method("set_action_value"));
	Ref<InputEventKey> bare = key_event(65, true);
	CHECK_FALSE(bare->has_method("set_from_device"));
	CHECK_FALSE(bare->has_method("set_synthetic"));

	h_seat = Ref<KeshInputRegistration>();
	game->retire_player(player);
	log.clear(); // the ghost's silence must be measurable: start from a quiet lane
	player->inject_input_event(key_event(65, true)); // the ghost is silent: nothing resolves, nothing notifies
	CHECK_FALSE(player->is_state_pressed("inj_song"));
	CHECK(log.is_empty());
}

TEST_CASE("[Kesh][Player] The scripted presence trio reads the Player's own truth") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_trio"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	Ref<KeshActionList> list = make_list("kesh_pj_trio", 57);
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	CHECK(player->has_method("is_action_pressed")); // the scripted door: bound, callable, never an error
	CHECK_FALSE(player->is_action_pressed("kesh_pj_never")); // an unregistered name is silence, never a NAN
	CHECK_FALSE(player->is_action_pressed("kesh_pj_trio"));
	CHECK_FALSE(player->is_action_just_pressed("kesh_pj_trio"));
	CHECK_FALSE(player->is_action_just_released("kesh_pj_trio"));

	KeshActionStateTransaction warm_up; // the fresh tower waits for one seen release
	player->resolve_event(key_event(57, false), warm_up);

	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	KeshActionStateTransaction txn;
	Vector<Ref<KeshActionEvent>> pressed = player->resolve_event(key_event(57, true), txn);
	REQUIRE(!pressed.is_empty());
	txn.commit(frame);
	CHECK(player->is_action_pressed("kesh_pj_trio"));
	CHECK(player->is_action_just_pressed("kesh_pj_trio")); // the commit frame IS this frame
	CHECK_FALSE(player->is_action_just_released("kesh_pj_trio"));

	KeshActionStateTransaction released;
	player->resolve_event(key_event(57, false), released); // releases apply at once, no commit to wait for
	CHECK_FALSE(player->is_action_pressed("kesh_pj_trio"));
	CHECK(player->is_action_just_released("kesh_pj_trio"));
	CHECK_FALSE(player->is_action_just_pressed("kesh_pj_trio")); // the pressed edge left with the state
}

// A source-form Axis End row: presence on one grain of one pad Axis.
static KeshBindingConfig end_config(int64_t p_axis, KeshInputAxisExtent p_extent) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::AXIS, p_axis, p_extent) });
	return config;
}

TEST_CASE("[Kesh][Player] a stick presses the End it moved toward and displaces the opposite End") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_up"), "test");
	registry.register_action(make_action("kesh_pj_down"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_up", Array {
			KeshInputBindings::config_to_dict(end_config(static_cast<int64_t>(JoyAxis::LEFT_Y), KeshInputAxisExtent::NEGATIVE)),
	});
	list->add_entry("kesh_pj_down", Array {
			KeshInputBindings::config_to_dict(end_config(static_cast<int64_t>(JoyAxis::LEFT_Y), KeshInputAxisExtent::POSITIVE)),
	});
	REQUIRE(bindings.register_list(list, error)); // the two Ends coexist: distinct promises

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(1, 0.0f), warm); // rest releases every identity: both rows' waits are spent

	KeshActionStateTransaction push;
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(motion_event(1, -0.8f), push);
	REQUIRE(answered.size() == 1); // the End press; the whole-axis identity has no row to speak
	CHECK(answered[0]->get_action_name() == "kesh_pj_up");
	CHECK(answered[0]->is_pressed());
	push.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_up"));
	CHECK_FALSE(player->is_state_pressed("kesh_pj_down"));

	// The swing is displacement: one pass retires up and activates down, because a
	// poll can deliver -0.9 then +0.8 with no rest event between - and the two Ends
	// of one Axis are never live at once.
	answered = player->resolve_event(motion_event(1, 0.8f), push);
	REQUIRE(answered.size() == 2);
	CHECK_FALSE(answered[0]->is_pressed()); // the displaced End speaks first
	CHECK(answered[0]->get_action_name() == "kesh_pj_up");
	CHECK(answered[1]->is_pressed());
	CHECK(answered[1]->get_action_name() == "kesh_pj_down");
	push.commit(101);
	CHECK_FALSE(player->is_state_pressed("kesh_pj_up"));
	CHECK(player->is_state_pressed("kesh_pj_down"));

	// Crossing back into rest retires the held End through the release-all lane;
	// the identities that hold nothing answer in silence.
	KeshActionStateTransaction rest;
	answered = player->resolve_event(motion_event(1, 0.05f), rest);
	REQUIRE(answered.size() == 1);
	CHECK_FALSE(answered[0]->is_pressed());
	CHECK(answered[0]->get_action_name() == "kesh_pj_down");
	rest.commit(102);
	CHECK_FALSE(player->is_state_pressed("kesh_pj_down"));
}

TEST_CASE("[Kesh][Player] a crossing into rest releases every identity of the Axis") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_pj_hold"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_hold", Array {
			KeshInputBindings::config_to_dict(stick_config(static_cast<int>(JoyAxis::LEFT_X), KeshBindingSettings::DEFAULT_DEADZONE, 1.0)),
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(0, 0.0f), warm);

	KeshActionStateTransaction push;
	// Only two identities press outside the gate (End + whole), and only the whole
	// row exists: the End press is silent and the whole row answers exactly as it
	// did before the grains existed.
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(motion_event(0, -0.9f), push);
	REQUIRE(answered.size() == 1);
	CHECK(answered[0]->get_action_name() == "kesh_pj_hold");
	push.commit(100);
	CHECK(player->is_state_pressed("kesh_pj_hold"));

	// Inside the gate the event presses nothing and releases all three identities;
	// the whole row's retirement is the one voice, exactly as before.
	answered = player->resolve_event(motion_event(0, -0.05f), push);
	REQUIRE(answered.size() == 1);
	CHECK_FALSE(answered[0]->is_pressed());
	push.commit(101);
	CHECK_FALSE(player->is_state_pressed("kesh_pj_hold"));
}

TEST_CASE("[Kesh][Player] the value follows the grain: Ends answer positive and the whole Axis keeps the sign") {
	KeshActionRegistry registry;
	registry.register_action(make_axis_action("kesh_pj_grain"), "test"); // authored End legs on LEFT_X
	registry.register_action(make_axis_action("kesh_pj_walk"), "test"); // whole-axis row on RIGHT_X
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	// The S6 authoring shape: each End leg carries its own direction vector, so the
	// sign the Action composes is authored, never physical (an invert-controls change
	// is a mapping edit on this row).
	KeshBindingConfig authored;
	KeshLogicalAxis legs;
	legs.add_input(KeshInputSource { KeshDeviceType::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, static_cast<int64_t>(JoyAxis::LEFT_X), KeshInputAxisExtent::NEGATIVE) },
			Vector2(-1.0, 0.0));
	legs.add_input(KeshInputSource { KeshDeviceType::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, static_cast<int64_t>(JoyAxis::LEFT_X), KeshInputAxisExtent::POSITIVE) },
			Vector2(1.0, 0.0));
	authored.set_axis(legs);

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_grain", Array { KeshInputBindings::config_to_dict(authored) });
	list->add_entry("kesh_pj_walk", Array {
			KeshInputBindings::config_to_dict(stick_config(static_cast<int>(JoyAxis::RIGHT_X), KeshBindingSettings::DEFAULT_DEADZONE, 1.0)),
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(0, 0.0f), warm); // spend the grain row's wait (both legs)
	player->resolve_event(motion_event(2, 0.0f), warm); // and the whole row's

	KeshActionStateTransaction push;
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(motion_event(0, -0.8f), push);
	REQUIRE(answered.size() == 1);
	// The End contributes the magnitude |v|; only the authored vector can make the
	// fold negative. A raw that leaked the physical sign would compose +0.8 here.
	CHECK(player->compose_action_value("kesh_pj_grain").x == doctest::Approx(-0.8));
	push.commit(100);

	// The swing: the displaced leg's deactivation says what it was saying (-0.8),
	// and the new activation carries the authored +0.6.
	answered = player->resolve_event(motion_event(0, 0.6f), push);
	REQUIRE(answered.size() == 2);
	CHECK(answered[0]->get_value().x == doctest::Approx(-0.8)); // e6 over the displaced leg
	CHECK(answered[1]->get_value().x == doctest::Approx(0.6));
	CHECK(player->compose_action_value("kesh_pj_grain").x == doctest::Approx(0.6));
	push.commit(101);

	// The whole-axis row keeps the signed physical value verbatim, both ways.
	answered = player->resolve_event(motion_event(2, -0.5f), push);
	REQUIRE(answered.size() == 1);
	CHECK(player->compose_action_value("kesh_pj_walk").x == doctest::Approx(-0.5));
	answered = player->resolve_event(motion_event(2, 0.5f), push); // value motion over the held row stays silent
	CHECK(answered.size() == 0);
	CHECK(player->compose_action_value("kesh_pj_walk").x == doctest::Approx(0.5));
	push.commit(102);
}

TEST_CASE("[Kesh][Player] a still stick keeps its End warm") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> hop = make_action("kesh_pj_hop");
	hop->set_responder(true); // the re-fire law's door: a responder already answering hears the repeat
	registry.register_action(hop, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_pj_hop", Array {
			KeshInputBindings::config_to_dict(end_config(static_cast<int64_t>(JoyAxis::LEFT_Y), KeshInputAxisExtent::NEGATIVE)),
	});
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	KeshActionStateTransaction warm;
	player->resolve_event(motion_event(1, 0.0f), warm);

	KeshActionStateTransaction push;
	REQUIRE(player->resolve_event(motion_event(1, -0.8f), push).size() == 1);
	push.commit(100);

	// A pump tick at the same reading: the stillness marker is the pump's own stamp.
	// The repeat must reach the End row (the responder re-fires) while the
	// whole-axis identity stays silent - the Frame Refresh law speaking to grains.
	Ref<InputEventJoypadMotion> still = motion_event(1, -0.8f);
	still->set_pump_repeat(true);
	Vector<Ref<KeshActionEvent>> answered = player->resolve_event(still, push);
	REQUIRE(answered.size() == 1);
	CHECK(answered[0]->get_action_name() == "kesh_pj_hop");
	CHECK(answered[0]->is_pressed());
	CHECK(player->is_state_pressed("kesh_pj_hop"));
}

} // namespace TestKeshPlayer
