// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_item_list)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/item_list.h"
#include "scene/gui/scroll_bar.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetItemList {

// Phase C widget loop, ItemList (owner ruling 2026-12-24): selection clicks and the wheel answer through the
// responders (the answer is the consumption), the nav/Use/cancel verbs answer at the door (accept marks it),
// hover and the empty click walk on, and the deferred single-select hold answers the exclusive-arrival cancel.

static Ref<InputEventMouseButton> mouse_button(MouseButton p_button, const Point2 &p_at, bool p_pressed, bool p_double = false, bool p_ctrl = false) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_double_click(p_double);
	ev->set_ctrl_pressed(p_ctrl);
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

static Point2 item_center(ItemList *p_list, int p_idx) {
	const Rect2 r = p_list->get_item_rect(p_idx);
	return r.position + r.size * 0.5 + Point2(p_list->get_position());
}

static ItemList *make_list(Window *p_root, ItemList::SelectMode p_mode, int p_items, const Size2 &p_size = Size2(100, 200)) {
	ItemList *l = memnew(ItemList);
	l->set_select_mode(p_mode);
	l->set_position(Point2(620, 20));
	l->set_size(p_size);
	for (int i = 0; i < p_items; i++) {
		l->add_item(vformat("item %d", i));
	}
	p_root->add_child(l);
	MessageQueue::get_singleton()->flush();
	return l;
}

TEST_CASE("[Kesh][SceneTree][WidgetItemList] a click selects its item, consumes, and fires item_selected") {
	Window *root = SceneTree::get_singleton()->get_root();
	ItemList *l = make_list(root, ItemList::SELECT_SINGLE, 4);

	SIGNAL_WATCH(l, "item_selected");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 1), true), root));
	SIGNAL_CHECK("item_selected", { { 1 } });
	CHECK(l->get_selected_items().has(1));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 1), false), root)); // the release answers through the pairing too

	SIGNAL_UNWATCH(l, "item_selected");
	memdelete(l);
}

TEST_CASE("[Kesh][SceneTree][WidgetItemList] the list keeps clicks on its face and declines its empty space") {
	Window *root = SceneTree::get_singleton()->get_root();
	ItemList *l = make_list(root, ItemList::SELECT_SINGLE, 2);

	// Whatever the pass's mouse truth is, the signal carries its list-local copy (CanvasItem::get_local_mouse_position's own math).
	const Point2 mouse_local = l->get_global_transform().affine_inverse().xform(root->get_mouse_position());

	// A right click on an item is still the list's click (item_clicked fires, selection does not move).
	const Point2 c0 = item_center(l, 0);
	SIGNAL_WATCH(l, "item_clicked");
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, c0, true), root));
	Array clicked;
	clicked.push_back(Array({ Variant(0), Variant(mouse_local), Variant((int)MouseButton::RIGHT) }));
	CHECK(SignalWatcher::get_singleton()->check("item_clicked", clicked));
	CHECK_FALSE(l->get_selected_items().has(0));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, c0, false), root);

	// Below the last row the list answers nothing: the walk continues behind (MR15).
	const Point2 empty = Point2(l->get_position()) + Point2(10, l->get_size().height - 2);
	SIGNAL_WATCH(l, "empty_clicked");
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, empty, true), root));
	Array empt;
	empt.push_back(Array({ Variant(mouse_local), Variant((int)MouseButton::LEFT) }));
	CHECK(SignalWatcher::get_singleton()->check("empty_clicked", empt));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, empty, false), root);

	SIGNAL_UNWATCH(l, "item_clicked");
	SIGNAL_UNWATCH(l, "empty_clicked");
	memdelete(l);
}

TEST_CASE("[Kesh][SceneTree][WidgetItemList] the double click activates through the pairing") {
	Window *root = SceneTree::get_singleton()->get_root();
	ItemList *l = make_list(root, ItemList::SELECT_SINGLE, 3);

	SIGNAL_WATCH(l, "item_activated");

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 2), true, true), root));
	SIGNAL_CHECK("item_activated", { { 2 } });
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 2), false), root);

	SIGNAL_UNWATCH(l, "item_activated");
	memdelete(l);
}

TEST_CASE("[Kesh][SceneTree][WidgetItemList] multi mode defers the single-select to release; motion and cancel retire it silently") {
	Window *root = SceneTree::get_singleton()->get_root();
	ItemList *l = make_list(root, ItemList::SELECT_MULTI, 3);

	// Seat two selections: Godot's own selection law - a plain click replaces (force-selects), Ctrl adds.
	Input *in = Input::get_singleton();
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), true), root);
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), false), root);
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 1), true, false, true), root); // ctrl adds
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 1), false), root);
	CHECK(l->get_selected_items().size() == 2);

	SIGNAL_WATCH(l, "multi_selected");

	// Pressing the already-selected item 0 defers; the release completes the collapse to one.
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), true), root));
	SIGNAL_CHECK_FALSE("multi_selected"); // the hold speaks nothing yet
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), false), root));
	Array collapsed; // the deferred hold lands on the release: item 0 alone stays selected
	collapsed.push_back(Array({ Variant(0), Variant(true) }));
	CHECK(SignalWatcher::get_singleton()->check("multi_selected", collapsed));
	CHECK(l->get_selected_items().size() == 1);

	// Seat two again, then press item 0 and move: the deferred hold dies with the motion, no collapse.
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 1), true, false, true), root); // ctrl adds
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 1), false), root);
	SIGNAL_DISCARD("multi_selected");
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), true), root));
	CHECK(in->dispatch_routing_pass(mouse_motion(item_center(l, 0) + Point2(0, 3)), root)); // the motion is the list's own to retire the hold
	SIGNAL_CHECK_FALSE("multi_selected");
	CHECK(l->get_selected_items().size() == 2);
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), false), root);

	// The exclusive-arrival cancel: the deferred press dies silently, exactly like the motion.
	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), true), root));
	l->cancel_hold();
	SIGNAL_CHECK_FALSE("multi_selected"); // no multi_selected follows a canceled hold
	in->dispatch_routing_pass(mouse_button(MouseButton::LEFT, item_center(l, 0), false), root);
	CHECK(l->get_selected_items().size() == 2);

	SIGNAL_UNWATCH(l, "multi_selected");
	memdelete(l);
}

TEST_CASE("[Kesh][SceneTree][WidgetItemList] the wheel scrolls a full list and a dead-end turn walks behind") {
	Window *root = SceneTree::get_singleton()->get_root();
	ItemList *l = make_list(root, ItemList::SELECT_SINGLE, 20, Size2(100, 60));
	MessageQueue::get_singleton()->flush();

	VScrollBar *bar = Object::cast_to<VScrollBar>(l->get_v_scroll_bar());
	CHECK(bar != nullptr);
	CHECK(bar->get_max() > 0.0);

	Input *in = Input::get_singleton();
	const Point2 at = l->get_position() + Point2(50, 30);

	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, at, true), root));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, at, false), root);
	CHECK(bar->get_value() > 0.0);

	bar->set_value(bar->get_max()); // park at the bottom: the next turn moves nothing and is not the list's to consume
	CHECK_FALSE(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, at, true), root));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, at, false), root);

	CHECK(in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, at, true), root));
	in->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, at, false), root);
	CHECK(bar->get_value() < bar->get_max());

	memdelete(l);
}

TEST_CASE("[Kesh][SceneTree][WidgetItemList] Use and the menu verb answer at the door; an unanswered cancel walks") {
	// The arrow/page verbs sit behind Input::is_action_just_pressed_or_echo - upstream's own edge gate, which consults
	// Input's per-frame action-state lane the headless dispatch loop never pumps. The stateless verbs (InputMap-matched
	// is_action) are the door's witnessable share here; the ScrollBar case already proves the lane delivers keys to it.
	Window *root = SceneTree::get_singleton()->get_root();
	ItemList *l = make_list(root, ItemList::SELECT_SINGLE, 4);
	l->set_allow_rmb_select(true);
	l->set_focus_mode(Control::FOCUS_ALL);
	l->grab_focus();
	l->set_current(0);

	SIGNAL_WATCH(l, "item_activated");
	SIGNAL_WATCH(l, "item_clicked");

	Input *in = Input::get_singleton();
	CHECK(in->dispatch_routing_pass(key(Key::ENTER, true), root)); // ui_commit (Enter) activates the current item: the door answered and marked it (MR14)
	SIGNAL_CHECK("item_activated", { { 0 } });
	in->dispatch_routing_pass(key(Key::ENTER, false), root);

	CHECK(in->dispatch_routing_pass(key(Key::MENU, true), root)); // ui_menu speaks through the list's own right-select law
	Array menu;
	menu.push_back(Array({ Variant(0), Variant(l->get_item_rect(0).position), Variant((int)MouseButton::RIGHT) }));
	CHECK(SignalWatcher::get_singleton()->check("item_clicked", menu));
	in->dispatch_routing_pass(key(Key::MENU, false), root);

	CHECK_FALSE(in->dispatch_routing_pass(key(Key::ESCAPE, true), root)); // nothing answered the Cancel: with no typed search to retire it walks on (MR14/MR15)
	in->dispatch_routing_pass(key(Key::ESCAPE, false), root);

	SIGNAL_UNWATCH(l, "item_activated");
	SIGNAL_UNWATCH(l, "item_clicked");
	memdelete(l);
}

} // namespace TestKeshWidgetItemList
