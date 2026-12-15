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
// Stack first. The Player Index is implicit: one table per Player, and
// cross-Player contention cannot exist on one Window (Index Exclusivity).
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
	};

	HashMap<KeshInputChord, Winner> winners;
};
