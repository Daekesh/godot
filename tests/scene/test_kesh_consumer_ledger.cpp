// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// The Consumer ledger (spec consumer-ledger): per-activation Consumer registration,
// the single-choke Retirement drain, and the Control-side interface beneath them.

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_context.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_input_registry.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "modules/gdscript/gdscript.h"
#include "scene/gui/button.h"
#include "scene/main/kesh_viewport_widget.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_consumer_ledger)

namespace {

// The lane's delivery idiom (same shape as the UseIntent suite's): real events through
// the full Input chain, because the lane, not the test, decides pairing and verdicts.
Ref<InputEventMouseButton> lane_button(MouseButton p_button, bool p_pressed, const Point2 &p_at) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

void clear_all_click_state() {
	for (MouseButton code : { MouseButton::LEFT, MouseButton::RIGHT, MouseButton::MIDDLE }) {
		Input::get_singleton()->parse_input_event(lane_button(code, false, Point2(0, 0)));
	}
}

void lane_click(const Point2 &p_at) {
	Input::get_singleton()->parse_input_event(lane_button(MouseButton::LEFT, true, p_at));
}

void lane_release(const Point2 &p_at) {
	Input::get_singleton()->parse_input_event(lane_button(MouseButton::LEFT, false, p_at));
}

// Witnesses one Consumer's whole feed: every verb answer lands as a Record, and the
// contexts are kept for the identity and freeze questions.
class LedgerProbe : public KeshRefCountedConsumer
{
public:
	struct Record {
		StringName action;
		bool pressed = false;
		bool cancelled = false;
		bool has_context = false;
		Ref<KeshActionContext> context;
	};

	Vector<Record> seen;
	bool halt = false;
	Ref<KeshRefCountedConsumer> auto_register; // when set, a press registration registers this Consumer onto the record (SC1 shape)

	bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		Record record;
		record.action = p_action_event->get_action_name();
		record.pressed = p_action_event->is_pressed();
		record.cancelled = p_action_event->is_cancelled();
		record.has_context = p_context.is_valid();
		record.context = p_context;
		seen.push_back(record);
		if (auto_register.is_valid() && p_context.is_valid() && p_action_event->is_pressed()) {
			p_context->register_consumer(auto_register.ptr());
		}
		return halt;
	}

	int press_count() const {
		int count = 0;
		for (const Record &record : seen) {
			if (record.pressed) {
				count++;
			}
		}
		return count;
	}

	int retire_count() const {
		int count = 0;
		for (const Record &record : seen) {
			if (!record.pressed) {
				count++;
			}
		}
		return count;
	}
};

// A Consumer that cannot name its Object: the gate must refuse it by law (R9).
class ObjectlessConsumer : public KeshInputConsumer
{
public:
	Object *get_object() override { return nullptr; }
};

// A Control answering the verbs from C++: the interface side of the widget family.
class ConsumerProbeControl : public Control
{
public:
	bool answer_action = false;
	bool answer_propagation = false;
	int action_hits = 0;

	Object *get_object() override { return this; } // inherited law, answered again to prove the override chain reaches Control subclasses

	bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		action_hits++;
		return answer_action;
	}

	bool propagate_input(const Ref<InputEvent> &p_event) override {
		return answer_propagation;
	}
};

// The lane's seat helper (same shape as the UseIntent suite's): a Game, a Player, and
// the KM User seated so the pointer Player question answers.
class LedgerSeat {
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

	~LedgerSeat() {
		if (user.is_valid()) {
			player->set_user(Ref<KeshUser>());
			user->deactivate();
		}
		SceneTree::get_singleton()->set_current_game(Ref<KeshGame>());
	}
};

Ref<KeshActionEvent> press_event(const Ref<KeshPlayer> &p_player, const StringName &p_action) {
	return KeshActionEvent::create(p_action, p_player, Ref<InputEvent>(), KeshBinding(), true);
}

Ref<KeshActionEvent> release_event(const Ref<KeshPlayer> &p_player, const StringName &p_action) {
	return KeshActionEvent::create(p_action, p_player, Ref<InputEvent>(), KeshBinding(), false);
}

// --- S1: the interface split -----------------------------------------------------

TEST_CASE("[Kesh][SceneTree][ConsumerLedger] resolve finds widget and seat consumer") {
	Button *button = memnew(Button);
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Object plain_object;

	CHECK(KeshInputConsumer::resolve(button) == static_cast<KeshInputConsumer *>(button)); // announced Control family (R7)
	CHECK(KeshInputConsumer::resolve(probe.ptr()) == static_cast<KeshInputConsumer *>(probe.ptr())); // announced convenience family
	CHECK(KeshInputConsumer::resolve(&plain_object) == nullptr); // a plain Object speaks no Consumer: null, never a guess
	CHECK(KeshInputConsumer::resolve(nullptr) == nullptr);

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][ConsumerLedger] control is a consumer") {
	// R7: the interface side of every widget, implementation beneath.
	Button *button = memnew(Button);
	KeshInputConsumer *iface = KeshInputConsumer::resolve(button);
	REQUIRE(iface != nullptr);
	CHECK(iface->get_object() == button); // the pair law holds on the widget side

	ConsumerProbeControl probe_control;
	KeshInputConsumer *probe_iface = KeshInputConsumer::resolve(&probe_control); // a Control subclass rides the same announced family
	REQUIRE(probe_iface != nullptr);
	const Ref<KeshActionEvent> event = KeshActionEvent::create(SNAME("kesh_ledger_probe"), Ref<KeshPlayer>(), Ref<InputEvent>(), KeshBinding());
	probe_control.answer_action = true;
	CHECK(probe_iface->consume_action(event, Ref<KeshActionContext>())); // the C++ override answers through the interface side
	probe_control.answer_action = false;
	CHECK_FALSE(probe_iface->consume_action(event, Ref<KeshActionContext>())); // and the silent path still answers false
	CHECK(probe_control.action_hits == 2);

	CHECK(ClassDB::has_method("Control", "consume_action")); // Control's own mirrors are the script surface (R-B)
	CHECK(ClassDB::has_method("Control", "propagate_input"));

	memdelete(button);
}

TEST_CASE("[Kesh][ConsumerLedger] register gate refuses objectless consumer") {
	// C18/C19 by law: refusal + a warning naming the failure, never a ghost seat.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	ObjectlessConsumer objectless;
	CHECK(player->add_game_notify_consumer(&objectless, 0).is_null());

	const Ref<KeshActionContext> record = KeshActionContext::create(SNAME("kesh_ledger_gate"), player);
	CHECK_FALSE(record->register_consumer(&objectless));
	CHECK(record->get_entry_count() == 0);
}

TEST_CASE("[Kesh][SceneTree][ConsumerLedger] plain control propagation default") {
	// SC10 first half: a plain Control answers the hand-off false and the walk proceeds.
	Control plain;
	const Ref<InputEvent> event;
	CHECK_FALSE(plain.propagate_input(event));

	ConsumerProbeControl probe_control;
	probe_control.answer_propagation = true;
	CHECK(probe_control.propagate_input(event)); // the verb is the override point the Focus Path asks (S3 wires it)

	Ref<InputEventKey> live_event; // concrete: InputEvent itself is abstract
	live_event.instantiate();
	KeshViewportWidget *widget = memnew(KeshViewportWidget);
	CHECK_FALSE(widget->propagate_input(live_event)); // the widget's own law: holding nothing, it refuses and the event leaks (R8 renamed the verb, not the verdict)
	memdelete(widget);
}

// --- S2: the ledger ---------------------------------------------------------------

TEST_CASE("[Kesh][ConsumerLedger] register then release retires unflagged") {
	// SC1: the span's whole life - open, register, retire exactly once, unflagged.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<LedgerProbe> seat_consumer;
	seat_consumer.instantiate();
	Ref<LedgerProbe> entry_consumer;
	entry_consumer.instantiate();
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(seat_consumer.ptr(), 0);
	seat_consumer->auto_register = entry_consumer; // the press registration, driven from the seat answer
	const StringName action = SNAME("kesh_ledger_hold");

	CHECK_FALSE(player->is_activation_held(action));
	player->broadcast_notify(press_event(player, action));
	CHECK(player->is_activation_held(action)); // the press broadcast opened the record (R1)
	REQUIRE(seat_consumer->press_count() == 1);
	CHECK(seat_consumer->seen[0].has_context);

	player->broadcast_notify(release_event(player, action));
	CHECK_FALSE(player->is_activation_held(action)); // erase-then-dispatch consumed the map entry
	CHECK(entry_consumer->retire_count() == 1); // the ledger entry heard its retirement (R3)
	REQUIRE(entry_consumer->seen.size() == 1); // index guard
	CHECK_FALSE(entry_consumer->seen[0].cancelled); // a plain release completes unflagged
	CHECK_FALSE(entry_consumer->seen[0].pressed);
	CHECK(entry_consumer->seen[0].has_context);
}

TEST_CASE("[Kesh][ConsumerLedger] repeats share one record") {
	// SC4/R1: repeats find, never reopen; the same context travels the whole span.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(probe.ptr(), 0);
	const StringName action = SNAME("kesh_ledger_repeat");

	player->broadcast_notify(press_event(player, action));
	REQUIRE(probe->seen.size() == 1); // index guard: repeats and the retirement index by position below
	const Ref<KeshActionContext> first = probe->seen[0].context;
	REQUIRE(first.is_valid());
	player->broadcast_notify(press_event(player, action));
	REQUIRE(probe->seen.size() == 2);
	CHECK(probe->seen[1].context == first); // identity across repeats (SC5's identity half)
	player->broadcast_notify(release_event(player, action));
	REQUIRE(probe->seen.size() == 3); // index guard
	CHECK(probe->seen[2].context == first); // the retirement answers to the same record
	CHECK(probe->retire_count() == 1); // exactly one retirement for the span
}

TEST_CASE("[Kesh][ConsumerLedger] dedupe and union") {
	// SC2/R3: seat-first union, identity dedupe, and a true answer mid-walk never halts it.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<LedgerProbe> dual; // seat AND record entry: must hear the retirement once
	dual.instantiate();
	dual->halt = true; // a true answer at the seat step: the drain ignores halts
	Ref<LedgerProbe> entry_only;
	entry_only.instantiate();
	Ref<LedgerProbe> late_seat; // a lower-priority seat behind the halting one: the drain must still reach it
	late_seat.instantiate();
	Ref<KeshInputRegistration> hd = player->add_game_notify_consumer(dual.ptr(), 10);
	Ref<KeshInputRegistration> hl = player->add_game_notify_consumer(late_seat.ptr(), 5);

	const StringName action = SNAME("kesh_ledger_union");
	player->broadcast_notify(press_event(player, action)); // the press leg opens the span (R1): registrations ride the delivered record
	REQUIRE(dual->seen.size() >= 1); // index guard
	const Ref<KeshActionContext> record = dual->seen[0].context;
	REQUIRE(record.is_valid());
	CHECK(record->register_consumer(dual.ptr())); // already a seat: dedupe by identity
	CHECK(record->register_consumer(dual.ptr())); // repeats answer true, the state holds, one entry stands
	CHECK(record->register_consumer(entry_only.ptr()));
	CHECK(record->get_entry_count() == 2);

	player->broadcast_notify(release_event(player, action));

	CHECK(dual->retire_count() == 1); // spoken once: the seat step spoke, the entry list skipped
	CHECK(entry_only->retire_count() == 1); // the ledger side reached the non-seats
	CHECK(late_seat->retire_count() == 1); // the halting true answer moved nobody (R3)
}

TEST_CASE("[Kesh][ConsumerLedger] dead entry skipped") {
	// SC3: an entry whose Consumer dies mid-span is skipped by liveness, never reached.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<LedgerProbe> seat_consumer;
	seat_consumer.instantiate();
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(seat_consumer.ptr(), 0);
	const StringName action = SNAME("kesh_ledger_dead");

	{
		Ref<LedgerProbe> doomed;
		doomed.instantiate();
		player->broadcast_notify(press_event(player, action));
		REQUIRE(seat_consumer->seen.size() >= 1); // index guard
		REQUIRE(seat_consumer->seen[0].has_context);
		CHECK(seat_consumer->seen[0].context->register_consumer(doomed.ptr()));
	} // the doomed entry dies here: the record keeps only its weak pair

	player->broadcast_notify(release_event(player, action)); // liveness skips the ghost: no crash, the drain completes
	CHECK_FALSE(player->is_activation_held(action));
	CHECK(seat_consumer->retire_count() == 1);
}

TEST_CASE("[Kesh][ConsumerLedger] frozen context refuses registration and keeps identity") {
	// SC5/R2: the retirement's context is the span's own, frozen, and a cold door.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(probe.ptr(), 0);
	const StringName action = SNAME("kesh_ledger_frozen");

	player->broadcast_notify(press_event(player, action));
	REQUIRE(probe->seen.size() == 1); // index guard
	const Ref<KeshActionContext> record = probe->seen[0].context;
	REQUIRE(record.is_valid());
	CHECK_FALSE(record->is_frozen());
	Ref<LedgerProbe> late;
	late.instantiate();
	CHECK(record->register_consumer(late.ptr())); // live spans take registrations

	player->broadcast_notify(release_event(player, action));
	REQUIRE(probe->seen.size() == 2); // index guard
	const Ref<KeshActionContext> retired = probe->seen[1].context;
	CHECK(retired == record); // same object at the terminus
	CHECK(retired->is_frozen());
	CHECK_FALSE(record->register_consumer(late.ptr())); // the frozen record is a cold door
	CHECK(record->get_entry_count() == 1); // the refusal added nothing
}

TEST_CASE("[Kesh][ConsumerLedger] cancel_action retires cancelled") {
	// SC6/R5: the scripted terminus stamps CANCELLED and drains exactly once.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(probe.ptr(), 0);
	Ref<LedgerProbe> entry;
	entry.instantiate();
	const StringName action = SNAME("kesh_ledger_cancel");

	player->broadcast_notify(press_event(player, action));
	REQUIRE(probe->seen.size() == 1); // index guard
	REQUIRE(probe->seen[0].has_context);
	probe->seen[0].context->register_consumer(entry.ptr());

	CHECK(player->cancel_action(action));
	CHECK_FALSE(player->is_activation_held(action));
	REQUIRE(entry->retire_count() == 1);
	REQUIRE(entry->seen.size() == 1); // index guard
	CHECK(entry->seen[0].cancelled); // the abort rides the retirement itself

	// The held span is gone: a second cancel says nothing twice.
	CHECK_FALSE(player->cancel_action(action));
}

TEST_CASE("[Kesh][ConsumerLedger] cancel_action refuses when not held") {
	// SC6: not-held is a refusal that names itself, never a silent false.
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);
	CHECK_FALSE(player->cancel_action(SNAME("kesh_ledger_never")));
}

TEST_CASE("[Kesh][ConsumerLedger] script consumer answers the widened verb") {
	// SC9: a script-side Consumer sees the 2-arg _consume_action and rides the seats
	// through the resolver. Asserted via can_instantiate, per the load-error truth.
	const StringName name = SNAME("kesh_ledger_script");
	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshPlayer> player = game->create_player(0);

	Ref<GDScript> script;
	script.instantiate();
	script->set_source_code(String(
			"extends KeshRefCountedConsumer\n"
			"var answered := false\n"
			"var saw_action := &\"\"\n"
			"var saw_context := false\n"
			"func _consume_action(event, context):\n"
			"\tanswered = true\n"
			"\tsaw_action = event.get_action_name()\n"
			"\tsaw_context = context != null\n"
			"\treturn true\n"));
	REQUIRE_MESSAGE(script->reload() == OK, "the script-side contract must parse");
	REQUIRE(script->can_instantiate());
	Variant instance = script->call(SNAME("new"));
	REQUIRE(instance.get_type() == Variant::OBJECT);
	Ref<RefCounted> keeper = instance; // the refcounted instance lives by this handle alone

	KeshRefCountedConsumer *scripted = Object::cast_to<KeshRefCountedConsumer>(instance.get_validated_object());
	REQUIRE(scripted != nullptr);
	CHECK(KeshInputConsumer::resolve(scripted) == static_cast<KeshInputConsumer *>(scripted)); // the convenience family announced its resolver

	Ref<KeshInputRegistration> handle = player->add_game_notify_consumer(scripted, 0);
	REQUIRE(handle.is_valid());
	player->broadcast_notify(press_event(player, name)); // the seat walk lands on the GDVIRTUAL bridge

	CHECK(instance.call("get", "answered").operator bool()); // the widened 2-arg verb reaches the script
	CHECK(instance.call("get", "saw_action") == Variant(name));
	CHECK(instance.call("get", "saw_context").operator bool()); // the live record rides the press leg to scripts too
}

// --- S2: the lane rides the ledger ------------------------------------------------

TEST_CASE("[Kesh][SceneTree][ConsumerLedger] lane press opens the record with the holder as first entry") {
	// R6: the lane commit's target widget is the record's first entry; the verdict's
	// release retires the span unflagged (the six UseIntent cases stay the verdict law).
	clear_all_click_state();
	LedgerSeat seat;
	seat.seat();
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Ref<KeshInputRegistration> handle = seat.player->add_game_notify_consumer(probe.ptr(), 0);

	Button *button = memnew(Button);
	button->set_position(Point2(0, 0));
	button->set_size(Vector2(100, 40));
	SceneTree::get_singleton()->get_root()->add_child(button);

	lane_click(Point2(5, 5)); // press pairs: the record opens, the holder rides first
	REQUIRE(probe->press_count() == 1);
	REQUIRE(probe->seen[0].has_context);
	CHECK(probe->seen[0].context->is_registered(button)); // the holder is the record's first entry
	CHECK(probe->seen[0].context->get_entry_count() == 1);
	CHECK(seat.player->is_activation_held(KeshStandardAction::use()));

	lane_release(Point2(5, 5));
	CHECK_FALSE(seat.player->is_activation_held(KeshStandardAction::use())); // the verdict drained it
	CHECK(probe->retire_count() == 1);
	CHECK_FALSE(probe->seen[probe->seen.size() - 1].cancelled);

	memdelete(button);
	clear_all_click_state();
}

TEST_CASE("[Kesh][SceneTree][ConsumerLedger] holder deleted retires cancelled") {
	// SC7: removal abandons the pairing - the unsettled Use goes out CANCELLED, once.
	clear_all_click_state();
	LedgerSeat seat;
	seat.seat();
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Ref<LedgerProbe> entry;
	entry.instantiate();
	Ref<KeshInputRegistration> handle = seat.player->add_game_notify_consumer(probe.ptr(), 0);
	probe->auto_register = entry;

	Button *button = memnew(Button);
	button->set_position(Point2(0, 0));
	button->set_size(Vector2(100, 40));
	SceneTree::get_singleton()->get_root()->add_child(button);

	lane_click(Point2(5, 5));
	REQUIRE(seat.player->is_activation_held(KeshStandardAction::use()));

	button->get_parent()->remove_child(button); // the tree exit runs the control-removed abandon site
	memdelete(button);

	CHECK_FALSE(seat.player->is_activation_held(KeshStandardAction::use())); // the abandon site retired the debt
	REQUIRE(entry->retire_count() == 1);
	CHECK(entry->seen[0].cancelled);
	clear_all_click_state();
}

TEST_CASE("[Kesh][SceneTree][ConsumerLedger] drag-begin retires cancelled") {
	// SC7: drag-begin abandons the pairing - same CANCELLED terminus, before the clear.
	// The fork's lane carries no motion-threshold drag slice (gui.drag_accum has no
	// consumer), so the drag begins through the engine's live begin path, Control::
	// force_drag -> _gui_force_drag: the same door every real drag-begin walks.
	clear_all_click_state();
	LedgerSeat seat;
	seat.seat();
	Ref<LedgerProbe> probe;
	probe.instantiate();
	Ref<LedgerProbe> entry;
	entry.instantiate();
	Ref<KeshInputRegistration> handle = seat.player->add_game_notify_consumer(probe.ptr(), 0);
	probe->auto_register = entry;

	Control *dragger = memnew(Control); // STOP filter by default: the press pairs on it
	dragger->set_position(Point2(0, 0));
	dragger->set_size(Vector2(200, 200));
	SceneTree::get_singleton()->get_root()->add_child(dragger);

	lane_click(Point2(5, 5)); // pairs on the dragger: the Use debt arms
	REQUIRE(seat.player->is_activation_held(KeshStandardAction::use()));

	dragger->force_drag(1, nullptr); // the drag begins: the abandon site retires the debt CANCELLED (R4c)

	CHECK_FALSE(seat.player->is_activation_held(KeshStandardAction::use())); // drag-begin retired the debt CANCELLED (R4c)
	REQUIRE(entry->retire_count() == 1);
	REQUIRE(entry->seen.size() == 1); // index guard: a failed REQUIRE does not stop the pass
	CHECK(entry->seen[0].cancelled);

	SceneTree::get_singleton()->get_root()->gui_perform_drop_at(Point2(), nullptr); // cancel the drag; leave no state for later cases
	lane_release(Point2(150, 150));
	memdelete(dragger);
	clear_all_click_state();
}

} // namespace
