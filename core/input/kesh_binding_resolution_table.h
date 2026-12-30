// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_stack.h"
#include "core/input/kesh_input_value.h"
#include "core/templates/hash_map.h"

class KeshActionRegistry;
class KeshInputBindings;

// A Player's derived chord -> winning-Binding links: which Binding's Action
// answers an incoming InputChord. Rebuilt from scratch under Reconciliation
// (subtraction is harder than rebuilding) from the Stack crossed with the
// InputBindings sliced at the Player's Index. When entries claim the same
// chord, the higher Priority wins; a tie keeps whichever entry joined the
// Stack first. Action authority then speaks: the topmost Priority carrying an
// Action owns that Action at EVERY chord, so winners belonging to a lower
// list's row of an Action carried strictly above are dropped - a muted chord
// answers nothing, it never falls through. A Whole Axis and an Axis End of one
// axis (equal modifiers) are one slot: after the chord claims settle, the
// better of the two claims keeps the axis and the loser's claim is dropped - a
// beaten Whole Axis is absent entirely, and the two Ends never drop each other.
// The Player Index is implicit: one table per Player, and cross-Player
// contention cannot exist on one Window (Index Exclusivity).
class KeshBindingResolutionTable
{
public:
	// Registry may be null (unregistered everything then resolves to nothing);
	// Filter NONE actions are blockers and never win.
	void rebuild(const KeshInputStack &p_stack, KeshInputBindings &p_bindings, KeshActionRegistry *p_registry, int p_player_index);

	const KeshBinding *find(const KeshInputChord &p_chord) const; // null = nothing answers
	bool has_action(const StringName &p_action) const;            // any live Binding carries it
	int get_winner_count() const;

	// Table-diffing for Reconciliation (fresh-Press marks): visits every
	// winning chord with its Binding, in unspecified order.
	template <typename Callback>
	void for_each_winning_binding(Callback p_callback) const
	{
		for (const KeyValue<KeshInputChord, Winner> &E : winners) {
			p_callback(E.key, E.value.binding);
		}
	}

private:
	struct Winner
	{
		KeshBinding binding;
		int priority = 0;
		int claim_order = 0; // rebuild's arrival sequence: the elder witness the tie laws read
	};

	HashMap<KeshInputChord, Winner> winners;
};
