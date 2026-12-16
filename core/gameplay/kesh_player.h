// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_action_state.h"
#include "core/input/kesh_binding_resolution_table.h"
#include "core/input/kesh_input_registry.h"
#include "core/input/kesh_input_stack.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/user/kesh_user.h"
#include "core/variant/array.h"

class InputEvent;
class KeshActionRegistry;
class KeshActionStateTransaction;
class KeshGame;
class KeshInputBindings;
class Viewport;

// One player's seat in a Game: which Player Index drives it (the Index its
// Input Stack filters BindingConfigs by), which User it answers to (null =
// unseated, input-inert), and which Viewport it is linked to (the link is the
// seat; two Players linked to one Viewport may never share an Index - Index
// Exclusivity, fatal on violation). Owns the derived truth: the Resolution
// Table and the Action States, both rebuilt from scratch under Reconciliation.
// Viewport is only ever held as an opaque pointer - scene-side code drives
// every call on it, never this class.
class KeshPlayer : public RefCounted
{
	GDCLASS(KeshPlayer, RefCounted)

public:
	int get_player_index() const;
	void set_player_index(int p_player_index); // queued; Index Exclusivity re-checked at apply

	Ref<KeshUser> get_user() const;
	void set_user(const Ref<KeshUser> &p_user); // null == unseated; a swap wakes every Player

	Viewport *get_viewport() const; // C++ only: the script surface reaches the link through SceneTree
	void set_viewport(Viewport *p_viewport);   // queued; FATAL on an Index Exclusivity violation

	Ref<KeshInputStackEntry> add_action_list(const Ref<KeshActionList> &p_list, int p_priority);
	void remove_action_list(const Ref<KeshActionList> &p_list); // the ui entry: not removable
	bool has_action_list(const Ref<KeshActionList> &p_list) const;
	Array get_stack_entries() const; // applied entries; pending joins at the next drain

	// Engine-internal reads (the script mirrors land with the value layer):
	bool is_state_pressed(const StringName &p_action) const;
	const KeshActionState *find_action_state(const StringName &p_action) const;
	bool is_awaiting_fresh_press(const StringName &p_action) const; // S7 consumes this
	const KeshBindingResolutionTable &get_binding_table() const { return binding_table; }
	const KeshInputStack &get_stack() const { return stack; }

	// Wake-ups: entry enable/priority flips and pending structural changes
	// mark this Player; the game's drain rebuilds the derived tables.
	void mark_input_dirty();
	void apply_pending_and_reconcile(); // drain hook, engine-internal

	// Game notification seat (R30): the shotgun broadcast walks these in
	// Priority order until one Consumer halts the Action Event.
	Ref<KeshInputRegistration> add_notify_consumer(const Ref<KeshInputConsumer> &p_consumer, int p_priority);
	bool broadcast_notify(const Ref<KeshActionEvent> &p_action_event); // engine-internal: the routing pass calls this
	int get_notify_consumer_count() const;                              // live entries, engine-internal

	// Routing (S7c, engine-internal): R4 Resolution against this Player's
	// table. Activations are provisional in the pass transaction until the
	// commit; deactivations apply immediately, always.
	Vector<Ref<KeshActionEvent>> resolve_event(const Ref<InputEvent> &p_event, KeshActionStateTransaction &p_transaction);
	static bool carries_release(const Ref<InputEvent> &p_event); // the event's own chord reads as a release: the Releases law sweep position
	bool release_committed(const StringName &p_action, uint64_t p_frame); // the deactivation lane: true only when committed state went pressed-to-released, and that transition is what broadcasts the deactivation - a row that never activated says nothing
	bool resolves_event_to(const Ref<InputEvent> &p_event, const StringName &p_action) const; // D4-minimal: does this Player's table answer this event with this Action

	// Frame Refresh pump (R19, engine-internal): appends one synthetic tick per
	// physical pad Axis this Player's winning Bindings cover, still values
	// stamped repeat. Delivery is scene-side - core/gameplay never includes
	// scene - and SceneTree's once-per-frame pump pass does exactly that,
	// pushing each tick through the Player's seat, the normal consume path.
	void collect_pump_ticks(Vector<Ref<InputEvent>> &r_ticks);

protected:
	static void _bind_methods();

private:
	// What a Binding is answering right now (R8): the exact chord that established
	// it and the row that won. Release is membership-driven - releasing ANY member
	// of an established chord retires that contribution - so the ledger, not the
	// release event's own (mutable) chord, decides what deactivates.
	struct EstablishedContribution
	{
		KeshInputChord chord; // the establishing InputChord, canonical form
		KeshBinding binding;  // the winning row at establishment
	};

	int player_index = 0;
	Ref<KeshUser> user;
	Viewport *viewport = nullptr;
	Viewport *pending_viewport = nullptr;
	bool viewport_pending = false;
	int pending_player_index = 0;
	bool index_pending = false;
	KeshInputStack stack;
	KeshBindingResolutionTable binding_table;
	HashMap<StringName, KeshActionState> action_states;
	HashSet<StringName> fresh_press_actions;                 // won or lost a chord last rebuild
	HashMap<KeshInputChord, EstablishedContribution> contributions; // the held-answer ledger (R8)
	HashMap<KeshInputSource, float> last_pump_values;        // last pumped value per covered Axis: identical = still = repeat (R19)
	int pump_device_id = -1;                                 // the pad those observations belong to; a swap re-observes every Axis
	KeshInputBindingHolder notify_consumers; // game broadcast seat; retired Players lose these
	bool input_dirty = true;                 // fresh players reconcile on the first drain
	KeshGame *game = nullptr;                // null = detached ghost: inert, never drains

	friend class KeshGame;                   // sole creator, the drain, and detach
	friend class KeshInputStack;             // the ui entry question and the owner link
	friend class KeshActionStateTransaction; // commit-side state writes

	void apply_committed_activation(const StringName &p_action, uint64_t p_frame);
	void attach_to_game(KeshGame *p_game);
	void detach_from_game(); // retirement: states and links go, the person (User) does not
	bool is_ui_list(const Ref<KeshActionList> &p_list) const;
	void reconcile();
	bool contributions_hold_action(const StringName &p_action) const; // the last-contribution question: does any live ledger entry still answer this Action?
	bool index_exclusivity_conflict(Viewport *p_viewport, int p_player_index) const;

	KeshPlayer() = default; // raw script ghosts stay inert: only a Game seats a Player
	~KeshPlayer();          // clears every handle's owner link before the seat is gone
};
