// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_ref_counted_consumer.h"

#include "core/input/kesh_action_context.h" // the verb signatures hold Refs of it: complete type required where the overrides are defined
#include "core/input/kesh_action_event.h"   // the GDVIRTUAL bridge converts the Action Event Ref to Variant: complete type required
#include "core/object/class_db.h"
#include "scene/main/window.h"

bool KeshRefCountedConsumer::consume_raw(const Ref<InputEvent> &p_event, Window *p_window)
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

bool KeshRefCountedConsumer::consume_input(const Ref<InputEvent> &p_event)
{
	bool handled = false;
	if (GDVIRTUAL_CALL(_consume_input, p_event, handled)) {
		return handled;
	}
	return false;
}

bool KeshRefCountedConsumer::consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context)
{
	bool handled = false;
	if (GDVIRTUAL_CALL(_consume_action, p_action_event, p_context, handled)) {
		return handled;
	}
	return false;
}

bool KeshRefCountedConsumer::propagate_input(const Ref<InputEvent> &p_event)
{
	bool handled = false;
	if (GDVIRTUAL_CALL(_propagate_input, p_event, handled)) {
		return handled;
	}
	return false;
}

KeshInputConsumer *KeshRefCountedConsumer::object_to_consumer(Object *p_object)
{
	return Object::cast_to<KeshRefCountedConsumer>(p_object);
}

void KeshRefCountedConsumer::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("consume_raw", "event", "window"), &KeshRefCountedConsumer::consume_raw);
	ClassDB::bind_method(D_METHOD("consume_input", "event"), &KeshRefCountedConsumer::consume_input);
	ClassDB::bind_method(D_METHOD("consume_action", "action_event", "context"), &KeshRefCountedConsumer::consume_action);
	ClassDB::bind_method(D_METHOD("propagate_input", "event"), &KeshRefCountedConsumer::propagate_input);

	GDVIRTUAL_BIND(_consume_raw, "event", "window");
	GDVIRTUAL_BIND(_consume_input, "event");
	GDVIRTUAL_BIND(_consume_action, "action_event", "context");
	GDVIRTUAL_BIND(_propagate_input, "event");

	// The convenience base announces its own family (the system never names
	// this class, so nobody else can do it): anything script-side becomes
	// resolvable the moment the class is registered.
	KeshInputConsumer::announce_resolver(&KeshRefCountedConsumer::object_to_consumer);
}
