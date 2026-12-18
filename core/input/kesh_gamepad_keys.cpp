// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_gamepad_keys.h"

#include "core/input/input_enums.h"
#include "core/string/ustring.h" // TTRC: translation-extraction marker on the mirror strings

namespace {

// Names are positional (the face letters differ across vendors - the
// descriptions keep each vendor's spelling); indices are the upstream enums'.
struct ButtonRow
{
	JoyButton button;
	const char *name;
	const char *label;
	const char *description;
};

const ButtonRow k_button_rows[] = {
	{ JoyButton::A, "GAMEPAD_BUTTON_BOTTOM", "A", TTRC("Bottom Action, Sony Cross, Xbox A, Nintendo B") },
	{ JoyButton::B, "GAMEPAD_BUTTON_RIGHT", "B", TTRC("Right Action, Sony Circle, Xbox B, Nintendo A") },
	{ JoyButton::X, "GAMEPAD_BUTTON_LEFT", "X", TTRC("Left Action, Sony Square, Xbox X, Nintendo Y") },
	{ JoyButton::Y, "GAMEPAD_BUTTON_TOP", "Y", TTRC("Top Action, Sony Triangle, Xbox Y, Nintendo X") },
	{ JoyButton::BACK, "GAMEPAD_BUTTON_BACK", "Back", TTRC("Back, Sony Select, Xbox Back, Nintendo -") },
	{ JoyButton::GUIDE, "GAMEPAD_BUTTON_GUIDE", "Guide", TTRC("Guide, Sony PS, Xbox Home") },
	{ JoyButton::START, "GAMEPAD_BUTTON_START", "Start", TTRC("Start, Xbox Menu, Nintendo +") },
	{ JoyButton::LEFT_STICK, "GAMEPAD_BUTTON_LEFT_STICK", "Left Stick", TTRC("Left Stick, Sony L3, Xbox L/LS") },
	{ JoyButton::RIGHT_STICK, "GAMEPAD_BUTTON_RIGHT_STICK", "Right Stick", TTRC("Right Stick, Sony R3, Xbox R/RS") },
	{ JoyButton::LEFT_SHOULDER, "GAMEPAD_BUTTON_LEFT_SHOULDER", "Left Shoulder", TTRC("Left Shoulder, Sony L1, Xbox LB") },
	{ JoyButton::RIGHT_SHOULDER, "GAMEPAD_BUTTON_RIGHT_SHOULDER", "Right Shoulder", TTRC("Right Shoulder, Sony R1, Xbox RB") },
	{ JoyButton::DPAD_UP, "GAMEPAD_BUTTON_DPAD_UP", "D-Pad Up", TTRC("D-pad Up") },
	{ JoyButton::DPAD_DOWN, "GAMEPAD_BUTTON_DPAD_DOWN", "D-Pad Down", TTRC("D-pad Down") },
	{ JoyButton::DPAD_LEFT, "GAMEPAD_BUTTON_DPAD_LEFT", "D-Pad Left", TTRC("D-pad Left") },
	{ JoyButton::DPAD_RIGHT, "GAMEPAD_BUTTON_DPAD_RIGHT", "D-Pad Right", TTRC("D-pad Right") },
	{ JoyButton::MISC1, "GAMEPAD_BUTTON_MISC1", "Misc 1", TTRC("Xbox Share, PS5 Microphone, Nintendo Capture") },
	{ JoyButton::PADDLE1, "GAMEPAD_BUTTON_PADDLE1", "Paddle 1", TTRC("Xbox Paddle 1") },
	{ JoyButton::PADDLE2, "GAMEPAD_BUTTON_PADDLE2", "Paddle 2", TTRC("Xbox Paddle 2") },
	{ JoyButton::PADDLE3, "GAMEPAD_BUTTON_PADDLE3", "Paddle 3", TTRC("Xbox Paddle 3") },
	{ JoyButton::PADDLE4, "GAMEPAD_BUTTON_PADDLE4", "Paddle 4", TTRC("Xbox Paddle 4") },
	{ JoyButton::TOUCHPAD, "GAMEPAD_BUTTON_TOUCHPAD", "Touchpad", TTRC("PS4/5 Touchpad") },
	{ JoyButton::MISC2, "GAMEPAD_BUTTON_MISC2", "Misc 2", "" },
	{ JoyButton::MISC3, "GAMEPAD_BUTTON_MISC3", "Misc 3", "" },
	{ JoyButton::MISC4, "GAMEPAD_BUTTON_MISC4", "Misc 4", "" },
	{ JoyButton::MISC5, "GAMEPAD_BUTTON_MISC5", "Misc 5", "" },
	{ JoyButton::MISC6, "GAMEPAD_BUTTON_MISC6", "Misc 6", "" },
};

struct AxisRow
{
	int64_t index; // upstream has enumerators only through TRIGGER_RIGHT; 6..9 are bare
	const char *name;
	const char *label;
	const char *description;
	const char *halves[2]; // the remap widget's direction reads, the editor's former table verbatim
};

const AxisRow k_axis_rows[] = {
	{ (int64_t)JoyAxis::LEFT_X, "GAMEPAD_AXIS_LEFT_X", "Left Stick X", TTRC("Left Stick X-Axis, Joystick 0 X-Axis"),
		{ TTRC("Left Stick Left, Joystick 0 Left"), TTRC("Left Stick Right, Joystick 0 Right") } },
	{ (int64_t)JoyAxis::LEFT_Y, "GAMEPAD_AXIS_LEFT_Y", "Left Stick Y", TTRC("Left Stick Y-Axis, Joystick 0 Y-Axis"),
		{ TTRC("Left Stick Up, Joystick 0 Up"), TTRC("Left Stick Down, Joystick 0 Down") } },
	{ (int64_t)JoyAxis::RIGHT_X, "GAMEPAD_AXIS_RIGHT_X", "Right Stick X", TTRC("Right Stick X-Axis, Joystick 1 X-Axis"),
		{ TTRC("Right Stick Left, Joystick 1 Left"), TTRC("Right Stick Right, Joystick 1 Right") } },
	{ (int64_t)JoyAxis::RIGHT_Y, "GAMEPAD_AXIS_RIGHT_Y", "Right Stick Y", TTRC("Right Stick Y-Axis, Joystick 1 Y-Axis"),
		{ TTRC("Right Stick Up, Joystick 1 Up"), TTRC("Right Stick Down, Joystick 1 Down") } },
	{ (int64_t)JoyAxis::TRIGGER_LEFT, "GAMEPAD_AXIS_TRIGGER_LEFT", "Left Trigger", TTRC("Joystick 2 X-Axis, Left Trigger, Sony L2, Xbox LT"),
		{ TTRC("Joystick 2 Left"), TTRC("Left Trigger, Sony L2, Xbox LT, Joystick 2 Right") } },
	{ (int64_t)JoyAxis::TRIGGER_RIGHT, "GAMEPAD_AXIS_TRIGGER_RIGHT", "Right Trigger", TTRC("Joystick 2 Y-Axis, Right Trigger, Sony R2, Xbox RT"),
		{ TTRC("Joystick 2 Up"), TTRC("Right Trigger, Sony R2, Xbox RT, Joystick 2 Down") } },
	{ 6, "GAMEPAD_AXIS_JOY_3_X", "Joystick 3 X", TTRC("Joystick 3 X-Axis"),
		{ TTRC("Joystick 3 Left"), TTRC("Joystick 3 Right") } },
	{ 7, "GAMEPAD_AXIS_JOY_3_Y", "Joystick 3 Y", TTRC("Joystick 3 Y-Axis"),
		{ TTRC("Joystick 3 Up"), TTRC("Joystick 3 Down") } },
	{ 8, "GAMEPAD_AXIS_JOY_4_X", "Joystick 4 X", TTRC("Joystick 4 X-Axis"),
		{ TTRC("Joystick 4 Left"), TTRC("Joystick 4 Right") } },
	{ 9, "GAMEPAD_AXIS_JOY_4_Y", "Joystick 4 Y", TTRC("Joystick 4 Y-Axis"),
		{ TTRC("Joystick 4 Up"), TTRC("Joystick 4 Down") } },
};

} // namespace

void KeshGamepadKeys::register_keys(KeshKeys &p_keys)
{
	for (const ButtonRow &row : k_button_rows) {
		KeshKeyData data;
		data.device = KeshKeyDevice::GAMEPAD;
		data.set = KeshInputDeviceSet::BUTTON;
		data.code = kesh_encode_source_code(KeshInputDeviceSet::BUTTON, (int64_t)row.button);
		data.name = row.name;
		data.label = row.label;
		data.description = row.description[0] != '\0' ? row.description : nullptr;
		p_keys.register_key(data);
	}
	for (const AxisRow &row : k_axis_rows) {
		KeshKeyData data;
		data.device = KeshKeyDevice::GAMEPAD;
		data.set = KeshInputDeviceSet::AXIS;
		data.code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, row.index);
		data.name = row.name;
		data.label = row.label;
		data.description = row.description;
		data.axis_halves = row.halves;
		p_keys.register_key(data);
	}
}
