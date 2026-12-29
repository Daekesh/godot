// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_drag_session)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_device_registry.h"
#include "core/input/kesh_drag_repository.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/message_queue.h"
#include "core/user/kesh_user.h"
#include "scene/gui/control.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshDragSession {

// The drag-session law on the routed lanes: the engine-wide repository holds the one session,
// the Can-Drag door begins it from the press pairing (payload is the second leg), the threshold
// arms what the ride carried, the doors answer held motion and buttons, and every ending is one
// retire (payload, preview, outcome, DRAG_END from the tree root). Focus-out is an ending too:
// the source tower retires its session cancelled and releases the held input with it.

class DragSource : public Control {
	GDCLASS(DragSource, Control);

public:
	int begin_count = 0;
	int end_count = 0;
	bool offer_consent = true;
	bool offer_payload = true;
	const StringName payload = SNAME("Kesh Drag Data");

	bool can_drag(const Point2 &p_point) const override {
		return offer_consent;
	}

	Variant get_drag_data(const Point2 &p_point) override {
		last_drag_point = p_point;
		return offer_payload ? Variant(payload) : Variant();
	}

	Point2 last_drag_point = Point2(NAN, NAN);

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

class DropTarget : public Control {
	GDCLASS(DropTarget, Control);

public:
	mutable int can_drop_count = 0;
	int drop_count = 0;
	int gui_input_count = 0;
	Variant dropped_data;

	bool can_drop_data(const Point2 &p_point, const Variant &p_data) const override {
		can_drop_count++;
		StringName name_data = p_data;
		return name_data == SNAME("Kesh Drag Data");
	}

	void drop_data(const Point2 &p_point, const Variant &p_data) override {
		drop_count++;
		dropped_data = p_data;
	}

	void gui_input(const Ref<InputEvent> &p_event) override {
		gui_input_count++;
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

static Ref<InputEventKey> key_event(Key p_key) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_physical_keycode(p_key);
	ev->set_pressed(true);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

// One fixture: source and target side by side, far from any other suite's widgets.
struct SessionFixture {
	Window *root = nullptr;
	DragSource *source = nullptr;
	DropTarget *target = nullptr;
	const Point2 source_pos = Point2(900, 300);
	const Point2 target_pos = Point2(1100, 300);

	SessionFixture() {
		root = SceneTree::get_singleton()->get_root();

		source = memnew(DragSource);
		source->set_position(Point2(850, 250));
		source->set_size(Vector2(100, 100));
		source->set_name(SNAME("KeshDragSource"));
		root->add_child(source);

		target = memnew(DropTarget);
		target->set_position(Point2(1050, 250));
		target->set_size(Vector2(100, 100));
		target->set_name(SNAME("KeshDropTarget"));
		root->add_child(target);

		MessageQueue::get_singleton()->flush();
	}

	~SessionFixture() {
		if (Input::get_singleton()->get_drag_repository().is_active()) {
			root->gui_cancel_drag(); // no fixture leaves a session armed for the next case
			MessageQueue::get_singleton()->flush();
		}

		memdelete(target);
		memdelete(source);
	}

	void press() {
		Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, source_pos, MouseButtonMask::LEFT, true));
		MessageQueue::get_singleton()->flush();
	}

	bool cross_threshold() {
		// One jump whose relative clears the threshold: the first motion asks the consent door (which rides
		// the payload), the crossing arms it. Begin and arm can share one event.
		Input::get_singleton()->parse_input_event(mouse_motion(source_pos + Vector2(20, 0), Vector2(20, 0), MouseButtonMask::LEFT));
		MessageQueue::get_singleton()->flush();
		return root->gui_is_dragging(); // the parse path speaks no answer: the session truth is the verdict
	}

	void hover_target() {
		Input::get_singleton()->parse_input_event(mouse_motion(target_pos, target_pos - (source_pos + Vector2(20, 0)), MouseButtonMask::LEFT));
		MessageQueue::get_singleton()->flush();
	}

	void release(const Point2 &p_at) {
		Input::get_singleton()->parse_input_event(mouse_button(MouseButton::LEFT, p_at, MouseButtonMask::NONE, false));
		MessageQueue::get_singleton()->flush();
	}
};

static Ref<KeshInputAction> make_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	return asset;
}

static Ref<KeshActionList> make_list(const StringName &p_action, int p_code) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource{ KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(0);
	Array bindings;
	bindings.push_back(KeshInputBindings::config_to_dict(config));

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

// The Game-side seating the release witnesses share: a registry, one Player bound through
// an action list, the tree's current-game stamp and game-ness - all cleared by the destructor.
struct GameSeat {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	SceneTree *tree = nullptr;
	bool ok = false;

	explicit GameSeat(const StringName &p_action, int p_code) {
		tree = SceneTree::get_singleton();
		tree->get_root()->set_game_viewport(true);

		registry.register_action(make_action(String(p_action)), "test");
		bindings.set_registry(&registry);
		String error;
		const Ref<KeshActionList> list = make_list(p_action, p_code);
		ok = bindings.register_list(list, error);

		game.instantiate();
		game->set_input_bindings(&bindings);
		game->set_action_registry(&registry);
		tree->set_current_game(game);

		player = game->create_player(0);
		Ref<KeshUser> user = Engine::get_singleton()->create_user();
		user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
		player->set_user(user);
		player->add_action_list(list, 0);
		player->set_viewport(tree->get_root());
		game->drain_pending_player_mutations();
	}

	~GameSeat() {
		player->set_viewport(nullptr);
		tree->set_current_game(Ref<KeshGame>());
		tree->get_root()->set_game_viewport(false);
	}
};

// The game-notify seat: counts what the roll call speaks and keeps the last event.
class ReleaseWitness : public KeshRefCountedConsumer {
public:
	int action_count = 0;
	Ref<KeshActionEvent> last_event;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		action_count++;
		last_event = p_action_event;
		return false;
	}
};

static Ref<InputEventKey> verb_key(int p_code, bool p_pressed) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(static_cast<Key>(p_code));
	ev->set_pressed(p_pressed);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE); // the composite id every kb/mouse event arrives stamped with
	return ev;
}

TEST_CASE("[Kesh][SceneTree][DragSession] the consenting pairing begins, and the threshold arms the payload") {
	SessionFixture fx;

	fx.press();
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK(fx.source->begin_count == 0);

	fx.cross_threshold();
	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(fx.root->gui_is_dragging());
	CHECK(session.is_active());
	CHECK(session.is_armed());
	CHECK(StringName(session.get_payload()) == fx.source->payload);
	CHECK(session.get_source_tower_id() == fx.root->get_instance_id());
	CHECK(fx.source->begin_count == 1); // the begin notification rides the arm, not the consent
	CHECK(fx.source->end_count == 0);
	CHECK(fx.root->gui_is_drag_successful() == false);

	fx.release(fx.target_pos);
	CHECK_FALSE(fx.root->gui_is_dragging());
}

TEST_CASE("[Kesh][SceneTree][DragSession] a consenting press with no payload is held as a bare grab") {
	SessionFixture fx;
	fx.source->offer_payload = false;

	fx.press();
	CHECK(fx.cross_threshold()); // the consent begins even though the payload found nothing
	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(fx.root->gui_is_dragging());
	CHECK(session.is_active());
	CHECK_FALSE(session.is_armed());
	CHECK(session.get_payload().get_type() == Variant::NIL);
	CHECK(fx.source->begin_count == 0); // no transfer began: no begin notification

	fx.hover_target();
	CHECK(fx.target->can_drop_count == 0); // the drop-hover walk is armed-transfer law alone
	CHECK(fx.target->gui_input_count == 0); // the owner keeps the capture stream: the target never hears it

	fx.release(fx.source_pos);
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK_FALSE(fx.root->gui_is_drag_successful());
	CHECK(fx.target->drop_count == 0);
	CHECK(fx.source->end_count == 1); // the end notification speaks whatever phase retired
}

TEST_CASE("[Kesh][SceneTree][DragSession] the session owns held motion and the release drops on the hovered target") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());
	fx.target->can_drop_count = 0;

	fx.hover_target();
	CHECK(fx.root->gui_is_dragging());
	CHECK(fx.target->can_drop_count > 0); // the drop-hover walk asks the target while the session lives
	CHECK(fx.target->gui_input_count == 0); // held motion is the drag's: the target's door never hears it

	fx.release(fx.target_pos);
	CHECK(fx.target->drop_count == 1);
	CHECK(StringName(fx.target->dropped_data) == fx.source->payload);
	CHECK(fx.root->gui_is_drag_successful()); // the target took the payload
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK(fx.source->end_count == 1); // the tree-root walk reaches the source
}

TEST_CASE("[Kesh][SceneTree][DragSession] a release over no target retires the session unsuccessfull") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());

	fx.release(Point2(1400, 300)); // empty ground: the drop attempt finds no addressee
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK_FALSE(fx.root->gui_is_drag_successful());
	CHECK(fx.target->drop_count == 0);
	CHECK(fx.source->end_count == 1);
}

TEST_CASE("[Kesh][SceneTree][DragSession] a right press during the session cancels it and pairs nothing") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());

	Input::get_singleton()->parse_input_event(mouse_button(MouseButton::RIGHT, fx.target_pos, MouseButtonMask::LEFT | MouseButtonMask::RIGHT, true));
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK_FALSE(fx.root->gui_is_drag_successful());
	CHECK(fx.target->drop_count == 0);

	fx.release(Point2(1400, 300)); // the stale left release reaches the ordinary lane: nothing is live
	CHECK(fx.target->drop_count == 0);
}

TEST_CASE("[Kesh][SceneTree][DragSession] Escape retires the session without a Game seated, as the key door hears") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());

	Input::get_singleton()->parse_input_event(key_event(Key::ESCAPE)); // the parse path resolves the key to ui_cancel, as real hardware does
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK_FALSE(fx.root->gui_is_drag_successful()); // the cancel is not a drop
	CHECK(fx.target->drop_count == 0);
	CHECK(fx.source->end_count == 1);
}

TEST_CASE("[Kesh][SceneTree][DragSession] a begin over a live session retires the previous one cancelled") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());
	const Variant first_payload = Input::get_singleton()->get_drag_repository().get_payload();

	Control *second = memnew(Control);
	second->set_name(SNAME("KeshForceSource"));
	fx.root->add_child(second);
	MessageQueue::get_singleton()->flush();

	second->force_drag(Variant(SNAME("Second Payload")), nullptr); // the scripted door begins over the live session
	MessageQueue::get_singleton()->flush();

	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	CHECK(session.is_active());
	CHECK(StringName(session.get_payload()) == SNAME("Second Payload"));
	CHECK(StringName(first_payload) == fx.source->payload); // the copy taken before the replace is the first session's own payload
	CHECK(fx.source->end_count == 1); // the replaced session walked its DRAG_END before the new begin
	CHECK(fx.root->gui_is_drag_successful() == false);

	fx.root->gui_cancel_drag();
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(fx.root->gui_is_dragging());
	memdelete(second);
}

TEST_CASE("[Kesh][SceneTree][DragSession] every tower answers the engine-wide session truth") {
	SessionFixture fx;

	SubViewport *other = memnew(SubViewport);
	fx.root->add_child(other);
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(other->gui_is_dragging());

	fx.press();
	CHECK(fx.cross_threshold());
	CHECK(other->gui_is_dragging()); // one session, spoken identically by every tower
	CHECK(StringName(other->gui_get_drag_data()) == fx.source->payload);

	fx.root->gui_cancel_drag();
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(other->gui_is_dragging());
	memdelete(other);
}

TEST_CASE("[Kesh][SceneTree][DragSession] the description rides the session and retires with it") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());

	Input::get_singleton()->get_drag_repository().set_description("carrying the witness");
	CHECK(fx.root->gui_get_drag_description() == "carrying the witness");

	fx.release(Point2(1400, 300));
	CHECK(Input::get_singleton()->get_drag_repository().get_description().is_empty()); // retire carries the description out: no ghost text survives the session
	CHECK(fx.root->gui_get_drag_description() == RTR("Drag-and-drop data")); // the accessor's default stays between sessions, per the upstream read
}

TEST_CASE("[Kesh][SceneTree][DragSession] a window focus-out retires the live session as the cancel it is") {
	SessionFixture fx;

	SubViewport *other = memnew(SubViewport); // a foreign tower sees the same transition: it may answer for nothing
	fx.root->add_child(other);
	MessageQueue::get_singleton()->flush();

	fx.press();
	CHECK(fx.cross_threshold());
	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();

	other->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	CHECK(session.is_active()); // the gate refused: this tower never opened the session
	CHECK(fx.source->end_count == 0);

	fx.root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT); // the source tower's own focus-out
	CHECK_FALSE(session.is_active());
	CHECK_FALSE(fx.root->gui_is_dragging());
	CHECK_FALSE(fx.root->gui_is_drag_successful()); // a focus loss retires cancelled: the outcome never reads a drop
	CHECK(fx.target->drop_count == 0);
	CHECK(fx.source->end_count == 1);

	fx.root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT); // one session, one ending: the repeat speaks nothing
	CHECK(fx.source->end_count == 1);

	memdelete(other);
}

TEST_CASE("[Kesh][SceneTree][DragSession] a focus-out with no session of this tower's touches no outcome") {
	SessionFixture fx;

	fx.press();
	CHECK(fx.cross_threshold());
	fx.hover_target();
	fx.release(fx.target_pos);
	REQUIRE(fx.root->gui_is_drag_successful()); // a completed session: the outcome reads success
	CHECK(fx.source->end_count == 1);

	fx.root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	CHECK(fx.root->gui_is_drag_successful()); // the gate refused: a no-session focus-out rewrites nothing
	CHECK(fx.source->end_count == 1); // and no second end speaks
}

TEST_CASE("[Kesh][SceneTree][DragSession] the focus-out of a live pointerless session retires it cancelled") {
	SessionFixture fx;
	fx.source->set_focus_mode(Control::FOCUS_ALL);
	fx.source->grab_focus();
	MessageQueue::get_singleton()->flush();

	GameSeat seat(KeshStandardAction::drag(), 41);
	REQUIRE(seat.ok);

	fx.root->push_input(verb_key(41, false), true); // the tower's wait, spent
	Ref<InputEventKey> press = verb_key(41, true);
	press->set_routing_player(seat.player.ptr()); // the door takes the session's Player from the routing member
	fx.root->push_input(press, true); // the consenting verb opens the pointerless session on the focus owner

	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	REQUIRE(session.is_active());
	REQUIRE(session.is_pointerless());
	CHECK(session.is_armed()); // the consenting edge armed the payload it rode
	CHECK(session.get_routing_player_id() == seat.player->get_instance_id());
	CHECK(fx.source->begin_count == 1); // the door answers the press above the sweep: the session is the hold, never Action State

	fx.root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	CHECK_FALSE(session.is_active()); // the law retires the live session mid-hold
	CHECK_FALSE(fx.root->gui_is_drag_successful()); // and it goes out CANCELLED: a stolen focus never delivers
	CHECK(fx.source->end_count == 1);
}

TEST_CASE("[Kesh][SceneTree][DragSession] a window focus-out releases the Game's held actions") {
	GameSeat seat(SNAME("focus_lane_jump"), 41);
	REQUIRE(seat.ok);

	Ref<ReleaseWitness> witness;
	witness.instantiate();
	Ref<KeshInputRegistration> h_witness = seat.player->add_game_notify_consumer(witness.ptr(), 0); // the handle is the registration's life

	Window *root = SceneTree::get_singleton()->get_root();
	root->push_input(verb_key(41, false), true); // the tower's wait, spent
	root->push_input(verb_key(41, true), true); // pressed the normal way, commit and all
	REQUIRE(seat.player->is_state_pressed("focus_lane_jump"));
	witness->action_count = 0;

	// The OS will never deliver this release: the tower's focus-out sends the Game's roll call.
	root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	CHECK_FALSE(seat.player->is_state_pressed("focus_lane_jump")); // immediate: releases never wait for a commit
	CHECK(seat.player->is_awaiting_fresh_press("focus_lane_jump"));
	REQUIRE(witness->last_event.is_valid()); // and the seat hears the retirement
	CHECK_FALSE(witness->last_event->is_pressed());
	CHECK(witness->action_count == 1);

	witness->action_count = 0;
	root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT); // the same transition seen twice retires nothing twice
	CHECK(witness->action_count == 0);
	CHECK_FALSE(seat.player->is_state_pressed("focus_lane_jump"));

	root->push_input(verb_key(41, true), true); // the key that never lifted is not heard
	CHECK_FALSE(seat.player->is_state_pressed("focus_lane_jump"));
}

TEST_CASE("[Kesh][SceneTree][DragSession] a sibling window's Escape leaves the session to its source tower") {
	SessionFixture fx;

	const bool embedded = fx.root->is_embedding_subwindows();
	fx.root->set_embedding_subwindows(false); // independent towers: the peer never borrows the root's input

	Window *peer = memnew(Window);
	peer->set_name(SNAME("KeshDragPeer"));
	peer->set_size(Vector2(200, 200));
	peer->set_visible(true);
	DragSource *peer_source = memnew(DragSource);
	peer_source->set_position(Point2(20, 20));
	peer_source->set_size(Vector2(100, 100));
	peer->add_child(peer_source);
	fx.root->add_child(peer);
	MessageQueue::get_singleton()->flush();

	// The delivery proof: a session the peer owns dies to the peer's own Escape.
	peer->push_input(mouse_button(MouseButton::LEFT, Point2(50, 50), MouseButtonMask::LEFT, true), true);
	peer->push_input(mouse_motion(Point2(80, 50), Vector2(30, 0), MouseButtonMask::LEFT), true);
	KeshDragRepository &session = Input::get_singleton()->get_drag_repository();
	REQUIRE(session.is_active()); // if this ever fails, the peer's lanes never heard the push: the inertness below would be vacuous
	REQUIRE(session.get_source_tower_id() == peer->get_instance_id());

	peer->push_input(key_event(Key::ESCAPE), true);
	CHECK_FALSE(session.is_active()); // the peer answered for its own session

	// The inertness: the same Escape at the same peer now faces a session it does not own.
	fx.source->begin_count = 0;
	fx.source->end_count = 0; // the peer's cancel-END rode the tree once (the watchers' breadth law): this leg counts only this tower's session

	// Independent towers: the mock server focuses the peer, so the parse path would steer this pair there - the tower takes its own input.
	fx.root->push_input(mouse_button(MouseButton::LEFT, fx.source_pos, MouseButtonMask::LEFT, true), false);
	MessageQueue::get_singleton()->flush();
	fx.root->push_input(mouse_motion(fx.source_pos + Vector2(20, 0), Vector2(20, 0), MouseButtonMask::LEFT), false); // the crossing jump, same lane
	MessageQueue::get_singleton()->flush();
	CHECK(fx.root->gui_is_dragging());
	REQUIRE(session.get_source_tower_id() == fx.root->get_instance_id());

	peer->push_input(key_event(Key::ESCAPE), true);
	CHECK(session.is_active()); // the gate refuses: a foreign tower's Escape cancels nothing
	CHECK(fx.source->end_count == 0);

	fx.root->notification(Node::NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	CHECK_FALSE(session.is_active()); // the source tower's focus-out stands as the exit behind the gate
	CHECK(fx.source->end_count == 1);

	fx.root->set_embedding_subwindows(embedded);
	memdelete(peer); // peer_source leaves with it
}

} // namespace TestKeshDragSession
