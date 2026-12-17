// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "kesh_action_state_transaction.h"

#include "core/gameplay/kesh_player.h"

void KeshActionStateTransaction::provision_activation(KeshPlayer *p_player, const StringName &p_action)
{
	ERR_FAIL_NULL(p_player);
	for (const Pending &candidate : pending) {
		if (candidate.player == p_player && candidate.action == p_action) {
			return;
		}
	}
	Pending fresh;
	fresh.player = p_player;
	fresh.action = p_action;
	pending.push_back(fresh);
}

bool KeshActionStateTransaction::queries_activation(const KeshPlayer *p_player, const StringName &p_action) const
{
	for (const Pending &candidate : pending) {
		if (candidate.player == p_player && candidate.action == p_action) {
			return true;
		}
	}
	return p_player != nullptr && p_player->is_state_pressed(p_action);
}

void KeshActionStateTransaction::commit(uint64_t p_frame)
{
	// The pass's sole commit point, all-or-nothing across every swept
	// Player: every provisional activation lands, or (when the transaction
	// was discarded instead) none of them ever did.
	for (const Pending &candidate : pending) {
		candidate.player->apply_committed_activation(candidate.action, p_frame);
	}
	pending.clear();
}

void KeshActionStateTransaction::discard()
{
	// The sole discard: this event's provisional activations are simply
	// never applied. Nothing rolls back, because nothing was applied.
	pending.clear();
}

bool KeshActionStateTransaction::is_empty() const
{
	return pending.is_empty();
}
