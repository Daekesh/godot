// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_keys)

#include "core/input/input_enums.h"
#include "core/input/input_event.h"
#include "core/input/kesh_keys.h"
#include "core/os/keyboard.h"

namespace {

Ref<InputEventJoypadButton> pad_button_event(int p_button) {
	Ref<InputEventJoypadButton> event;
	event.instantiate();
	event->set_button_index(static_cast<JoyButton>(p_button));
	return event;
}

Ref<InputEventJoypadMotion> pad_motion_event(int p_axis, float p_value) {
	Ref<InputEventJoypadMotion> event;
	event.instantiate();
	event->set_axis(static_cast<JoyAxis>(p_axis));
	event->set_axis_value(p_value);
	return event;
}

} // namespace

namespace TestKeshKeys {

TEST_CASE("[Kesh][Keys] gamepad codes answer from the registry with their vendor mirrors")
{
	KeshKeys *keys = KeshKeys::get_singleton();

	const KeshKeyData *a = keys->find(KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::BUTTON, (int64_t)JoyButton::A));
	// The collision that the Index Set law killed: A and LEFT_X coexist.
	const KeshKeyData *left_x = keys->find(KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, (int64_t)JoyAxis::LEFT_X));
	CHECK(a != nullptr);
	CHECK(left_x != nullptr);
	CHECK(String(a->name) == "GAMEPAD_BUTTON_BOTTOM");
	CHECK(String(a->label) == "A");
	CHECK(String(a->description) == "Bottom Action, Sony Cross, Xbox A, Nintendo B");
	CHECK(String(left_x->description) == "Left Stick X-Axis, Joystick 0 X-Axis");
	CHECK(a->code != left_x->code);

	// The remap widget's direction reads ride the same record.
	CHECK(String(left_x->axis_halves[0]) == "Left Stick Left, Joystick 0 Left");
	CHECK(String(left_x->axis_halves[1]) == "Left Stick Right, Joystick 0 Right");
	const KeshKeyData *trigger_l = keys->find(KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, (int64_t)JoyAxis::TRIGGER_LEFT));
	CHECK(String(trigger_l->axis_halves[1]) == "Left Trigger, Sony L2, Xbox LT, Joystick 2 Right");
	CHECK(a->axis_halves == nullptr); // Buttons carry no halves

	// Hardware beyond the described table falls through to the consumers.
	CHECK(keys->find(KeshKeyDevice::GAMEPAD,
			  kesh_encode_source_code(KeshInputDeviceSet::BUTTON, (int64_t)JoyButton::MAX - 1)) == nullptr);
	CHECK(keys->find(KeshKeyDevice::GAMEPAD, 47) == nullptr);

	CHECK(keys->get_key_count(KeshKeyDevice::GAMEPAD) == 26 + 10);
	CHECK(keys->get_keys(KeshKeyDevice::GAMEPAD, KeshInputDeviceSet::BUTTON).size() == 26);
	CHECK(keys->get_keys(KeshKeyDevice::GAMEPAD, KeshInputDeviceSet::AXIS).size() == 10);
}

TEST_CASE("[Kesh][Keys] keyboard registry entries spell exactly what the legacy helpers spelled")
{
	KeshKeys *keys = KeshKeys::get_singleton();

	for (const KeshKeyData *key : keys->get_keys(KeshKeyDevice::KEYBOARD)) {
		// UNKNOWN is code 0, which the legacy helper answers as the empty
		// modifier join before the table is ever consulted.
		if ((Key)key->code == Key::UNKNOWN) {
			continue;
		}
		CHECK(keycode_get_string((Key)key->code) == String(key->label));
	}

	CHECK(keycode_get_string(Key::A) == "A");
	CHECK(keycode_get_string(Key::KP_ENTER) == "Kp Enter");
	CHECK(keycode_get_string(Key::CTRL) == "Ctrl");
	CHECK(keycode_get_string((Key)((int)Key::CTRL | (int)KeyModifierMask::SHIFT)) == "Shift+Ctrl");

	// The parse lane: first spelling, then the aliases upstream deduplicated.
	CHECK(find_keycode("Escape") == Key::ESCAPE);
	CHECK(find_keycode("Kp Enter") == Key::KP_ENTER);
	CHECK(find_keycode("option") == Key::ALT);
	CHECK(find_keycode("meta") == Key::META);
	CHECK(find_keycode("NotAKeyAtAll") == Key::NONE);
	CHECK(find_keycode("Ctrl+A") == (Key)((int)Key::A | (int)KeyModifierMask::CTRL));

	// The enumeration lane the editor dialog rides.
	CHECK(keycode_get_count() == keys->get_key_count(KeshKeyDevice::KEYBOARD));
	for (int i = 0; i < keycode_get_count(); i++) {
		const KeshKeyData *key = keys->get_key_by_index(KeshKeyDevice::KEYBOARD, i);
		CHECK(key != nullptr);
		CHECK(keycode_get_value_by_index(i) == (int)key->code);
		CHECK(String(keycode_get_name_by_index(i)) == String(key->label));
	}
}

TEST_CASE("[Kesh][Keys] pad as_text speaks the upstream strings through the registry")
{
	CHECK(pad_button_event((int)JoyButton::A)->as_text() ==
			"Joypad Button 0 (Bottom Action, Sony Cross, Xbox A, Nintendo B)");
	CHECK(pad_button_event(99)->as_text() == "Joypad Button 99");
	CHECK(pad_button_event((int)JoyButton::TOUCHPAD)->as_text() == "Joypad Button 20 (PS4/5 Touchpad)");
	CHECK(pad_motion_event((int)JoyAxis::TRIGGER_LEFT, 0.5f)->as_text() ==
			"Joypad Motion on Axis 4 (Joystick 2 X-Axis, Left Trigger, Sony L2, Xbox LT) with Value 0.50");
	// set_axis accepts JoyAxis::MAX itself but no table row covers it - the
	// one axis value whose description genuinely falls back.
	CHECK(pad_motion_event((int)JoyAxis::MAX, 0.0f)->as_text() ==
			"Joypad Motion on Axis 10 (Unknown Joypad Axis) with Value 0.00");
}

TEST_CASE("[Kesh][Keys] keyboard, mouse and gamepad keep separate code spaces")
{
	KeshKeys *keys = KeshKeys::get_singleton();

	// Code 1 exists on all three devices and none of them is another's.
	CHECK(keys->is_registered(KeshKeyDevice::MOUSE, (int64_t)MouseButton::RIGHT));
	CHECK(keys->is_registered(KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, 1)));
	CHECK(!keys->is_registered(KeshKeyDevice::KEYBOARD, 1));
	CHECK(keys->get_key_count(KeshKeyDevice::MOUSE) == 9);

	const KeshKeyData *mouse_left = keys->find(KeshKeyDevice::MOUSE, (int64_t)MouseButton::LEFT);
	CHECK(mouse_left != nullptr);
	CHECK(String(mouse_left->name) == "MOUSE_BUTTON_LEFT");
	// A gamepad BUTTON-set index beyond the described table is nobody's:
	// codes 256..281 are Buttons 0..25, and MOUSE's button 1 stays MOUSE's.
	CHECK(keys->find(KeshKeyDevice::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 27)) == nullptr);

	CHECK(keys->get_keys().size() == keys->get_key_count(KeshKeyDevice::KEYBOARD) +
											 keys->get_key_count(KeshKeyDevice::MOUSE) +
											 keys->get_key_count(KeshKeyDevice::GAMEPAD));
}

} // namespace TestKeshKeys
