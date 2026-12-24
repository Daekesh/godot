// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_tree)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/scroll_bar.h"
#include "scene/gui/tree.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/display_server_mock.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetTree {

// Phase C widget loop (Tree, owner ruling 2026-12-24): the item click selects and owns both edges, the empty-tree
// click answers empty_clicked for itself, the right button claims the item it seats, the wheel scrolls only its
// overflowing content else it walks behind, the column title owns its click, keys keep answering at the door,
// and hover claims nothing (MR15).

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

static Ref<InputEventKey> key_press(Key p_key) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_pressed(true);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

// The shared fixture: a 300x200 tree at (500, 240) with p_item_count rows under the hidden root.
// r_items (optional) receives the created TreeItems: TreeItem::get_child indexes the sort-time
// children_cache, whose contents are a pump-timing artifact - the pointers from create_item are the
// stable witnesses.
static Tree *make_tree(Window *p_root, int p_item_count, bool p_titles = false, TreeItem **r_items = nullptr) {
	Tree *tree = memnew(Tree);
	tree->set_columns(1);
	tree->set_column_titles_visible(p_titles);
	tree->set_position(Point2(500, 240));
	tree->set_size(Vector2(300, 200));
	p_root->add_child(tree);
	for (int i = 0; i < p_item_count; i++) {
		TreeItem *item = tree->create_item(tree->get_root());
		item->set_text(0, String("row ") + String::num_int64(i));
		if (r_items != nullptr) {
			r_items[i] = item;
		}
	}
	MessageQueue::get_singleton()->flush();
	SceneTree::get_singleton()->process(0); // the layout pass: item rects are stamped by Tree's resort, which rides process (upstream layout idiom)
	MessageQueue::get_singleton()->flush();
	return tree;
}

static VScrollBar *vscroll_of(Tree *tree) {
	for (int i = 0; i < tree->get_child_count(); i++) {
		VScrollBar *vs = Object::cast_to<VScrollBar>(tree->get_child(i));
		if (vs != nullptr) {
			return vs;
		}
	}
	return nullptr;
}

TEST_CASE("[Kesh][SceneTree][WidgetTree] a click on an item selects it and owns both edges") {
	Window *root = SceneTree::get_singleton()->get_root();
	TreeItem *items[3] = {};
	Tree *tree = make_tree(root, 3, false, items);
	TreeItem *second = items[1];

	const Point2 at = Point2(500, 240) + tree->get_item_rect(second).get_center();

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(at), root)); // hover answers nothing and claims nothing (MR15)

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root)); // the selection is the tree's own answer
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, false), root)); // the release closes the tree's own press: the gesture tail
	CHECK(tree->get_selected() == second);

	memdelete(tree);
}

TEST_CASE("[Kesh][SceneTree][WidgetTree] an empty-tree click answers empty_clicked and owns the press") {
	Window *root = SceneTree::get_singleton()->get_root();
	Tree *tree = make_tree(root, 0);

	SIGNAL_WATCH(tree, "empty_clicked");

	const Point2 at(550, 300); // hidden root with no children: nothing to select anywhere
	_SEND_DISPLAYSERVER_EVENT(mouse_motion(at)); // the mock records the mouse position: empty_clicked carries get_local_mouse_position(), which live-queries the DS
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root)); // the tree speaks its own empty_clicked: MR15 answer
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, false), root);

	Array empties;
	empties.push_back(Array({ Variant(Vector2(50, 60)), Variant((int)MouseButton::LEFT) })); // the signal carries the local position and the button
	SIGNAL_CHECK("empty_clicked", empties);

	memdelete(tree);
}

TEST_CASE("[Kesh][SceneTree][WidgetTree] the right button claims the item it seats") {
	Window *root = SceneTree::get_singleton()->get_root();
	TreeItem *items[3] = {};
	Tree *tree = make_tree(root, 3, false, items);
	tree->set_allow_rmb_select(true); // upstream law: RIGHT seats a selection only when the tree allows it
	TreeItem *third = items[2];

	const Point2 at = Point2(500, 240) + tree->get_item_rect(third).get_center();

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, at, true), root)); // the right press seats its selection: the tree's own answer
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, at, false), root);
	CHECK(tree->get_selected() == third);

	memdelete(tree);
}

TEST_CASE("[Kesh][SceneTree][WidgetTree] the wheel scrolls its own overflowing content; else it walks behind") {
	Window *root = SceneTree::get_singleton()->get_root();
	Tree *overflowing = make_tree(root, 60);
	VScrollBar *vs = vscroll_of(overflowing);
	REQUIRE(vs != nullptr);
	REQUIRE(vs->get_max() > 0);

	const Point2 at(550, 300);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, at, true), root)); // the tree's own content moved
	CHECK(vs->get_value() > 0);
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, at, false), root);
	memdelete(overflowing);

	Tree *tiny = make_tree(root, 1);
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(510, 250), true), root)); // nothing to scroll: the wheel walks behind

	memdelete(tiny);
}

TEST_CASE("[Kesh][SceneTree][WidgetTree] the column title owns its click at both edges") {
	Window *root = SceneTree::get_singleton()->get_root();
	Tree *tree = make_tree(root, 3, true);

	SIGNAL_WATCH(tree, "column_title_clicked");

	const Point2 at(540, 245); // inside the title bar strip, over the first column
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root)); // the press arms the tree's own title click
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, false), root)); // the release fires column_title_clicked: the tree's answer

	Array title_clicks;
	title_clicks.push_back(Array({ Variant(0), Variant((int)MouseButton::LEFT) }));
	SIGNAL_CHECK("column_title_clicked", title_clicks);

	memdelete(tree);
}

TEST_CASE("[Kesh][SceneTree][WidgetTree] keys still answer at the door") {
	Window *root = SceneTree::get_singleton()->get_root();
	TreeItem *items[3] = {};
	Tree *tree = make_tree(root, 3, false, items);
	tree->set_cursor_can_exit_tree(false); // upstream law: nav keys are consumed only when the cursor may not exit the tree
	TreeItem *first = items[0];
	first->select(0); // upstream law: the keys steer an existing selection, they never seat one
	tree->grab_focus();
	MessageQueue::get_singleton()->flush();

	_SEND_DISPLAYSERVER_EVENT(key_press(Key::DOWN)); // ui_down's just_pressed gate reads Input's live action state: deliver through the OS-like chain
	CHECK(tree->get_selected() == items[1]); // the door answered; the claim machinery is witnessed by the mouse cases

	memdelete(tree);
}

} // namespace TestKeshWidgetTree
