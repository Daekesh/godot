// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_device_instance.h"
#include "core/input/input_event.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

// Live device instances keyed by registry id - the hardware axis of the
// layered input system. Plain member of the Input singleton; threading
// follows its funnel: mutations happen on the main thread only (the joypad
// funnel reaches this deferred), reads are main-thread game code.
// The composite kb+mouse entry exists from process start and is NEVER
// removable; pad slots are stable ids (a replug yields a NEW instance object
// under the SAME id).
class KeshDeviceRegistry
{
	static Ref<KeshDeviceInstance> make_instance(int p_id, KeshDeviceType p_type, const String &p_description, const String &p_identity); // friend-ctor bridge

	HashMap<int, Ref<KeshDeviceInstance>> instances; // ONE map; kb+mouse included

public:
	static constexpr int INVALID_ID = -1;                            // never a registry id
	// 48 = 16 + 32; id 0 IS a joypad slot, never the composite. An ordinary entry
	static constexpr int KB_MOUSE_ID = InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE;
	// The composite's permanent identity token: there is exactly one, forever.
	static constexpr const char *KB_MOUSE_IDENTITY = "kesh.kb_mouse_composite";

	KeshDeviceRegistry();
	KeshDeviceRegistry(const KeshDeviceRegistry &) = delete;
	KeshDeviceRegistry &operator=(const KeshDeviceRegistry &) = delete;

	Ref<KeshDeviceInstance> find_instance(int p_id) const; // null = unknown
	Ref<KeshDeviceInstance> get_keyboard_mouse() const; // sugar over KB_MOUSE_ID
	Vector<Ref<KeshDeviceInstance>> get_connected_devices(KeshDeviceType p_type) const;

	// Lifecycle for Input's deferred joypad funnel. Both return null when
	// nothing changed (rejected or unknown id), so callers emit their signals
	// on a valid return only - never a duplicate. p_identity is the
	// hardware-stable token (empty = the instance can never be restored by
	// Last-Used history).
	Ref<KeshDeviceInstance> connect_device(int p_id, KeshDeviceType p_type, const String &p_description, const String &p_identity = String());
	Ref<KeshDeviceInstance> disconnect_device(int p_id); // departs instance (marked disconnected); the map keeps only live entries
};
