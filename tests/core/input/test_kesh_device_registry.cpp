// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_device_registry)

#include "core/input/input_event.h"
#include "core/input/kesh_device_registry.h"
#include "tests/test_tools.h"

namespace TestKeshDeviceRegistry {

static Ref<KeshDeviceInstance> connect_pad(KeshDeviceRegistry &p_registry, int p_id, const String &p_name = "Pad") {
	return p_registry.connect_device(p_id, KeshDeviceType::GAMEPAD, p_name);
}

TEST_CASE("[Kesh][DeviceRegistry] composite kb+mouse entry exists from construction") {
	KeshDeviceRegistry registry;

	Ref<KeshDeviceInstance> kb = registry.get_keyboard_mouse();
	REQUIRE(kb.is_valid());
	CHECK(kb == registry.find_instance(KeshDeviceRegistry::KB_MOUSE_ID)); // sugar is the same entry
	CHECK(kb->get_id() == KeshDeviceRegistry::KB_MOUSE_ID);
	CHECK(KeshDeviceRegistry::KB_MOUSE_ID == InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE); // pin: registry constant IS the event constant
	CHECK(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE == 48);
	CHECK(InputEvent::DEVICE_ID_KEYBOARD + InputEvent::DEVICE_ID_MOUSE == 48);
	CHECK(kb->get_device_type() == KeshDeviceType::KEYBOARD_MOUSE);
	CHECK(kb->is_connected_to_host());
	CHECK_FALSE(kb->get_description().is_empty());

	// Negative conditions: no other id resolves, raw engine ids least of all.
	CHECK(registry.find_instance(KeshDeviceRegistry::INVALID_ID).is_null());
	CHECK(registry.find_instance(0).is_null()); // empty pad slot, not kb/mouse
	CHECK(registry.find_instance(InputEvent::DEVICE_ID_KEYBOARD).is_null());
	CHECK(registry.find_instance(InputEvent::DEVICE_ID_MOUSE).is_null());
	CHECK(registry.find_instance(9999).is_null());
}

TEST_CASE("[Kesh][DeviceRegistry] connect, enumerate, disconnect, replug") {
	KeshDeviceRegistry registry;
	ErrorDetector detector;

	Ref<KeshDeviceInstance> pad = connect_pad(registry, 3, "Test Pad");
	REQUIRE(pad.is_valid());
	CHECK_FALSE(detector.has_error); // happy path stays silent
	CHECK(pad->get_id() == 3);
	CHECK(pad->get_device_type() == KeshDeviceType::GAMEPAD);
	CHECK(pad->is_connected_to_host());
	CHECK(pad->get_description() == "Test Pad");
	CHECK(registry.find_instance(3) == pad);

	CHECK(registry.get_connected_devices(KeshDeviceType::GAMEPAD).size() == 1);
	CHECK(registry.get_connected_devices(KeshDeviceType::KEYBOARD_MOUSE).size() == 1); // composite included, ordinary
	CHECK(registry.get_connected_devices(KeshDeviceType::TOUCH).is_empty());
	CHECK(registry.get_connected_devices(KeshDeviceType::NONE).is_empty());

	// Connect over a live slot: logged, rejected, the live instance survives.
	Ref<KeshDeviceInstance> dup = connect_pad(registry, 3, "Impostor");
	CHECK(dup.is_null());
	CHECK(detector.has_error);
	CHECK(registry.find_instance(3) == pad);
	detector.clear();

	Ref<KeshDeviceInstance> gone = registry.disconnect_device(3);
	CHECK(gone == pad);
	CHECK_FALSE(pad->is_connected_to_host()); // the departed instance reports its state to holders
	CHECK(registry.find_instance(3).is_null()); // the map keeps only live entries
	CHECK(registry.get_connected_devices(KeshDeviceType::GAMEPAD).is_empty());

	// Replug: same slot id, NEW instance object.
	Ref<KeshDeviceInstance> replug = connect_pad(registry, 3);
	REQUIRE(replug.is_valid());
	CHECK(replug != pad);
	CHECK(replug->get_id() == 3);
	CHECK(replug->is_connected_to_host());

	// Unknown disconnect: silent no-op, nothing to emit.
	CHECK(registry.disconnect_device(7).is_null());
	CHECK_FALSE(detector.has_error);

	// The composite is permanent.
	Ref<KeshDeviceInstance> kb = registry.get_keyboard_mouse();
	CHECK(registry.disconnect_device(KeshDeviceRegistry::KB_MOUSE_ID).is_null());
	CHECK(detector.has_error);
	CHECK(registry.get_keyboard_mouse() == kb);
}

TEST_CASE("[Kesh][DeviceRegistry] rejections keep the map clean") {
	KeshDeviceRegistry registry;
	ErrorDetector detector;

	CHECK(connect_pad(registry, KeshDeviceRegistry::KB_MOUSE_ID).is_null()); // composite id not issuable
	CHECK(detector.has_error);
	detector.clear();

	CHECK(connect_pad(registry, -5).is_null()); // negative ids rejected
	CHECK(detector.has_error);
	detector.clear();

	CHECK(registry.get_connected_devices(KeshDeviceType::GAMEPAD).is_empty());
	CHECK(registry.get_keyboard_mouse().is_valid()); // only the permanent entry remains
}

} // namespace TestKeshDeviceRegistry
