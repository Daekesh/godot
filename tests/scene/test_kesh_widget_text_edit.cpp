// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_text_edit)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/scroll_bar.h"
#include "scene/gui/text_edit.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/display_server_mock.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetTextEdit {

// Phase C widget loop (TextEdit, owner ruling 2026-12-24): the caret click owns both edges, the selection drag
// claims its motion stream while hover claims nothing, the right button's caret jump and menu are the edit's
// own answers, the wheel scrolls only its overflowing content else it walks behind, keys keep answering at
// the door, and cancel_hold ends the selection drag without completing it.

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

// The shared fixture: a 200x120 edit at (500, 240) whose first line begins at x=0.
static TextEdit *make_edit(Window *p_root, const String &p_text) {
	TextEdit *te = memnew(TextEdit);
	te->set_text(p_text);
	te->set_position(Point2(500, 240));
	te->set_size(Vector2(200, 120));
	p_root->add_child(te);
	MessageQueue::get_singleton()->flush();
	return te;
}

static VScrollBar *vscroll_of(TextEdit *te) {
	for (int i = 0; i < te->get_child_count(); i++) {
		VScrollBar *vs = Object::cast_to<VScrollBar>(te->get_child(i));
		if (vs != nullptr) {
			return vs;
		}
	}
	return nullptr;
}

TEST_CASE("[Kesh][SceneTree][WidgetTextEdit] a click seats the caret and owns both edges") {
	Window *root = SceneTree::get_singleton()->get_root();
	TextEdit *te = make_edit(root, "hello world\nsecond line");

	CHECK(te->get_caret_column() == 0);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(530, 248), true), root)); // the caret seats: the edit's own answer
	CHECK(te->get_caret_column() > 0);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(530, 248), false), root)); // the gesture tail retires the press

	memdelete(te);
}

TEST_CASE("[Kesh][SceneTree][WidgetTextEdit] the selection drag claims its motion stream; hover claims nothing") {
	Window *root = SceneTree::get_singleton()->get_root();
	TextEdit *te = make_edit(root, "hello world\nsecond line");

	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(530, 248)), root)); // bare hover claims nothing (MR15)

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(520, 248), true), root));

	_SEND_DISPLAYSERVER_EVENT(mouse_motion(Point2(580, 248))); // the mock records the mouse position (get_local_mouse_pos live-queries the DS); the unmasked leg extends no selection
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(580, 248), Vector2(60, 0), held), root)); // the selection stream belongs to the edit
	CHECK_FALSE(te->get_selected_text().is_empty()); // the pointer selection extended synchronously

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(580, 248), false), root)); // the tail retires the drag

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(560, 248), Vector2(-20, 0), held), root)); // the released hold claims no more motion

	memdelete(te);
}

TEST_CASE("[Kesh][SceneTree][WidgetTextEdit] the wheel scrolls only its overflowing content; otherwise it walks behind") {
	Window *root = SceneTree::get_singleton()->get_root();

	String lines;
	for (int i = 0; i < 40; i++) {
		lines += vformat("line %d\n", i);
	}
	TextEdit *te = make_edit(root, lines);
	MessageQueue::get_singleton()->flush();

	VScrollBar *vs = vscroll_of(te);
	CHECK(vs != nullptr);
	CHECK(vs->is_visible()); // the overflow raised its own scroll bar

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(540, 280), true), root));
	CHECK(vs->get_value() > 0.0); // the turn scrolled the edit's own content

	memdelete(te);

	TextEdit *shorty = make_edit(root, "one line");
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(540, 280), true), root)); // no overflow: the turn is not the edit's (MR15)
	memdelete(shorty);
}

TEST_CASE("[Kesh][SceneTree][WidgetTextEdit] the right button jumps the caret and owns the gesture") {
	Window *root = SceneTree::get_singleton()->get_root();
	TextEdit *te = make_edit(root, "hello world\nsecond line");
	te->set_move_caret_on_right_click_enabled(true);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(540, 248), true), root)); // the caret jump is the edit's own answer
	CHECK(te->get_caret_column() > 0);

	memdelete(te);
}

TEST_CASE("[Kesh][SceneTree][WidgetTextEdit] keys still answer at the door") {
	Window *root = SceneTree::get_singleton()->get_root();
	TextEdit *te = make_edit(root, "hello world\nsecond line");
	te->grab_focus();
	MessageQueue::get_singleton()->flush();

	CHECK(te->get_caret_line() == 0);
	CHECK(Input::get_singleton()->dispatch_routing_pass(key_press(Key::DOWN), root)); // ui_caret_down is the door's verb: marked, consumed
	CHECK(te->get_caret_line() == 1);

	memdelete(te);
}

TEST_CASE("[Kesh][SceneTree][WidgetTextEdit] cancel_hold retires the selection drag without completing it") {
	Window *root = SceneTree::get_singleton()->get_root();
	TextEdit *te = make_edit(root, "hello world\nsecond line");

	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(520, 248), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(580, 248), Vector2(60, 0), held), root)); // the selection stream is live

	te->cancel_hold(); // the exclusive-arrival cancel

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(560, 248), Vector2(-20, 0), held), root)); // the hold is dead: the motion walks on

	memdelete(te);
}

} // namespace TestKeshWidgetTextEdit
