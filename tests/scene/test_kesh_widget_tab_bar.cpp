// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_tab_bar)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/tab_bar.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetTabBar {

// Phase C widget loop, TabBar (owner ruling 2026-12-24): the tab face answers clicks through the responder
// (the answer is the consumption), the nav verbs answer at the door (accept marks them), hover motion
// repaints without consuming, and the empty bar face plus a dead-end wheel turn walk on.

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

static Ref<InputEventKey> key(Key p_key, bool p_pressed) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_pressed(p_pressed);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static TabBar *make_tabs(Window *p_root, int p_count) {
	TabBar *bar = memnew(TabBar);
	bar->set_position(Point2(800, 20));
	bar->set_size(Vector2(300, 40));
	for (int i = 0; i < p_count; i++) {
		bar->add_tab(vformat("Tab %d", i));
	}
	p_root->add_child(bar);
	MessageQueue::get_singleton()->flush();
	return bar;
}

static Point2 tab_center(TabBar *p_bar, int p_idx) {
	const Rect2 r = p_bar->get_tab_rect(p_idx);
	return r.position + r.size * 0.5 + Point2(p_bar->get_position());
}

TEST_CASE("[Kesh][SceneTree][WidgetTabBar] a click selects its tab, consumes, and fires tab_clicked") {
	Window *root = SceneTree::get_singleton()->get_root();
	TabBar *bar = make_tabs(root, 3);
	CHECK(bar->get_tab_rect(1).position.x > bar->get_tab_rect(0).position.x); // the bar has shaped its tabs: the lane can aim at them

	SIGNAL_WATCH(bar, "tab_clicked");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, tab_center(bar, 1), true), root));
	SIGNAL_CHECK("tab_clicked", { { 1 } });
	CHECK(bar->get_current_tab() == 1);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, tab_center(bar, 1), false), root)); // the release is the tail of the bar's gesture

	SIGNAL_UNWATCH(bar, "tab_clicked");
	memdelete(bar);
}

TEST_CASE("[Kesh][SceneTree][WidgetTabBar] a right click marks its tab and is the bar's own") {
	Window *root = SceneTree::get_singleton()->get_root();
	TabBar *bar = make_tabs(root, 3);
	const int before = bar->get_current_tab();

	SIGNAL_WATCH(bar, "tab_rmb_clicked");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, tab_center(bar, 0), true), root));
	SIGNAL_CHECK("tab_rmb_clicked", { { 0 } });
	CHECK(bar->get_current_tab() == before); // the RMB marks, it does not select

	SIGNAL_WATCH(bar, "tab_clicked");
	SIGNAL_CHECK_FALSE("tab_clicked");
	SIGNAL_UNWATCH(bar, "tab_clicked");

	SIGNAL_UNWATCH(bar, "tab_rmb_clicked");
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, tab_center(bar, 0), false), root);
	memdelete(bar);
}

TEST_CASE("[Kesh][SceneTree][WidgetTabBar] a disabled tab is the bar's refusal and the empty face walks on") {
	Window *root = SceneTree::get_singleton()->get_root();
	TabBar *bar = make_tabs(root, 3);
	bar->set_tab_disabled(2, true);
	const int before = bar->get_current_tab();

	SIGNAL_WATCH(bar, "tab_clicked");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, tab_center(bar, 2), true), root)); // the tab face belongs to the bar even when it declines to change
	SIGNAL_CHECK_FALSE("tab_clicked");
	CHECK(bar->get_current_tab() == before);
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, tab_center(bar, 2), false), root);

	// Past the last tab there is nothing to answer for: the walk continues behind (MR15).
	const Point2 empty = bar->get_position() + Point2(bar->get_size().width - 5, bar->get_size().height * 0.5);
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, empty, true), root));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, empty, false), root);

	SIGNAL_UNWATCH(bar, "tab_clicked");
	memdelete(bar);
}

TEST_CASE("[Kesh][SceneTree][WidgetTabBar] a wheel turn with nowhere to scroll walks behind the bar") {
	Window *root = SceneTree::get_singleton()->get_root();
	TabBar *bar = make_tabs(root, 3); // the tabs fit: the scroll chrome never showed, so the offset has nowhere to move

	Input *in = Input::get_singleton();
	CHECK_FALSE(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, tab_center(bar, 0), true), root)); // dead-end turn (MR15)
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, tab_center(bar, 0), false), root);

	memdelete(bar);
}

TEST_CASE("[Kesh][SceneTree][WidgetTabBar] nav keys move the selection at the door and cancel_hold is silent") {
	Window *root = SceneTree::get_singleton()->get_root();
	TabBar *bar = make_tabs(root, 3);
	bar->set_focus_mode(Control::FOCUS_ALL);
	bar->grab_focus();
	bar->set_current_tab(0);

	SIGNAL_WATCH(bar, "tab_close_pressed");
	SIGNAL_WATCH(bar, "tab_button_pressed");

	Input *in = Input::get_singleton();
	CHECK(in->dispatch_routing_pass(key(Key::RIGHT, true), root)); // the door answered and marked it (MR14)
	CHECK(bar->get_current_tab() == 1);
	in->dispatch_routing_pass(key(Key::RIGHT, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::LEFT, true), root));
	CHECK(bar->get_current_tab() == 0);
	in->dispatch_routing_pass(key(Key::LEFT, false), root);

	// The exclusive-arrival cancel over a plain selection gesture: nothing pending, nothing spoken.
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, tab_center(bar, 2), true), root));
	bar->cancel_hold();
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, tab_center(bar, 2), false), root);
	SIGNAL_CHECK_FALSE("tab_close_pressed");
	SIGNAL_CHECK_FALSE("tab_button_pressed");

	SIGNAL_UNWATCH(bar, "tab_close_pressed");
	SIGNAL_UNWATCH(bar, "tab_button_pressed");
	memdelete(bar);
}

} // namespace TestKeshWidgetTabBar
