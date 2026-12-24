// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_menu_bar)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/menu_bar.h"
#include "scene/gui/popup_menu.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshWidgetMenuBar {

// Phase C widget loop, MenuBar (owner ruling 2026-12-24): a press on a title opens that menu and answers, the
// release is the gesture's tail, hover tracking repaints without consuming, and a press between the titles
// walks on behind the bar (MR15).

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
	ev->set_relative(Point2(1, 1));
	ev->set_velocity(Point2(1, 1));
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static PopupMenu *add_title(MenuBar *p_bar, const String &p_title) {
	PopupMenu *pm = memnew(PopupMenu);
	pm->set_title(p_title);
	pm->add_item(p_title + " entry");
	p_bar->add_child(pm); // the bar adopts its popup-children directly (this fork has no add_popup)
	return pm;
}

TEST_CASE("[Kesh][SceneTree][WidgetMenuBar] a click on a title opens its menu and answers") {
	Window *root = SceneTree::get_singleton()->get_root();
	MenuBar *bar = memnew(MenuBar);
	bar->set_size(Vector2(300, 24));
	PopupMenu *alpha = add_title(bar, "Alpha");
	add_title(bar, "Beta");
	root->add_child(bar);
	MessageQueue::get_singleton()->flush();
	CHECK(alpha->get_item_count() == 1); // the bar adopted its popup

	Input *in = Input::get_singleton();
	const Point2 title(10, 12);
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, title, true), root)); // the bar opened a popup: the answer is the consumption
	MessageQueue::get_singleton()->flush();
	CHECK(alpha->is_visible());
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, title, false), root)); // the release is the gesture's tail (both-edges law)

	alpha->hide();
	root->remove_child(bar);
	memdelete(bar);
}

TEST_CASE("[Kesh][SceneTree][WidgetMenuBar] a press between the titles walks on behind the bar") {
	Window *root = SceneTree::get_singleton()->get_root();
	MenuBar *bar = memnew(MenuBar);
	bar->set_size(Vector2(300, 24));
	add_title(bar, "Alpha");
	root->add_child(bar);
	MessageQueue::get_singleton()->flush();

	Input *in = Input::get_singleton();
	const Point2 empty_face(290, 12); // past the one title, on the bar's own dead face
	CHECK_FALSE(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, empty_face, true), root)); // MR15: a press the bar does not speak is nobody's click
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, empty_face, false), root);

	root->remove_child(bar);
	memdelete(bar);
}

TEST_CASE("[Kesh][SceneTree][WidgetMenuBar] hover tracking consumes nothing") {
	Window *root = SceneTree::get_singleton()->get_root();
	MenuBar *bar = memnew(MenuBar);
	bar->set_size(Vector2(300, 24));
	add_title(bar, "Alpha");
	root->add_child(bar);
	MessageQueue::get_singleton()->flush();

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(10, 12)), root)); // the bar repaints its selection: motion is not consumption (MR15)

	root->remove_child(bar);
	memdelete(bar);
}

} // namespace TestKeshWidgetMenuBar
