// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/object/ref_counted.h"
#include "core/templates/vector.h"
#include "core/variant/typed_array.h"

class KeshActionRegistry;
class KeshInputBindings;
class KeshPlayer;

// The current session's umbrella object: the live Players, exactly one per
// Game. A game-mode SceneTree auto-creates one empty Game at boot, so
// "exactly one current" holds from frame zero; game code creates Players
// through this class. Swapping the Game retires its Players - their states
// and registrations die - while Users, the process-level people behind the
// seats, are untouched.
class KeshGame : public RefCounted
{
	GDCLASS(KeshGame, RefCounted)

public:
	// Index duplicates across Players are legal data (different Windows may
	// seat the same Index); Index Exclusivity bites at the Viewport link.
	Ref<KeshPlayer> create_player(int p_player_index);
	TypedArray<KeshPlayer> get_players() const;
	void retire_player(const Ref<KeshPlayer> &p_player); // states die, registrations go

	KeshGame() = default; // the boot seats one via SceneTree; an unhosted Game never drains, so it stays inert

	// Engine-internal wake-ups and hosting seams (not script-bound).
	void mark_all_input_dirty(); // config edits and User reassignments: one algorithm wakes everyone
	void drain_pending_mutations(); // SceneTree calls this at the head of each frame until S7 re-homes it
	void release_all_held(); // focus-out roll call (R11): every Player retires its held contributions

	void set_input_bindings(KeshInputBindings *p_bindings);  // test seam; default is the Input singleton's
	void set_action_registry(KeshActionRegistry *p_registry); // test seam; default is the Input singleton's
	KeshInputBindings *get_input_bindings() const;            // may be null (no Input yet, nothing resolves)
	KeshActionRegistry *get_action_registry() const;          // may be null (everything unregistered)

protected:
	static void _bind_methods();

private:
	Vector<Ref<KeshPlayer>> players;
	KeshInputBindings *bindings_override = nullptr;
	KeshActionRegistry *registry_override = nullptr;

	friend class SceneTree; // the swap law: replacing the current Game retires this one's Players
	friend class KeshPlayer; // the backlink and the Index Exclusivity roll call

	void game_swapped(); // retires every Player; the Users they seated survive
};
