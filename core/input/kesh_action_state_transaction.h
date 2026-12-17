// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/string/string_name.h"
#include "core/templates/vector.h"

class KeshPlayer;

// One event pass's provisional activations. Created at the head of the swept
// Viewport's consume path, visible to every state query made inside the pass,
// committed at the boundary to the game notification loop, and simply dropped
// when a barrier halts the event - there is no rollback anywhere in this
// system, so discard means those activations were never applied. Deactivations
// never travel through here: release is information, never a contended
// resource, and applies to the state tables directly.
class KeshActionStateTransaction
{
public:
	void provision_activation(KeshPlayer *p_player, const StringName &p_action);

	// In-pass state queries read the provisional union committed.
	bool queries_activation(const KeshPlayer *p_player, const StringName &p_action) const; // const: the S8d poll mirrors read through it

	void commit(uint64_t p_frame); // all-or-nothing across every swept Player
	void discard();
	bool is_empty() const;

private:
	struct Pending
	{
		KeshPlayer *player = nullptr;
		StringName action;
	};

	Vector<Pending> pending;
};
