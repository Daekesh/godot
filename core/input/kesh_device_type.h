// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/typedefs.h"

// Hardware axis: the physical nature of a device. The identity of a concrete,
// connectable device is KeshDeviceInstance (plan S2) - this enum never speaks
// about instances, sessions or players.
enum class KeshDeviceType : uint8_t
{
	NONE, // enum-safety zero; a constructed instance always carries a real type
	KEYBOARD_MOUSE,
	GAMEPAD,
	JOYSTICK,
	TOUCH,
	REMOTE,
};
