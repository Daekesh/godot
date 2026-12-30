// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_action_list.h"
#include "core/object/kesh_weak_ptr.h"
#include "core/object/ref_counted.h"

// The Scope holder: one Action List riding a Player's Stack for as long as this
// handle lives. The handle IS the scope - close() retires it early, and the
// destructor closes it when the last reference drops, so a widget's focus
// transition can open on one line and trust the pop. Seats are weak: a dead
// Player leaves the close a silent no-op (its Stack died with it), and nothing
// resolves by fallback. Push and pop ride the Stack's drain-queued Player
// mutations like every other change: the scope lands at the next drain.
class KeshActionScope : public RefCounted
{
	GDCLASS(KeshActionScope, RefCounted)

public:
	~KeshActionScope();

	// The one opening: pushes p_list onto p_player's Stack at p_priority and
	// returns the holder keeping both seats. A null Player or null List is
	// refused: nothing was pushed and the return is null.
	static Ref<KeshActionScope> open(const Ref<KeshPlayer> &p_player, const Ref<KeshActionList> &p_list, int p_priority);

	void close(); // idempotent: the first call pops, later ones say nothing

	bool is_open() const;
	Ref<KeshPlayer> get_player() const;         // null once the Player seat is dead
	Ref<KeshActionList> get_action_list() const; // the Stack holds the reference: live while open

protected:
	static void _bind_methods();

private:
	KeshWeakPtr<KeshPlayer> player;
	KeshWeakPtr<KeshActionList> list;
	bool scope_open = false;
};
