// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_mouse_hover)

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshMouseHover {

// The enter/exit bridge is the hover_start/hover_end surface (Phase A): these counts are the hover law's observable intents.
class Recorder : public Object {
public:
	int count = 0;

	void inc() { count++; }
};

static Ref<InputEventMouseMotion> mouse_motion(const Point2 &p_at) {
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventMouseButton> mouse_wheel(const Point2 &p_at) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(MouseButton::WHEEL_UP);
	ev->set_pressed(true);
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

TEST_CASE("[Kesh][SceneTree][MouseHover] hover follows pick-path membership and diffs the chain") {
	Window *root = SceneTree::get_singleton()->get_root();
	const bool embed_was = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true); // the hover pass takes the embedder path in the mock server

	Button *button = memnew(Button);
	button->set_size(Vector2(100, 40));
	root->add_child(button);

	Label *label = memnew(Label);
	label->set_mouse_filter(Control::MOUSE_FILTER_PASS); // the spec's MR26 witness: a PASS child over its parent
	label->set_position(Vector2(20, 0));
	label->set_size(Vector2(60, 40));
	button->add_child(label);

	Recorder button_in, button_out, label_in, label_out;
	button->connect(SNAME("mouse_entered"), callable_mp(&button_in, &Recorder::inc));
	button->connect(SNAME("mouse_exited"), callable_mp(&button_out, &Recorder::inc));
	label->connect(SNAME("mouse_entered"), callable_mp(&label_in, &Recorder::inc));
	label->connect(SNAME("mouse_exited"), callable_mp(&label_out, &Recorder::inc));

	// Enter the parent alone: the chain is [Button].
	root->push_input(mouse_motion(Point2(5, 5)), true);
	CHECK(button_in.count == 1);
	CHECK(label_in.count == 0);

	// Onto the child: chain grows to [Button, Label] - the common prefix sees no transition (MR26).
	root->push_input(mouse_motion(Point2(50, 20)), true);
	CHECK(label_in.count == 1);
	CHECK(button_out.count == 0);

	// Back to the parent's own ground: only the Label leaves.
	root->push_input(mouse_motion(Point2(5, 5)), true);
	CHECK(label_out.count == 1);
	CHECK(button_out.count == 0);

	// Off everything: the last member leaves.
	root->push_input(mouse_motion(Point2(4000, 4000)), true);
	CHECK(button_out.count == 1);

	root->set_embedding_subwindows(embed_was);
	memdelete(label);
	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][MouseHover] the frame tick hovers a parked cursor without a mouse event") {
	Window *root = SceneTree::get_singleton()->get_root();

	Control *stage = memnew(Control);
	stage->set_size(Vector2(50, 50));
	root->add_child(stage);

	Recorder stage_in, stage_out;
	stage->connect(SNAME("mouse_entered"), callable_mp(&stage_in, &Recorder::inc));
	stage->connect(SNAME("mouse_exited"), callable_mp(&stage_out, &Recorder::inc));

	root->push_input(mouse_motion(Point2(10, 10)), true);
	CHECK(stage_in.count == 1);

	stage->set_position(Vector2(400, 400)); // slide out from under the parked cursor: no mouse event follows

	root->notification(Node::NOTIFICATION_INTERNAL_PROCESS); // one tick, as Main::iteration drives it
	CHECK(stage_out.count == 1);

	memdelete(stage);
}

TEST_CASE("[Kesh][SceneTree][MouseHover] the pick cache lives one frame: events share it, the tick renews it") {
	Window *root = SceneTree::get_singleton()->get_root();

	Control *stage = memnew(Control);
	stage->set_size(Vector2(100, 100));
	root->add_child(stage);

	const uint64_t base = root->gui_get_pick_count();
	const Point2 parked(10, 10);

	root->push_input(mouse_motion(parked), true);
	CHECK(root->gui_get_pick_count() - base == 1); // one pick for the event

	root->push_input(mouse_wheel(parked), true);
	CHECK(root->gui_get_pick_count() - base == 1); // same frame, same position: the lane shares the hover pick

	root->notification(Node::NOTIFICATION_INTERNAL_PROCESS); // the tick: invalidate, then re-pick the parked cursor
	CHECK(root->gui_get_pick_count() - base == 2);

	root->push_input(mouse_wheel(parked), true);
	CHECK(root->gui_get_pick_count() - base == 2); // the tick's fresh pick serves the next event

	memdelete(stage);
}

} // namespace TestKeshMouseHover
