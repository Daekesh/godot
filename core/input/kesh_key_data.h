// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_value.h" // KeshInputDeviceSet: the index space a code numbers
#include "core/typedefs.h"

// A key's registry-side device. The hardware axis is KeshDeviceType, whose
// KEYBOARD_MOUSE value keyboard and mouse share when routed; the registry keeps
// them apart because their code spaces are separate - KEYBOARD and MOUSE codes
// never collide, and neither collides with the gamepad's. The one bridge: a key
// becoming a routable KeshInputSource maps KEYBOARD and MOUSE onto
// KeshDeviceType::KEYBOARD_MOUSE and GAMEPAD onto itself. The reserved tables
// arrive with their devices' rounds.
enum class KeshKeyDevice : uint8_t
{
	KEYBOARD,
	MOUSE,
	GAMEPAD,
	JOYSTICK,
	TOUCH,
	REMOTE,
	MAX,
};
VARIANT_ENUM_CAST(KeshKeyDevice); // the script door and the bound constants speak the enum by name

// One key's whole static identity - the engine's only key-information record
// (upstream's keycode table and joypad description tables are subsumed here).
// Strings are untranslated source text, translated at read time as upstream had
// it: registration runs early, and a stale locale must never bake into a key.
// description and aliases are nullable; consumers fall back to label.
struct KeshKeyData
{
	KeshKeyDevice device = KeshKeyDevice::KEYBOARD; // whose code space; KeshKeys indexes with it
	KeshInputDeviceSet set = KeshInputDeviceSet::BUTTON; // what the code numbers
	int64_t code = 0; // identity within the device; register_key indexes with this
	const char *name = ""; // stable id ("GAMEPAD_BUTTON_BOTTOM"); the display text where no distinct id exists
	const char *label = ""; // short display ("A"); upstream's own key text where it exists
	const char *description = nullptr; // long display, the vendor mirrors; nullable
	const char *const *axis_halves = nullptr; // pollable Axes: {negative-half, positive-half} displays; nullable
	const char *const *aliases = nullptr; // nullptr-terminated extra parse spellings; nullable
};
