// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_device_instance.h"

#include "core/object/class_db.h"

void KeshDeviceInstance::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_id"), &KeshDeviceInstance::get_id);
	ClassDB::bind_method(D_METHOD("get_device_type"), &KeshDeviceInstance::get_device_type);
	ClassDB::bind_method(D_METHOD("is_connected_to_host"), &KeshDeviceInstance::is_connected_to_host);
	ClassDB::bind_method(D_METHOD("get_description"), &KeshDeviceInstance::get_description);
	ClassDB::bind_method(D_METHOD("get_identity"), &KeshDeviceInstance::get_identity);

	// The device-type family, named for scripts (the exposure law: a family
	// scripts speak is a family scripts may name - no more literal 2s).
	BIND_ENUM_CONSTANT_EXT(KeshDeviceType::NONE, NONE);
	BIND_ENUM_CONSTANT_EXT(KeshDeviceType::KEYBOARD_MOUSE, KEYBOARD_MOUSE);
	BIND_ENUM_CONSTANT_EXT(KeshDeviceType::GAMEPAD, GAMEPAD);
	BIND_ENUM_CONSTANT_EXT(KeshDeviceType::JOYSTICK, JOYSTICK);
	BIND_ENUM_CONSTANT_EXT(KeshDeviceType::TOUCH, TOUCH);
	BIND_ENUM_CONSTANT_EXT(KeshDeviceType::REMOTE, REMOTE);

	// No constructor bound. A raw script-built instance can never reach the
	// registry and reports itself invalid and disconnected forever.
}
