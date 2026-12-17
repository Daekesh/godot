// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_game.h"

#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/object/class_db.h"

Ref<KeshPlayer> KeshGame::create_player(int p_player_index)
{
	ERR_FAIL_COND_V_MSG(p_player_index < 0, Ref<KeshPlayer>(), "A Player Index is never negative.");
	Ref<KeshPlayer> player = Ref<KeshPlayer>(memnew(KeshPlayer));
	player->player_index = p_player_index;
	player->attach_to_game(this);
	players.push_back(player);
	return player;
}

TypedArray<KeshPlayer> KeshGame::get_players() const
{
	TypedArray<KeshPlayer> result;
	for (const Ref<KeshPlayer> &player : players) {
		result.push_back(player);
	}
	return result;
}

void KeshGame::retire_player(const Ref<KeshPlayer> &p_player)
{
	ERR_FAIL_NULL(p_player);
	ERR_FAIL_COND_MSG(!players.has(p_player), "Cannot retire a Player that is not seated in this Game.");
	// Removal is immediate: the departing Player's tables die with it and
	// nothing derived from the others depends on it. The remaining Players
	// wake through the next drain like every other mutation.
	p_player->detach_from_game();
	players.erase(p_player);
}

void KeshGame::mark_all_input_dirty()
{
	for (const Ref<KeshPlayer> &player : players) {
		player->mark_input_dirty();
	}
}

void KeshGame::release_all_held()
{
	for (const Ref<KeshPlayer> &player : players) {
		player->release_all_held();
	}
}

void KeshGame::drain_pending_mutations()
{
	// One algorithm for every wake-up: queued structure lands, then each
	// dirty Player rebuilds its derived truth. Draining a drained game is a
	// quiet no-op, so callers need no bookkeeping of their own.
	for (int i = 0; i < players.size(); i++) {
		players[i]->apply_pending_and_reconcile();
	}
}

void KeshGame::set_input_bindings(KeshInputBindings *p_bindings)
{
	bindings_override = p_bindings;
	mark_all_input_dirty();
}

void KeshGame::set_action_registry(KeshActionRegistry *p_registry)
{
	registry_override = p_registry;
	mark_all_input_dirty();
}

KeshInputBindings *KeshGame::get_input_bindings() const
{
	if (bindings_override != nullptr) {
		return bindings_override;
	}
	Input *input = Input::get_singleton();
	return input != nullptr ? &input->get_input_bindings() : nullptr;
}

KeshActionRegistry *KeshGame::get_action_registry() const
{
	if (registry_override != nullptr) {
		return registry_override;
	}
	Input *input = Input::get_singleton();
	return input != nullptr ? &input->get_action_registry() : nullptr;
}

void KeshGame::game_swapped()
{
	// The swap law: replacing the current Game retires its Players here and
	// now - states and registrations die with the seat. Users are process-
	// level people, not seat fixtures, and this path never touches them.
	for (const Ref<KeshPlayer> &player : players) {
		player->detach_from_game();
	}
	players.clear();
}

void KeshGame::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("create_player", "player_index"), &KeshGame::create_player);
	ClassDB::bind_method(D_METHOD("get_players"), &KeshGame::get_players);
	ClassDB::bind_method(D_METHOD("retire_player", "player"), &KeshGame::retire_player);
}
