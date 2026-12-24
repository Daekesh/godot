// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_spin_box)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/spin_box.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetSpinBox {

// Phase C widget loop (SpinBox, owner ruling 2026-12-24): the arrows, the drag scrub and the wheel answer
// through the responders (the answer is the consumption); keys belong to the inner LineEdit and ride its
// own pass. The wheel is the walk-behind citizen: it moves the value only while the field is editing.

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

// A 200x40 box at p_at: the arrow strip is the theme-wide block at the right edge, so a point a few
// pixels inside the right border at a quarter height is the up arrow and at three quarters the down one.
static SpinBox *make_spin(Window *p_root, const Point2 &p_at, double p_value = 50) {
	SpinBox *s = memnew(SpinBox);
	s->set_min(0);
	s->set_max(100);
	s->set_step(1);
	s->set_value(p_value);
	s->set_position(p_at);
	s->set_size(Vector2(200, 40));
	p_root->add_child(s);
	MessageQueue::get_singleton()->flush();
	return s;
}

TEST_CASE("[Kesh][SceneTree][WidgetSpinBox] a press on the arrow steps the value, seats field focus, and its release is owned") {
	Window *root = SceneTree::get_singleton()->get_root();
	SpinBox *s = make_spin(root, Point2(300, 20));

	SIGNAL_WATCH(s, "mouse_entered");
	root->push_input(mouse_motion(Point2(300 + 196, 20 + 10)), true); // hover arrives at the up arrow (lane hover truth)
	SIGNAL_CHECK("mouse_entered", { {} });
	SIGNAL_UNWATCH(s, "mouse_entered");

	// The press steps the arrow, focuses the inner field, and is the spin box's to consume (MR15).
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 20 + 10), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 51));
	CHECK(s->get_line_edit()->has_focus());

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 20 + 10), false), root));

	// The released hold is gone: later motion scrubs nothing.
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(300 + 196, 20 + 30), Vector2(0, 20)), root));
	CHECK(Math::is_equal_approx(s->get_value(), 51));

	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetSpinBox] the right button jumps to the extremes and owns the jump") {
	Window *root = SceneTree::get_singleton()->get_root();
	SpinBox *s = make_spin(root, Point2(300, 70));

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(300 + 196, 70 + 10), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 100));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(300 + 196, 70 + 10), false), root);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(300 + 196, 70 + 30), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 0));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(300 + 196, 70 + 30), false), root);

	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetSpinBox] the wheel moves the value only while the field edits; otherwise it walks behind") {
	Window *root = SceneTree::get_singleton()->get_root();
	SpinBox *s = make_spin(root, Point2(300, 120));

	// Not editing: the turn is not the spin box's (MR15) - the walk continues behind.
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(300 + 100, 120 + 20), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 50));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(300 + 100, 120 + 20), false), root);

	// A press seats field focus: now the same turn steps and is owned.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 120 + 10), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 120 + 10), false), root));
	CHECK(s->get_line_edit()->is_editing());

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(300 + 100, 120 + 20), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 50)); // 51 - 1: the wheel answers while editing
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(300 + 100, 120 + 20), false), root);

	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetSpinBox] a held drag on the arrow scrubs the value and the release releases the capture") {
	Window *root = SceneTree::get_singleton()->get_root();
	SpinBox *s = make_spin(root, Point2(300, 170));

	// Press the up arrow (steps once), then break the 2px threshold: the scrub arms and captures the pointer.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 170 + 10), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 51));

	const MouseButtonMask held = MouseButtonMask::LEFT;
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(300 + 196, 170 + 22), Vector2(0, 12), held), root)); // arms the scrub (the mock DS never echoes mouse mode, so the scrub itself witnesses the capture)

	// The scrub speaks through the capture stream: downward drags count down.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(300 + 196, 170 + 34), Vector2(0, 12), held), root));
	CHECK(s->get_value() < 51.0);
	const double scrubbed = s->get_value();

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 170 + 34), false), root)); // the release retires the scrub and its capture

	// The released hold is gone: later held motion scrubs nothing.
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(300 + 196, 170 + 2), Vector2(0, -30), held), root));
	CHECK(Math::is_equal_approx(s->get_value(), scrubbed));

	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetSpinBox] cancel_hold retires the spin hold silently") {
	Window *root = SceneTree::get_singleton()->get_root();
	SpinBox *s = make_spin(root, Point2(300, 220));

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 220 + 10), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 51));
	const MouseButtonMask held = MouseButtonMask::LEFT;
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(300 + 196, 220 + 22), Vector2(0, 12), held), root)); // arms the scrub

	s->cancel_hold(); // the exclusive-arrival cancel

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(300 + 196, 220 + 34), Vector2(0, 12), held), root)); // the hold is dead: the motion walks on
	CHECK(Math::is_equal_approx(s->get_value(), 51));
	CHECK(Input::get_singleton()->get_mouse_mode() != Input::MouseMode::MOUSE_MODE_CAPTURED);

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 220 + 34), false), root);
	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetSpinBox] an uneditable spin box answers no mouse button at all") {
	Window *root = SceneTree::get_singleton()->get_root();
	SpinBox *s = make_spin(root, Point2(300, 270));
	s->set_editable(false);

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 270 + 10), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 50));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(300 + 196, 270 + 10), false), root);

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(300 + 100, 270 + 20), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 50));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(300 + 100, 270 + 20), false), root);

	memdelete(s);
}

} // namespace TestKeshWidgetSpinBox
