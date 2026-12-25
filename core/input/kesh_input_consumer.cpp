// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_consumer.h"

#include "core/object/class_db.h"
#include "core/templates/vector.h"

namespace KeshInputConsumerPrivate {
// Written at class init (each implementer family announces once, from its own
// _bind_methods or register_scene_types) and read ever after: boot writes
// happen before any route can resolve, so the list needs no lock.
inline static Vector<KeshInputConsumer::ResolverFunc> resolvers;
} // namespace KeshInputConsumerPrivate

void KeshInputConsumer::announce_resolver(ResolverFunc p_resolver)
{
	ERR_FAIL_NULL(p_resolver);
	KeshInputConsumerPrivate::resolvers.push_back(p_resolver);
}

KeshInputConsumer *KeshInputConsumer::resolve(Object *p_object)
{
	if (p_object == nullptr) {
		return nullptr;
	}
	for (ResolverFunc resolver : KeshInputConsumerPrivate::resolvers) {
		if (KeshInputConsumer *consumer = resolver(p_object)) {
			return consumer;
		}
	}
	return nullptr; // unknown object, or no family announced: the caller refuses with a warning
}

Object *KeshInputRegistration::get_consumer() const
{
	KeshInputConsumer *consumer = this->consumer; // the conversion is the liveness check
	if (consumer == nullptr) {
		return nullptr;
	}
	return consumer->get_object(); // null once dead: the Object it names
}

void KeshInputRegistration::set_priority(int p_priority)
{
	priority = p_priority; // the next pass's snapshot picks it up; live passes never reshuffle
}

bool KeshInputRegistration::is_active() const {
	return consumer.is_valid();
}

void KeshInputRegistration::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_consumer"), &KeshInputRegistration::get_consumer);
	ClassDB::bind_method(D_METHOD("get_seat"), &KeshInputRegistration::get_seat);
	ClassDB::bind_method(D_METHOD("get_priority"), &KeshInputRegistration::get_priority);
	ClassDB::bind_method(D_METHOD("set_priority", "priority"), &KeshInputRegistration::set_priority);
	ClassDB::bind_method(D_METHOD("is_active"), &KeshInputRegistration::is_active);

	// The seat family rides the handle that names a seat (the interface itself
	// carries no reflection): the exposure law, an exposed family is exposed
	// whole, COUNT included.
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::GAME_BROADCAST, GAME_BROADCAST);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::PRE_UI_HOOK, PRE_UI_HOOK);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::POST_UI_HOOK, POST_UI_HOOK);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::POST_GAME_HOOK, POST_GAME_HOOK);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::COUNT, COUNT);
}
