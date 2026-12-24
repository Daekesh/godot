// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_foldable)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/foldable_container.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetFoldable {

// Phase C widget loop, FoldableContainer (owner ruling 2026-12-24): the title bar owns its click through the
// responder (the answer is the consumption), Use/Commit answer at the door (accept marks it), hover motion
// repaints without consuming, and a click the title does not speak walks on.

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

static FoldableContainer *make_panel(Window *p_root) {
	FoldableContainer *fc = memnew(FoldableContainer);
	fc->set_position(Point2(760, 20));
	fc->set_size(Vector2(120, 80));
	p_root->add_child(fc);
	MessageQueue::get_singleton()->flush();
	return fc;
}

TEST_CASE("[Kesh][SceneTree][WidgetFoldable] a title-bar click folds and unfolds, consumed by answer") {
	Window *root = SceneTree::get_singleton()->get_root();
	FoldableContainer *fc = make_panel(root);

	SIGNAL_WATCH(fc, "folding_changed");

	const Point2 title = fc->get_position() + Point2(60, 4); // the title strip is the widget's top band
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, title, true), root));
	SIGNAL_CHECK("folding_changed", { { true } });
	CHECK(fc->is_folded());
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, title, false), root);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, title, true), root));
	SIGNAL_CHECK("folding_changed", { { false } });
	CHECK_FALSE(fc->is_folded());
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, title, false), root);

	SIGNAL_UNWATCH(fc, "folding_changed");
	memdelete(fc);
}

TEST_CASE("[Kesh][SceneTree][WidgetFoldable] a body click is not the container's and walks on") {
	Window *root = SceneTree::get_singleton()->get_root();
	FoldableContainer *fc = make_panel(root);

	const Point2 body = fc->get_position() + Point2(60, 60); // below the title strip, inside the panel
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, body, true), root)); // the title speaks no body click (MR15)
	CHECK_FALSE(fc->is_folded());
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, body, false), root);

	memdelete(fc);
}

TEST_CASE("[Kesh][SceneTree][WidgetFoldable] Use folds at the door and hover truth rides the lane") {
	Window *root = SceneTree::get_singleton()->get_root();
	FoldableContainer *fc = make_panel(root);
	fc->set_focus_mode(Control::FOCUS_ALL);
	fc->grab_focus();

	SIGNAL_WATCH(fc, "folding_changed");
	SIGNAL_WATCH(fc, "mouse_entered");

	root->push_input(mouse_motion(fc->get_position() + Point2(60, 4)), true); // the cursor arrives over the title: lane hover truth
	SIGNAL_CHECK("mouse_entered", { {} });

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ENTER, true), root)); // the door answered and marked it (MR14)
	SIGNAL_CHECK("folding_changed", { { true } });
	Input::get_singleton()->dispatch_routing_pass(key(Key::ENTER, false), root);

	SIGNAL_UNWATCH(fc, "folding_changed");
	SIGNAL_UNWATCH(fc, "mouse_entered");
	memdelete(fc);
}

} // namespace TestKeshWidgetFoldable
