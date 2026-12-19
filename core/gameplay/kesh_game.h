// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/gameplay/kesh_game_director.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/typed_array.h"

class InputEvent;
class KeshActionRegistry;
class KeshDeviceInstance;
class KeshInputBindings;
class KeshPlayer;

// The door's ask, broadcast once per device until a seat or a loss resolves
// it: the name is defined once here, SNAME caching the one program-wide
// instance.
namespace KeshGameSignal {
inline const StringName &join_requested() { return SNAME("join_requested"); }
} // namespace KeshGameSignal

// The current session's umbrella object: the live Players, exactly one per
// Game. A game-mode SceneTree auto-creates one empty Game at boot, so
// "exactly one current" holds from frame zero; game code creates Players
// through this class. Swapping the Game retires its Players - their states
// and registrations die - while Users, the process-level people behind the
// seats, are untouched. A fresh Game carries a default KeshGameDirector: the
// governance the claim door consults, swappable whole, and null means the door
// answers silence.
class KeshGame : public RefCounted
{
	GDCLASS(KeshGame, RefCounted)

public:
	// Index duplicates across Players are legal data (different Windows may
	// seat the same Index); Index Exclusivity bites at the Viewport link.
	Ref<KeshPlayer> create_player(int p_player_index);
	TypedArray<KeshPlayer> get_players() const;
	void retire_player(const Ref<KeshPlayer> &p_player); // states die, registrations go

	KeshGame(); // carries a default Director from birth; the boot seats one via SceneTree

	// The claim door's governance (spec: Device Claiming). set_director(null)
	// silences the door until a Game installs new governance.
	Ref<KeshGameDirector> get_director() const { return director; }
	void set_director(const Ref<KeshGameDirector> &p_director);

	// Engine-internal wake-ups and hosting seams (not script-bound).
	void mark_all_input_dirty(); // config edits and User reassignments: one algorithm wakes everyone
	void drain_pending_mutations(); // SceneTree calls this at the head of each frame until S7 re-homes it
	void release_all_held(); // focus-out roll call (R11): every Player retires its held contributions

	// The claim door (spec: Device Claiming), called from the Viewport routing
	// pass before the hearing gate: unclaimed-device input is answered by the
	// lanes Restore > Join > Auto-Switch, and a hand-off acts this very pass.
	void claim_door_step(const Ref<InputEvent> &p_event);

	// Device-Loss Deactivation (spec): SceneTree forwards Input's
	// device_disconnected here; every User holding this instance leaves with
	// the DEVICE_LOST reason, and the device's Join Pending marker goes with it.
	void handle_device_lost(const Ref<KeshDeviceInstance> &p_instance);

	void set_input_bindings(KeshInputBindings *p_bindings);  // test seam; default is the Input singleton's
	void set_action_registry(KeshActionRegistry *p_registry); // test seam; default is the Input singleton's
	KeshInputBindings *get_input_bindings() const;            // may be null (no Input yet, nothing resolves)
	KeshActionRegistry *get_action_registry() const;          // may be null (everything unregistered)

protected:
	static void _bind_methods();

private:
	Vector<Ref<KeshPlayer>> players;
	Ref<KeshGameDirector> director; // never null unless a Game silences its own door
	HashSet<int> join_pending; // device ids awaiting a seat: one join notice per device until resolved
	KeshInputBindings *bindings_override = nullptr;
	KeshActionRegistry *registry_override = nullptr;

	friend class SceneTree; // the swap law: replacing the current Game retires this one's Players
	friend class KeshPlayer; // the backlink and the Index Exclusivity roll call

	void game_swapped(); // retires every Player; the Users they seated survive
};
