// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_keys)

#include "core/config/engine.h"
#include "core/input/input_enums.h"
#include "core/input/input_event.h"
#include "core/input/kesh_keys.h"
#include "core/object/class_db.h"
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

TEST_CASE("[Kesh][Keys] scripts reach the registry as the KeshKeys singleton")
{
	CHECK(Engine::get_singleton()->has_singleton("KeshKeys"));
	CHECK(Engine::get_singleton()->get_singleton_object("KeshKeys") == KeshKeys::get_singleton());

	// The script door takes ints; every engine code space rides one intact.
	Dictionary a = KeshKeys::get_singleton()->get_key((int)KeshKeyDevice::GAMEPAD, 256);
	CHECK((String)a["name"] == "GAMEPAD_BUTTON_BOTTOM");
	CHECK((String)a["label"] == "A");
	CHECK((int)a["set"] == (int)KeshInputDeviceSet::BUTTON);
	CHECK((int)a["code"] == 256);
	CHECK(((Array)a["axis_halves"]).is_empty()); // Buttons carry no halves
	CHECK(((String)a["description"]).contains("Sony Cross"));

	CHECK(KeshKeys::get_singleton()->get_key((int)KeshKeyDevice::GAMEPAD, 47).is_empty());
	CHECK(!KeshKeys::get_singleton()->is_key_registered((int)KeshKeyDevice::KEYBOARD, 1));
	CHECK(KeshKeys::get_singleton()->is_key_registered((int)KeshKeyDevice::MOUSE, 1));
	CHECK(KeshKeys::get_singleton()->get_key_label((int)KeshKeyDevice::KEYBOARD, (int64_t)Key::A) == "A");
	CHECK(KeshKeys::get_singleton()->get_key_description((int)KeshKeyDevice::KEYBOARD, (int64_t)Key::A) == "");
	CHECK(KeshKeys::get_singleton()->get_keys_for_device((int)KeshKeyDevice::MOUSE).size() == 9);
	CHECK(KeshKeys::get_singleton()->get_keys_in_set((int)KeshKeyDevice::GAMEPAD, (int)KeshInputDeviceSet::AXIS).size() == 10);
	CHECK(KeshKeys::get_singleton()->get_all_keys().size() == KeshKeys::get_singleton()->get_keys().size());

	// The bound names and constants the docs promise.
	CHECK(ClassDB::has_method("KeshKeys", "get_keys"));
	CHECK(ClassDB::has_method("KeshKeys", "get_key"));
	bool ok = false;
	CHECK(ClassDB::get_integer_constant("KeshKeys", "GAMEPAD", &ok) == (int64_t)KeshKeyDevice::GAMEPAD);
	CHECK(ok);
	CHECK(ClassDB::get_integer_constant("KeshKeys", "BUTTON", &ok) == (int64_t)KeshInputDeviceSet::BUTTON);
	CHECK(ok);

	// Virtual registration hides the creation dialog, not .new() itself; a
	// ghost is a private second table - the Engine singleton above is the one
	// every consumer reads.
	Object *ghost = ClassDB::instantiate("KeshKeys");
	CHECK(ghost != nullptr);
	CHECK(ghost != (Object *)KeshKeys::get_singleton());
	memdelete(ghost);
}

TEST_CASE("[Kesh][Keys] an Axis End names its half, and the extent family is exposed whole")
{
	KeshKeys *keys = KeshKeys::get_singleton();
	const int64_t left_y = (int64_t)JoyAxis::LEFT_Y;
	const int64_t up_code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_y, KeshInputAxisExtent::NEGATIVE);
	const int64_t down_code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_y, KeshInputAxisExtent::POSITIVE);

	// The grain reads the way the remap widget reads it: the registered half
	// display, sign-for-sign (LEFT_Y negative is physically Up).
	CHECK(keys->get_key_description((int)KeshKeyDevice::GAMEPAD, up_code) == "Left Stick Up, Joystick 0 Up");
	CHECK(keys->get_key_description((int)KeshKeyDevice::GAMEPAD, down_code) == "Left Stick Down, Joystick 0 Down");
	CHECK(keys->get_key_label((int)KeshKeyDevice::GAMEPAD, up_code) == "Left Stick Up, Joystick 0 Up");

	// The whole-axis doors answer exactly as before: an extent never leaks into
	// the lanes that speak no direction, and the exact-code doors keep their
	// whole-code semantics.
	CHECK(keys->get_key_description((int)KeshKeyDevice::GAMEPAD, left_y) == "Left Stick Y-Axis, Joystick 0 Y-Axis");
	CHECK(keys->is_registered(KeshKeyDevice::GAMEPAD, left_y)); // the whole axis is the registered record
	CHECK(!keys->is_registered(KeshKeyDevice::GAMEPAD, up_code)); // the end itself is not a table entry
	CHECK(keys->get_key((int)KeshKeyDevice::GAMEPAD, up_code).is_empty());

	// A known axis with no registered halves falls back to the base display plus
	// a generic direction word (never Unknown); probed on a ghost table so the
	// Engine singleton's counts stay put.
	Object *probe_obj = ClassDB::instantiate("KeshKeys");
	KeshKeys *probe = Object::cast_to<KeshKeys>(probe_obj);
	REQUIRE(probe != nullptr);
	KeshKeyData probe_axis;
	probe_axis.device = KeshKeyDevice::GAMEPAD;
	probe_axis.set = KeshInputDeviceSet::AXIS;
	probe_axis.code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, 63);
	probe_axis.name = "PROBE_AXIS";
	probe_axis.label = "Probe Axis";
	probe_axis.description = "Probe Axis Description"; // axis_halves stays null: the fallback's fixture
	probe->register_key(probe_axis);
	CHECK(probe->get_key_description((int)KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, 63, KeshInputAxisExtent::NEGATIVE)) == "Probe Axis Description (negative end)");
	CHECK(probe->get_key_label((int)KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, 63, KeshInputAxisExtent::POSITIVE)) == "Probe Axis (positive end)");
	memdelete(probe_obj);

	// An end of an unknown axis stays unknown.
	CHECK(keys->get_key_description((int)KeshKeyDevice::GAMEPAD,
			kesh_encode_source_code(KeshInputDeviceSet::AXIS, 63, KeshInputAxisExtent::NEGATIVE)) == "");

	// The exposure law: the whole family is bound, MAX sentinel included.
	bool ok = false;
	CHECK(ClassDB::get_integer_constant("KeshKeys", "AXIS_EXTENT_FULL", &ok) == (int64_t)KeshInputAxisExtent::FULL);
	CHECK(ok);
	CHECK(ClassDB::get_integer_constant("KeshKeys", "AXIS_EXTENT_POSITIVE", &ok) == (int64_t)KeshInputAxisExtent::POSITIVE);
	CHECK(ok);
	CHECK(ClassDB::get_integer_constant("KeshKeys", "AXIS_EXTENT_NEGATIVE", &ok) == (int64_t)KeshInputAxisExtent::NEGATIVE);
	CHECK(ok);
	CHECK(ClassDB::get_integer_constant("KeshKeys", "AXIS_EXTENT_MAX", &ok) == (int64_t)KeshInputAxisExtent::MAX);
	CHECK(ok);
}

} // namespace TestKeshKeys
