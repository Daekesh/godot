// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_consumer.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"
#include "core/templates/vector.h"

class KeshPlayer;

/**
 * One held span of one Action on one Player: the activation ledger's record and the
 * context the verbs carry, the same object. Opened by the press delivery at the head of
 * an Action's legs, gone when the retirement walk drains it: registrations made here
 * live exactly as long as the span and hear the retirement beside the seats.
 * The record freezes at retirement - the frozen record is a rollback notice's
 * envelope, never a registration door again. A retirement whose span was never held
 * carries a notice born frozen, so no delivery is contextless.
 */
class KeshActionContext : public RefCounted
{
	GDCLASS(KeshActionContext, RefCounted)

public:
	// Engine-internal: the Player's ledger is the sole creator; a raw script ghost
	// owns no span and routes nothing.
	static Ref<KeshActionContext> create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player);

	StringName get_action_name() const { return action_name; }
	Ref<KeshPlayer> get_owner_player() const; // weak seat: answers null once the Player is gone
	int get_entry_count() const { return entries.size(); }
	bool is_frozen() const { return frozen; }
	void freeze() { frozen = true; } // at retirement: the drain walk still reads the entry list

	// The gate is the law: the Consumer must answer get_object() with a live
	// Object or it is refused with a warning naming the failure; a frozen record
	// refuses likewise. An Object already on the list answers true: dedupe by
	// identity is the union walk's law, and the state the caller asked for holds.
	bool register_consumer(KeshInputConsumer *p_consumer);

	// Weak identity read: does this Object's Consumer ride this span?
	bool is_registered(Object *p_consumer) const;

	const Vector<KeshWeakConsumer> &get_entries() const { return entries; }

protected:
	static void _bind_methods();

private:
	bool script_register(Object *p_consumer); // the script door: resolves via KeshInputConsumer::resolve, refuses null with a warning naming the class

	StringName action_name;
	ObjectID owner_player_id; // weak seat, the same doctrine as the entries
	Vector<KeshWeakConsumer> entries;
	bool frozen = false;

	friend class KeshPlayer; // the ledger is the sole creator

	KeshActionContext() = default;
};
