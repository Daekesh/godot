// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_action_context.h"

#include "core/gameplay/kesh_player.h"
#include "core/object/class_db.h"

Ref<KeshActionContext> KeshActionContext::create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player)
{
	Ref<KeshActionContext> record(memnew(KeshActionContext));
	record->action_name = p_action_name;
	record->owner_player_id = p_player.is_valid() ? p_player->get_instance_id() : ObjectID();
	return record;
}

Ref<KeshPlayer> KeshActionContext::get_owner_player() const
{
	KeshPlayer *player = Object::cast_to<KeshPlayer>(ObjectDB::get_instance(owner_player_id));
	if (player == nullptr) {
		return Ref<KeshPlayer>();
	}
	return Ref<KeshPlayer>(player);
}

bool KeshActionContext::register_consumer(KeshInputConsumer *p_consumer)
{
	ERR_FAIL_NULL_V_MSG(p_consumer, false, "KeshActionContext: registration refused: no Consumer given.");
	if (frozen) {
		WARN_PRINT(vformat("KeshActionContext: registration refused for action '%s': its activation has retired, the record is frozen.", action_name));
		return false;
	}
	Object *object = p_consumer->get_object();
	if (object == nullptr) {
		WARN_PRINT(vformat("KeshActionContext: registration refused for action '%s': the Consumer answered get_object() with null - every Consumer must be an Object.", action_name));
		return false;
	}
	const ObjectID candidate_id = object->get_instance_id();
	for (const KeshWeakConsumer &entry : entries) {
		if (entry.get_id() == candidate_id) {
			return true; // already riding the span: identity dedupe
		}
	}
	entries.push_back(KeshWeakConsumer(p_consumer));
	return true;
}

bool KeshActionContext::claim_retirement_listener(ObjectID p_id)
{
	if (retirement_listeners.has(p_id)) {
		return false; // another retirement path already handed this Consumer the notice
	}

	retirement_listeners.insert(p_id);
	return true;
}

bool KeshActionContext::is_registered(Object *p_consumer) const
{
	if (p_consumer == nullptr) {
		return false;
	}
	const ObjectID candidate_id = p_consumer->get_instance_id();
	for (const KeshWeakConsumer &entry : entries) {
		if (entry.get_id() == candidate_id) {
			return true;
		}
	}
	return false;
}

bool KeshActionContext::script_register(Object *p_consumer)
{
	if (p_consumer == nullptr) {
		WARN_PRINT("KeshActionContext: register() refused: no Consumer given.");
		return false;
	}
	KeshInputConsumer *consumer = KeshInputConsumer::resolve(p_consumer);
	if (consumer == nullptr) {
		WARN_PRINT(vformat("KeshActionContext: register() refused: '%s' does not implement the Consumer interface.", p_consumer->get_class()));
		return false;
	}
	return register_consumer(consumer);
}

void KeshActionContext::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("register", "consumer"), &KeshActionContext::script_register);
	ClassDB::bind_method(D_METHOD("get_action_name"), &KeshActionContext::get_action_name);
	ClassDB::bind_method(D_METHOD("get_entry_count"), &KeshActionContext::get_entry_count);
	ClassDB::bind_method(D_METHOD("is_registered", "consumer"), &KeshActionContext::is_registered);
}
