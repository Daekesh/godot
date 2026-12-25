// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_use_intent)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/class_db.h"
#include "core/object/message_queue.h"
#include "core/templates/list.h"
#include "core/user/kesh_user.h"
#include "scene/gui/button.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshUseIntent {

// The Use-commit law (spec input-mouse MR22/OQ6, owner rulings 2026-12-25): the pairing is the press edge,
// exactly one retirement settles it, and a failed pair's retirement arrives stamped CANCELLED. The witnesses
// are the seated Player's game-notify seat and the Button's own signals: the lane delivers, the class decides.

class UseWitness : public KeshRefCountedConsumer {
public:
	struct Record {
		StringName action;
		bool pressed = false;
		bool cancelled = false;
		ObjectID target;
		Ref<InputEvent> source;
	};

	Vector<Record> seen;

	bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		Record record;
		record.action = p_action_event->get_action_name();
		record.pressed = p_action_event->is_pressed();
		record.cancelled = p_action_event->is_cancelled();
		record.source = p_action_event->get_source_event();
		const Object *target = p_action_event->get_target_widget();
		record.target = target != nullptr ? target->get_instance_id() : ObjectID();
		seen.push_back(record);
		return false; // witness only: the shotgun broadcast is never halted from the seat
	}
};

class UseSeat {
public:
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	Ref<KeshUser> user;

	void seat(bool p_activate = true) {
		game.instantiate();
		SceneTree::get_singleton()->set_current_game(game);
		player = game->create_player(0);
		if (p_activate) {
			user = Engine::get_singleton()->create_user();
			user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
			player->set_user(user);
		}
	}

	~UseSeat() {
		if (user.is_valid()) {
			player->set_user(Ref<KeshUser>());
			user->deactivate();
		}
		SceneTree::get_singleton()->set_current_game(Ref<KeshGame>());
	}
};

// Answers its own door like any Button while witnessing the pulse it is handed: the origin stamp must be
// readable beside the lane's raw and routed deliveries (MR7).
class OriginProbe : public Button {
public:
	int use_presses = 0;
	int use_releases = 0;
	int emulation_stamps = 0;

	void gui_input(const Ref<InputEvent> &p_event) override {
		const Ref<InputEventAction> action = p_event;
		if (action.is_valid() && action->is_action(KeshStandardAction::use())) {
			if (action->get_device() == InputEvent::DEVICE_ID_EMULATION) {
				emulation_stamps++;
			}
			if (action->is_pressed()) {
				use_presses++;
			} else {
				use_releases++;
			}
		}
		Button::gui_input(p_event); // the class's own Use law answers after the witness
	}
};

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

static Button *make_button(const char *p_name, const Point2 &p_at, const Vector2 &p_size) {
	Button *button = memnew(Button);
	button->set_name(p_name);
	button->set_position(p_at);
	button->set_size(p_size);
	SceneTree::get_singleton()->get_root()->add_child(button);
	return button;
}

TEST_CASE("[Kesh][SceneTree][UseIntent] the intent verb family speaks to scripts whole") {
	// MR6/MR18: every member reaches ClassDB, COUNT included, so scripts never speak the family through literals.
	List<StringName> enums;
	ClassDB::get_enum_list("Control", &enums, true);
	CHECK(enums.find("KeshWidgetIntent") != nullptr);

	List<StringName> constants;
	ClassDB::get_enum_constants("Control", "KeshWidgetIntent", &constants, true);
	CHECK(constants.size() == Control::INTENT_COUNT + 1);
	CHECK(constants.find("INTENT_USE") != nullptr);
	CHECK(constants.find("INTENT_DOUBLE_USE") != nullptr); // exposed but producer-less until the combo round (MR21)
	CHECK(constants.find("INTENT_COUNT") != nullptr);
}

TEST_CASE("[Kesh][SceneTree][UseIntent] a click commits the Use edges to the pointer's seated Player") {
	clear_mouse_buttons();
	UseSeat seat;
	seat.seat();
	Ref<UseWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> witness_handle = seat.player->add_game_notify_consumer(witness.ptr(), 0); // the handle IS the seat: drop it and the entry dies

	Button *button = make_button("use_b0", Point2(0, 0), Vector2(100, 40));
	SIGNAL_WATCH(button, "button_down");

	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, true, Point2(5, 5)));
	REQUIRE(witness->seen.size() == 1);
	CHECK(witness->seen[0].action == KeshStandardAction::use()); // the pairing is the press edge
	CHECK(witness->seen[0].pressed);
	CHECK(witness->seen[0].target == button->get_instance_id());
	CHECK(Object::cast_to<InputEventMouseButton>(witness->seen[0].source.ptr()) != nullptr); // raw-mouse origin (MR7)
	Array down_emissions;
	down_emissions.push_back(Array());
	SIGNAL_CHECK("button_down", down_emissions); // one emission per press: lane commit and door answer stay one response (MR14)

	SIGNAL_WATCH(button, "button_up");
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, false, Point2(10, 10)));
	REQUIRE(witness->seen.size() == 2);
	CHECK(witness->seen[1].action == KeshStandardAction::use()); // the up edge is the completion
	CHECK_FALSE(witness->seen[1].pressed);
	CHECK_FALSE(witness->seen[1].cancelled); // a completed release speaks no terminus flag
	CHECK(witness->seen[1].target == button->get_instance_id());
	Array up_emissions;
	up_emissions.push_back(Array());
	SIGNAL_CHECK("button_up", up_emissions);
	SIGNAL_UNWATCH(button, "button_down");
	SIGNAL_UNWATCH(button, "button_up");

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][UseIntent] a click released off the holder retires cancelled") {
	clear_mouse_buttons();
	UseSeat seat;
	seat.seat();
	Ref<UseWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> witness_handle = seat.player->add_game_notify_consumer(witness.ptr(), 0); // the handle IS the seat: drop it and the entry dies

	Button *button = make_button("use_off_b", Point2(0, 0), Vector2(100, 40));

	// MR22's drag-off verdict: the release outside the holder bounds retires the debt stamped CANCELLED.
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, true, Point2(5, 5)));
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, false, Point2(400, 400)));
	REQUIRE(witness->seen.size() == 2); // one retirement per terminus: the cancel rides the retirement itself
	CHECK(witness->seen[1].action == KeshStandardAction::use());
	CHECK_FALSE(witness->seen[1].pressed);
	CHECK(witness->seen[1].cancelled);
	CHECK(witness->seen[1].target == button->get_instance_id());

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][UseIntent] an exclusive arrival retires the live Use pairing at once") {
	clear_mouse_buttons();
	UseSeat seat;
	seat.seat();
	Ref<UseWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> witness_handle = seat.player->add_game_notify_consumer(witness.ptr(), 0); // the handle IS the seat: drop it and the entry dies

	Button *button = make_button("use_pop_b", Point2(0, 0), Vector2(100, 40));

	// The owner's law: a Use never dangles and never completes behind an open exclusive boundary - the sweep's
	// cancel is terminal, and the later in-bounds release finds no pairing to complete.
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, true, Point2(5, 5)));
	REQUIRE(witness->seen.size() == 1);

	Window *tower = memnew(Window); // a plain window: exclusive BEFORE the show, so its sub-window registration IS the arrival (as the ownership tests' dialog does)
	SceneTree::get_singleton()->get_root()->add_child(tower);
	tower->set_size(Vector2i(100, 60));
	tower->set_position(Vector2i(200, 200));
	tower->set_exclusive(true);
	tower->show(); // the arrival sweep rides the registration: the debt retires here, now
	MessageQueue::get_singleton()->flush();
	REQUIRE(witness->seen.size() == 2);
	CHECK(witness->seen[1].action == KeshStandardAction::use());
	CHECK_FALSE(witness->seen[1].pressed);
	CHECK(witness->seen[1].cancelled);

	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, false, Point2(5, 5)));
	CHECK(witness->seen.size() == 2); // the debt was already settled: no second retirement

	tower->hide();
	memdelete(tower);
	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][UseIntent] an unseated pointer answers the door and commits nothing") {
	clear_mouse_buttons();
	UseSeat seat;
	seat.seat(false); // a Player exists but holds no device: the editor role
	Ref<UseWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> witness_handle = seat.player->add_game_notify_consumer(witness.ptr(), 0); // the handle IS the seat: drop it and the entry dies

	// The D2 silent skip: the responses below the commit door stand untouched when the pointer has no seat.
	Button *button = make_button("use_unseated_b", Point2(0, 0), Vector2(100, 40));
	SIGNAL_WATCH(button, "button_down");
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, true, Point2(5, 5)));
	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, false, Point2(5, 5)));
	Array down_emissions;
	down_emissions.push_back(Array());
	SIGNAL_CHECK("button_down", down_emissions); // the door answers an unseated pointer exactly as before
	SIGNAL_UNWATCH(button, "button_down");
	CHECK(witness->seen.is_empty());

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][UseIntent] scripted use() is address-only, EMULATION-stamped, and commits no edge") {
	clear_mouse_buttons();
	UseSeat seat;
	seat.seat();
	Ref<UseWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> witness_handle = seat.player->add_game_notify_consumer(witness.ptr(), 0); // the handle IS the seat: drop it and the entry dies

	Button *focused = make_button("use_focus_b", Point2(200, 0), Vector2(50, 20));
	OriginProbe *probe = memnew(OriginProbe);
	probe->set_name("use_probe_b");
	probe->set_position(Point2(300, 0));
	probe->set_size(Vector2(50, 20));
	SceneTree::get_singleton()->get_root()->add_child(probe);
	focused->grab_focus();

	probe->use(); // the scripted pulse: this control's door only
	CHECK(probe->use_presses == 1);
	CHECK(probe->use_releases == 1);
	CHECK(probe->emulation_stamps == 2); // R21's stamp on both legs: origin readable beside raw and routed events
	CHECK(focused->has_focus()); // MR12: focus and Use stay separate calls
	CHECK(witness->seen.is_empty()); // scripted Use is not a pointer Use: no edge enters the records flow

	memdelete(probe);
	memdelete(focused);
}

} // namespace TestKeshUseIntent
