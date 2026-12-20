// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_consumer.h"

#include "core/object/class_db.h"
#include "scene/main/window.h"

bool KeshInputConsumer::consume_raw(const Ref<InputEvent> &p_event, Window *p_window)
{
	bool handled = false;
	Variant window_variant;
	if (p_window != nullptr) {
		window_variant = p_window; // the script eye sees the Window it arrived on, or null
	}
	if (GDVIRTUAL_CALL(_consume_raw, p_event, window_variant, handled)) {
		return handled;
	}
	return false;
}

bool KeshInputConsumer::propagate_input(const Ref<InputEvent> &p_event)
{
	bool handled = false;
	if (GDVIRTUAL_CALL(_propagate_input, p_event, handled)) {
		return handled;
	}
	return false;
}

bool KeshInputConsumer::consume_input(const Ref<InputEvent> &p_event)
{
	bool handled = false;
	if (GDVIRTUAL_CALL(_consume_input, p_event, handled)) {
		return handled;
	}
	return false;
}

bool KeshInputConsumer::consume_action(const Ref<KeshActionEvent> &p_action_event)
{
	bool handled = false;
	if (GDVIRTUAL_CALL(_consume_action, p_action_event, handled)) {
		return handled;
	}
	return false;
}

Ref<KeshInputConsumer> KeshInputRegistration::get_consumer() const {
	KeshInputConsumer *consumer = Object::cast_to<KeshInputConsumer>(ObjectDB::get_instance(consumer_id));
	Ref<KeshInputConsumer> ref;
	if (consumer != nullptr) {
		ref = Ref<KeshInputConsumer>(consumer);
	}
	return ref;
}

void KeshInputRegistration::set_priority(int p_priority)
{
	priority = p_priority; // the next pass's snapshot picks it up; live passes never reshuffle
}

bool KeshInputRegistration::is_active() const {
	return ObjectDB::get_instance(consumer_id) != nullptr;
}

void KeshInputConsumer::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("consume_raw", "event", "window"), &KeshInputConsumer::consume_raw);
	ClassDB::bind_method(D_METHOD("propagate_input", "event"), &KeshInputConsumer::propagate_input);
	ClassDB::bind_method(D_METHOD("consume_input", "event"), &KeshInputConsumer::consume_input);
	ClassDB::bind_method(D_METHOD("consume_action", "action_event"), &KeshInputConsumer::consume_action);

	GDVIRTUAL_BIND(_consume_raw, "event", "window");
	GDVIRTUAL_BIND(_propagate_input, "event");
	GDVIRTUAL_BIND(_consume_input, "event");
	GDVIRTUAL_BIND(_consume_action, "action_event");

	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::GAME_BROADCAST, GAME_BROADCAST);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::PRE_UI_HOOK, PRE_UI_HOOK);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::POST_UI_HOOK, POST_UI_HOOK);
	BIND_ENUM_CONSTANT_EXT(KeshInputSeat::POST_GAME_HOOK, POST_GAME_HOOK);
}

void KeshInputRegistration::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_consumer"), &KeshInputRegistration::get_consumer);
	ClassDB::bind_method(D_METHOD("get_seat"), &KeshInputRegistration::get_seat);
	ClassDB::bind_method(D_METHOD("get_priority"), &KeshInputRegistration::get_priority);
	ClassDB::bind_method(D_METHOD("set_priority", "priority"), &KeshInputRegistration::set_priority);
	ClassDB::bind_method(D_METHOD("is_active"), &KeshInputRegistration::is_active);
}
