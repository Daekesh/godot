// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_mouse_lane)

#include "core/input/input.h"
#include "scene/gui/button.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshMouseLane {

// C++ probes override gui_input, never _gui_input: in 4.8 the underscore name is script-side only.
class DoorProbe : public Control {
public:
	int door_hits = 0;

protected:
	void gui_input(const Ref<InputEvent> &p_event) override {
		door_hits++;
		accept_event();
	}
};

class ResponderProbe : public Control {
public:
	int button_hits = 0;
	int motion_hits = 0;

protected:
	void on_event(const Ref<InputEventMouseButton> &p_event) override {
		button_hits++;
		accept_event();
	}

	void on_motion(const Ref<InputEventMouseMotion> &p_motion) override {
		motion_hits++;
		accept_event();
	}
};

class SiloButton : public Button {
public:
	int press_acks = 0;

protected:
	void pressed() override {
		press_acks++;
		Button::pressed();
	}
};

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

TEST_CASE("[Kesh][SceneTree][MouseLane] a hit click lands on the door and is consumed, accepted or not") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	DoorProbe *door = memnew(DoorProbe);
	door->set_size(Vector2(50, 50));
	root->add_child(door);

	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root);
	CHECK(door->door_hits == 1);
	CHECK(consumed); // the monolith's law: a hit click is consumed by the lane, not by the widget's grace

	memdelete(door);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] the on_* responders answer when the door leaves the event") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	ResponderProbe *probe = memnew(ResponderProbe);
	probe->set_size(Vector2(50, 50));
	root->add_child(probe);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(probe->button_hits == 1); // the base door is silent by design: the responder is the consumer

	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] motion lands on the leaf but is never consumed") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	ResponderProbe *probe = memnew(ResponderProbe);
	probe->set_size(Vector2(50, 50));
	root->add_child(probe);

	// The probe accepts, yet the lane still returns unconsumed: the monolith never consumed motion,
	// so a Player's look binding lives beside the UI.
	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(10, 10)), root);
	CHECK(probe->motion_hits == 1);
	CHECK_FALSE(consumed);

	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] BaseButton presses and completes through its responder silos") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	SiloButton *button = memnew(SiloButton);
	button->set_size(Vector2(50, 50));
	root->add_child(button);
	// Seat hovering deterministically: the mock server sends no OS enter events, and the press
	// semantics (upstream, verbatim) gate on it.
	button->notification(Control::NOTIFICATION_MOUSE_ENTER);

	const Point2 center(10, 10);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, center, true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, center, false), root));
	CHECK(button->press_acks == 1); // ACTION_MODE_BUTTON_RELEASE: the completion lands on the release

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] a click that picks nothing falls through to the sweep") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(4000, 4000), true), root);
	CHECK_FALSE(consumed); // shoot-on-click stays bindable: unconsumed mouse reaches the chord legs
}

TEST_CASE("[Kesh][SceneTree][MouseLane] pick runs once per event; wheel and click reuse it") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();
	const bool embed_was = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true); // the hover pass takes the embedder path in the mock server

	Control *stage = memnew(Control);
	stage->set_size(Vector2(100, 100));
	root->add_child(stage);

	const uint64_t base = root->gui_get_pick_count();

	// Five motions at distinct positions, through the real door (push_input drives hover too):
	// each event picks exactly once - the hover pass and the lane share the cache (MR2).
	const Vector<Point2> stops = { Point2(5, 5), Point2(15, 5), Point2(25, 5), Point2(35, 5), Point2(45, 5) };
	for (const Point2 &stop : stops) {
		root->push_input(mouse_motion(stop), true);
	}
	CHECK(root->gui_get_pick_count() - base == static_cast<uint64_t>(stops.size()));

	// The parked cursor: a wheel and a click reuse the motion pick (MR2's reuse half).
	const Point2 parked = stops[stops.size() - 1];
	root->push_input(mouse_button(MouseButton::WHEEL_UP, parked, true), true);
	root->push_input(mouse_button(MouseButton::LEFT, parked, true), true);
	CHECK(root->gui_get_pick_count() - base == static_cast<uint64_t>(stops.size()));

	memdelete(stage);
	root->set_embedding_subwindows(embed_was);
}

} // namespace TestKeshMouseLane
