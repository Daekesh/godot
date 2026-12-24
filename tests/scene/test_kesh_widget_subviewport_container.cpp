// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_subviewport_container)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/button.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/subviewport_container.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetSVC {

// Phase C widget loop (SubViewportContainer, owner ruling 2026-12-24): the container is a forwarder, not a
// consumer - position-carrying pointer events it is offered go to the inner SubViewport (4.8 forwarding law),
// hover truth descends through it, and a forwarding that the inside consumed is the container's to claim.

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

// The shared fixture: a 100x100 container at (400, 20) over a same-sized SubViewport holding a Button
// at (10, 10, 80, 40) - the button's outer rect in base coordinates is (410..490, 30..70).
static SubViewportContainer *make_svc(Window *p_root, SubViewport **r_sv, Button **r_button) {
	SubViewportContainer *svc = memnew(SubViewportContainer);
	svc->set_position(Point2(400, 20));
	svc->set_size(Vector2(100, 100));
	p_root->add_child(svc);

	SubViewport *sv = memnew(SubViewport);
	sv->set_size(Vector2i(100, 100));
	svc->add_child(sv);

	Button *b = memnew(Button);
	b->set_text("");
	b->set_position(Point2(10, 10));
	b->set_size(Vector2(80, 40));
	sv->add_child(b);

	MessageQueue::get_singleton()->flush();
	*r_sv = sv;
	*r_button = b;
	return svc;
}

TEST_CASE("[Kesh][SceneTree][WidgetSVC] a click on the container drives the button inside") {
	Window *root = SceneTree::get_singleton()->get_root();
	SubViewport *sv = nullptr;
	Button *b = nullptr;
	SubViewportContainer *svc = make_svc(root, &sv, &b);

	SIGNAL_WATCH(b, "mouse_entered");
	root->push_input(mouse_motion(Point2(450, 50)), true); // the cursor arrives first: hover descends and seats the inner hovering state (push-input's hop; a dispatched click alone carries no hover, as elsewhere)
	SIGNAL_CHECK("mouse_entered", { {} });
	SIGNAL_UNWATCH(b, "mouse_entered");

	SIGNAL_WATCH(b, "pressed");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(450, 50), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(450, 50), false), root));
	SIGNAL_CHECK("pressed", { {} }); // the press/release pair reached the inner button through the forwarding

	SIGNAL_UNWATCH(b, "pressed");
	memdelete(svc);
}

TEST_CASE("[Kesh][SceneTree][WidgetSVC] hover truth descends through the container") {
	Window *root = SceneTree::get_singleton()->get_root();
	SubViewport *sv = nullptr;
	Button *b = nullptr;
	SubViewportContainer *svc = make_svc(root, &sv, &b);

	SIGNAL_WATCH(b, "mouse_entered");
	root->push_input(mouse_motion(Point2(450, 50)), true); // the hover hop recurses into the inner viewport
	SIGNAL_CHECK("mouse_entered", { {} });
	SIGNAL_UNWATCH(b, "mouse_entered");

	SIGNAL_WATCH(b, "mouse_exited");
	root->push_input(mouse_motion(Point2(450, 150)), true); // out of the container: the inner hover dies
	SIGNAL_CHECK("mouse_exited", { {} });
	SIGNAL_UNWATCH(b, "mouse_exited");

	memdelete(svc);
}

TEST_CASE("[Kesh][SceneTree][WidgetSVC] the wheel scrolls a container living inside") {
	Window *root = SceneTree::get_singleton()->get_root();
	SubViewport *sv = nullptr;
	Button *b = nullptr;
	SubViewportContainer *svc = make_svc(root, &sv, &b);
	b->set_mouse_filter(Control::MOUSE_FILTER_IGNORE); // a STOP leaf over the scroll area would answer the turn itself

	ScrollContainer *inner = memnew(ScrollContainer);
	inner->set_position(Point2(10, 10));
	inner->set_size(Vector2(80, 80));
	Control *content = memnew(Control);
	content->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	content->set_custom_minimum_size(Vector2(70, 400));
	inner->add_child(content);
	content->set_size(Vector2(70, 400));
	sv->add_child(inner);
	MessageQueue::get_singleton()->flush();

	VScrollBar *bar = Object::cast_to<VScrollBar>(inner->get_v_scroll_bar());
	CHECK(bar != nullptr);
	CHECK(bar->get_max() > 0.0);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(450, 50), true), root));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(450, 50), false), root);
	CHECK(bar->get_value() > 0.0); // the turn scrolled inside: the container forwarded it

	memdelete(svc);
}

TEST_CASE("[Kesh][SceneTree][WidgetSVC] a hold begun inside dies when released outside the button but still lands") {
	Window *root = SceneTree::get_singleton()->get_root();
	SubViewport *sv = nullptr;
	Button *b = nullptr;
	SubViewportContainer *svc = make_svc(root, &sv, &b);

	SIGNAL_WATCH(b, "pressed");

	root->push_input(mouse_motion(Point2(450, 50)), true); // hover first: the press arms inside the button
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(450, 50), true), root);
	root->push_input(mouse_motion(Point2(450, 90)), true); // still inside the container, off the button
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(450, 90), false), root);

	SIGNAL_CHECK_FALSE("pressed"); // the release outside the button retires the hold without activation
	SIGNAL_UNWATCH(b, "pressed");
	memdelete(svc);
}

} // namespace TestKeshWidgetSVC
