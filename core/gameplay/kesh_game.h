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
class Viewport;
class Window;

// The door's and the Users' news, broadcast to the Game: join_requested
// once per device until a seat or a loss resolves it, user_deactivated on every
// Deactivation with its reason, and device_reconnection_wait_expired once per waiter
// when the window lapses. The names are defined once here, SNAME caching the
// one program-wide instance.
namespace KeshGameSignal {
inline const StringName &join_requested() { return SNAME("join_requested"); }
inline const StringName &user_deactivated() { return SNAME("user_deactivated"); }
inline const StringName &device_reconnection_wait_expired() { return SNAME("device_reconnection_wait_expired"); }
} // namespace KeshGameSignal

// The current session's umbrella object: the live Players, exactly one per
// Game. Boot hosts the configured Game through host_from_settings (an empty
// class boots gameless by law); game code creates Players through this class.
// Swapping the Game retires its Players - their states and registrations die -
// while Users, the process-level people behind the seats, are untouched. A
// fresh Game carries a default KeshGameDirector: the governance the claim door
// consults, swappable whole, and null means the door answers silence.
class KeshGame : public RefCounted
{
	GDCLASS(KeshGame, RefCounted)

public:
	KeshGame(); // carries a default Director from birth; boot seats its own Players from the hosting side

	// The one Game the process routes through: towers resolve dispatch here unless the tower pins a host (Viewport::set_host_game).
	static Ref<KeshGame> get_current();
	static void set_current(const Ref<KeshGame> &p_game); // the swap law: the old Game's Players retire, its Users survive process-wide

	// The boot lever: creates the configured Game (and Director, when named) and hosts it while no Game stands.
	// An empty game class is by-law silence - it hosts nothing and reports no error; an empty director class keeps the Game's birth Director.
	// A name that is not a class, or not a KeshGame (KeshGameDirector) child, is refused with r_error naming what was found.
	static Ref<KeshGame> host_from_settings(const String &p_game_class, const String &p_director_class, String &r_error);

	// Index duplicates across Players are legal data: the Index law strikes only when BOTH Players are seated (User-linked).
	virtual Ref<KeshPlayer> create_player(int p_player_index);
	TypedArray<KeshPlayer> get_players() const;
	void retire_player(const Ref<KeshPlayer> &p_player); // states die, registrations go

	// The claim door's governance (spec: Device Claiming). set_director(null)
	// silences the door until a Game installs new governance.
	Ref<KeshGameDirector> get_director() const { return director; }
	void set_director(const Ref<KeshGameDirector> &p_director);

	// The game's viewport declaration, mirroring the tower's Viewport::host_game pin:
	// unset is the primary Game - it answers on every primary window through the process slot;
	// set declares a subgame living in that Viewport's tower (a SubViewport or an extra Window).
	// Held as an instance id (the pass-carrier's idiom): a freed tower's declaration reads as unset,
	// and the Game never touches freed memory.
	Viewport *get_viewport() const;
	void set_viewport(Viewport *p_viewport);

	// Which tower this Game's input is injected at: the declared viewport's top-level Window
	// (the pass opens on the Window branch of push_input), or null for the primary Game -
	// no tower exists to name, so injection is global: any unpinned primary window resolves here.
	Window *get_input_tower() const;

	// Engine-internal wake-ups and hosting seams (not script-bound).
	void mark_all_input_dirty(); // config edits and User reassignments: one algorithm wakes everyone
	void drain_pending_player_mutations(); // the dispatcher calls this at the head of every pass
	void release_all_actions(); // focus-out roll call: every Player retires its held contributions

	// The claim door (spec: Device Claiming), called from central dispatch
	// before the sweep: lane policy is the Director's opt-in - a
	// multi-local tenure runs Restore > Join on input, a single-local tenure
	// runs Auto-Switch alone. A hand-off acts this very pass.
	void device_claim_step(const Ref<InputEvent> &p_event);

	// The Reconnect lane: SceneTree forwards Input's device_connected
	// here. Runs under EVERY Director, single-local included: a User whose
	// DEVICE_LOST news stands inside device_reconnect_window re-activate()s
	// onto the arriving instance AT CONNECT, before any press exists.
	void device_reconnection_step(const Ref<KeshDeviceInstance> &p_instance);

	// Engine-internal input-process tick (SceneTree calls it once per
	// frame): announces device_reconnection_wait_expired once per lapsed waiter.
	void advance_device_reconnection_waits();

	// Device-Loss Deactivation (spec): SceneTree forwards Input's
	// device_disconnected here; every User holding this instance leaves with
	// the DEVICE_LOST reason, and the device's Join Pending marker goes with it.
	void handle_device_lost(const Ref<KeshDeviceInstance> &p_instance);

	// The pointer's seat: the seated Player whose active User holds the
	// keyboard/mouse instance. Null when none claims it (an unseated pointer: the lane's Use
	// commit skips silently); null after a warning when several do (never pick quietly).
	Ref<KeshPlayer> seated_pointer_player() const;

	void set_input_bindings(KeshInputBindings *p_bindings);  // test seam; default is the Input singleton's
	void set_action_registry(KeshActionRegistry *p_registry); // test seam; default is the Input singleton's
	KeshInputBindings *get_input_bindings() const;            // may be null (no Input yet, nothing resolves)
	KeshActionRegistry *get_action_registry() const;          // may be null (everything unregistered)

protected:
	static void _bind_methods();

private:
	static Ref<KeshGame> current; // the process slot: Main::cleanup empties it before static destruction

	Vector<Ref<KeshPlayer>> players;
	Ref<KeshGameDirector> director; // never null unless a Game silences its own door
	ObjectID viewport_id; // the game's viewport declaration: empty is the primary Game, set declares a subgame's tower
	HashSet<int> join_pending; // device ids awaiting a seat: one join notice per device until resolved
	KeshInputBindings *bindings_override = nullptr;
	KeshActionRegistry *registry_override = nullptr;

	friend class SceneTree; // the swap law: replacing the current Game retires this one's Players
	friend class KeshPlayer; // the backlink and the Index law's roll call

	void game_swapped(); // retires every Player; the Users they seated survive
};
