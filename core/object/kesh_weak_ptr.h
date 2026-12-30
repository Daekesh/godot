// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/object/object.h"

#include <type_traits>

/**
 * An Object held by both of its names: the id that outlives it and the pointer that was live when the pair was minted.
 * Resolution is the fetch-compare law - the ObjectDB answers the id and only the SAME object the handle captured
 * resolves; the stored ptr is the live version the id named, so equality can never be fooled by an id seen twice.
 * Checking before calling is mandatory: a dead seat converts to null, and a call through a null operator-> is a
 * crash, exactly as with a null Ref. The three states read distinctly: an intentionally null handle (is_null(), the
 * id answers for itself, no lookup - UE's IsNull law), a dead seat, and a live one. The handle never retains.
 * T is an Object-derived class: the ptr and the id name the one object, and the typed view is a downcast. A seat
 * that speaks a NON-Object interface SUBOBJECT (the Consumer family) breaks the same-object law and keeps its own
 * view-pair struct instead.
 */
class KeshWeakPtrBase
{
public:
	bool is_null() const { return !id.is_valid(); } // the handle itself: never minted (or explicitly cleared)
	bool is_valid() const { return resolve() != nullptr; } // the fetch-compare answers the pair

	Object *get_object() const { return resolve(); } // the live version this handle named, null once dead or mismatched
	ObjectID get_id() const { return id; }

	bool operator==(const KeshWeakPtrBase &p_other) const { return id == p_other.id && object == p_other.object; }

protected:
	// The one lookup: the ObjectDB's answer to the id must BE the captured object - belt against an id seen twice.
	Object *resolve() const
	{
		const Object *live = ObjectDB::get_instance(id);
		return live == object ? const_cast<Object *>(live) : nullptr;
	}

	ObjectID id;
	Object *object = nullptr; // the live version the id named at mint
};

template <typename T>
class KeshWeakPtr : public KeshWeakPtrBase
{
	static_assert(std::is_base_of<Object, T>::value, "KeshWeakPtr names one Object: T must derive from Object");

public:
	// The one mint: id and ptr are two names of p_object.
	static KeshWeakPtr for_object(T *p_object)
	{
		KeshWeakPtr seat;
		seat.object = p_object;
		if (p_object != nullptr) {
			seat.id = p_object->get_instance_id();
		}
		return seat;
	}

	operator T *() const { return static_cast<T *>(resolve()); } // null once dead
	T *operator->() const { return static_cast<T *>(resolve()); } // null once dead: check first
};
