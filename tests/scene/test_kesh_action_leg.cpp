// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_action_leg)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/message_queue.h"
#include "core/user/kesh_user.h"
#include "scene/gui/button.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/popup.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshActionLeg {

// The action leg's law (owner ruling 2026-12-23): an unseated device may answer doors with keys, but only a
// heard seat triggers Actions - navigation, popup close. Pad events ride the seat's device id; the filter
// reads ids, not device classes.

class LegSeat {
public:
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	Ref<KeshUser> user;

	void seat() {
		game.instantiate();
		SceneTree::get_singleton()->set_current_game(game);
		player = game->create_player(0);
		user = Engine::get_singleton()->create_user();
		user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
		player->set_user(user);
	}

	~LegSeat() {
		if (user.is_valid()) {
			player->set_user(Ref<KeshUser>());
			user->deactivate();
		}
		SceneTree::get_singleton()->set_current_game(Ref<KeshGame>());
	}
};

static Ref<InputEventKey> key(Key p_key, bool p_shift = false) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_shift_pressed(p_shift);
	ev->set_pressed(true);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventJoypadButton> pad_button(JoyButton p_button, bool p_pressed = true) {
	Ref<InputEventJoypadButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventJoypadMotion> pad_motion(JoyAxis p_axis, real_t p_value) {
	Ref<InputEventJoypadMotion> ev;
	ev.instantiate();
	ev->set_axis(p_axis);
	ev->set_axis_value(p_value);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Button *make_button(const char *p_name) {
	Button *button = memnew(Button);
	button->set_name(p_name);
	button->set_size(Vector2(50, 20));
	SceneTree::get_singleton()->get_root()->add_child(button);
	return button;
}

TEST_CASE("[Kesh][SceneTree][ActionLeg] a seated keyboard walks focus; Shift+Tab walks back") {
	LegSeat seat;
	seat.seat();
	Window *root = SceneTree::get_singleton()->get_root();

	Button *b0 = make_button("leg_b0");
	Button *b1 = make_button("leg_b1");
	Button *b2 = make_button("leg_b2");
	b0->grab_focus();

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::TAB), root));
	CHECK(b1->has_focus());

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::TAB, true), root));
	CHECK(b0->has_focus());

	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::DOWN), root));
	CHECK(b0->has_focus()); // no focus neighbours authored: a neighbour key that moves nothing leaks on

	memdelete(b0);
	memdelete(b1);
	memdelete(b2);
}

TEST_CASE("[Kesh][SceneTree][ActionLeg] an unseated keyboard still answers the door but triggers no navigation") {
	Window *root = SceneTree::get_singleton()->get_root();

	Button *b0 = make_button("leg_u_b0");
	LineEdit *edit = memnew(LineEdit);
	edit->set_size(Vector2(80, 20));
	root->add_child(edit);

	b0->grab_focus();
	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::TAB), root));
	CHECK(b0->has_focus()); // navigation is an Action: unheard hardware cannot trigger it, so the seat holds

	edit->grab_focus();
	Ref<InputEventKey> typed = key(Key::A);
	typed->set_unicode('a');
	Input::get_singleton()->dispatch_routing_pass(typed, root);
	CHECK(edit->get_text() == "a"); // typing is a direct key response: the door answers it unseated

	memdelete(b0);
	memdelete(edit);
}

TEST_CASE("[Kesh][SceneTree][ActionLeg] pad-A presses the focused Button only through a heard seat") {
	// The editor-default InputMap is keyboard-only (upstream's load_default filter): the witness authors
	// ui_use's pad half the way a game project's saved map holds it (the MR20 bundle).
	Ref<InputEventJoypadButton> pad_a = InputEventJoypadButton::create_reference(JoyButton::A);
	InputMap::get_singleton()->action_add_event(SNAME("ui_use"), pad_a);

	Window *root = SceneTree::get_singleton()->get_root();
	Button *button = make_button("leg_pad_b");
	button->grab_focus();
	SIGNAL_WATCH(button, "button_down");

	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(pad_button(JoyButton::A), root));
	SIGNAL_CHECK_FALSE("button_down"); // an unseated device never triggers Actions, including the door's Use branch

	LegSeat seat;
	seat.seat();

	CHECK(Input::get_singleton()->dispatch_routing_pass(pad_button(JoyButton::A), root));
	Array down_emissions;
	down_emissions.push_back(Array()); // one emission, no arguments
	SIGNAL_CHECK("button_down", down_emissions); // the same ui_use branch the mouse Use answers (MR14)
	SIGNAL_WATCH(button, "button_up");

	CHECK(Input::get_singleton()->dispatch_routing_pass(pad_button(JoyButton::A, false), root));
	Array up_emissions;
	up_emissions.push_back(Array());
	SIGNAL_CHECK("button_up", up_emissions); // the release retires the hold: a full Use cycle through the door

	SIGNAL_UNWATCH(button, "button_down");
	SIGNAL_UNWATCH(button, "button_up");
	InputMap::get_singleton()->action_erase_event(SNAME("ui_use"), pad_a);
	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][ActionLeg] heard Escape closes the frontmost popup; unseated Escape closes nothing") {
	Window *root = SceneTree::get_singleton()->get_root();

	Popup *back = memnew(Popup);
	root->add_child(back);
	back->set_size(Vector2i(50, 50));
	back->popup();

	Popup *front = memnew(Popup);
	root->add_child(front);
	front->set_size(Vector2i(50, 50));
	front->popup();

	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root));
	CHECK(front->is_visible());
	CHECK(back->is_visible());

	LegSeat seat;
	seat.seat();

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root));
	MessageQueue::get_singleton()->flush(); // Popup::_close_pressed hides deferred: the queue drain is the close landing
	CHECK_UNARY_FALSE(front->is_visible()); // z-order front-first: the frontmost popup answers first (a back-first walk would have hidden 'back')
	CHECK_UNARY_FALSE(back->is_visible()); // the embedder's refocus closes the sibling popup too (Popup::_parent_focused law)

	// Nothing left to close: the walk stays silent. (The pass still consumes this resolved ui_cancel by
	// Window doctrine, so the absence of a close is what phase 2 already proved, not the return value.)
	Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root);

	memdelete(front);
	memdelete(back);
}

TEST_CASE("[Kesh][SceneTree][ActionLeg] Commit submits the focused LineEdit and never moves the caret") {
	LegSeat seat;
	seat.seat();
	Window *root = SceneTree::get_singleton()->get_root();

	LineEdit *edit = memnew(LineEdit);
	edit->set_size(Vector2(80, 20));
	root->add_child(edit);
	edit->set_text("hello");
	edit->set_caret_column(2);
	edit->grab_focus();

	SignalWatcher::get_singleton()->watch_signal(edit, "text_submitted");
	const bool consumed = Input::get_singleton()->dispatch_routing_pass(key(Key::ENTER), root);
	CHECK(consumed);
	Array submitted_args = { { String("hello") } }; // the submitted text is the signal's one argument
	SIGNAL_CHECK("text_submitted", submitted_args);
	SignalWatcher::get_singleton()->unwatch_signal(edit, "text_submitted");
	CHECK_EQ(edit->get_caret_column(), 2); // a Commit that moved the caret would prove a second handler ran

	memdelete(edit);
}

TEST_CASE("[Kesh][SceneTree][ActionLeg] a stick push walks focus once while held") {
	Ref<InputEventJoypadMotion> bind;
	bind.instantiate();
	bind->set_axis(JoyAxis::LEFT_X);
	bind->set_axis_value(1.0);
	bind->set_device(InputMap::ALL_DEVICES); // InputEvent's member default is device 0 (pad slot 0): unstamped, InputMap's device gate refuses it for composite-id events
	InputMap::get_singleton()->action_add_event(SNAME("ui_focus_next"), bind);

	LegSeat seat;
	seat.seat();
	Window *root = SceneTree::get_singleton()->get_root();

	Button *b0 = make_button("leg_s_b0");
	Button *b1 = make_button("leg_s_b1");
	b0->grab_focus();

	CHECK(Input::get_singleton()->dispatch_routing_pass(pad_motion(JoyAxis::LEFT_X, 1.0), root)); // the deadzone crossing is the edge
	CHECK(b1->has_focus());

	// A held stick resolves the Action, so the pass consumes by Window doctrine; what must not happen again
	// is the MOVE - the deadzone crossing is the only edge.
	Input::get_singleton()->dispatch_routing_pass(pad_motion(JoyAxis::LEFT_X, 1.0), root);
	CHECK(b1->has_focus()); // held stick: no second edge, no second move

	Input::get_singleton()->dispatch_routing_pass(pad_motion(JoyAxis::LEFT_X, 0.0), root); // sub-deadzone frames re-arm the edge
	b0->grab_focus();
	CHECK(Input::get_singleton()->dispatch_routing_pass(pad_motion(JoyAxis::LEFT_X, 1.0), root));
	CHECK(b1->has_focus());

	InputMap::get_singleton()->action_erase_event(SNAME("ui_focus_next"), bind);
	memdelete(b0);
	memdelete(b1);
}

} // namespace TestKeshActionLeg
