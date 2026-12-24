// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_keyboard_ownership)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "core/user/kesh_user.h"
#include "scene/gui/button.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/popup.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshKeyboardOwnership {

// The keyboard law (owner rulings 2026-12-23, MR15 via MR13): the keyboard obeys the ownership chain like
// the pointer. Overlays (is_popup()) are invisible to keys; non-exclusive owner towers PASS (declines
// continue behind them); an exclusive window is the boundary - nothing behind it hears a key. At the owning
// tower the class answers before its widgets, in the native door's order: Popup's ui_cancel and the
// dialog's ui_close_dialog live on the classes and mark their own answer (the AcceptDialog family stamps
// itself exclusive at construction, so dialogs are the boundary by default). ui_input_mode gates a tower's
// own answer: PASSTHROUGH sleeps the tower and keeps its subtree live; DISABLED severs. An EXCLUSIVE tower
// stops everything whatever its mode (owner ruling 2026-12-24): hover, click, keyboard, position-free.

static Ref<InputEventKey> key(Key p_key, char32_t p_unicode = 0) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_physical_keycode(p_key);
	ev->set_unicode(p_unicode);
	ev->set_pressed(true);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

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

class PressProbe : public Button {
public:
	int presses = 0;

protected:
	void pressed() override {
		presses++;
		Button::pressed();
	}
};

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

static Popup *open_popup(Window *p_root, const Point2i &p_at, const Size2i &p_size) {
	Popup *popup = memnew(Popup);
	p_root->add_child(popup);
	popup->set_size(p_size);
	popup->popup();
	popup->set_position(p_at);
	MessageQueue::get_singleton()->flush();
	return popup;
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] typing reaches the LineEdit inside a popup tower") {
	Window *root = SceneTree::get_singleton()->get_root();

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50));
	LineEdit *edit = memnew(LineEdit);
	edit->set_position(Vector2(5, 5));
	edit->set_size(Vector2(90, 20));
	front->add_child(edit);
	MessageQueue::get_singleton()->flush();
	edit->grab_focus(); // the popup tower seats its own focus owner

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::A, U'a'), root)); // the door answers keys unseated (MR23)
	CHECK(edit->get_text() == "a"); // dead before MR15: the key never reached an embedded tower

	memdelete(front); // frees edit too
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] a plain popup passes the keyboard to the base behind it") {
	Window *root = SceneTree::get_singleton()->get_root();

	LineEdit *base = memnew(LineEdit);
	base->set_size(Vector2(100, 50));
	root->add_child(base);

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50)); // empty: its chain and leg decline
	base->grab_focus();
	MessageQueue::get_singleton()->flush();

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::A, U'a'), root));
	CHECK(base->get_text() == "a"); // PASS: a non-exclusive owner that declines lets the key walk behind it

	memdelete(front);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] an exclusive dialog swallows keys and closes on heard Escape at its own door") {
	Window *root = SceneTree::get_singleton()->get_root();

	LineEdit *base = memnew(LineEdit);
	base->set_size(Vector2(100, 50));
	root->add_child(base);
	base->grab_focus();

	ConfirmationDialog *dialog = memnew(ConfirmationDialog);
	root->add_child(dialog);
	dialog->popup();
	dialog->set_position(Vector2i(30, 30));
	MessageQueue::get_singleton()->flush();

	CHECK(dialog->is_exclusive()); // the dialog family stamps itself exclusive (dialogs.cpp), which is the keyboard's STOP marker
	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::A, U'a'), root)); // STOP: the decline leaks, nothing behind hears
	CHECK(base->get_text() == ""); // the base behind the exclusive window stays silent

	{
		LegSeat seat;
		seat.seat();
		CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // ui_close_dialog answered by AcceptDialog's own door
	}
	MessageQueue::get_singleton()->flush();
	CHECK_UNARY_FALSE(dialog->is_visible());

	memdelete(dialog);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] the popup answers Escape at its class door, unseated Escape closes nothing") {
	Window *root = SceneTree::get_singleton()->get_root();

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50));

	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // MR13 preserved: an unseated device never triggers the class door
	CHECK(front->is_visible());

	{
		LegSeat seat;
		seat.seat();
		CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // the class's answer is the consumption
	}
	MessageQueue::get_singleton()->flush();
	CHECK_UNARY_FALSE(front->is_visible()); // close_from_cancel, the popup's own verb, with the canceled reason

	memdelete(front);
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] a tooltip in front never eats Escape: the popup beneath closes, the tooltip is untold") {
	LegSeat seat;
	seat.seat();
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	base->set_tooltip_text("dwell witness");
	root->add_child(base);

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50));
	root->push_input(mouse_motion(Point2(10, 10)), true);
	root->show_tooltip(base);
	MessageQueue::get_singleton()->flush(); // the tooltip is the tail sub-window: the walk meets it BEFORE the popup
	CHECK(root->gui_get_tooltip_control() != nullptr);

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // overlays are invisible to keys: the popup answers
	CHECK(root->gui_get_tooltip_control() != nullptr); // the keyboard tells the tooltip nothing (owner ruling 2026-12-23)

	MessageQueue::get_singleton()->flush();
	CHECK_UNARY_FALSE(front->is_visible());

	root->cancel_tooltip();
	MessageQueue::get_singleton()->flush();
	memdelete(base);
	memdelete(front);
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] window focus follows a click into a tower, even one the tower declines") {
	Window *root = SceneTree::get_singleton()->get_root();

	Window *a = memnew(Window); // a plain embedded window: an owner tower that the _parent_focused law never retires
	a->set_size(Vector2i(80, 40));
	root->add_child(a);
	a->show();
	a->set_position(Vector2i(20, 20));

	Popup *f = open_popup(root, Point2i(30, 30), Size2i(100, 50)); // over a's right half, empty: it declines
	MessageQueue::get_singleton()->flush();
	CHECK(root->get_focused_subwindow() == f); // the newest window holds the seat

	// Click (40,40): inside f and inside a. f's empty tower declines the click (nothing under the cursor) and a's
	// tower declines too - yet a's window is seated anyway (upstream's any-embed-mousedown grab, ruling 2026-12-23).
	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(40, 40), true), root));
	CHECK(root->get_focused_subwindow() == a); // the walk reached a, and its window took the seat
	CHECK(f->is_visible()); // an inside click is no ending for f: the outside law never fired

	memdelete(f);
	memdelete(a);
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] a DISABLED popup is severed from both lanes") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	root->add_child(base);

	LineEdit *base_edit = memnew(LineEdit);
	base_edit->set_position(Vector2(0, 60));
	base_edit->set_size(Vector2(90, 20));
	root->add_child(base_edit);

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50));
	LineEdit *inner = memnew(LineEdit);
	inner->set_position(Vector2(5, 5));
	inner->set_size(Vector2(90, 20));
	front->add_child(inner);
	MessageQueue::get_singleton()->flush();
	inner->grab_focus(); // both towers seat a focus owner: only the live one may answer
	base_edit->grab_focus();
	front->set_ui_input_mode(Viewport::UI_INPUT_MODE_DISABLED);
	MessageQueue::get_singleton()->flush();

	root->push_input(mouse_motion(Point2(40, 40)), true); // over the disabled popup, at base button
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(40, 40), true), root));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(40, 40), false), root);
	CHECK(base->presses == 1); // the disabled tower is invisible to the pointer walk too

	base_edit->grab_focus(); // the click seated the button (focus follows the click): re-seat the LineEdit for the keyboard half
	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::A, U'a'), root));
	CHECK(base_edit->get_text() == "a"); // and to the keyboard walk
	CHECK(inner->get_text() == ""); // the severed tower answers nothing even with its own focus seat
	CHECK(front->is_visible()); // severing is not closing

	front->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED);
	memdelete(front); // frees inner too
	memdelete(base_edit);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][KeyboardOwnership] a DISABLED exclusive tower prevents all input") {
	LegSeat seat;
	seat.seat();
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(120, 80));
	root->add_child(base);

	LineEdit *base_edit = memnew(LineEdit);
	base_edit->set_position(Vector2(0, 90));
	base_edit->set_size(Vector2(90, 20));
	root->add_child(base_edit);
	base_edit->grab_focus();

	ConfirmationDialog *dialog = memnew(ConfirmationDialog);
	root->add_child(dialog);
	dialog->popup();
	dialog->set_position(Vector2i(30, 30));
	MessageQueue::get_singleton()->flush();
	dialog->set_ui_input_mode(Viewport::UI_INPUT_MODE_DISABLED); // the uncancellable modal: the tower is voiced off, the boundary stands (owner ruling 2026-12-24)
	MessageQueue::get_singleton()->flush();

	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::A, U'a'), root)); // keyboard: halted at the boundary, the pass leaks
	CHECK(base_edit->get_text() == ""); // the base behind the frozen dialog stays silent

	CHECK_UNARY_FALSE(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // voiceless: the dialog cannot be canceled, and no cancel law behind it fires
	MessageQueue::get_singleton()->flush();
	CHECK(dialog->is_visible());

	root->push_input(mouse_motion(Point2(50, 50)), true); // inside dialog and base: the hover dies at the boundary
	CHECK_UNARY_FALSE(base->is_hovered());
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 50), true), root)); // the boundary swallows, as the voiced dialog holds
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 50), false), root);
	CHECK(base->presses == 0); // and the base behind it never happened

	dialog->set_ui_input_mode(Viewport::UI_INPUT_MODE_ENABLED); // the dial back: the voiced dialog answers again and still shields the base (STOP)
	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // ui_close_dialog at the dialog's own class door
	MessageQueue::get_singleton()->flush();
	CHECK_UNARY_FALSE(dialog->is_visible());

	memdelete(dialog);
	memdelete(base_edit);
	memdelete(base);
}

} // namespace TestKeshKeyboardOwnership
