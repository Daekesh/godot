// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_action_context.h"
#include "core/input/kesh_action_state.h"
#include "core/input/kesh_axis_fold.h"
#include "core/input/kesh_binding_resolution_table.h"
#include "core/input/kesh_input_action.h"
#include "core/input/kesh_input_registry.h"
#include "core/input/kesh_input_stack.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/user/kesh_user.h"
#include "core/variant/array.h"
#include "core/variant/callable.h"

class InputEvent;
class KeshActionRegistry;
class KeshActionStateTransaction;
class KeshGame;
class KeshInputBindings;
class Viewport;

// One player's seat in a Game: which Player Index drives it (the Index its
// Input Stack filters BindingConfigs by), which User it answers to (the User
// link IS the seat: null = unseated, input-inert), and - optionally - which
// Viewport it is paired to via the Director-managed view slot (a
// convenience, in no way the Player's purpose; many Players may pair one
// Viewport). The Player Index law is GENERAL: no two seated Players
// ever share an Index, whatever Windows they view or devices their Users
// hold - refused at the User link. Owns the derived truth: the Resolution
// Table and the Action States, both rebuilt from scratch under Reconciliation.
// Viewport is only ever held as an opaque pointer - scene-side code drives
// every call on it, never this class.
class KeshPlayer : public RefCounted
{
	GDCLASS(KeshPlayer, RefCounted)

public:
	int get_player_index() const;
	void set_player_index(int p_player_index); // queued; the Index law re-checked at apply

	Ref<KeshUser> get_user() const;
	// null == unseated; a swap wakes every Player. Seating is refused when the
	// Player Index law would seat two Players at one Index. Seating also
	// subscribes this Player to the User's input_device_changed: the dirty-wake
	// that lets a device swap reach Reconciliation, and the seat's forwarded signal.
	void set_user(const Ref<KeshUser> &p_user);

	Viewport *get_viewport() const; // the applied Director slot (the script surface rides KeshGameDirector)
	void set_viewport(Viewport *p_viewport); // queued; the pairing slot is free - the Index law never consults it

	// Game input disabled: a disabled seat hears no game-leg
	// notification - raw steps, hooks and the focus path run normally for it,
	// and Resolution and Commit are laws that never look at it. Queued like
	// every Player mutation; the read answers the applied value.
	bool is_game_input_disabled() const { return game_input_disabled; }
	void set_game_input_disabled(bool p_disable); // queued; the broadcast leg is all it silences

	Ref<KeshInputStackEntry> add_action_list(const Ref<KeshActionList> &p_list, int p_priority);
	void remove_action_list(const Ref<KeshActionList> &p_list); // the ui entry: not removable
	bool has_action_list(const Ref<KeshActionList> &p_list) const;
	Array get_stack_entries() const; // applied entries; pending joins at the next drain

	// Engine-internal reads (the script mirrors land with the value layer):
	bool is_state_pressed(const StringName &p_action) const;
	const KeshActionState *find_action_state(const StringName &p_action) const;
	Vector2 compose_action_value(const StringName &p_action) const; // extremes-fold of the ledger's live answers: raw value, no normalization
	bool is_awaiting_fresh_press(const StringName &p_action) const; // the routing pass consumes this
	const KeshBindingResolutionTable &get_binding_table() const { return binding_table; }
	const KeshInputStack &get_stack() const { return stack; }

	// Script poll mirrors: pure reads of the Answer, never an edge, never a broadcast. Each reader answers its own types
	// only; an unregistered name, a STATELESS Action (instantaneous Sources pulse and retain nothing), a wrong type and
	// an out-of-range component are all errors: the read prints and returns NAN, never a lying 0 (polling an
	// unregistered name is an error, never false). Composed values are RAW: normalization is the consumer's. A
	// registered name whose state no live Binding reaches answers rest - a known question at rest is truth, not a lie.
	double get_action_value(const StringName &p_action) const;   // Bool: pressed 1/0; Axis1D: composed x
	Vector2 get_action_vector(const StringName &p_action) const; // Axis2D: the composed answer
	double get_action_axis_value(const StringName &p_action, int p_axis) const; // component read: Axis1D x; Axis2D x/y

	// Scripted presence trio (the scoped-query law): the Player's own answer,
	// never an error - an unregistered or resting name is simply false (the
	// NAN law belongs to value reads). While a pass is sweeping THIS Player,
	// an activation provisioning toward Commit reads pressed.
	bool is_action_pressed(const StringName &p_action) const;
	bool is_action_just_pressed(const StringName &p_action) const;
	bool is_action_just_released(const StringName &p_action) const;

	// The mid-pass query lane: the Input facade routes mid-pass polls here - the open pass's provisional activations
	// read active until Commit (values are already immediate, so only the Bool edge needs the union).
	double get_pass_action_value(const StringName &p_action, const KeshActionStateTransaction &p_pass) const;
	Vector2 get_pass_action_vector(const StringName &p_action, const KeshActionStateTransaction &p_pass) const;
	double get_pass_action_axis_value(const StringName &p_action, int p_axis, const KeshActionStateTransaction &p_pass) const;

	// Wake-ups: entry enable/priority flips and pending structural changes
	// mark this Player; the game's drain rebuilds the derived tables.
	void mark_input_dirty();
	void apply_pending_and_reconcile(); // drain hook, engine-internal

	// Game notification seat: the shotgun broadcast walks these in
	// Priority order until one Consumer halts the Action Event. The door takes
	// the bare interface; the registration gate mints the weak entry from
	// get_object(), and script eyes pass any Object through the resolver.
	Ref<KeshInputRegistration> add_game_notify_consumer(KeshInputConsumer *p_consumer, int p_priority);
	bool broadcast_notify(const Ref<KeshActionEvent> &p_action_event); // engine-internal: the routing pass calls this; the ledger choke lives here
	int get_notify_consumer_count() const;                              // live entries, engine-internal

	// The Consumer ledger: one record per held span, keyed by Action; the
	// map entry's consumption is the exactly-once guarantee. A record belongs to
	// this Player alone, so two Players holding one Action on different devices
	// never end each other's spans.
	bool is_activation_held(const StringName &p_action) const; // weak truth: a live record answers true

	// The one close of a held span: erases the ledger entry, freezes the record and drains it, whether or not any Consumer is
	// owed the notice. A release always deactivates its own Player's span; what p_notify_seats withholds is the GAME_BROADCAST
	// notice alone (an answered Retirement, a halt, a Player with game input disabled, a tower that declares no game).
	bool close_activation(const Ref<KeshActionEvent> &p_retirement, bool p_notify_seats); // engine-internal: the pass tail's own close

	Ref<KeshActionContext> open_activation_context(const StringName &p_action, bool p_pressed); // the ledger's one door for every Action delivery: a press opens or finds the span's live record; a retirement carries that record frozen, or a frozen notice when no span was held
	void abandon_activation_context(const StringName &p_action); // engine-internal: the pass that opened this record is discarding, so a discarded activation opens no ledger
	bool cancel_action(const StringName &p_action);            // retires the held span stamped CANCELLED; warns and answers false when not held

	// The mouse lane's Use commit: the Viewport lane is the sole producer. The activation edge lands at pairing, exactly
	// one retirement at completion even when the holder died mid-pair, and a failed pair's retirement arrives stamped
	// CANCELLED - one event per terminus. Notices, not chord commits: the click answers no Binding row, so no
	// contribution is touched and no state row exists to flip - the event stream is the record (ui_use is index-0).
	void commit_pointer_use_press(const Ref<InputEvent> &p_source_event, KeshInputConsumer *p_target_widget);
	void commit_pointer_use_retire(const Ref<InputEvent> &p_source_event, KeshInputConsumer *p_target_widget, bool p_cancelled);

	// Routing (engine-internal): Resolution against this Player's
	// table. Activations are provisional in the pass transaction until the
	// commit; deactivations apply immediately, always.
	Vector<Ref<KeshActionEvent>> resolve_event(const Ref<InputEvent> &p_event, KeshActionStateTransaction &p_transaction);
	static bool carries_release(const Ref<InputEvent> &p_event); // the event's own chord reads as a release: the Releases law sweep position
	// The deactivation lane: true only when committed state went pressed-to-released, and that transition is what
	// broadcasts the deactivation - a row that never activated says nothing
	bool release_committed(const StringName &p_action, uint64_t p_frame);
	// Either-direction edge: the value law's flip; release_committed is its false leg
	bool edge_committed(const StringName &p_action, bool p_new_active, uint64_t p_frame);
	// Silent information update of an existing state: value motion is never an edge
	void update_state_value(const StringName &p_action, const Vector2 &p_value);
	bool answers_value_domain(const StringName &p_action) const; // the Action's live asset is an Axis type: its states and edges read the fold
	// The Player lane's membership question: does any live Binding in this Player's table carry the name
	bool knows_action(const StringName &p_action) const;
	// Minimal mid-pass query: does this Player's table answer this event with this Action
	bool resolves_event_to(const Ref<InputEvent> &p_event, const StringName &p_action) const;

	// Frame Refresh pump (engine-internal): appends one synthetic tick per
	// physical pad Axis this Player's winning Bindings cover, still values
	// stamped repeat. Delivery is scene-side - core/gameplay never includes
	// scene - and SceneTree's once-per-frame pump pass does exactly that,
	// pushing each tick at the central dispatcher, the null-window rule.
	void collect_pump_ticks(Vector<Ref<InputEvent>> &r_ticks);

	// The Player-targeted Injection door (the remote/AI lane): duplicates,
	// stamps and runs this Player's Resolution -> commit -> broadcast with no
	// Viewport and no User required - device hearing is a routing law, and here
	// the target IS the authority. Device-level events only: Action Events and
	// Action State are neither injectable nor writable, the split-brain door.
	void inject_input_event(const Ref<InputEvent> &p_event);

protected:
	static void _bind_methods();

private:
	// What a Binding is answering right now: the exact chord that established
	// it and the row that won. Release is membership-driven - releasing ANY member
	// of an established chord retires that contribution - so the ledger, not the
	// release event's own (mutable) chord, decides what deactivates.
	struct EstablishedContribution
	{
		KeshInputChord chord; // the establishing InputChord, canonical form
		KeshBinding binding;  // the winning row at establishment
		KeshAxisContribution axis; // the answer's value: stamped at establishment, refreshed by fresh re-deliveries
	};

	int player_index = 0;
	Ref<KeshUser> user;
	Callable user_device_changed_callable; // the live subscription to the seated User (empty = none)
	Viewport *viewport = nullptr; // the Director sets it as a convenience, not a per-Player law: it speaks no uniqueness - many Players may share one Viewport, or none pair it; read by no law
	Viewport *pending_viewport = nullptr;
	bool viewport_pending = false;
	int pending_player_index = 0;
	bool index_pending = false;
	bool game_input_disabled = false;       // read only by the broadcast leg
	bool pending_game_input_disabled = false; // the queued value, applied at the drain
	bool game_input_disable_pending = false;
	KeshInputStack stack;
	KeshBindingResolutionTable binding_table;
	HashMap<StringName, KeshActionState> action_states;
	HashSet<StringName> fresh_press_actions;                 // won or lost a chord last rebuild
	HashMap<KeshInputChord, EstablishedContribution> contributions; // the held-answer ledger
	HashMap<KeshInputSource, float> last_pump_values;        // last pumped value per covered Axis: identical = still = repeat
	int pump_device_id = -1;                                 // the pad those observations belong to; a swap re-observes every Axis
	KeshInputBindingHolder notify_consumers; // game broadcast seat; retired Players lose these
	HashMap<StringName, Ref<KeshActionContext>> held_activations; // the Activation Ledger: one record per held span, opened at the legs' head by a press delivery, closed by the retirement that drains it or by the pass that discards it
	bool input_dirty = true;                 // fresh players reconcile on the first drain
	KeshGame *game = nullptr;                // null = detached ghost: inert, never drains

	friend class KeshGame;                   // sole creator, the drain, and detach
	friend class KeshInputStack;             // the ui entry question and the owner link
	friend class KeshActionStateTransaction; // commit-side state writes

	Ref<KeshInputRegistration> script_add_game_notify_consumer(Object *p_object, int p_priority); // the script door: resolves via KeshInputConsumer::resolve, refuses null with a warning naming the class
	Ref<KeshActionContext> find_or_open_activation(const StringName &p_action); // repeats find, never reopen
	bool retire_activation(const StringName &p_action, const Ref<InputEvent> &p_source_event, bool p_cancelled); // builds the retirement notice and drains it through the choke; false when not held
	void retire_all_activations(); // detach drain: every still-held record goes out CANCELLED
	void apply_committed_activation(const StringName &p_action, uint64_t p_frame);
	void attach_to_game(KeshGame *p_game);
	void detach_from_game(); // retirement: states and links go, the person (User) does not
	void release_all_actions(); // focus-out law: every held contribution retires now, and the Fresh Press wait arms for their return
	bool is_ui_list(const Ref<KeshActionList> &p_list) const;
	void reconcile();
	// The last-contribution question: does any live ledger entry still answer this Action?
	bool contributions_hold_action(const StringName &p_action) const;
	// Mirror core (shared by the six readers; a null pass answers committed state
	// only). The name must be registered and its asset answer one of the two
	// accepted types; on an illegal question ERR_PRINTs for p_reader and returns
	// nullptr. r_active carries the Bool edge with the pass's provisional union
	// folded in (value readers ignore it: their answer is the state's raw value).
	const KeshInputAction *mirror_gate(const StringName &p_action, const char *p_reader, KeshInputAction::Type p_type_a,
			KeshInputAction::Type p_type_b, const KeshActionStateTransaction *p_pass, bool &r_active) const;
	// Reader bodies behind the mirror pairs (a null pass answers committed state only).
	double polled_action_value(const StringName &p_action, const KeshActionStateTransaction *p_pass) const;
	Vector2 polled_action_vector(const StringName &p_action, const KeshActionStateTransaction *p_pass) const;
	double polled_action_axis_value(const StringName &p_action, int p_axis, const KeshActionStateTransaction *p_pass) const;
	bool index_law_conflict(int p_player_index, bool p_self_seated) const; // one Index among the Game's seated Players, no Window or device qualifier
	// Seat-subscription handler: the seated User's device changes wake this
	// Player's Reconciliation and speak on the seat's forwarded signal.
	void on_user_device_changed(const Ref<KeshDeviceInstance> &p_device);

	KeshPlayer() = default; // raw script ghosts stay inert: only a Game seats a Player
	~KeshPlayer();          // clears every handle's owner link before the seat is gone
};
