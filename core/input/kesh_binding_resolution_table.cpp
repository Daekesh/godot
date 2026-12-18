// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "kesh_binding_resolution_table.h"

#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"

void KeshBindingResolutionTable::rebuild(const KeshInputStack &p_stack, KeshInputBindings &p_bindings, KeshActionRegistry *p_registry,
		int p_player_index)
{
	winners.clear();
	if (p_registry == nullptr) {
		return; // no actions registered: nothing can answer
	}
	for (int e = 0; e < p_stack.get_entry_count(); e++) {
		const Ref<KeshInputStackEntry> entry = p_stack.get_entry_at(e);
		if (entry.is_null() || !entry->is_enabled()) {
			continue;
		}
		const Ref<KeshActionList> list = entry->get_action_list();
		if (list.is_null()) {
			continue;
		}
		for (const KeshActionEntry &row : list->get_action_entries()) {
			const Ref<KeshInputAction> action = p_registry->find_action(row.action);
			if (action.is_null()) {
				continue; // dangling name: warned at register, skipped here
			}
			if (action->get_filter() == KeshInputAction::Filter::NONE) {
				continue; // the action blocker: a NONE-filter action never resolves
			}
			const Vector<KeshBindingConfig> configs = p_bindings.get_bindings(list, row.action, p_player_index);
			for (const KeshBindingConfig &config : configs) {
				for (const KeshInputChord &chord : config.compute_chords()) {
					Winner *current = winners.getptr(chord);
					if (current != nullptr) {
						// Same Action keeps its first claim; another Action takes the chord
						// only on a strictly higher Priority, so the earlier entry wins ties.
						if (current->binding.action == action || current->priority >= entry->get_priority()) {
							continue;
						}
					}
					KeshBinding binding;
					binding.action = action;
					binding.config = config;
					if (current != nullptr) {
						current->binding = binding;
						current->priority = entry->get_priority();
					} else {
						Winner fresh;
						fresh.binding = binding;
						fresh.priority = entry->get_priority();
						winners.insert(chord, fresh);
					}
				}
			}
		}
	}
}

const KeshBinding *KeshBindingResolutionTable::find(const KeshInputChord &p_chord) const
{
	const Winner *winner = winners.getptr(p_chord);
	return winner != nullptr ? &winner->binding : nullptr;
}

bool KeshBindingResolutionTable::has_action(const StringName &p_action) const
{
	for (const KeyValue<KeshInputChord, Winner> &E : winners) {
		if (E.value.binding.action.is_valid() && E.value.binding.action->get_action_name() == p_action) {
			return true;
		}
	}
	return false;
}

int KeshBindingResolutionTable::get_winner_count() const
{
	return winners.size();
}
