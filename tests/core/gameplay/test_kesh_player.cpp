// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_player)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/input/kesh_input_bindings.h"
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

} // namespace TestKeshPlayer
