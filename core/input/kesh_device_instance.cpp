// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_device_instance.h"

#include "core/object/class_db.h"

void KeshDeviceInstance::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_id"), &KeshDeviceInstance::get_id);
	ClassDB::bind_method(D_METHOD("get_device_type"), &KeshDeviceInstance::get_device_type);
	ClassDB::bind_method(D_METHOD("is_connected_to_host"), &KeshDeviceInstance::is_connected_to_host);
	ClassDB::bind_method(D_METHOD("get_description"), &KeshDeviceInstance::get_description);
	ClassDB::bind_method(D_METHOD("get_identity"), &KeshDeviceInstance::get_identity);
	// No constructor bound. A raw script-built instance can never reach the
	// registry and reports itself invalid and disconnected forever.
}
