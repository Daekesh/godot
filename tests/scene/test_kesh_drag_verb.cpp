// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_drag_verb)

#include "core/input/input.h"
#include "core/input/kesh_drag_repository.h"
#include "core/object/message_queue.h"
#include "scene/gui/control.h"
#include "scene/gui/slider.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshDragVerb {

// The begin law's doors: the Can-Drag consent opens the session (the payload is the second leg
// and never begins anything on its own), the threshold arms what the ride carried, the climb
// stops where the pick law stops, and a widget's cancel_hold retires the pairing's gesture.

class VerbSource : public Control {
	GDCLASS(VerbSource, Control);

public:
	int begin_count = 0;
	int end_count = 0;
	int ask_count = 0;
	bool offer_consent = true;
	bool offer_payload = true;
	const StringName payload = SNAME("Kesh Verb Payload");

	bool can_drag(const Point2 &p_point) const override {
		return offer_consent;
	}

	Variant get_drag_data(const Point2 &p_point) override {
		ask_count++;
		return offer_payload ? Variant(payload) : Variant();
	}

	void _notification(int p_what) {
		switch (p_what) {
			case NOTIFICATION_DRAG_BEGIN: {
				begin_count++;
			} break;
			case NOTIFICATION_DRAG_END: {
				end_count++;
			} break;
			default: {
			} break;
		}
	}
};

// The old-law supplier: it answers the payload door and never consents. Under the begin law
// its chain must begin nothing, and its payload door must never even be asked.
class PayloadOnlySource : public Control {
	GDCLASS(PayloadOnlySource, Control);

public:
	int ask_count = 0;

	Variant get_drag_data(const Point2 &p_point) override {
		ask_count++;
		return StringName("Never Rides");
	}
};

static Ref<InputEventMouseButton> mouse_button(MouseButton p_button, const Point2 &p_at, MouseButtonMask p_mask, bool p_pressed) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_button_mask(p_mask);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventMouseMotion> mouse_motion(const Point2 &p_at, const Vector2 &p_relative, MouseButtonMask p_mask) {
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_relative(p_relative);
	ev->set_button_mask(p_mask);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

struct VerbFixture {
	Window *root = nullptr;
	VerbSource *source = nullptr;
	PayloadOnlySource *payload_only = nullptr;
	const Point2 source_pos = Point2(900, 500);
	const Point2 payload_only_pos = Point2(900, 590);

	VerbFixture() {
		root = SceneTree::get_singleton()->get_root();

		source = memnew(VerbSource);
		source->set_position(Point2(850, 450));
		source->set_size(Vector2(100, 100));
		source->set_name(SNAME("KeshVerbSource"));
		root->add_child(source);

		payload_only = memnew(PayloadOnlySource);
		payload_only->set_position(Point2(850, 560));
		payload_only->set_size(Vector2(100, 60));
		payload_only->set_name(SNAME("KeshPayloadOnly"));
		root->add_child(payload_only);

		MessageQueue::get_singleton()->flush();
	}

	~VerbFixture() {
		if (Input::get_singleton()->get_drag_repository().is_active()) {
			root->gui_cancel_drag(); // no fixture leaves a session live for the next case
			MessageQueue::get_singleton()->flush();
		}

		memdelete(payload_only);
		memdelete(source);
	}

	void press(const Point2 &p_at) {
		Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, p_at, MouseButtonMask::LEFT, true));
		MessageQueue::get_singleton()->flush();
	}

	void move(const Point2 &p_at, const Vector2 &p_relative) {
		Input::get_singleton()->parse_input_event(mouse_motion(p_at, p_relative, MouseButtonMask::LEFT));
		MessageQueue::get_singleton()->flush();
	}

	void release(const Point2 &p_at) {
		Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, p_at, MouseButtonMask::NONE, false));
		MessageQueue::get_singleton()->flush();
	}
};

TEST_CASE("[Kesh][SceneTree][DragVerb] a chain that only supplies a payload begins nothing and is never asked") {
	VerbFixture fx;

	fx.press(fx.payload_only_pos);
	fx.move(fx.payload_only_pos + Vector2(20, 0), Vector2(20, 0)); // the old-law gesture: travel past any threshold

	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK_FALSE(session.is_active());
	CHECK(fx.payload_only->ask_count == 0); // consent comes first: a refused chain never reaches the payload

	fx.release(Point2(1400, 300));
}

TEST_CASE("[Kesh][SceneTree][DragVerb] the consenting control owns the session the first held motion begins") {
	VerbFixture fx;
	fx.source->offer_payload = false;

	fx.press(fx.source_pos);
	CHECK_FALSE(fx.root->gui_is_dragging()); // the press alone opens nothing

	fx.move(fx.source_pos + Vector2(20, 0), Vector2(20, 0));
	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(session.is_active()); // consent begins on the first held motion, under the threshold
	CHECK_FALSE(session.is_armed());
	CHECK(session.get_owner_id() == fx.source->get_instance_id());
	CHECK(fx.source->ask_count == 1); // the payload was asked once, as the second leg of the begin
	CHECK(fx.source->begin_count == 0);

	fx.release(fx.source_pos);
	CHECK_FALSE(session.is_active());
	CHECK_FALSE(fx.root->gui_is_drag_successful());
	CHECK(fx.source->end_count == 1);
}

TEST_CASE("[Kesh][SceneTree][DragVerb] the consent climbs the pick chain and the payload rides from there") {
	VerbFixture fx;

	Control *leaf = memnew(Control);
	leaf->set_name(SNAME("KeshVerbLeaf"));
	leaf->set_position(Point2(10, 10));
	leaf->set_size(Vector2(80, 80));
	leaf->set_mouse_filter(Control::MOUSE_FILTER_PASS); // the climb passes through: the filter answers, the door never lied
	fx.source->add_child(leaf);
	MessageQueue::get_singleton()->flush();

	fx.press(fx.source_pos);
	fx.move(fx.source_pos + Vector2(20, 0), Vector2(20, 0));

	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(session.is_active());
	CHECK(session.is_armed()); // the climb consented at the parent, whose payload rode
	CHECK(session.get_owner_id() == fx.source->get_instance_id());
	CHECK(StringName(session.get_payload()) == fx.source->payload);
	CHECK(fx.source->ask_count == 1);

	fx.release(Point2(1400, 300));
	memdelete(leaf);
}

TEST_CASE("[Kesh][SceneTree][DragVerb] a top-level leaf stops the climb, so the chain begins nothing") {
	VerbFixture fx;

	Control *leaf = memnew(Control);
	leaf->set_name(SNAME("KeshVerbTopLeaf"));
	leaf->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	fx.source->add_child(leaf);
	leaf->set_as_top_level(true);
	leaf->set_position(Point2(860, 460));
	leaf->set_size(Vector2(80, 80));
	MessageQueue::get_singleton()->flush();

	fx.press(fx.source_pos);
	fx.move(fx.source_pos + Vector2(20, 0), Vector2(20, 0));

	CHECK_FALSE(fx.root->gui_is_dragging()); // the consenting parent sits above the top-level stop: never reached
	CHECK(fx.source->ask_count == 0);

	fx.release(Point2(1400, 300));
	memdelete(leaf);
}

TEST_CASE("[Kesh][SceneTree][DragVerb] the threshold re-asks once, so a payload that arrived after begin arms") {
	VerbFixture fx;
	fx.source->offer_payload = false;

	fx.press(fx.source_pos);
	fx.move(fx.source_pos + Vector2(2, 0), Vector2(2, 0)); // the begin: consent, empty ride, no crossing yet

	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(session.is_active());
	CHECK_FALSE(session.is_armed());
	CHECK(fx.source->ask_count == 1);

	fx.source->offer_payload = true; // the drag created its payload on the way, as a selection drag does
	fx.move(fx.source_pos + Vector2(22, 0), Vector2(20, 0)); // the crossing re-asks once and arms

	CHECK(session.is_armed());
	CHECK(StringName(session.get_payload()) == fx.source->payload);
	CHECK(fx.source->begin_count == 1);
	CHECK(fx.source->ask_count == 2);

	fx.move(fx.source_pos + Vector2(42, 0), Vector2(20, 0)); // later travels speak no third ask
	CHECK(fx.source->ask_count == 2);

	fx.release(Point2(1400, 300));
}

TEST_CASE("[Kesh][SceneTree][DragVerb] the owning widget's cancel_hold retires the grab and kills the pairing's gesture") {
	VerbFixture fx;

	Slider *slider = memnew(Slider);
	slider->set_name(SNAME("KeshVerbSlider"));
	slider->set_position(Point2(1000, 450));
	slider->set_size(Vector2(140, 20));
	fx.root->add_child(slider);
	MessageQueue::get_singleton()->flush();

	const Point2 grab_pos = Point2(1010, 460);
	fx.press(grab_pos);
	fx.move(grab_pos + Vector2(10, 0), Vector2(10, 0)); // the slider consents (editable): a bare grab of the scrub

	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(session.is_active());
	CHECK(session.get_owner_id() == slider->get_instance_id());

	slider->cancel_hold(); // the scrub's truth dies: the session beside it must die too
	CHECK_FALSE(session.is_active());
	CHECK_FALSE(fx.root->gui_is_drag_successful());

	fx.move(grab_pos + Vector2(40, 0), Vector2(30, 0)); // the pairing's door was consumed: no re-begin
	CHECK_FALSE(session.is_active());

	fx.release(grab_pos);
	memdelete(slider);
}

} // namespace TestKeshDragVerb
