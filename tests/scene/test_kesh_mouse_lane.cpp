// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_mouse_lane)

#include "core/input/input.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/panel.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshMouseLane {

// The lane's law (MR5 + owner ruling 2026-12-23): covering candidates are asked in z-order, the filter
// decides who else is asked, and the widget's answer is the consumption. Probes cover all three answers:
// C++ probes override gui_input, never _gui_input: in 4.8 the underscore name is script-side only.

class DoorProbe : public Control { // accepts: the script-side "true" shape
public:
	int door_hits = 0;

protected:
	void gui_input(const Ref<InputEvent> &p_event) override {
		door_hits++;
		accept_event();
	}
};

class DoorRefuser : public Control { // answers the walk but consumes nothing: the legacy Phase B shape
public:
	int door_hits = 0;

protected:
	void gui_input(const Ref<InputEvent> &p_event) override {
		door_hits++;
	}
};

class ResponderProbe : public Control { // translates through the on_* responders
public:
	int button_hits = 0;
	int motion_hits = 0;

protected:
	bool on_event(const Ref<InputEventMouseButton> &p_event) override {
		button_hits++;
		return true;
	}

	bool on_motion(const Ref<InputEventMouseMotion> &p_motion) override {
		motion_hits++;
		return true;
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

TEST_CASE("[Kesh][SceneTree][MouseLane] an accepting door consumes the click it answered") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	DoorProbe *door = memnew(DoorProbe);
	door->set_size(Vector2(50, 50));
	root->add_child(door);

	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root);
	CHECK(door->door_hits == 1);
	CHECK(consumed); // the translator consumed (MR5)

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

TEST_CASE("[Kesh][SceneTree][MouseLane] accepted motion is consumed, refused motion falls through") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	ResponderProbe *probe = memnew(ResponderProbe);
	probe->set_size(Vector2(50, 50));
	root->add_child(probe);

	// The ruling of 2026-12-23 retired the monolith's motion exemption: whatever answers, consumes.
	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(10, 10)), root);
	CHECK(probe->motion_hits == 1);
	CHECK(consumed);

	memdelete(probe);

	DoorRefuser *refuser = memnew(DoorRefuser);
	refuser->set_size(Vector2(50, 50));
	root->add_child(refuser);

	const bool leaked = Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(10, 10)), root);
	CHECK(refuser->door_hits == 1);
	CHECK_FALSE(leaked); // no translator: the sweep's look bindings still hear the mouse

	memdelete(refuser);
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

TEST_CASE("[Kesh][SceneTree][MouseLane] a PASS refusal yields to the button behind: click through a label") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	SiloButton *button = memnew(SiloButton);
	button->set_size(Vector2(100, 40));
	root->add_child(button);

	Label *label = memnew(Label); // the MR5 witness: a PASS child over its translator parent
	label->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	label->set_size(Vector2(100, 40));
	button->add_child(label);

	button->notification(Control::NOTIFICATION_MOUSE_ENTER);

	// The label is asked (door refuses, responder false), yields per PASS, the button's silo translates.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 20), true), root));
	CHECK(button->press_acks == 0); // ACTION_MODE_BUTTON_RELEASE: press alone arms, release completes
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 20), false), root));
	CHECK(button->press_acks == 1);

	memdelete(label);
	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] covering siblings are asked in z-order and STOP refuses at the boundary") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	// (a) front accepts: the rear sibling is never asked.
	ResponderProbe *rear = memnew(ResponderProbe);
	rear->set_size(Vector2(100, 100));
	root->add_child(rear);

	DoorProbe *front = memnew(DoorProbe);
	front->set_size(Vector2(100, 100));
	root->add_child(front); // later child: in front

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(front->door_hits == 1);
	CHECK(rear->button_hits == 0);

	memdelete(front);
	memdelete(rear);

	// (b) front STOP refuses: nothing behind is asked and the click is not consumed.
	ResponderProbe *behind = memnew(ResponderProbe);
	behind->set_size(Vector2(100, 100));
	root->add_child(behind);

	DoorRefuser *stopper = memnew(DoorRefuser); // Control defaults: STOP filter
	stopper->set_size(Vector2(100, 100));
	root->add_child(stopper);

	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root);
	CHECK(stopper->door_hits == 1);
	CHECK(behind->button_hits == 0); // the STOP boundary stopped the walk
	CHECK_FALSE(consumed); // refused at the boundary is unresolved, not consumed

	memdelete(stopper);
	memdelete(behind);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] IGNORE is consulted before asking: the widget never hears the event") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	ResponderProbe *behind = memnew(ResponderProbe);
	behind->set_size(Vector2(100, 100));
	root->add_child(behind);

	DoorProbe *ghost = memnew(DoorProbe);
	ghost->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	ghost->set_size(Vector2(100, 100));
	root->add_child(ghost);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(ghost->door_hits == 0); // never asked
	CHECK(behind->button_hits == 1); // the event went straight through

	memdelete(ghost);
	memdelete(behind);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] the focus climb takes a click through a child and the miss hides the ring") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();
	const bool embed_was = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true); // the hover pass takes the embedder path in the mock server

	Panel *container = memnew(Panel); // the MR12 witness: the focusable owner behind its PASS child
	container->set_focus_mode(Control::FOCUS_ALL);
	container->set_size(Vector2(100, 40));
	root->add_child(container);

	Label *child = memnew(Label);
	child->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	child->set_size(Vector2(100, 40));
	container->add_child(child);

	root->push_input(mouse_motion(Point2(50, 20)), true); // seat the hover chain: the climb grabs only hovered climbers

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 20), true), root)); // Phase B: Panel answers void - refused
	CHECK(root->gui_get_focus_owner() == container); // the climb moved focus, refused delivery notwithstanding

	container->grab_focus(); // keyboard-style grab: the ring shows again, so the miss below is its only writer
	CHECK_FALSE(root->gui_is_focus_hidden());

	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(4000, 4000), true), root);
	CHECK_FALSE(consumed); // the miss falls through to the sweep
	CHECK(root->gui_get_focus_owner() == container); // the soft blur never moves focus
	CHECK(root->gui_is_focus_hidden()); // the ring stopped drawing

	root->gui_release_focus();

	// Retire the stale flag the miss-press quirk leaves (the monolith's assignment law, verbatim).
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(4000, 4000), false), root));

	root->set_embedding_subwindows(embed_was);
	memdelete(child);
	memdelete(container);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] the pairing streams the release to the holder: drag-off cancels") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	SiloButton *button = memnew(SiloButton);
	button->set_size(Vector2(50, 50));
	root->add_child(button);
	button->notification(Control::NOTIFICATION_MOUSE_ENTER);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(root->gui_get_press_holder() == button); // the translator captured the press (MR9)

	// Drive a real drag-off through the push gate: it seats the viewport's pointer truth (BaseButton
	// judges completion on the cursor, not on the event's coordinates) and the motion rides the
	// capture stream to the holder on the way.
	root->push_input(mouse_motion(Point2(400, 400)));

	// The cursor has left: the release is still addressed to the holder, and outside the bounds it
	// cancels rather than presses (MR22).
	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(400, 400), false), root);
	CHECK(consumed);
	CHECK(button->press_acks == 0);
	CHECK(root->gui_get_press_holder() == nullptr);

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] paired motion is addressed to the holder, not the walker") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	ResponderProbe *probe = memnew(ResponderProbe);
	probe->set_size(Vector2(50, 50));
	root->add_child(probe);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(root->gui_get_press_holder() == probe);

	const bool consumed = Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(500, 500)), root);
	CHECK(probe->motion_hits == 1); // the stream followed the holder, not the cursor
	CHECK(consumed);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(500, 500), false), root));
	CHECK(root->gui_get_press_holder() == nullptr);

	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] a release with no pairing asks no door; a paired one reaches the holder") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	DoorProbe *door = memnew(DoorProbe);
	door->set_size(Vector2(50, 50));
	root->add_child(door);

	const bool leaked = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), false), root);
	CHECK(door->door_hits == 0); // a release never acts as a fresh click (MR22)
	CHECK_FALSE(leaked); // the sweep's legs still hear it

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(door->door_hits == 1);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), false), root));
	CHECK(door->door_hits == 2); // this time it had an addressee

	memdelete(door);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] an unresolved press pairs with the picked leaf: the Phase B stream") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	DoorRefuser *refuser = memnew(DoorRefuser); // Control defaults: STOP filter, void door
	refuser->set_size(Vector2(50, 50));
	root->add_child(refuser);

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(root->gui_get_press_holder() == refuser); // nothing translated: the leaf holds the pairing

	const bool leaked = Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(400, 400)), root);
	CHECK(refuser->door_hits == 2); // streamed outside its bounds
	CHECK_FALSE(leaked); // Phase B: a void answer keeps leaking to the sweep

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(400, 400), false), root));
	CHECK(refuser->door_hits == 3);
	CHECK(root->gui_get_press_holder() == nullptr);

	memdelete(refuser);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] a second button joins the holder; the last release retires it") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	SiloButton *button = memnew(SiloButton);
	button->set_size(Vector2(50, 50));
	root->add_child(button);
	button->notification(Control::NOTIFICATION_MOUSE_ENTER);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(root->gui_get_press_holder() == button);

	// The foreign code joins the mask and the holder is not stolen (monolith no-steal law); the
	// walk still runs for this press, and the button's silo stays quiet about the right button.
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(10, 10), true), root));
	CHECK(root->gui_get_press_holder() == button);

	// The first release still finds the pairing alive: the mask keeps the right button.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), false), root));
	CHECK(root->gui_get_press_holder() == button);

	// The last release empties the mask and retires the holder before delivery; the unanswered
	// right release then falls on through to the sweep.
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(10, 10), false), root));
	CHECK(root->gui_get_press_holder() == nullptr);

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][MouseLane] a stale mask without a holder refuses a foreign button code") {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	DoorProbe *door = memnew(DoorProbe);
	door->set_size(Vector2(50, 50));
	root->add_child(door);

	// Pair with the door, then a miss-press: the holder goes null while the flag waits for its
	// release (the quirk the monolith left in place).
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(root->gui_get_press_holder() == door);
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(4000, 4000), true), root));
	CHECK(root->gui_get_press_holder() == nullptr);
	const int hits_after_miss = door->door_hits;

	// The foreign code against the stale mask shares with nothing: it asks no door at all, and the
	// sweep's legs still hear it.
	const bool leaked = Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(10, 10), true), root);
	CHECK(door->door_hits == hits_after_miss);
	CHECK_FALSE(leaked);

	// The same code as the stale flag is a fresh press: it walks and pairs again.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(door->door_hits == hits_after_miss + 1);
	CHECK(root->gui_get_press_holder() == door);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), false), root));
	CHECK(root->gui_get_press_holder() == nullptr);

	memdelete(door);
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
