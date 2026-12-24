// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_popup_menu)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/popup_menu.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetPopupMenu {

// Phase C widget loop, PopupMenu (owner ruling 2026-12-24): the popup tower's class door carries the item law
// (activation on the release, hover tracking on motion, the face keeping the rest of the clicks inside the
// open menu). The Escape law of popups already has its witness in the keyboard-ownership tests.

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
	ev->set_relative(Point2(1, 1)); // the popup's hover law ignores motion that carries no movement
	ev->set_velocity(Point2(1, 1));
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static PopupMenuItems *find_items(Node *p_node) {
	PopupMenuItems *items = Object::cast_to<PopupMenuItems>(p_node);
	if (items != nullptr) {
		return items;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		items = find_items(p_node->get_child(i));
		if (items != nullptr) {
			return items;
		}
	}
	return nullptr;
}

static PopupMenu *make_menu(Window *p_root, int p_count) {
	PopupMenu *menu = memnew(PopupMenu);
	for (int i = 0; i < p_count; i++) {
		menu->add_item(vformat("Item %d", i));
	}
	p_root->add_child(menu);
	menu->popup(Rect2i(Point2i(400, 300), Size2i())); // position-only popup: the menu sizes itself to its items
	MessageQueue::get_singleton()->flush();
	return menu;
}

// The item area speaks the popup's own coordinates; the dispatch aims in the base's.
static Point2 item_aim(PopupMenu *p_menu, bool p_first) {
	PopupMenuItems *items = find_items(p_menu);
	ERR_FAIL_NULL_V(items, Point2());
	const Rect2 r = items->get_global_rect();
	const double y = p_first ? r.position.y + 3 : (r.position + r.size).y - 8; // bottom-8 stays inside the last row, clear of its edge
	return Point2(p_menu->get_position()) + Point2(r.position.x + r.size.width * 0.5, y);
}

TEST_CASE("[Kesh][SceneTree][WidgetPopupMenu] a click on an item activates it on the release") {
	Window *root = SceneTree::get_singleton()->get_root();
	PopupMenu *menu = make_menu(root, 3);
	CHECK(find_items(menu)->get_global_rect().size.y > 0); // the menu has shaped its items: the lane can aim at them

	SIGNAL_WATCH(menu, "id_pressed");

	const Point2 at = item_aim(menu, true);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root)); // the face keeps the press inside the open menu
	SIGNAL_CHECK_FALSE("id_pressed"); // the press only highlights: activation is the release's (upstream law, carried by the class door)
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, false), root)); // the class door answered the activation and marked it
	SIGNAL_CHECK("id_pressed", { { 0 } });

	SIGNAL_UNWATCH(menu, "id_pressed");
	menu->hide();
	memdelete(menu);
}

TEST_CASE("[Kesh][SceneTree][WidgetPopupMenu] hover tracks motion without consuming it") {
	Window *root = SceneTree::get_singleton()->get_root();
	PopupMenu *menu = make_menu(root, 3);

	const Point2 at = item_aim(menu, false);
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(at), root)); // hover is not consumption (MR15)
	CHECK(menu->get_focused_item() == 2); // the class door's hover law followed the motion to the last row (this fork's hover eye)

	menu->hide();
	memdelete(menu);
}

TEST_CASE("[Kesh][SceneTree][WidgetPopupMenu] a disabled row is the menu's own click and speaks nothing") {
	Window *root = SceneTree::get_singleton()->get_root();
	PopupMenu *menu = make_menu(root, 1);
	menu->set_item_disabled(0, true);

	SIGNAL_WATCH(menu, "id_pressed");

	const Point2 at = item_aim(menu, true);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root)); // the row face belongs to the menu even when it refuses
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, false), root));
	SIGNAL_CHECK_FALSE("id_pressed");

	SIGNAL_UNWATCH(menu, "id_pressed");
	menu->hide();
	memdelete(menu);
}

TEST_CASE("[Kesh][SceneTree][WidgetPopupMenu] a wheel turn with nothing to scroll walks behind the menu") {
	Window *root = SceneTree::get_singleton()->get_root();
	PopupMenu *menu = make_menu(root, 2); // the items fit: no bar lives, so the turn has nowhere to move

	Input *in = Input::get_singleton();
	CHECK_FALSE(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, item_aim(menu, true), true), root)); // dead-end turn (MR15)
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, item_aim(menu, true), false), root);

	menu->hide();
	memdelete(menu);
}

} // namespace TestKeshWidgetPopupMenu
