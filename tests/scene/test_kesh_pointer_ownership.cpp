// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_pointer_ownership)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "core/user/kesh_user.h"
#include "scene/gui/button.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/popup.h"
#include "scene/gui/popup_menu.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshPointerOwnership {

// The ownership law (owner ruling 2026-12-23, MR15): the lane delivers, the class decides. Owners answer
// inside their rect and decide outside it (Popup closes, a dialog holds, the base declines); passive
// overlays hold nothing at all; wheel and motion stop at the tip; releases follow the pairing anywhere.
// An exclusive tower stops everything (owner ruling 2026-12-24): its decline ends the walk position-free,
// no hover lives behind it, and its arrival cancels what lives below - hover, pairing holds (class
// reaction, no activation), dwell timers, and popup panels retired by their own law (popup_hide fires).

class PressProbe : public Button {
public:
	int presses = 0;

protected:
	void pressed() override {
		presses++;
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

static Ref<InputEventKey> key(Key p_key) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_pressed(true);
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

// Hover truth is push-input's product (its _update_mouse_over hop), and BaseButton gates its press
// answer on it: witnesses that expect a full click precede the dispatched press with a pushed motion,
// mirroring how a real cursor arrives.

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

TEST_CASE("[Kesh][SceneTree][PointerOwnership] the frontmost owner answers inside its rect and the base never hears") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	root->add_child(base);

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50)); // covers base's (30..100, 30..50)
	PressProbe *inner = memnew(PressProbe);
	inner->set_size(Vector2(100, 50));
	front->add_child(inner);
	MessageQueue::get_singleton()->flush();
	root->push_input(mouse_motion(Point2(40, 40)), true); // hover the inner: the walk hops the hover into the popup's tower (MR15's owners take hover)

	// The click closes the embedded-tower gap: the popup's own tower answers it, base's walk never runs.
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(40, 40), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(40, 40), false), root)); // the release follows the pairing into the popup's tower
	CHECK(inner->presses == 1);
	CHECK(base->presses == 0); // the base behind the owner stays silent (MR15)

	memdelete(front); // frees inner too
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] a click outside the popup closes it once and presses nothing") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	root->add_child(base);

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50));
	root->push_input(mouse_motion(Point2(5, 5)), true); // hover base where the popup cannot reach

	SIGNAL_WATCH(base, "button_down");
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(5, 5), true), root)); // inside base, outside the popup
	SIGNAL_CHECK_FALSE("button_down"); // the popup's retirement IS the handling: the click presses nothing behind it
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(5, 5), false), root);

	MessageQueue::get_singleton()->flush(); // Popup::_close_pressed hides deferred
	CHECK_UNARY_FALSE(front->is_visible());

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(5, 5), true), root)); // the chain is gone: base answers now
	SIGNAL_CHECK("button_down", { { } });
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(5, 5), false), root);
	SIGNAL_UNWATCH(base, "button_down");

	memdelete(front);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] wheel behind the popup is swallowed by the chain") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	root->add_child(base);

	Popup *front = open_popup(root, Point2i(30, 30), Size2i(100, 50));

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(200, 200), true), root)); // wheel stops at the tip, outside or not
	CHECK(front->is_visible()); // a wheel turn tells the popup nothing: no notification fires for it
	CHECK(root->gui_get_press_holder() == nullptr); // the swallowed wheel paired nothing behind the chain
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(200, 200), false), root);
	CHECK(base->presses == 0);

	memdelete(front);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] a passive overlay retires on the click and the click continues") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	base->set_tooltip_text("dwell witness");
	root->add_child(base);
	root->push_input(mouse_motion(Point2(10, 10)), true); // hover first: the click's BaseButton answer needs hover truth, and the enter fires before any tooltip exists
	root->show_tooltip(base);
	MessageQueue::get_singleton()->flush();
	CHECK(root->gui_get_tooltip_control() != nullptr);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), true), root));
	CHECK(root->gui_get_tooltip_control() == nullptr); // retired by the overlay's own reaction, not by the lane
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(10, 10), false), root);
	CHECK(base->presses == 1); // and the widget beneath still got the click: the overlay held nothing

	root->cancel_tooltip();
	MessageQueue::get_singleton()->flush();
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] wheel over a tooltip tells it nothing and presses nothing") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	base->set_tooltip_text("dwell witness");
	root->add_child(base);
	root->show_tooltip(base);
	MessageQueue::get_singleton()->flush();
	CHECK(root->gui_get_tooltip_control() != nullptr);

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(10, 10), true), root);
	CHECK(root->gui_get_tooltip_control() != nullptr); // a wheel turn is not a click: the tooltip holds its place
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(10, 10), false), root);
	CHECK(base->presses == 0);

	root->cancel_tooltip();
	MessageQueue::get_singleton()->flush();
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] Escape no longer dies in a tooltip") {
	LegSeat seat;
	seat.seat();
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	base->set_tooltip_text("dwell witness");
	root->add_child(base);
	root->push_input(mouse_motion(Point2(10, 10)), true); // hover first, before any tooltip exists (the enter fires harmlessly)
	root->show_tooltip(base);
	MessageQueue::get_singleton()->flush();
	CHECK(root->gui_get_tooltip_control() != nullptr);

	Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root); // an unanswered resolved ui_cancel leaks the pass: the witness is the tooltip's survival
	CHECK(root->gui_get_tooltip_control() != nullptr); // a passive overlay blocks nothing for keys (owner ruling 2026-12-23)

	root->cancel_tooltip();
	MessageQueue::get_singleton()->flush();
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] a held dialog ignores background clicks") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(100, 50));
	root->add_child(base);

	AcceptDialog *dialog = memnew(AcceptDialog);
	root->add_child(dialog);
	dialog->set_size(Vector2i(120, 80));
	dialog->popup();
	dialog->set_position(Vector2i(30, 30));
	MessageQueue::get_singleton()->flush();

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(5, 5), true), root)); // the held dialog swallows
	CHECK(dialog->is_visible()); // held: it does not flinch
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(5, 5), false), root);
	MessageQueue::get_singleton()->flush();
	CHECK(dialog->is_visible());
	CHECK(base->presses == 0); // and the press behind it never happened

	memdelete(dialog);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] an exclusive tower stops the pointer everywhere") {
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(200, 80));
	root->add_child(base);

	Window *tower = memnew(Window); // a plain window: exclusivity stamped by hand
	root->add_child(tower);
	tower->set_size(Vector2i(100, 60));
	tower->show();
	tower->set_position(Vector2i(20, 20));
	tower->set_exclusive(true); // stamped over a live tower: the arrival sweep rides the stamp, not the show
	MessageQueue::get_singleton()->flush();

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 40), true), root)); // inside its rect over the base: the tower declines and the boundary holds
	CHECK(base->presses == 0);
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(50, 40), false), root);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(150, 40), true), root)); // outside its rect too: exclusive is position-free
	CHECK(base->presses == 0);
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(150, 40), false), root);

	root->push_input(mouse_motion(Point2(150, 40)), true); // and behind the boundary nothing is hovered
	CHECK_UNARY_FALSE(base->is_hovered());

	tower->hide();
	root->push_input(mouse_motion(Point2(150, 40)), true); // the boundary gone: the hover falls through again
	CHECK(base->is_hovered());

	memdelete(tower);
	memdelete(base);
}

TEST_CASE("[Kesh][SceneTree][PointerOwnership] an exclusive arrival retires popups and cancels holds behind it") {
	LegSeat seat;
	seat.seat(); // the dialog's escape door runs heard, for the close half
	Window *root = SceneTree::get_singleton()->get_root();

	PressProbe *base = memnew(PressProbe);
	base->set_size(Vector2(120, 60));
	root->add_child(base);

	root->push_input(mouse_motion(Point2(60, 30)), true);
	CHECK(base->is_hovered());
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(60, 30), true), root)); // a press seats the pairing on the button

	PopupMenu *menu = memnew(PopupMenu); // a context menu no user will ever click away from...
	root->add_child(menu);
	menu->add_item("One");
	menu->popup(Rect2i(200, 20, 80, 40));
	PopupMenu *sub = memnew(PopupMenu); // ...and a second menu above it: the chain coexists, focus moves never close popups
	root->add_child(sub);
	sub->add_item("Deep");
	sub->popup(Rect2i(280, 30, 80, 40));
	MessageQueue::get_singleton()->flush();
	CHECK(menu->is_visible());
	CHECK(sub->is_visible()); // both exist: no exclusive boundary stands, nothing retires

	ConfirmationDialog *dialog = memnew(ConfirmationDialog); // the random confirm: the arrival alone acts
	root->add_child(dialog);
	dialog->popup();
	MessageQueue::get_singleton()->flush(); // _close_pressed hides deferred: the retire lands at flush, popup_hide with it

	CHECK_UNARY_FALSE(menu->is_visible()); // the sweep retires popups below the boundary by their own law
	CHECK_UNARY_FALSE(sub->is_visible());
	CHECK_UNARY_FALSE(base->is_hovered()); // and the hover it held dies with the sweep

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(60, 30), false), root)); // the release meets the boundary: pairing canceled, nothing routes behind
	MessageQueue::get_singleton()->flush();
	CHECK(base->presses == 0); // the canceled hold ends as a release outside: no activation follows

	CHECK(Input::get_singleton()->dispatch_routing_pass(key(Key::ESCAPE), root)); // the voiced dialog answers at its own door
	MessageQueue::get_singleton()->flush();
	CHECK_UNARY_FALSE(dialog->is_visible());

	root->push_input(mouse_motion(Point2(60, 30)), true); // with the boundary gone the base lives again
	CHECK(base->is_hovered());
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(60, 30), true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(60, 30), false), root));
	CHECK(base->presses == 1); // one clean click: the pairing machinery rearms

	memdelete(dialog);
	memdelete(sub);
	memdelete(menu);
	memdelete(base);
}

} // namespace TestKeshPointerOwnership
