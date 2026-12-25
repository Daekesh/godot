// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_action_context.h" // the GDVIRTUAL below holds a Ref of it: complete type required
#include "core/input/kesh_action_event.h"   // and one of the Action Event too
#include "core/input/kesh_input_consumer.h"
#include "core/object/ref_counted.h"

/**
 * The refcounted lifetime base for script-side and plain C++ Consumers: it exists
 * only as convenience (owner ruling 2026-12-25) - the routing system never
 * references this class, its seats and records speak the bare interface through
 * KeshWeakConsumer. Inheriting announces this family's resolver at class init,
 * so resolve() finds the interface side of anything built on it, and the
 * GDVIRTUALs below let scripts answer the verbs.
 */
class KeshRefCountedConsumer : public RefCounted, public KeshInputConsumer
{
	GDCLASS(KeshRefCountedConsumer, RefCounted)

public:
	virtual bool consume_raw(const Ref<InputEvent> &p_event, Window *p_window) override;
	virtual bool consume_input(const Ref<InputEvent> &p_event) override;
	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override;
	virtual bool propagate_input(const Ref<InputEvent> &p_event) override;

	virtual Object *get_object() override { return this; }

	// The announced Object -> interface side of this family.
	static KeshInputConsumer *object_to_consumer(Object *p_object);

protected:
	static void _bind_methods();

	GDVIRTUAL2RC(bool, _consume_raw, Ref<InputEvent>, Variant)
	GDVIRTUAL1RC(bool, _consume_input, Ref<InputEvent>)
	GDVIRTUAL2RC(bool, _consume_action, Ref<KeshActionEvent>, Ref<KeshActionContext>)
	GDVIRTUAL1RC(bool, _propagate_input, Ref<InputEvent>)
};
