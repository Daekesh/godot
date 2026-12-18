// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_mouse_keys.h"

#include "core/input/input_enums.h"

namespace {

struct MouseRow
{
	MouseButton button;
	const char *name;
	const char *label;
};

const MouseRow k_mouse_rows[] = {
	{ MouseButton::LEFT, "MOUSE_BUTTON_LEFT", "Left Button" },
	{ MouseButton::RIGHT, "MOUSE_BUTTON_RIGHT", "Right Button" },
	{ MouseButton::MIDDLE, "MOUSE_BUTTON_MIDDLE", "Middle Button" },
	{ MouseButton::WHEEL_UP, "MOUSE_BUTTON_WHEEL_UP", "Wheel Up" },
	{ MouseButton::WHEEL_DOWN, "MOUSE_BUTTON_WHEEL_DOWN", "Wheel Down" },
	{ MouseButton::WHEEL_LEFT, "MOUSE_BUTTON_WHEEL_LEFT", "Wheel Left" },
	{ MouseButton::WHEEL_RIGHT, "MOUSE_BUTTON_WHEEL_RIGHT", "Wheel Right" },
	{ MouseButton::MB_XBUTTON1, "MOUSE_BUTTON_X1", "Extra Button 1" },
	{ MouseButton::MB_XBUTTON2, "MOUSE_BUTTON_X2", "Extra Button 2" },
};

} // namespace

void KeshMouseKeys::register_keys(KeshKeys &p_keys)
{
	for (const MouseRow &row : k_mouse_rows) {
		KeshKeyData data;
		data.device = KeshKeyDevice::MOUSE;
		data.set = KeshInputDeviceSet::BUTTON;
		data.code = (int64_t)row.button;
		data.name = row.name;
		data.label = row.label;
		p_keys.register_key(data);
	}
}
