// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_action_list.h"
#include "core/object/ref_counted.h"
#include "core/templates/vector.h"

class KeshPlayer;

// One slot of a Player's Input Stack: which Action List, whether it answers,
// and its Priority (higher resolves first within this Player). Handle
// semantics: the stack owns the entry, the caller may still flip enabled
// later on purpose. The implicit `ui` entry is automatic and read-only.
class KeshInputStackEntry : public RefCounted
{
	GDCLASS(KeshInputStackEntry, RefCounted)

public:
	Ref<KeshActionList> get_action_list() const;
	bool is_enabled() const;
	void set_enabled(bool p_enabled);
	int get_priority() const;
	void set_priority(int p_priority);
	bool is_implicit_ui() const; // the automatic `ui` slot: read-only

protected:
	static void _bind_methods();

private:
	Ref<KeshActionList> action_list;
	bool enabled = true;
	int priority = 0;
	bool implicit_ui = false;
	KeshPlayer *owner = nullptr; // the stack's Player; entries never outlive it

	friend class KeshInputStack; // construction and ownership bookkeeping

	KeshInputStackEntry() = default;
};

// The ordered list of Stack Entries on a Player: shared lists, per-Player
// enable and Priority. Additions and removals queue and apply at the game's
// next drain (one pass sees one tower); enabled and priority apply to the
// entry at once, but their effect on resolution waits for the same drain -
// passes read only the rebuilt Resolution Table, never the entries.
class KeshInputStack
{
public:
	int get_entry_count() const;
	Ref<KeshInputStackEntry> get_entry_at(int p_index) const;
	Ref<KeshInputStackEntry> find_entry(const Ref<KeshActionList> &p_list) const; // null = absent

	// Idempotent per list object: an already-added (or still-pending) list
	// hands back its existing handle. The `ui` list is automatic, never
	// added or removed through this surface.
	Ref<KeshInputStackEntry> add_entry(const Ref<KeshActionList> &p_list, int p_priority);
	void remove_entry(const Ref<KeshActionList> &p_list);

	// Applies queued adds/removes; called by the Player's drain hook only.
	void apply_pending();

private:
	KeshPlayer *owner = nullptr;
	Vector<Ref<KeshInputStackEntry>> entries;              // applied state one pass just saw
	Vector<Ref<KeshInputStackEntry>> pending_adds;         // live from the next drain
	Vector<Ref<KeshActionList>> pending_removes;           // gone from the next drain

	void attach_ui_entry(const Ref<KeshActionList> &p_list); // the automatic ui slot, seated with the Player
	void detach_owner();                                     // retirement: every handle's owner link dies with the Player

	friend class KeshPlayer; // construction, the ui entry, and the drain hook
};
