// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_rest.h"

#include "core/input/input_enums.h" // the wheel's mouse button indices

KeshInputActivityType kesh_activity_type_of(const KeshInputSource &p_source)
{
	if (p_source.type == KeshDeviceType::KEYBOARD_MOUSE) {
		const bool wheel = kesh_is_wheel_button_code(p_source.code);
		if (wheel) {
			return KeshInputActivityType::INSTANTANEOUS;
		}
		// Keyboard keys and non-wheel mouse buttons rest; ALWAYS_ACTIVE gains its
		// first member when the mouse round adds the screenspace-position code.
	}
	return KeshInputActivityType::ACTIVATE_BY_VALUE; // pad, stick, touch, remote: value-driven rest
}

bool kesh_retires_on(const KeshInputSource &p_source, bool p_pressed)
{
	if (kesh_activity_type_of(p_source) == KeshInputActivityType::ALWAYS_ACTIVE) {
		return false; // no rest: only the structural doors retire it
	}
	return !p_pressed;
}
