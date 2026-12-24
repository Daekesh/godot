// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_virtual_joystick)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/virtual_joystick.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetVirtualJoystick {

// Phase C widget loop (VirtualJoystick, owner ruling 2026-12-24): the mouse legs answer through the silos —
// the arm at the press (base-rect law decides), the tracking on the capture stream, the release as gesture
// tail; touch keeps its own door branch. An arm outside the base rect in FIXED mode is a refusal, not a
// claim, and a canceled hold ends with the released notice but never with a tap or a flick.

static Ref<InputEventMouseButton> mouse_button(MouseButton p_button, const Point2 &p_at, bool p_pressed) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventMouseMotion> mouse_motion(const Point2 &p_at, const Vector2 &p_relative = Vector2(), BitField<MouseButtonMask> p_mask = BitField<MouseButtonMask>()) {
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_relative(p_relative);
	ev->set_velocity(p_relative * 60.0);
	ev->set_button_mask(p_mask);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

// A 200x200 control at (500, 20) with the fixed joystick centered: the base disk is the default-sized
// block about the control center (500+100, 20+100).
static VirtualJoystick *make_pad(Window *p_root, VirtualJoystick::JoystickMode p_mode) {
	VirtualJoystick *vj = memnew(VirtualJoystick);
	vj->set_joystick_mode(p_mode);
	vj->set_position(Point2(500, 20));
	vj->set_size(Vector2(200, 200));
	p_root->add_child(vj);
	MessageQueue::get_singleton()->flush();
	return vj;
}

TEST_CASE("[Kesh][SceneTree][WidgetVirtualJoystick] the mouse holds the fixed pad: arm, track on the stream, release with the vector") {
	Window *root = SceneTree::get_singleton()->get_root();
	VirtualJoystick *vj = make_pad(root, VirtualJoystick::JOYSTICK_FIXED);

	SIGNAL_WATCH(vj, "pressed");
	SIGNAL_WATCH(vj, "released");

	const Point2 center(600, 120);
	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, center, true), root));
	SIGNAL_CHECK("pressed", { {} });

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(center + Vector2(70, 0), Vector2(70, 0), held), root)); // full deflection east on the capture stream
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, center + Vector2(70, 0), false), root));
	Array releases;
	releases.push_back(Array({ Variant(Vector2(1, 0)) })); // single-arg witnesses need an explicit outer Array: a lone braced element copy-constructs flat
	SIGNAL_CHECK("released", releases); // the release carries the last vector

	SIGNAL_UNWATCH(vj, "pressed");
	SIGNAL_UNWATCH(vj, "released");
	memdelete(vj);
}

TEST_CASE("[Kesh][SceneTree][WidgetVirtualJoystick] a fixed-pad press outside the base disk refuses: no claim, no signal") {
	Window *root = SceneTree::get_singleton()->get_root();
	VirtualJoystick *vj = make_pad(root, VirtualJoystick::JOYSTICK_FIXED);

	SIGNAL_WATCH(vj, "pressed");

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(505, 25), true), root)); // inside the control, outside the base rect (MR15)
	SIGNAL_CHECK_FALSE("pressed");
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(505, 25), false), root);

	SIGNAL_UNWATCH(vj, "pressed");
	memdelete(vj);
}

TEST_CASE("[Kesh][SceneTree][WidgetVirtualJoystick] the dynamic pad re-seats its base under the press and owns it") {
	Window *root = SceneTree::get_singleton()->get_root();
	VirtualJoystick *vj = make_pad(root, VirtualJoystick::JOYSTICK_DYNAMIC);

	SIGNAL_WATCH(vj, "pressed");

	const Point2 corner(530, 50);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, corner, true), root));
	SIGNAL_CHECK("pressed", { {} });
	CHECK(vj->get_joystick_position().is_equal_approx(Vector2(30, 30))); // the base re-seated under the press (control-local)

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, corner, false), root);
	SIGNAL_UNWATCH(vj, "pressed");
	memdelete(vj);
}

TEST_CASE("[Kesh][SceneTree][WidgetVirtualJoystick] cancel_hold ends the pad with its released notice and no tap") {
	Window *root = SceneTree::get_singleton()->get_root();
	VirtualJoystick *vj = make_pad(root, VirtualJoystick::JOYSTICK_FIXED);

	SIGNAL_WATCH(vj, "released");
	SIGNAL_WATCH(vj, "tapped");

	const Point2 center(600, 120);
	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, center, true), root));

	vj->cancel_hold(); // the exclusive-arrival cancel

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(center + Vector2(50, 0), Vector2(50, 0), held), root)); // the hold is dead: the motion walks on
	Array cancels;
	cancels.push_back(Array({ Variant(Vector2()) }));
	SIGNAL_CHECK("released", cancels); // the notice fires with the zeroed vector...
	SIGNAL_CHECK_FALSE("tapped"); // ...but a canceled hold never completes as a tap

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, center + Vector2(50, 0), false), root);
	SIGNAL_UNWATCH(vj, "released");
	SIGNAL_UNWATCH(vj, "tapped");
	memdelete(vj);
}

} // namespace TestKeshWidgetVirtualJoystick
