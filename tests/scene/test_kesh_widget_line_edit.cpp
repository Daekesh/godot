// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_line_edit)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/line_edit.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetLineEdit {

// Phase C widget loop (LineEdit, owner ruling 2026-12-24): the click seats the caret and the edit mode and is
// owned at both edges (upstream's own "don't pass events past a text field" law), the selection drag claims
// its motion stream while hover motion claims nothing, the clear button answers at the right edge, and keys
// keep answering at the door.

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

// The shared fixture: a 200x40 field at (500, 240) holding "hello world".
static LineEdit *make_edit(Window *p_root) {
	LineEdit *le = memnew(LineEdit);
	le->set_text("hello world");
	le->set_position(Point2(500, 240));
	le->set_size(Vector2(200, 40));
	p_root->add_child(le);
	MessageQueue::get_singleton()->flush();
	return le;
}

TEST_CASE("[Kesh][SceneTree][WidgetLineEdit] a click seats the caret and the edit mode, owned at both edges") {
	Window *root = SceneTree::get_singleton()->get_root();
	LineEdit *le = make_edit(root);

	SIGNAL_WATCH(le, "editing_toggled");

	const Point2 click_at(560, 260);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, click_at, true), root)); // a text field keeps its clicks (upstream's own law)
	CHECK(le->is_editing()); // the field entered edit mode at the press

	const Array edit_toggles = { Array({ Variant(true) }), Array({ Variant(true) }) }; // upstream's double notice per click-edit: the body emits, then the focus-enter notification edits and emits again
	SIGNAL_CHECK("editing_toggled", edit_toggles);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, click_at, false), root)); // the gesture tail retires the press

	SIGNAL_UNWATCH(le, "editing_toggled");
	memdelete(le);
}

TEST_CASE("[Kesh][SceneTree][WidgetLineEdit] the selection drag claims its motion stream; hover claims nothing") {
	Window *root = SceneTree::get_singleton()->get_root();
	LineEdit *le = make_edit(root);

	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(520, 260)), root)); // bare hover claims nothing (MR15)... until a press makes the motion the field's own

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(520, 260), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(590, 260), Vector2(70, 0), held), root)); // the selection stream belongs to the field
	CHECK_FALSE(le->get_selected_text().is_empty()); // the drag selected text synchronously

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(590, 260), false), root)); // the tail retires the creation
	CHECK(le->has_selection()); // the finished selection survives the release

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(540, 260), Vector2(-50, 0), held), root)); // the released hold claims no more motion

	memdelete(le);
}

TEST_CASE("[Kesh][SceneTree][WidgetLineEdit] the clear button answers at the right edge") {
	Window *root = SceneTree::get_singleton()->get_root();
	LineEdit *le = make_edit(root);
	le->set_clear_button_enabled(true);

	const Point2 clear_at(500 + 192, 260); // the clear button hugs the right edge of the field
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, clear_at, true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, clear_at, false), root));
	CHECK(le->get_text().is_empty()); // the press-and-release inside the clear button cleared the field

	memdelete(le);
}

TEST_CASE("[Kesh][SceneTree][WidgetLineEdit] the right button opens the context menu and owns the gesture") {
	Window *root = SceneTree::get_singleton()->get_root();
	LineEdit *le = make_edit(root);
	le->set_context_menu_enabled(true);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(560, 260), true), root)); // upstream already accepts this at the door

	bool menu_visible = false;
	for (int i = 0; i < le->get_child_count(); i++) {
		PopupMenu *pm = Object::cast_to<PopupMenu>(le->get_child(i));
		if (pm != nullptr && pm->is_visible()) {
			menu_visible = true;
		}
	}
	CHECK(menu_visible);

	for (int i = 0; i < le->get_child_count(); i++) {
		PopupMenu *pm = Object::cast_to<PopupMenu>(le->get_child(i));
		if (pm != nullptr) {
			pm->hide();
		}
	}
	memdelete(le);
}

TEST_CASE("[Kesh][SceneTree][WidgetLineEdit] keys still answer at the door") {
	Window *root = SceneTree::get_singleton()->get_root();
	LineEdit *le = make_edit(root);
	le->grab_focus();
	le->edit();
	MessageQueue::get_singleton()->flush();

	SIGNAL_WATCH(le, "text_submitted");

	CHECK(Input::get_singleton()->dispatch_routing_pass(key_press(Key::ENTER), root)); // ui_text_submit is the door's verb: marked, consumed
	Array metas;
	metas.push_back(Array({ Variant(String("hello world")) })); // single-arg witnesses need an explicit outer Array: a lone braced element copy-constructs flat
	SIGNAL_CHECK("text_submitted", metas);

	SIGNAL_UNWATCH(le, "text_submitted");
	memdelete(le);
}

TEST_CASE("[Kesh][SceneTree][WidgetLineEdit] cancel_hold retires the selection creation silently") {
	Window *root = SceneTree::get_singleton()->get_root();
	LineEdit *le = make_edit(root);

	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(520, 260), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(590, 260), Vector2(70, 0), held), root)); // creation live

	le->cancel_hold(); // the exclusive-arrival cancel

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(540, 260), Vector2(-50, 0), held), root)); // the hold is dead: the motion walks on

	memdelete(le);
}

} // namespace TestKeshWidgetLineEdit
