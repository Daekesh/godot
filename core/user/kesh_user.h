// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_device_instance.h"
#include "core/object/ref_counted.h"

class Engine;

// One person in the process: exactly one device instance drives their input,
// or None (the default) hears nothing. Engine::create_user() is the creator
// consumers see: the Engine list is what gets consulted, and it lives for the
// process, outliving games, scene trees and device departures. A raw
// script-constructed instance is unlisted and therefore never consulted. A
// departed instance stays in hand and reports itself disconnected - the choice
// it stands for survives until replaced.
class KeshUser : public RefCounted
{
	GDCLASS(KeshUser, RefCounted)

public:
	Ref<KeshDeviceInstance> get_input_device() const { return input_device; }

	// Replaces the held instance (null = None). Many users may hold one
	// instance at the same time. Releasing the replaced instance's held
	// contributions is the reconciliation layer's job, not this setter's.
	void set_input_device(const Ref<KeshDeviceInstance> &p_device) { input_device = p_device; }

protected:
	static void _bind_methods();

private:
	Ref<KeshDeviceInstance> input_device;

	friend class Engine; // sole creator behind the consumer-visible list

	KeshUser() = default;
};
