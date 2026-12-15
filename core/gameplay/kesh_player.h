// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_action_state.h"
#include "core/input/kesh_binding_resolution_table.h"
#include "core/input/kesh_input_stack.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/user/kesh_user.h"
#include "core/variant/array.h"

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

protected:
	static void _bind_methods();

private:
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
	HashSet<StringName> fresh_press_actions; // won or lost a chord last rebuild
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
	bool index_exclusivity_conflict(Viewport *p_viewport, int p_player_index) const;

	KeshPlayer() = default; // raw script ghosts stay inert: only a Game seats a Player
	~KeshPlayer();          // clears every handle's owner link before the seat is gone
};
