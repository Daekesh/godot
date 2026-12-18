// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/user/kesh_user.h"

#include "core/object/class_db.h"

void KeshUser::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_input_device"), &KeshUser::get_input_device);
	ClassDB::bind_method(D_METHOD("set_input_device", "device"), &KeshUser::set_input_device);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "input_device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance"),
			"set_input_device", "get_input_device");
}
