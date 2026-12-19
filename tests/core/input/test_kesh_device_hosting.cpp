// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// Connection seam: Input hosts the registry, stamps arrival ids, and drives
// the registry + its lifecycle signals through the legacy joypad funnel.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_device_hosting)

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/input/kesh_device_registry.h"
#include "core/object/message_queue.h"
#include "core/variant/array.h"
#include "tests/signal_watcher.h"

namespace TestKeshDeviceHosting {

TEST_CASE("[Kesh][SceneTree][Input] device registry is hosted on the Input singleton") {
	Input *input = Input::get_singleton();
	REQUIRE(input != nullptr);

	Ref<KeshDeviceInstance> kb = input->get_device_registry().get_keyboard_mouse();
	REQUIRE(kb.is_valid());
	CHECK(kb == input->get_keyboard_mouse_instance());
	CHECK(input->get_device_instance(KeshDeviceRegistry::KB_MOUSE_ID) == kb);
	CHECK(input->get_device_instance(16).is_null()); // raw ids are dead for lookups
	CHECK(input->get_device_instance(32).is_null());

	CHECK(input->get_connected_device_instances(KeshDeviceType::KEYBOARD_MOUSE).size() == 1);
	CHECK(input->get_connected_device_instances(KeshDeviceType::GAMEPAD).is_empty());
}

TEST_CASE("[Kesh][SceneTree][Input] stamping maps raw arrival ids to instance ids") {
	Input *input = Input::get_singleton();

	Ref<InputEventKey> key;
	key.instantiate();
	REQUIRE(key->get_device() == InputEvent::DEVICE_ID_KEYBOARD);
	input->stamp_game_device(key);
	CHECK(key->get_device() == InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);

	Ref<InputEventMouseButton> button;
	button.instantiate();
	REQUIRE(button->get_device() == InputEvent::DEVICE_ID_MOUSE);
	input->stamp_game_device(button);
	CHECK(button->get_device() == InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);

	Ref<InputEventScreenTouch> touch;
	touch.instantiate();
	touch->set_device(InputEvent::DEVICE_ID_EMULATION); // mouse-derived emulated touch
	input->stamp_game_device(touch);
	CHECK(touch->get_device() == InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);

	Ref<InputEventJoypadButton> pad;
	pad.instantiate();
	pad->set_device(3); // pad slots already ARE registry ids - untouched
	input->stamp_game_device(pad);
	CHECK(pad->get_device() == 3);

	Ref<InputEventKey> internal;
	internal.instantiate();
	internal->set_device(InputEvent::DEVICE_ID_INTERNAL); // internal never routes
	input->stamp_game_device(internal);
	CHECK(internal->get_device() == InputEvent::DEVICE_ID_INTERNAL);

	Ref<InputEventKey> reserved;
	reserved.instantiate();
	reserved->set_device(17); // reserved future-keyboard range passes through
	input->stamp_game_device(reserved);
	CHECK(reserved->get_device() == 17);

	input->stamp_game_device(Ref<InputEvent>()); // null event: no crash
}

static void flush_lifecycle() {
	MessageQueue::get_singleton()->flush(); // the funnel's deferred emit_signal
	MessageQueue::get_singleton()->flush(); // the deferred lifecycle slot it triggers
}

TEST_CASE("[Kesh][SceneTree][Input] joypad funnel drives registry lifecycle with signals") {
	Input *input = Input::get_singleton();
	SIGNAL_WATCH(input, KeshInputSignal::device_connected());
	SIGNAL_WATCH(input, KeshInputSignal::device_disconnected());

	input->joy_connection_changed(3, true, "Funnel Pad", "", Dictionary());
	flush_lifecycle();

	Ref<KeshDeviceInstance> pad = input->get_device_instance(3);
	REQUIRE(pad.is_valid());
	CHECK(pad->get_device_type() == KeshDeviceType::GAMEPAD);
	CHECK(pad->get_description() == "Funnel Pad");
	// SIGNAL_CHECK args are a vector of emissions; build imperatively -
	// brace-init flattens the nesting into a single object Variant.
	Array connected_arg;
	connected_arg.push_back(Variant(pad.ptr()));
	Array connected_args;
	connected_args.push_back(Variant(connected_arg));
	SIGNAL_CHECK(KeshInputSignal::device_connected(), connected_args);
	CHECK(input->get_connected_device_instances(KeshDeviceType::GAMEPAD).size() == 1);

	input->joy_connection_changed(3, false, "", "", Dictionary());
	flush_lifecycle();

	CHECK_FALSE(pad->is_connected_to_host()); // departed instance state
	CHECK(input->get_device_instance(3).is_null());
	Array disconnected_arg;
	disconnected_arg.push_back(Variant(pad.ptr()));
	Array disconnected_args;
	disconnected_args.push_back(Variant(disconnected_arg));
	SIGNAL_CHECK(KeshInputSignal::device_disconnected(), disconnected_args);

	// Replug: same slot id, new object, signal again.
	input->joy_connection_changed(3, true, "Funnel Pad 2", "", Dictionary());
	flush_lifecycle();
	Ref<KeshDeviceInstance> replug = input->get_device_instance(3);
	REQUIRE(replug.is_valid());
	CHECK(replug != pad);
	CHECK(replug->get_id() == 3);
	Array replug_arg;
	replug_arg.push_back(Variant(replug.ptr()));
	Array replug_args;
	replug_args.push_back(Variant(replug_arg));
	SIGNAL_CHECK(KeshInputSignal::device_connected(), replug_args);

	// Leave the shared singleton clean for other suites.
	input->joy_connection_changed(3, false, "", "", Dictionary());
	flush_lifecycle();
	CHECK(input->get_device_instance(3).is_null());

	SIGNAL_UNWATCH(input, KeshInputSignal::device_connected());
	SIGNAL_UNWATCH(input, KeshInputSignal::device_disconnected());
}

TEST_CASE("[Kesh][SceneTree][InputMap] composite id matches keyboard and mouse bindings") {
	InputMap *map = InputMap::get_singleton();
	REQUIRE(map != nullptr);

	Ref<InputEventKey> keyboard_binding;
	keyboard_binding.instantiate();
	keyboard_binding->set_keycode(Key::F24);
	keyboard_binding->set_device(InputEvent::DEVICE_ID_KEYBOARD);
	map->add_action("kesh_gate_keyboard_binding");
	map->action_add_event("kesh_gate_keyboard_binding", keyboard_binding);

	Ref<InputEventKey> composite_binding;
	composite_binding.instantiate();
	composite_binding->set_keycode(Key::F24);
	composite_binding->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	map->add_action("kesh_gate_composite_binding");
	map->action_add_event("kesh_gate_composite_binding", composite_binding);

	Ref<InputEventKey> wildcard_binding;
	wildcard_binding.instantiate();
	wildcard_binding->set_keycode(Key::F24);
	wildcard_binding->set_device(InputMap::ALL_DEVICES);
	map->add_action("kesh_gate_wildcard_binding");
	map->action_add_event("kesh_gate_wildcard_binding", wildcard_binding);

	Ref<InputEventKey> stamped;
	stamped.instantiate();
	stamped->set_keycode(Key::F24);
	stamped->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE); // as a game window delivers it
	CHECK(map->event_is_action(stamped, "kesh_gate_keyboard_binding", false)); // stamped event keeps raw-id bindings - ui_* must survive stamping
	CHECK(map->event_is_action(stamped, "kesh_gate_composite_binding", false));
	CHECK(map->event_is_action(stamped, "kesh_gate_wildcard_binding", false));

	Ref<InputEventKey> raw;
	raw.instantiate();
	raw->set_keycode(Key::F24); // the InputEventKey ctor stamps device 16
	CHECK(map->event_is_action(raw, "kesh_gate_keyboard_binding", false));
	CHECK(map->event_is_action(raw, "kesh_gate_composite_binding", false)); // symmetric: raw ids still reach composite bindings

	Ref<InputEventKey> reserved;
	reserved.instantiate();
	reserved->set_keycode(Key::F24);
	reserved->set_device(17); // reserved range is NOT the composite (and dodges the legacy 0 -> 16 binding normalisation)
	CHECK_FALSE(map->event_is_action(reserved, "kesh_gate_keyboard_binding", false));
	CHECK_FALSE(map->event_is_action(reserved, "kesh_gate_composite_binding", false));
	CHECK(map->event_is_action(reserved, "kesh_gate_wildcard_binding", false)); // wildcard behaviour unchanged

	map->erase_action("kesh_gate_keyboard_binding");
	map->erase_action("kesh_gate_composite_binding");
	map->erase_action("kesh_gate_wildcard_binding");
}

} // namespace TestKeshDeviceHosting
