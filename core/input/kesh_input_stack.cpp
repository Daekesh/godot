// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "kesh_input_stack.h"

#include "core/gameplay/kesh_player.h"
#include "core/object/class_db.h"

Ref<KeshActionList> KeshInputStackEntry::get_action_list() const
{
	return action_list;
}

bool KeshInputStackEntry::is_enabled() const
{
	return enabled;
}

void KeshInputStackEntry::set_enabled(bool p_enabled)
{
	ERR_FAIL_COND_MSG(implicit_ui,
			"The implicit ui Stack Entry is read-only: ui answers or stays silent with the Player's own enable levers, not this one.\n");
	if (enabled == p_enabled) {
		return;
	}
	enabled = p_enabled;
	if (owner != nullptr) {
		owner->mark_input_dirty();
	}
}

int KeshInputStackEntry::get_priority() const
{
	return priority;
}

void KeshInputStackEntry::set_priority(int p_priority)
{
	ERR_FAIL_COND_MSG(implicit_ui, "The implicit ui Stack Entry is read-only: raise a game List's Priority to outrank it instead.\n");
	if (priority == p_priority) {
		return;
	}
	priority = p_priority;
	if (owner != nullptr) {
		owner->mark_input_dirty();
	}
}

bool KeshInputStackEntry::is_implicit_ui() const
{
	return implicit_ui;
}

void KeshInputStackEntry::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_action_list"), &KeshInputStackEntry::get_action_list);
	ClassDB::bind_method(D_METHOD("is_enabled"), &KeshInputStackEntry::is_enabled);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &KeshInputStackEntry::set_enabled);
	ClassDB::bind_method(D_METHOD("get_priority"), &KeshInputStackEntry::get_priority);
	ClassDB::bind_method(D_METHOD("set_priority", "priority"), &KeshInputStackEntry::set_priority);
	ClassDB::bind_method(D_METHOD("is_implicit_ui"), &KeshInputStackEntry::is_implicit_ui);
}

int KeshInputStack::get_entry_count() const
{
	return entries.size();
}

Ref<KeshInputStackEntry> KeshInputStack::get_entry_at(int p_index) const
{
	ERR_FAIL_INDEX_V_MSG(p_index, entries.size(), Ref<KeshInputStackEntry>(), "Stack Entry index is out of bounds.");
	return entries[p_index];
}

Ref<KeshInputStackEntry> KeshInputStack::find_entry(const Ref<KeshActionList> &p_list) const
{
	for (const Ref<KeshInputStackEntry> &entry : entries) {
		if (entry->get_action_list() == p_list) {
			return entry;
		}
	}
	for (const Ref<KeshInputStackEntry> &entry : pending_adds) {
		if (entry->get_action_list() == p_list) {
			return entry;
		}
	}
	return Ref<KeshInputStackEntry>();
}

Ref<KeshInputStackEntry> KeshInputStack::add_entry(const Ref<KeshActionList> &p_list, int p_priority)
{
	ERR_FAIL_NULL_V_MSG(owner, Ref<KeshInputStackEntry>(), "This Player belongs to no Game, so its Input Stack cannot grow.");
	ERR_FAIL_NULL_V_MSG(p_list, Ref<KeshInputStackEntry>(), "Cannot add a null Action List to the Input Stack.");
	const Ref<KeshInputStackEntry> existing = find_entry(p_list);
	if (existing.is_valid()) {
		return existing; // idempotent per list object, pending adds included
	}
	if (owner->is_ui_list(p_list)) {
		ERR_FAIL_V_MSG(Ref<KeshInputStackEntry>(), "The implicit ui Stack Entry is automatic: it is never added by hand.");
	}
	if (pending_removes.has(p_list)) {
		pending_removes.erase(p_list); // the same pass adds it back: the removal never lands
	}
	// The stack is the constructor's friend: handles are never script- or externally made
	Ref<KeshInputStackEntry> entry = Ref<KeshInputStackEntry>(memnew(KeshInputStackEntry));
	entry->action_list = p_list;
	entry->priority = p_priority;
	entry->owner = owner;
	pending_adds.push_back(entry);
	owner->mark_input_dirty();
	return entry;
}

void KeshInputStack::remove_entry(const Ref<KeshActionList> &p_list)
{
	ERR_FAIL_NULL_MSG(owner, "This Player belongs to no Game, so its Input Stack cannot shrink.");
	ERR_FAIL_NULL_MSG(p_list, "Cannot remove a null Action List from the Input Stack.");
	if (owner->is_ui_list(p_list)) {
		ERR_FAIL_MSG("The implicit ui Stack Entry is automatic: it is never removed by hand.");
	}
	const Ref<KeshInputStackEntry> existing = find_entry(p_list);
	ERR_FAIL_COND_MSG(existing.is_null(), "That Action List is not on this Player's Input Stack.");
	if (existing->is_implicit_ui()) {
		ERR_FAIL_MSG("The implicit ui Stack Entry is automatic: it is never removed by hand.");
	}
	const int pending_idx = pending_adds.find(existing);
	if (pending_idx >= 0) {
		pending_adds.remove_at(pending_idx); // never applied: cancel the add instead
		owner->mark_input_dirty();
		return;
	}
	pending_removes.push_back(p_list);
	owner->mark_input_dirty();
}

void KeshInputStack::apply_pending()
{
	// Applied-entry lookup only: find_entry deliberately includes the pending
	// set and would self-match every pending add here, freezing the tower.
	auto find_applied = [this](const Ref<KeshActionList> &p_list) -> Ref<KeshInputStackEntry> {
		for (const Ref<KeshInputStackEntry> &entry : entries) {
			if (entry->get_action_list() == p_list) {
				return entry;
			}
		}
		return Ref<KeshInputStackEntry>();
	};

	for (const Ref<KeshActionList> &list : pending_removes) {
		const Ref<KeshInputStackEntry> entry = find_applied(list);
		if (entry.is_valid() && !entry->is_implicit_ui()) {
			entries.erase(entry);
		}
	}
	pending_removes.clear();
	for (const Ref<KeshInputStackEntry> &entry : pending_adds) {
		if (find_applied(entry->get_action_list()).is_null()) {
			entries.push_back(entry);
		}
	}
	pending_adds.clear();
}

void KeshInputStack::attach_ui_entry(const Ref<KeshActionList> &p_list)
{
	ERR_FAIL_NULL(p_list);
	if (find_entry(p_list).is_valid()) {
		return; // one ui slot per Player
	}
	Ref<KeshInputStackEntry> entry = Ref<KeshInputStackEntry>(memnew(KeshInputStackEntry)); // see add_entry: the stack alone constructs entries
	entry->action_list = p_list;
	entry->implicit_ui = true;
	entry->owner = owner;
	entries.push_back(entry); // seated at once: the ui slot is never a queued add
}

void KeshInputStack::detach_owner()
{
	for (Ref<KeshInputStackEntry> &entry : entries) {
		entry->owner = nullptr; // handles in callers' hands must not outlive the seat
	}
	for (Ref<KeshInputStackEntry> &entry : pending_adds) {
		entry->owner = nullptr;
	}
	entries.clear();
	pending_adds.clear();
	pending_removes.clear();
	owner = nullptr;
}
