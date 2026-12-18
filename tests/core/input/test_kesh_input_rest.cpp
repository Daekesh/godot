// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_input_rest)

#include "core/input/input_enums.h"
#include "core/input/kesh_input_rest.h"
#include "core/os/keyboard.h"

namespace TestKeshInputRest {

static KeshInputSource kbm(int64_t p_code) {
	return KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code };
}

TEST_CASE("[Kesh][InputRest] the wheel ticks and everything else rests") {
	CHECK(kesh_activity_type_of(kbm((int64_t)MouseButton::WHEEL_UP)) == KeshInputActivityType::INSTANTANEOUS);
	CHECK(kesh_activity_type_of(kbm((int64_t)MouseButton::WHEEL_DOWN)) == KeshInputActivityType::INSTANTANEOUS);
	CHECK(kesh_activity_type_of(kbm((int64_t)MouseButton::WHEEL_LEFT)) == KeshInputActivityType::INSTANTANEOUS);
	CHECK(kesh_activity_type_of(kbm((int64_t)MouseButton::WHEEL_RIGHT)) == KeshInputActivityType::INSTANTANEOUS);

	CHECK(kesh_activity_type_of(kbm((int64_t)MouseButton::LEFT)) == KeshInputActivityType::ACTIVATE_BY_VALUE);
	CHECK(kesh_activity_type_of(kbm((int64_t)MouseButton::MB_XBUTTON2)) == KeshInputActivityType::ACTIVATE_BY_VALUE); // past the wheel window
	CHECK(kesh_activity_type_of(kbm((int64_t)Key::A)) == KeshInputActivityType::ACTIVATE_BY_VALUE); // keycodes live outside the button window
	CHECK(kesh_activity_type_of(kbm((int64_t)Key::ESCAPE)) == KeshInputActivityType::ACTIVATE_BY_VALUE);
	// A stick axis rests at zero
	CHECK(kesh_activity_type_of(KeshInputSource { KeshDeviceType::GAMEPAD, 0 }) == KeshInputActivityType::ACTIVATE_BY_VALUE);
	CHECK(kesh_activity_type_of(KeshInputSource { KeshDeviceType::TOUCH, 0 }) == KeshInputActivityType::ACTIVATE_BY_VALUE);
	// The enum-safety zero defaults to rest
	CHECK(kesh_activity_type_of(KeshInputSource { KeshDeviceType::NONE, 0 }) == KeshInputActivityType::ACTIVATE_BY_VALUE);
}

TEST_CASE("[Kesh][InputRest] the retirement law") {
	const KeshInputSource key { KeshDeviceType::KEYBOARD_MOUSE, (int64_t)Key::A };
	const KeshInputSource wheel { KeshDeviceType::KEYBOARD_MOUSE, (int64_t)MouseButton::WHEEL_UP };
	CHECK_FALSE(kesh_retires_on(key, true)); // a pressed reading never retires
	CHECK(kesh_retires_on(key, false)); // its release retires it: restful
	CHECK_FALSE(kesh_retires_on(wheel, true)); // a tick never retires
	CHECK(kesh_retires_on(wheel, false)); // the tail ends the pulse: instantaneous retires to its tail
}

TEST_CASE("[Kesh][InputRest] no constructible Source is unclassified and ALWAYS_ACTIVE stays empty") {
	// The no-rest class is forward-declared for the mouse round's screenspace-position
	// code (spec:755-759): nothing may claim it until that round arrives, and this
	// guard fails the day the table grows one - forcing the release law to be
	// revisited deliberately rather than inheriting a silent behavior change.
	for (int64_t code = 0; code <= 512; code++) {
		CHECK(kesh_activity_type_of(kbm(code)) != KeshInputActivityType::ALWAYS_ACTIVE);
	}
	const KeshDeviceType types[] = { KeshDeviceType::GAMEPAD, KeshDeviceType::JOYSTICK, KeshDeviceType::TOUCH,
			KeshDeviceType::REMOTE, KeshDeviceType::NONE };
	for (const KeshDeviceType type : types) {
		for (int64_t code = 0; code <= 32; code++) {
			CHECK(kesh_activity_type_of(KeshInputSource { type, code }) != KeshInputActivityType::ALWAYS_ACTIVE);
		}
	}
}

} // namespace TestKeshInputRest
