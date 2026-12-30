// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_weak_ptr)

#include "core/object/kesh_weak_ptr.h"

namespace TestKeshWeakPtr {

TEST_CASE("[Kesh][WeakPtr] A live seat resolves under both of its names")
{
	Object *object = memnew(Object);
	const KeshWeakPtr<Object> seat = KeshWeakPtr<Object>::for_object(object);

	CHECK_FALSE(seat.is_null());
	CHECK(seat.is_valid());
	CHECK(seat.get_object() == object);
	CHECK(static_cast<Object *>(seat) == object);
	CHECK(seat->get_instance_id() == object->get_instance_id()); // the seat answers through operator->

	memdelete(object);
}

TEST_CASE("[Kesh][WeakPtr] A dead seat converts to null yet remains a non-null handle")
{
	Object *object = memnew(Object);
	KeshWeakPtr<Object> seat = KeshWeakPtr<Object>::for_object(object);
	memdelete(object);

	CHECK_FALSE(seat.is_null()); // dead is not the intentionally null handle: the id still names what it saw
	CHECK_FALSE(seat.is_valid());
	CHECK(seat.get_object() == nullptr);
	CHECK(static_cast<Object *>(seat) == nullptr);
}

TEST_CASE("[Kesh][WeakPtr] The default handle is intentionally null")
{
	const KeshWeakPtr<Object> seat;

	CHECK(seat.is_null());
	CHECK_FALSE(seat.is_valid());
	CHECK(seat.get_object() == nullptr);
}

TEST_CASE("[Kesh][WeakPtr] Equality is the pair: id and captured object together")
{
	Object *object = memnew(Object);
	Object *other = memnew(Object);

	const KeshWeakPtr<Object> first = KeshWeakPtr<Object>::for_object(object);
	const KeshWeakPtr<Object> twin = KeshWeakPtr<Object>::for_object(object);
	const KeshWeakPtr<Object> different = KeshWeakPtr<Object>::for_object(other);

	CHECK(first == twin);
	CHECK_FALSE(first == different);
	CHECK_FALSE(first == KeshWeakPtr<Object>()); // the empty handle equals no seat

	memdelete(object);
	memdelete(other);
}

TEST_CASE("[Kesh][WeakPtr] A freed id never names the new tenant of its slot")
{
	Object *first_object = memnew(Object);
	const KeshWeakPtr<Object> seat = KeshWeakPtr<Object>::for_object(first_object);
	const ObjectID id = seat.get_id();
	memdelete(first_object);

	Object *tenant = memnew(Object);
	CHECK_FALSE(seat.is_valid()); // a live stranger, same slot or not, answers nothing to an old seat
	CHECK(seat.get_object() == nullptr);
	CHECK(id != tenant->get_instance_id()); // the validator law: Godot ids carry their slot's birth
	memdelete(tenant);
}

} // namespace TestKeshWeakPtr
