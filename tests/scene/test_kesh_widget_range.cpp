// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_range)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/scroll_bar.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/slider.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetRange {

// Phase C widget loop, first trio (Range/Slider/ScrollBar, owner ruling 2026-12-24): the class answers
// mouse families through the responders (the answer is the consumption), keys through the door (accept
// marks it), the grab rides the capture stream past the rect, hover truth comes from the lane, and a
// canceled hold dies silently without activation.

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

static Ref<InputEventMouseMotion> mouse_motion(const Point2 &p_at) {
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventKey> key(Key p_key, bool p_pressed) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_pressed(p_pressed);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static HSlider *make_slider(Window *p_root, const Point2 &p_at) {
	HSlider *s = memnew(HSlider);
	s->set_min(0);
	s->set_max(10);
	s->set_step(1);
	s->set_position(p_at);
	s->set_size(Vector2(100, 20));
	p_root->add_child(s);
	MessageQueue::get_singleton()->flush();
	return s;
}

static VScrollBar *make_bar(Window *p_root, const Point2 &p_at, double p_page = 20) {
	VScrollBar *b = memnew(VScrollBar);
	b->set_min(0);
	b->set_max(100);
	b->set_page(p_page);
	b->set_step(1);
	b->set_position(p_at);
	b->set_size(Vector2(20, 200));
	p_root->add_child(b);
	MessageQueue::get_singleton()->flush();
	return b;
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] a click into the slider moves the grabber, consumes, and seats focus") {
	Window *root = SceneTree::get_singleton()->get_root();
	HSlider *s = make_slider(root, Point2(200, 20));

	SIGNAL_WATCH(s, "drag_started");
	SIGNAL_WATCH(s, "drag_ended");
	SIGNAL_WATCH(s, "mouse_entered");

	root->push_input(mouse_motion(Point2(250, 30)), true); // the cursor arrives: hover truth for the highlight (lane producer)
	SIGNAL_CHECK("mouse_entered", { {} });

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(230, 30), true), root));
	SIGNAL_CHECK("drag_started", { {} });
	CHECK(s->get_value() > 0.0); // the click positioned the grabber
	CHECK(s->has_focus());       // the click-focus law seats the widget (MR12)

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(280, 30)), root)); // the capture stream rides the pairing
	CHECK(s->get_value() > 0.0);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(280, 30), false), root));
	SIGNAL_CHECK("drag_ended", { { true } }); // the release ends the hold through the pairing

	// The released hold is gone: later motion moves nothing.
	const double settled = s->get_value();
	Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(210, 30)), root);
	CHECK(Math::is_equal_approx(s->get_value(), settled));

	SIGNAL_UNWATCH(s, "drag_started");
	SIGNAL_UNWATCH(s, "drag_ended");
	SIGNAL_UNWATCH(s, "mouse_entered");
	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] the wheel steps a scrollable slider; a plain one lets it walk behind") {
	Window *root = SceneTree::get_singleton()->get_root();

	HSlider *s = make_slider(root, Point2(200, 60));
	s->set_value(5);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(250, 70), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 6));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(250, 70), false), root); // the wheel release answers nothing
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(250, 70), true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 5));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(250, 70), false), root);
	memdelete(s);

	HSlider *plain = make_slider(root, Point2(200, 90));
	plain->set_scrollable(false);
	plain->set_value(5);
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(250, 100), true), root)); // not the slider's: the walk continues behind (MR15)
	CHECK(Math::is_equal_approx(plain->get_value(), 5));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(250, 100), false), root);
	memdelete(plain);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] arrows step the focused slider at its door; home and end jump") {
	Window *root = SceneTree::get_singleton()->get_root();
	HSlider *s = make_slider(root, Point2(200, 120));
	s->grab_focus();
	s->set_value(5);

	Input *in = Input::get_singleton();
	CHECK(in->dispatch_routing_pass(key(Key::LEFT, true), root)); // the door answered and marked it: the pass consumed (MR14)
	CHECK(Math::is_equal_approx(s->get_value(), 4));
	in->dispatch_routing_pass(key(Key::LEFT, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::RIGHT, true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 5));
	in->dispatch_routing_pass(key(Key::RIGHT, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::HOME, true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 0));
	in->dispatch_routing_pass(key(Key::HOME, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::END, true), root));
	CHECK(Math::is_equal_approx(s->get_value(), 10));
	in->dispatch_routing_pass(key(Key::END, false), root);

	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] cancel_hold retires the grabbed slider silently") {
	Window *root = SceneTree::get_singleton()->get_root();
	HSlider *s = make_slider(root, Point2(200, 150));

	SIGNAL_WATCH(s, "drag_ended");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(230, 160), true), root));
	const double pressed_value = s->get_value();

	s->cancel_hold(); // the exclusive-arrival cancel: the hold dies as if released outside, no activation follows
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(290, 160)), root)); // no grab: the motion is not the slider's to translate
	CHECK(Math::is_equal_approx(s->get_value(), pressed_value));
	SIGNAL_CHECK_FALSE("drag_ended"); // no drag-ended follows a canceled hold

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(290, 160), false), root);
	SIGNAL_UNWATCH(s, "drag_ended");
	memdelete(s);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] the scrollbar drags its grabber and pages on a range click") {
	Window *root = SceneTree::get_singleton()->get_root();
	VScrollBar *b = make_bar(root, Point2(320, 20));

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(330, 30), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(330, 180)), root)); // the grabber rides the stream
	const double dragged = b->get_value();
	CHECK(dragged > 0.0);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(330, 180), false), root));

	// A click on the range pages the bar (upstream's own click law, now consumed by answer).
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(330, 195), true), root));
	CHECK(b->get_value() >= dragged);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(330, 195), false), root));

	memdelete(b);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] the scrollbar scrolls on wheel and answers arrows at its door") {
	Window *root = SceneTree::get_singleton()->get_root();
	VScrollBar *b = make_bar(root, Point2(360, 20), 8); // page 8: the wheel turn is exactly one step, so the witness asserts exact arithmetic

	Input *in = Input::get_singleton();
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(370, 100), true), root));
	CHECK(b->get_value() > 0.0);
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(370, 100), false), root);
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(370, 100), true), root));
	CHECK(Math::is_equal_approx(b->get_value(), 0));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(370, 100), false), root);

	b->set_focus_mode(Control::FOCUS_ALL); // focus_by_default is off for game scrollbars: the witness asks for focus
	b->grab_focus();
	b->set_value(50);
	CHECK(in->dispatch_routing_pass(key(Key::UP, true), root)); // the door answered and marked it: the pass consumed
	CHECK(Math::is_equal_approx(b->get_value(), 49));
	in->dispatch_routing_pass(key(Key::UP, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::END, true), root));
	CHECK(Math::is_equal_approx(b->get_value(), b->get_max() - b->get_page())); // Range's page law (allow_greater false): the scrollable ceiling is max - page
	in->dispatch_routing_pass(key(Key::END, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::HOME, true), root));
	CHECK(Math::is_equal_approx(b->get_value(), 0));
	in->dispatch_routing_pass(key(Key::HOME, false), root);

	memdelete(b);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] cancel_hold releases the scrollbar grabber silently") {
	Window *root = SceneTree::get_singleton()->get_root();
	VScrollBar *b = make_bar(root, Point2(400, 20));

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(410, 30), true), root));
	b->cancel_hold();

	const double held = b->get_value();
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(410, 190)), root)); // no drag: the hilite motion walks on
	CHECK(Math::is_equal_approx(b->get_value(), held));

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(410, 190), false), root);
	memdelete(b);
}

TEST_CASE("[Kesh][SceneTree][WidgetRange] the scroll container scrolls on wheel and lets a dead-end turn walk behind") {
	Window *root = SceneTree::get_singleton()->get_root();

	ScrollContainer *sc = memnew(ScrollContainer);
	sc->set_position(Point2(500, 20));
	sc->set_size(Vector2(100, 100));
	Control *content = memnew(Control);
	content->set_mouse_filter(Control::MOUSE_FILTER_PASS); // a STOP leaf would stop the wheel walk before the container - upstream's own boundary law (test_range pitfall), so the content lets events through
	content->set_custom_minimum_size(Vector2(90, 400)); // the container scrolls what its content demands at minimum: a plain Control's set size alone says nothing to it
	sc->add_child(content);
	content->set_size(Vector2(90, 400));
	root->add_child(sc);
	MessageQueue::get_singleton()->flush();

	VScrollBar *bar = Object::cast_to<VScrollBar>(sc->get_v_scroll_bar());
	CHECK(bar != nullptr);
	CHECK(bar->get_max() > 0.0); // the layout law beneath the lane law: an unmeasured container has nothing to scroll
	CHECK(bar->is_visible());

	Input *in = Input::get_singleton();
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(540, 60), true), root));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(540, 60), false), root);
	CHECK(bar->get_value() > 0.0);

	bar->set_value(bar->get_max()); // park at the bottom: the next turn moves nothing and is not the container's to consume
	CHECK_FALSE(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(540, 60), true), root));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(540, 60), false), root);

	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(540, 60), true), root));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(540, 60), false), root);
	CHECK(bar->get_value() < bar->get_max());

	memdelete(sc);
}

} // namespace TestKeshWidgetRange
