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
	int claim_seq = 0; // arrival sequence across the whole rebuild: the elder witness for ties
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
						// A chord is taken only on a strictly higher Priority, so the
						// earlier entry wins ties - the same Action included: the
						// carrier's own row must be the one that speaks (Action authority).
						if (current->priority >= entry->get_priority()) {
							continue;
						}
					}
					KeshBinding binding;
					binding.action = action;
					binding.config = config;
					if (current != nullptr) {
						current->binding = binding;
						current->priority = entry->get_priority();
						current->claim_order = claim_seq++;
					} else {
						Winner fresh;
						fresh.binding = binding;
						fresh.priority = entry->get_priority();
						fresh.claim_order = claim_seq++;
						winners.insert(chord, fresh);
					}
				}
			}
		}
	}

	// The Action authority law (see the class comment): the topmost Priority at
	// which any enabled live list carries an Action owns that Action at EVERY
	// chord. The carrier map reads rows, not chords - a carried row speaks its
	// Action even where it binds nothing. Drop every winner belonging to a
	// lower list's row of an Action carried strictly above; the chord then
	// answers NOTHING - a muted chord never falls through to the rows below.
	HashMap<StringName, int> carriers; // Action name -> topmost carrying Priority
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
			int *top = carriers.getptr(row.action);
			if (top == nullptr) {
				carriers.insert(row.action, entry->get_priority());
			} else if (entry->get_priority() > *top) {
				*top = entry->get_priority();
			}
		}
	}

	Vector<KeshInputChord> muted;
	for (const KeyValue<KeshInputChord, Winner> &E : winners) {
		const int *top = carriers.getptr(E.value.binding.action->get_action_name());
		if (top != nullptr && *top > E.value.priority) {
			muted.push_back(E.key);
		}
	}
	for (const KeshInputChord &chord : muted) {
		winners.erase(chord);
	}

	// The axis slot law (see the class comment): whole and end of one axis, under equal
	// modifiers, are one promise's slot. Compare each axis's grain claims among the
	// settled winners and drop the loser; same-grain contention was already decided
	// above, and the two Ends never compare with each other.
	struct GrainClaim
	{
		int order = -1; // -1: this grain claims no slot
		int priority = 0;
	};

	struct AxisSlot
	{
		KeshInputChord full_chord;
		GrainClaim full;
		KeshInputChord end_chords[2]; // [POSITIVE], [NEGATIVE]
		GrainClaim ends[2];
	};

	HashMap<KeshInputChord, AxisSlot> axis_slots;
	for (const KeyValue<KeshInputChord, Winner> &E : winners) {
		const KeshInputSource &source = E.key.source;
		if (source.type != KeshDeviceType::GAMEPAD || kesh_decode_source_set(source.code) != KeshInputDeviceSet::AXIS) {
			continue;
		}
		const KeshInputAxisExtent extent = kesh_decode_source_axis_extent(source.code);
		KeshInputChord slot_key = E.key;
		slot_key.source.code = kesh_strip_source_axis_extent(source.code); // mods stay part of the key
		AxisSlot &slot = axis_slots[slot_key];
		if (extent == KeshInputAxisExtent::FULL) {
			slot.full_chord = E.key;
			slot.full = { E.value.claim_order, E.value.priority };
		} else if (extent == KeshInputAxisExtent::POSITIVE || extent == KeshInputAxisExtent::NEGATIVE) {
			const int end = extent == KeshInputAxisExtent::POSITIVE ? 0 : 1;
			slot.end_chords[end] = E.key;
			slot.ends[end] = { E.value.claim_order, E.value.priority };
		}
	}

	// The better claim owns the slot: strictly higher Priority, or equal Priority and
	// the earlier claim - the same law the chord loop above applies.
	const auto claims_better = [](const GrainClaim &p_a, const GrainClaim &p_b) {
		if (p_a.order < 0 || p_b.order < 0) {
			return false; // a claim that is not in the table wins nothing
		}
		return p_a.priority > p_b.priority || (p_a.priority == p_b.priority && p_a.order < p_b.order);
	};

	Vector<KeshInputChord> doomed;
	for (const KeyValue<KeshInputChord, AxisSlot> &E : axis_slots) {
		const AxisSlot &slot = E.value;
		if (slot.full.order < 0) {
			continue; // ends-only axis: both Ends keep their slots
		}
		if (claims_better(slot.ends[0], slot.full) || claims_better(slot.ends[1], slot.full)) {
			doomed.push_back(slot.full_chord); // the Whole Axis loses the axis entirely
		} else {
			if (claims_better(slot.full, slot.ends[0])) {
				doomed.push_back(slot.end_chords[0]);
			}
			if (claims_better(slot.full, slot.ends[1])) {
				doomed.push_back(slot.end_chords[1]);
			}
		}
	}
	for (const KeshInputChord &chord : doomed) {
		winners.erase(chord);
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
