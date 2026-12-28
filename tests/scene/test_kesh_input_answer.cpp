// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_input_answer)

#include "core/input/input.h"
#include "scene/gui/control.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshInputAnswer {

// The answer rides the event: consumption is a Delivery Section stamped on the InputEvent by its
// acceptor (FIRST-WINS, named responder), every delivery head shears the section, the tower keeps
// only the Last-Delivery Pointer behind the handling door. The probes consume through the
// parameterless door, which answers from the dispatcher's live offer.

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

static Ref<InputEventKey> key_press(Key p_key) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_pressed(true);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

class AnswerProbe : public Control {
public:
	int door_hits = 0;
	bool answers = true;
	Ref<InputEvent> first_heard;

protected:
	void gui_input(const Ref<InputEvent> &p_event) override {
		door_hits++;
		if (first_heard.is_null()) {
			first_heard = p_event;
		}
		if (answers) {
			p_event->consume(); // the parameterless door: the offer answers
		}
	}
};

class DoubleAnswerProbe : public Control {
public:
	Control *decoy = nullptr;

protected:
	void gui_input(const Ref<InputEvent> &p_event) override {
		p_event->consume(); // the first answer names the offer (this control)
		p_event->consume(decoy); // a second answer must leave the section untouched
	}
};

static AnswerProbe *make_probe(Window *p_root, const Point2 &p_at, const Vector2 &p_size) {
	AnswerProbe *probe = memnew(AnswerProbe);
	probe->set_position(p_at);
	probe->set_size(p_size);
	p_root->add_child(probe);
	return probe;
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] a consuming candidate names itself on the source event") {
	Window *root = SceneTree::get_singleton()->get_root();
	AnswerProbe *probe = make_probe(root, Point2(500, 240), Vector2(100, 100));

	const Ref<InputEventMouseButton> ev = mouse_button(MouseButton::LEFT, Point2(540, 280), true);
	CHECK_FALSE(ev->is_consumed());
	CHECK(Input::get_singleton()->dispatch_routing_pass(ev, root));

	// The candidate answered on its local copy; the propagation law put the answer on the source.
	CHECK(ev->is_consumed());
	CHECK(ev->get_responder() == probe);
	CHECK(ev->get_responder_id() == probe->get_instance_id());

	root->remove_child(probe);
	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] the first answer wins") {
	Window *root = SceneTree::get_singleton()->get_root();
	DoubleAnswerProbe *probe = memnew(DoubleAnswerProbe);
	probe->set_position(Point2(500, 240));
	probe->set_size(Vector2(100, 100));
	AnswerProbe *decoy = make_probe(root, Point2(100, 100), Vector2(50, 50));
	probe->decoy = decoy;
	root->add_child(probe);

	const Ref<InputEventMouseButton> ev = mouse_button(MouseButton::LEFT, Point2(540, 280), true);
	CHECK(Input::get_singleton()->dispatch_routing_pass(ev, root));
	CHECK(ev->get_responder() == probe); // the second answer named the decoy and changed nothing
	CHECK(decoy->door_hits == 0); // the walk halted at the answer

	root->remove_child(probe);
	memdelete(probe);
	root->remove_child(decoy);
	memdelete(decoy);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] consume without an offer or a principal is refused") {
	Ref<InputEventKey> ev = key_press(Key::A);
	ev->consume(); // parameterless and nobody is being asked: development error, no stamp
	CHECK_FALSE(ev->is_consumed());
	CHECK(ev->get_responder() == nullptr);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] an explicit principal answers by name") {
	Control *named = memnew(Control);
	Ref<InputEventKey> ev = key_press(Key::A);
	ev->consume(named);
	CHECK(ev->is_consumed());
	CHECK(ev->get_responder() == named);
	memdelete(named);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] the delivery head shears a stale answer") {
	Window *root = SceneTree::get_singleton()->get_root();
	AnswerProbe *probe = make_probe(root, Point2(500, 240), Vector2(100, 100)); // unfocused, away from the shot

	const Ref<InputEventKey> ev = key_press(Key::A); // no action bound, no focus owner: nobody will answer
	ev->consume(probe); // a stale answer from a previous round of life
	CHECK(ev->is_consumed());

	root->push_input(ev, true); // local coords: this very event re-enters the tower and the head shears it

	CHECK_FALSE(ev->is_consumed()); // the stale answer is gone and the empty tower answered nothing
	CHECK(probe->door_hits == 0);
	CHECK(root->get_last_delivery_event() == ev);
	CHECK_FALSE(root->is_input_handled()); // the door reads this delivery's answer, not the stale one

	root->remove_child(probe);
	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] the Last-Delivery Pointer is the handling door's subject") {
	Window *root = SceneTree::get_singleton()->get_root();
	AnswerProbe *probe = make_probe(root, Point2(500, 240), Vector2(100, 100));
	probe->set_focus_mode(Control::FOCUS_ALL);
	probe->grab_focus();

	const Ref<InputEventKey> answered = key_press(Key::ENTER); // the focus door asks the probe: it answers
	root->push_input(answered, true);
	CHECK(probe->door_hits == 1);
	CHECK(root->get_last_delivery_event() == answered);
	CHECK(root->is_input_handled()); // the push's event answered, so the tower reports handling

	probe->answers = false;
	const Ref<InputEventKey> leak = key_press(Key::A); // unbound and refused: this delivery answers nothing
	root->push_input(leak, true); // a fresh delivery overwrites the pointer
	CHECK(root->get_last_delivery_event() == leak);
	CHECK(probe->door_hits == 2);
	CHECK_FALSE(root->is_input_handled()); // the answered key is no longer the door's subject
	CHECK(answered->is_consumed()); // the pointer moved, the answered event kept its own truth

	root->remove_child(probe);
	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] the scripted pulse rides its own answer") {
	Window *root = SceneTree::get_singleton()->get_root();
	AnswerProbe *probe = make_probe(root, Point2(500, 240), Vector2(100, 100));

	probe->use(); // press and release pulses: fresh events, each carrying its own empty section

	CHECK(probe->door_hits == 2);
	CHECK(probe->first_heard.is_valid());
	CHECK(probe->first_heard->is_consumed());
	CHECK(probe->first_heard->get_responder() == probe); // use() stamped the offer as this control
	CHECK(Object::cast_to<InputEventAction>(*probe->first_heard) != nullptr);

	root->remove_child(probe);
	memdelete(probe);
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] the answer outlives a freed responder") {
	Control *probe = memnew(Control);
	const ObjectID id = probe->get_instance_id();
	Ref<InputEventKey> ev = key_press(Key::A);
	ev->consume(probe);
	memdelete(probe);

	CHECK(ev->is_consumed());
	CHECK(ev->get_responder() == nullptr); // the object is gone
	CHECK(ev->get_responder_id() == id); // the answer still names where the acceptance came from
}

TEST_CASE("[Kesh][SceneTree][InputAnswer] the key lane's focus door offers the focus owner") {
	Window *root = SceneTree::get_singleton()->get_root();
	AnswerProbe *probe = make_probe(root, Point2(500, 240), Vector2(100, 100));
	probe->set_focus_mode(Control::FOCUS_ALL);
	probe->grab_focus();

	const Ref<InputEventKey> ev = key_press(Key::ENTER);
	CHECK(Input::get_singleton()->dispatch_routing_pass(ev, root));
	CHECK(probe->door_hits == 1);
	CHECK(ev->get_responder() == probe); // the focus door stamped the offer, so the bare answer named the probe

	root->remove_child(probe);
	memdelete(probe);
}

} // namespace TestKeshInputAnswer
