// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_mouse_dwell)

#include "core/input/input.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshMouseDwell {

// The dwell law's observable is the timer's IDENTITY across hover moves; the popup surface itself is untouched
// upstream code (probe territory). Presses ride Input::parse_input_event so the button-mask law is real.

static Ref<InputEventMouseMotion> mouse_motion(const Point2 &p_at) {
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventMouseButton> mouse_button(MouseButton p_button, bool p_pressed, const Point2 &p_at) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static void clear_mouse_buttons() {
	for (MouseButton code : { MouseButton::LEFT, MouseButton::RIGHT, MouseButton::MIDDLE }) {
		Input::get_singleton()->parse_input_event(mouse_button(code, false, Point2(0, 0)));
	}
}

TEST_CASE("[Kesh][SceneTree][MouseDwell] dwell keys on the tooltip owner, not the hover leaf") {
	Window *root = SceneTree::get_singleton()->get_root();
	const bool embed_was = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true);
	clear_mouse_buttons();

	Button *owner_button = memnew(Button);
	owner_button->set_tooltip_text("Open");
	owner_button->set_size(Vector2(100, 40));
	root->add_child(owner_button);

	Label *child = memnew(Label);
	child->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	child->set_position(Vector2(20, 0));
	child->set_size(Vector2(60, 40));
	owner_button->add_child(child);

	Button *other = memnew(Button);
	other->set_tooltip_text("Other");
	other->set_position(Vector2(200, 0));
	other->set_size(Vector2(100, 40));
	root->add_child(other);

	// The owner's own ground arms the dwell on the owner.
	root->push_input(mouse_motion(Point2(5, 5)), true);
	Ref<SceneTreeTimer> dwell = root->gui_get_tooltip_timer();
	CHECK(dwell.is_valid());
	CHECK(root->gui_get_tooltip_control() == owner_button);

	// Motion within the owner's own ground: same timer.
	root->push_input(mouse_motion(Point2(10, 12)), true);
	CHECK(root->gui_get_tooltip_timer() == dwell);

	// Onto the PASS child: hover re-fires (MR26), dwell holds (MR4 core).
	root->push_input(mouse_motion(Point2(50, 20)), true);
	CHECK(root->gui_get_tooltip_timer() == dwell);
	CHECK(root->gui_get_tooltip_control() == owner_button);

	// Crossing to another owner re-arms from scratch.
	root->push_input(mouse_motion(Point2(250, 20)), true);
	CHECK(root->gui_get_tooltip_timer().is_valid());
	CHECK(root->gui_get_tooltip_timer() != dwell);
	CHECK(root->gui_get_tooltip_control() == other);

	// Hover out disarms.
	root->push_input(mouse_motion(Point2(4000, 4000)), true);
	CHECK(root->gui_get_tooltip_timer().is_null());
	CHECK(root->gui_get_tooltip_control() == nullptr);

	root->set_embedding_subwindows(embed_was);
	memdelete(child);
	memdelete(other);
	memdelete(owner_button);
}

TEST_CASE("[Kesh][SceneTree][MouseDwell] a click hides the dwell and pressed motion never re-arms it") {
	Window *root = SceneTree::get_singleton()->get_root();
	const bool embed_was = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true);
	clear_mouse_buttons();

	Button *button = memnew(Button);
	button->set_tooltip_text("Tip");
	button->set_size(Vector2(100, 40));
	root->add_child(button);

	root->push_input(mouse_motion(Point2(5, 5)), true);
	CHECK(root->gui_get_tooltip_timer().is_valid());

	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, true, Point2(5, 5)));
	CHECK(root->gui_get_tooltip_timer().is_null());
	CHECK(root->gui_get_tooltip_control() == nullptr);

	// Scrubbing is not hovering: pressed motion holds the dwell dead.
	root->push_input(mouse_motion(Point2(50, 20)), true);
	CHECK(root->gui_get_tooltip_timer().is_null());

	// Release makes hover truth of the cursor's rest spot again.
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, false, Point2(50, 20)));
	CHECK(root->gui_get_tooltip_timer().is_valid());
	CHECK(root->gui_get_tooltip_control() == button);

	root->push_input(mouse_motion(Point2(4000, 4000)), true);
	root->set_embedding_subwindows(embed_was);
	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][MouseDwell] a custom-tooltip widget with no text still arms the dwell") {
	// make_custom_tooltip is the second tooltip surface: a widget may render its popup as any
	// Control and keep tooltip_text empty. Arming must not speak through text alone.
	class CustomTipButton : public Button {
	public:
		Control *make_custom_tooltip(const String &p_text) const override {
			Label *content = memnew(Label);
			content->set_text("Custom");
			return content;
		}
	};

	Window *root = SceneTree::get_singleton()->get_root();
	const bool embed_was = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true);
	clear_mouse_buttons();

	CustomTipButton *custom = memnew(CustomTipButton);
	custom->set_size(Vector2(100, 40));
	root->add_child(custom);

	root->push_input(mouse_motion(Point2(5, 5)), true);
	CHECK(root->gui_get_tooltip_timer().is_valid());
	CHECK(root->gui_get_tooltip_control() == custom);

	root->push_input(mouse_motion(Point2(4000, 4000)), true);
	CHECK(root->gui_get_tooltip_timer().is_null());

	root->set_embedding_subwindows(embed_was);
	memdelete(custom);
}

} // namespace TestKeshMouseDwell
