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
#include "core/input/kesh_input_consumer.h"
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
class RoutingProbe : public KeshInputConsumer
{
public:
	int id = 0;
	bool halt_action = false;
	bool halt_raw = false;
	bool halt_state = false;
	bool halt_propagation = false;
	Vector<String> *log = nullptr;

	KeshPlayer *mid_pass_register = nullptr;  // set to register from inside consume_action
	Ref<KeshInputConsumer> mid_pass_neighbor; // the Consumer registered mid-pass
	Ref<KeshInputRegistration> kept_handle;   // held like any real owner would
	Ref<KeshActionEvent> last_event;          // the newest Action Event this seat answered

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event) override {
		if (log != nullptr) {
			log->push_back(vformat("action:%d", id));
		}
		last_event = p_action_event;
		if (mid_pass_register != nullptr) {
			kept_handle = mid_pass_register->add_notify_consumer(mid_pass_neighbor, 5);
		}
		return halt_action;
	}

	virtual bool consume_raw(const Ref<InputEvent> &p_event) override {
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

	virtual bool propagate_input(const Ref<InputEvent> &p_event) override {
		if (log != nullptr) {
			log->push_back(vformat("propagate:%d", id));
		}
		return halt_propagation;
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
	game->drain_pending_mutations();
	CHECK(player->get_player_index() == 3);

	player->set_player_index(-1); // refused at the call: an Index is never negative
	game->drain_pending_mutations();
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
	game->drain_pending_mutations();

	KeshActionStateTransaction txn;
	txn.provision_activation(player.ptr(), "kesh_pj_a");
	txn.provision_activation(player.ptr(), "kesh_pj_b");
	txn.commit(Engine::get_singleton()->get_frames_drawn());

	player->remove_action_list(list_a); // the drain retires A's chord: its state dies, B carries across
	game->drain_pending_mutations();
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
	game->drain_pending_mutations();
	REQUIRE(player->get_binding_table().find(chord_for(23)) != nullptr);

	player->add_action_list(new_list, 1); // the chord changes hands at the next rebuild
	game->drain_pending_mutations();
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
	game->drain_pending_mutations();
	game->retire_player(first);
	CHECK(game->get_players().size() == 1);
	CHECK(first->get_player_index() == 2); // fields survive on the detached shell, inertly: nothing queues or drains again
	CHECK(first->add_action_list(make_list("kesh_pj_x", 99), 0).is_null());
	CHECK(first->get_viewport() == nullptr);
	game->drain_pending_mutations(); // the drain skips the departed: no crash, no resurrection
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

	Ref<KeshInputRegistration> h_first = player->add_notify_consumer(first, 0);
	Ref<KeshInputRegistration> h_stopper = player->add_notify_consumer(stopper, 10);
	Ref<KeshInputRegistration> h_middle = player->add_notify_consumer(middle, 5);
	CHECK(player->get_notify_consumer_count() == 3);
	CHECK(h_stopper->get_seat() == KeshInputSeat::GAME_BROADCAST);
	CHECK(h_first->get_priority() == 0);
	CHECK(h_first->is_active());

	player->broadcast_notify(make_event(player));
	CHECK(log == Vector<String>({ "action:2" })); // the top seat halted: nothing downstream ran

	Ref<RoutingProbe> tie = make_probe(4, &log); // same Priority as middle, later registered: dispatches after it
	Ref<KeshInputRegistration> h_tie = player->add_notify_consumer(tie, 5);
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
		Ref<KeshInputRegistration> handle = player->add_notify_consumer(stopper, 0);
		CHECK(player->broadcast_notify(make_event(player)));
		CHECK(log.size() == 1);
	} // the handle drops here: explicit unregistration IS the drop

	Ref<KeshActionEvent> after_drop = make_event(player);
	CHECK_FALSE(player->broadcast_notify(after_drop)); // dead entry skipped during the pass
	CHECK_FALSE(after_drop->is_processed());           // R30: reachability changed, state never
	CHECK(player->get_notify_consumer_count() == 0);   // compacted after the pass, never mid-iteration

	Ref<KeshInputRegistration> kept = player->add_notify_consumer(stopper, 0);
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
	Ref<KeshInputRegistration> h_registrar = player->add_notify_consumer(registrar, 0); // the handle is the registration's sole life support: dropping it here would deregister at once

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
	Ref<KeshInputRegistration> handle = player->add_notify_consumer(stopper, 0);
	CHECK(player->broadcast_notify(make_event(player)));

	game->retire_player(player);
	CHECK(player->get_notify_consumer_count() == 0); // R30: reachability dies with the seat; the handle goes inert
	CHECK_FALSE(player->broadcast_notify(make_event(player)));
	CHECK(log.size() == 1); // the retired Player routes nothing at all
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
	game->drain_pending_mutations();

	// A freshly built tower waits for one seen release before it answers (R19 guard);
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
	CHECK_FALSE(player->is_state_pressed("kesh_pj_jump"));                    // D7: provisional until the commit boundary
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
	game->drain_pending_mutations();

	KeshActionStateTransaction warm_up;
	player->resolve_event(key_event(41, false), warm_up); // one seen release satisfies the tower's wait

	KeshActionStateTransaction txn;
	player->resolve_event(key_event(41, true), txn);
	txn.commit(Engine::get_singleton()->get_frames_drawn());
	CHECK(player->is_state_pressed("kesh_pj_jump"));

	player->remove_action_list(list); // the chord evaporates under a held Action
	game->drain_pending_mutations();
	CHECK(player->is_awaiting_fresh_press("kesh_pj_jump"));

	player->add_action_list(list, 0); // the chord is back, but the key never left the down position
	game->drain_pending_mutations();

	KeshActionStateTransaction muted;
	CHECK(player->resolve_event(key_event(41, true), muted).is_empty()); // the returning chord stays mute (R19)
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
	game->drain_pending_mutations();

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
	game->drain_pending_mutations();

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
	Ref<KeshInputRegistration> held = player->add_notify_consumer(listener, 0);
	player->add_action_list(list, 0);
	game->drain_pending_mutations();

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
	game->drain_pending_mutations(); // the Reconciliation pass: sweep first, announce, mark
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
	game->drain_pending_mutations();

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
	CHECK(player->resolve_event(echo_event(41), press).size() == 1); // every echo re-fires (R19: policy on yields >1 activation)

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
	game->drain_pending_mutations();
	player->add_action_list(drum_list, 0);
	game->drain_pending_mutations();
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

} // namespace TestKeshPlayer
