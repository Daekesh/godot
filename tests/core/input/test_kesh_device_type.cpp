// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_device_type)

#include "core/input/kesh_device_type.h"
#include "core/templates/hash_map.h"

namespace TestKeshDeviceType {

TEST_CASE("[Kesh][DeviceType] enum is a zero-based distinct set") {
	CHECK(static_cast<int>(KeshDeviceType::NONE) == 0); // enum-safety zero
	CHECK(static_cast<int>(KeshDeviceType::KEYBOARD_MOUSE) == 1);
	CHECK(static_cast<int>(KeshDeviceType::GAMEPAD) == 2);
	CHECK(static_cast<int>(KeshDeviceType::JOYSTICK) == 3);
	CHECK(static_cast<int>(KeshDeviceType::TOUCH) == 4);
	CHECK(static_cast<int>(KeshDeviceType::REMOTE) == 5);
	CHECK(sizeof(KeshDeviceType) == sizeof(uint8_t));
}

TEST_CASE("[Kesh][DeviceType] hashes and compares as a HashMap key with no extra plumbing") {
	// Enums hash via their underlying type (hashfuncs.h) - the S1 value types
	// rely on this being available for KeshInputSource's type field.
	HashMap<KeshDeviceType, int> by_type;
	by_type[KeshDeviceType::GAMEPAD] = 1;
	by_type[KeshDeviceType::TOUCH] = 2;
	by_type[KeshDeviceType::GAMEPAD] = 3; // replace by key equality, not add

	CHECK(by_type.size() == 2);
	CHECK(by_type[KeshDeviceType::GAMEPAD] == 3);
	CHECK(by_type.has(KeshDeviceType::TOUCH));
	CHECK_FALSE(by_type.has(KeshDeviceType::REMOTE)); // absent key stays absent
}

} // namespace TestKeshDeviceType
