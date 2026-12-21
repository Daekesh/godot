// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// The claim door (spec: Device Claiming): the door step KeshGame answers for
// unclaimed-device input before the hearing gate. These cases drive
// device_claim_step directly (the dispatch seam is a one-line call exercised by
// the hosting suite), covering the opt-in-gated lanes (multi-local: Restore >
// Join; single-local: Auto-Switch alone), the Reconnect lane at device
// arrival, Join Pending's lifecycle, Device-Loss Deactivation, the persisted
// Deactivation reason, and the Director's governance.
//
// Pads live on the SHARED singleton registry (the door reads it): ids 12/13/14
// are reserved here, always released by the case that took them. The composite
// can be held by Users earlier suites created and left active, and a claimed
// composite is a correctly silent door - so cases that speak through the
// composite first release its holders: after their assertions ran, retiring a
// leftover holder affects nothing that follows.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_claim_door)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_game_director.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/kesh_device_registry.h"
#include "core/input/kesh_input_value.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "core/variant/dictionary.h"
#include "scene/main/scene_tree.h" // the visibility leg hosts its Game: the prompt getters read the CURRENT Director
#include "tests/signal_watcher.h"

namespace TestKeshClaimDoor {

static KeshDeviceRegistry &registry() {
	return Input::get_singleton()->get_device_registry();
}

static Ref<KeshDeviceInstance> connect_pad(int p_id, const String &p_identity = String()) {
	return registry().connect_device(p_id, KeshDeviceType::GAMEPAD, "Door Pad", p_identity);
}

static Ref<KeshDeviceInstance> live_pad(int p_id) {
	return registry().find_instance(p_id);
}

static Ref<InputEventJoypadButton> pad_press(int p_id, int p_button = 0) {
	Ref<InputEventJoypadButton> ev = memnew(InputEventJoypadButton);
	ev->set_device(p_id);
	ev->set_button_index(static_cast<JoyButton>(p_button));
	ev->set_pressed(true);
	return ev;
}

static Ref<InputEventJoypadButton> pad_release(int p_id, int p_button = 0) {
	Ref<InputEventJoypadButton> ev = pad_press(p_id, p_button);
	ev->set_pressed(false);
	return ev;
}

static Ref<InputEventJoypadMotion> pad_motion(int p_id, float p_value) {
	Ref<InputEventJoypadMotion> ev = memnew(InputEventJoypadMotion);
	ev->set_device(p_id);
	ev->set_axis(JoyAxis::LEFT_X);
	ev->set_axis_value(p_value);
	return ev;
}

static Ref<InputEventMouseMotion> mouse_motion() {
	Ref<InputEventMouseMotion> ev = memnew(InputEventMouseMotion);
	ev->set_device(KeshDeviceRegistry::KB_MOUSE_ID);
	return ev;
}

static Ref<InputEventKey> key_press() {
	Ref<InputEventKey> ev = memnew(InputEventKey);
	ev->set_device(KeshDeviceRegistry::KB_MOUSE_ID);
	ev->set_keycode(Key::A);
	ev->set_pressed(true);
	return ev;
}

static Dictionary join_row(KeshDeviceType p_type, int64_t p_code) {
	Dictionary row;
	row[KeshSourceDict::source_type()] = static_cast<int>(p_type);
	row[KeshSourceDict::source_code()] = p_code;
	return row;
}

static void release_composite_holders() {
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
		if (user.is_valid() && user->get_input_device() == composite) {
			user->deactivate();
		}
	}
}

// One emission's argument vector (the join signal carries two arguments: the
// asking device and the matched row), wrapped singly for SIGNAL_CHECK - built
// in functions because braced commas would split the macro arguments.
static Array fire1(const Ref<KeshDeviceInstance> &p_device) {
	Array args;
	args.push_back(Variant(p_device.ptr()));
	return args;
}

static Array fire2(const Ref<KeshDeviceInstance> &p_device, const Dictionary &p_row) {
	Array args;
	args.push_back(Variant(p_device.ptr()));
	args.push_back(Variant(p_row));
	return args;
}

// The user_deactivated pair (the User, the reason as the int the signal
// carries), built in a function because braced commas would split the macro.
static Array fire_user_reason(const Ref<KeshUser> &p_user, KeshUserDeactivationReason p_reason) {
	Array args;
	args.push_back(Variant(p_user.ptr()));
	args.push_back(static_cast<int>(p_reason));
	return args;
}

static Array single(const Array &p_args) {
	Array fires;
	fires.push_back(p_args);
	return fires;
}

TEST_CASE("[Kesh][SceneTree][Game] a fresh Game carries a default Director governing the door") {
	Ref<KeshGame> game;
	game.instantiate(); // the door is the Game's own; no SceneTree hosting needed to consult it
	REQUIRE(game->get_director().is_valid());
	CHECK(game->get_director()->get_auto_switch_input_device());
	CHECK(game->get_director()->get_restore_last_used_devices());
	CHECK(game->get_director()->get_join_codes().is_empty()); // silence is the door's resting answer

	CHECK(ClassDB::has_property("KeshGame", "director"));
	CHECK(ClassDB::has_property("KeshGameDirector", "auto_switch_input_device"));
	CHECK(ClassDB::has_property("KeshGameDirector", "restore_last_used_devices"));
	CHECK(ClassDB::has_property("KeshGameDirector", "join_codes"));
	CHECK(ClassDB::has_signal("KeshGame", KeshGameSignal::join_requested(), true));
	CHECK(ClassDB::has_signal("KeshPlayer", KeshUserSignal::input_device_changed(), true)); // the seat's forwarded copy
	CHECK_FALSE(ClassDB::is_virtual("KeshGameDirector")); // games author their governance: creatable by tooling
}

TEST_CASE("[Kesh][SceneTree][Game] an ungoverned or knob-silenced door answers nothing") {
	release_composite_holders();
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	REQUIRE(composite.is_valid());
	REQUIRE(connect_pad(12).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(composite);
	game->create_player(0)->set_user(user);

	game->set_director(Ref<KeshGameDirector>()); // a Game may silence its own door
	game->device_claim_step(pad_press(12));
	CHECK(user->get_input_device() == composite); // null governance: the seat is untouched

	game->set_director(Ref<KeshGameDirector>(memnew(KeshGameDirector)));
	game->get_director()->set_auto_switch_input_device(false);
	game->get_director()->set_restore_last_used_devices(false);
	game->device_claim_step(pad_press(12));
	CHECK(user->get_input_device() == composite); // knobs off: still silent

	user->deactivate();
	registry().disconnect_device(12);
}

TEST_CASE("[Kesh][SceneTree][Game] Auto-Switch retargets the sole seated person and acts the same pass") {
	release_composite_holders();
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	REQUIRE(composite.is_valid());
	REQUIRE(connect_pad(12).is_valid());
	REQUIRE(connect_pad(13).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshUser> user = Engine::get_singleton()->create_user(); // inactive: the press must activate, not just swap
	Ref<KeshPlayer> player = game->create_player(0);
	player->set_user(user);

	SIGNAL_WATCH(player.ptr(), String(KeshUserSignal::input_device_changed()));

	// Mouse motion switches even with no press anywhere (owner veto: motion speaks).
	game->device_claim_step(mouse_motion());
	CHECK(user->is_active());
	CHECK(user->get_input_device() == composite);

	game->device_claim_step(pad_press(12)); // the pad press retargets...
	CHECK(user->get_input_device() == live_pad(12));
	CHECK(live_pad(12).is_valid());

	game->device_claim_step(pad_release(13)); // ...a release never darkens the door
	CHECK(user->get_input_device() == live_pad(12));

	game->device_claim_step(pad_motion(13, 0.1f)); // sub-deadzone motion stays sub-deadzone
	CHECK(user->get_input_device() == live_pad(12));

	game->device_claim_step(pad_motion(13, 0.5f)); // past the engine threshold: the stick speaks
	CHECK(user->get_input_device() == live_pad(13));

	game->device_claim_step(key_press()); // a keyboard press switches back: the kb chord space works too
	CHECK(user->get_input_device() == composite);

	// Every hand-off spoke on the seat's forwarded signal, in order, once each.
	Array handoffs;
	handoffs.push_back(fire1(composite));
	handoffs.push_back(fire1(live_pad(12)));
	handoffs.push_back(fire1(live_pad(13)));
	handoffs.push_back(fire1(composite));
	SIGNAL_CHECK(String(KeshUserSignal::input_device_changed()), handoffs);
	SIGNAL_UNWATCH(player.ptr(), String(KeshUserSignal::input_device_changed()));

	user->deactivate();
	registry().disconnect_device(12);
	registry().disconnect_device(13);
}

TEST_CASE("[Kesh][SceneTree][Game] the door is silent with nobody or several people seated") {
	release_composite_holders();
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	REQUIRE(connect_pad(12).is_valid());

	Ref<KeshUser> bystander = Engine::get_singleton()->create_user();
	bystander->activate(composite);

	Ref<KeshGame> empty_game; // no Players at all
	empty_game.instantiate();
	empty_game->device_claim_step(pad_press(12));
	CHECK(bystander->get_input_device() == composite); // zero seated people: nobody to retarget
	CHECK(live_pad(12).is_valid());
	CHECK(Engine::get_singleton()->get_users().size() > 0);

	Ref<KeshGame> two_game; // two seated people: this machine has more than one human
	two_game.instantiate();
	Ref<KeshUser> first = Engine::get_singleton()->create_user();
	Ref<KeshUser> second = Engine::get_singleton()->create_user();
	first->activate(composite);
	second->activate(composite);
	two_game->create_player(0)->set_user(first);
	two_game->create_player(1)->set_user(second);
	two_game->device_claim_step(pad_press(12));
	CHECK(first->get_input_device() == composite);
	CHECK(second->get_input_device() == composite); // the headcount picks the target: several seated, nobody sole

	first->deactivate();
	second->deactivate();
	bystander->deactivate();
	registry().disconnect_device(12);
}

TEST_CASE("[Kesh][SceneTree][Game] Join asks once per device until a seat or a loss resolves it") {
	release_composite_holders();
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	REQUIRE(connect_pad(12).is_valid());
	REQUIRE(connect_pad(13).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	const Dictionary row = join_row(KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 0));
	Array rows;
	rows.push_back(row);
	game->get_director()->set_multi_local(true); // Join is a multi-local lane (R58): the opt-in opens it, and Auto-Switch dies here
	game->get_director()->set_join_codes(rows);

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(composite);
	game->create_player(0)->set_user(user);

	SIGNAL_WATCH(game.ptr(), String(KeshGameSignal::join_requested()));

	game->device_claim_step(pad_press(12)); // the named code on an unclaimed device: the Game is asked
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(12), row)));

	game->device_claim_step(pad_press(12)); // Join Pending: one notice per device, not one per press
	game->device_claim_step(pad_motion(12, 0.9f)); // motion never joins
	game->device_claim_step(pad_press(12, 1)); // an unnamed code asks nothing
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::join_requested()));

	user->set_input_device(live_pad(12)); // the seat resolves the pending...
	game->device_claim_step(pad_press(12)); // ...and the claimed device never darkens the door again
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::join_requested()));

	user->deactivate(); // and once nobody holds it, a fresh press may ask again
	game->device_claim_step(pad_press(12));
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(12), row)));

	// A loss clears the pending too: the re-asking pad is a genuinely new device.
	user->activate(live_pad(12)); // (resolve the just-emitted notice first, then lose the pad)
	game->device_claim_step(pad_press(13)); // new pending on 13
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(13), row)));
	const Ref<KeshDeviceInstance> departed13 = registry().disconnect_device(13);
	game->handle_device_lost(departed13);
	REQUIRE(connect_pad(13).is_valid());
	game->device_claim_step(pad_press(13)); // pending cleared by the loss: the new instance may ask
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(13), row)));

	SIGNAL_UNWATCH(game.ptr(), String(KeshGameSignal::join_requested()));
	user->deactivate();
	registry().disconnect_device(12);
	registry().disconnect_device(13);
}

TEST_CASE("[Kesh][SceneTree][Game] Restore carries the returning device's User home, above the other lanes") {
	release_composite_holders();
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	const String guid = "kesh.test.door.restore";
	REQUIRE(connect_pad(12, guid).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	game->get_director()->set_multi_local(true); // Restore is a multi-local lane (R58)

	// A record is planted by losing the device, and needs no seat to be found.
	Ref<KeshUser> away = Engine::get_singleton()->create_user();
	away->activate(live_pad(12));
	away->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	REQUIRE(away->get_last_used_device_identity() == guid);

	// The Join lane would answer this same press (the code matches)...
	const Dictionary row = join_row(KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 0));
	Array rows;
	rows.push_back(row);
	game->get_director()->set_join_codes(rows);
	SIGNAL_WATCH(game.ptr(), String(KeshGameSignal::join_requested()));

	game->device_claim_step(pad_press(12)); // ...but Restore runs first: the pad carries its person home
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::join_requested()));
	SIGNAL_UNWATCH(game.ptr(), String(KeshGameSignal::join_requested()));
	CHECK(away->is_active());
	CHECK(away->get_input_device() == live_pad(12));
	CHECK(away->get_last_used_device_identity() == ""); // the seat retired the record everywhere

	// Restore never hijacks a seat: an ACTIVE rememberer is not a candidate, and the
	// press falls through to the lanes below it.
	Ref<KeshUser> seated = Engine::get_singleton()->create_user();
	REQUIRE(connect_pad(13, guid).is_valid());
	seated->activate(live_pad(13));
	seated->deactivate(KeshUserDeactivationReason::DEVICE_LOST); // seated now remembers the shared identity, later stamp
	seated->activate(composite); // seating the composite leaves the guid record standing
	REQUIRE(seated->get_last_used_device_identity() == guid);
	away->deactivate(); // away remembers nothing now; seated's record is the only one, and she is in-game

	REQUIRE(connect_pad(14, guid).is_valid()); // the same hardware GUID on a fresh slot: identity match, not id match
	game->get_director()->set_join_codes(Array()); // nothing else asks either this press
	game->create_player(0)->set_user(seated); // one person seated, throughout both legs below

	// The multi-local tenure: Restore skips the active rememberer, Join has no
	// row, and Auto-Switch is DEAD under this opt-in even with exactly one
	// person seated (R58: the gate is the opt-in, not the headcount -
	// switching where others may join is theft). The press dies at the doorstep.
	game->device_claim_step(pad_press(14));
	CHECK(seated->is_active());
	CHECK(seated->get_input_device() == composite); // nothing moved

	// The same Game on a single-local Director: the switch lane breathes again
	// and answers the very next press (Restore never runs single-local at all).
	game->get_director()->set_multi_local(false);
	game->device_claim_step(pad_press(14));
	CHECK(seated->get_input_device() == live_pad(14));

	seated->deactivate(); // signs out its guid record (last news: LEFT_SESSION)
	away->clear_last_used_device(); // inactive since the fall-through: the hygiene verb, not deactivate
	registry().disconnect_device(12);
	registry().disconnect_device(13);
	registry().disconnect_device(14);
}

TEST_CASE("[Kesh][SceneTree][Game] losing a device deactivates every holder with the DEVICE_LOST reason") {
	release_composite_holders();
	const Ref<KeshDeviceInstance> composite = registry().get_keyboard_mouse();
	const String guid = "kesh.test.door.loss";
	REQUIRE(connect_pad(12, guid).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshUser> one = Engine::get_singleton()->create_user(); // one pad, two hands: legal data
	Ref<KeshUser> two = Engine::get_singleton()->create_user();
	Ref<KeshUser> untouched = Engine::get_singleton()->create_user();
	one->activate(live_pad(12));
	two->activate(live_pad(12));
	untouched->activate(composite);

	const Ref<KeshDeviceInstance> departed = registry().disconnect_device(12); // what Input's signal ferries
	game->handle_device_lost(departed);

	CHECK_FALSE(one->is_active()); // the Game performs every consequence
	CHECK_FALSE(two->is_active());
	CHECK(one->get_last_used_device_identity() == guid); // both may carry the pad's identity home
	CHECK(two->get_last_used_device_identity() == guid);
	CHECK(one->get_deactivation_reason() == KeshUserDeactivationReason::DEVICE_LOST); // the news persists (R57)
	CHECK(untouched->get_input_device() == composite); // other devices' seats are unaffected

	// Sign out the records for the suites that follow: deactivate's door only
	// opens for active Users, and these two are already inactive - the
	// sign-out hygiene is clear_last_used_device().
	one->clear_last_used_device();
	two->clear_last_used_device();
	untouched->deactivate();
}

TEST_CASE("[Kesh][SceneTree][Game] a dead object in hand claims nothing when the slot returns") {
	release_composite_holders();
	REQUIRE(connect_pad(12).is_valid());
	const Ref<KeshDeviceInstance> first_instance = live_pad(12);

	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(first_instance);
	Ref<KeshPlayer> player = game->create_player(0);
	player->set_user(user); // no handle_device_lost here: the User still holds the dead object

	registry().disconnect_device(12);
	REQUIRE(connect_pad(12).is_valid()); // same slot id, genuinely new instance

	game->device_claim_step(pad_press(12)); // the claim question is pointer-true: the dead object is no claim
	CHECK(user->get_input_device() == live_pad(12)); // so the door answered: switched onto the live instance
	CHECK(user->get_input_device() != first_instance);

	user->deactivate();
	registry().disconnect_device(12);
}

TEST_CASE("[Kesh][SceneTree][Game] the Director keeps the sound join codes and logs off the rest") {
	Ref<KeshGame> game;
	game.instantiate();
	const Dictionary good = join_row(KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 3));
	Array rows;
	rows.push_back(42); // not even a dict
	rows.push_back(Dictionary()); // a dict with no keys
	rows.push_back(good);
	game->get_director()->set_join_codes(rows); // authored data errors: logged and skipped, never fatal
	REQUIRE(game->get_director()->get_join_codes().size() == 1);

	// The surviving row answers presses of its own (type, code) and nothing else.
	Dictionary matched;
	CHECK(game->get_director()->matches_join_code(KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 3), &matched));
	CHECK(matched == good);
	CHECK_FALSE(game->get_director()->matches_join_code(KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 4), &matched));
	CHECK_FALSE(game->get_director()->matches_join_code(KeshDeviceType::KEYBOARD_MOUSE, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, 3), &matched));
}

TEST_CASE("[Kesh][SceneTree][Game] the Reconnect lane re-pairs its waiter at connect, under every Director") {
	release_composite_holders();
	const String guid = "kesh.test.door.reconnect";
	REQUIRE(connect_pad(12, guid).is_valid());

	Ref<KeshGame> game;
	game.instantiate(); // the default Director is single-local - the Reconnect lane rides it all the same (R56)

	Ref<KeshUser> away = Engine::get_singleton()->create_user();
	away->activate(live_pad(12));
	const Ref<KeshDeviceInstance> departed = registry().disconnect_device(12);
	game->handle_device_lost(departed); // the Device-Loss law records the identity and the reason
	REQUIRE_FALSE(away->is_active());
	REQUIRE(away->get_last_used_device_identity() == guid);

	REQUIRE(connect_pad(12, guid).is_valid()); // the replug: same identity, genuinely new instance
	game->device_reconnection_step(live_pad(12)); // device_connected news - NO press anywhere in this case
	CHECK(away->is_active()); // re-paired AT CONNECT, before any press exists (R56)
	CHECK(away->get_input_device() == live_pad(12));
	CHECK(away->get_last_used_device_identity() == ""); // seating ends the wait: the record retires with the pairing

	// The same scene under a multi-local tenure: the lane is not opt-in gated
	// - EVERY Director rides it (R56).
	game->get_director()->set_multi_local(true);
	const Ref<KeshDeviceInstance> departed_m = registry().disconnect_device(12);
	game->handle_device_lost(departed_m); // the loss empties the seat and records the news
	REQUIRE_FALSE(away->is_active());
	REQUIRE(away->get_last_used_device_identity() == guid);
	REQUIRE(connect_pad(12, guid).is_valid());
	game->device_reconnection_step(live_pad(12));
	CHECK(away->is_active()); // re-paired at connect under the multi-local tenure too
	game->get_director()->set_multi_local(false); // back to the default tenure for the window leg

	// Outside the window nothing rides home. A fresh DEVICE_LOST record, then
	// the window zeroes: the arriving pad is a stranger until the input lanes
	// (single-local: Auto-Switch alone) get a press to answer.
	away->deactivate(KeshUserDeactivationReason::DEVICE_LOST); // records again, wait re-armed
	REQUIRE(away->get_last_used_device_identity() == guid);
	game->get_director()->set_device_reconnect_window(0.0);
	const Ref<KeshDeviceInstance> departed2 = registry().disconnect_device(12);
	game->handle_device_lost(departed2); // away is already inactive: the loss just sweeps Join Pending
	REQUIRE(connect_pad(12, guid).is_valid());
	game->device_reconnection_step(live_pad(12));
	CHECK_FALSE(away->is_active()); // the wait expired: no repair at connect

	away->clear_last_used_device(); // sign out the expired record: no armed wait for the suites that follow
	registry().disconnect_device(12);
}

TEST_CASE("[Kesh][SceneTree][Game] Deactivation news: the reason, the wait, and one lapse notice") {
	release_composite_holders();
	SceneTree *tree = SceneTree::get_singleton();
	const Ref<KeshGame> hosted = tree->get_current_game(); // restore the tree's guest when this case is done
	const String guid = "kesh.test.door.visible";
	REQUIRE(connect_pad(12, guid).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game); // the prompt getters read the CURRENT Director's window

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(live_pad(12));
	CHECK_FALSE(user->is_waiting_for_device_reconnection()); // an active seat waits for nothing

	SIGNAL_WATCH(game.ptr(), String(KeshGameSignal::user_deactivated()));
	const Ref<KeshDeviceInstance> departed = registry().disconnect_device(12);
	game->handle_device_lost(departed); // the news rides every Deactivation, reason included (R57)
	Array fires;
	fires.push_back(fire_user_reason(user, KeshUserDeactivationReason::DEVICE_LOST));
	SIGNAL_CHECK(String(KeshGameSignal::user_deactivated()), fires);
	SIGNAL_UNWATCH(game.ptr(), String(KeshGameSignal::user_deactivated()));

	CHECK(user->get_deactivation_reason() == KeshUserDeactivationReason::DEVICE_LOST);
	CHECK(user->is_waiting_for_device_reconnection()); // the prompt answer inside the sixty-second window

	// The lapse: the window out (zeroed here - the suite never sleeps) and the
	// Game's input-process tick announces ONCE per waiter, then stays silent.
	SIGNAL_WATCH(game.ptr(), String(KeshGameSignal::device_reconnection_wait_expired()));
	game->get_director()->set_device_reconnect_window(0.0);
	game->advance_device_reconnection_waits();
	Array lapsed;
	Array lapse_args;
	lapse_args.push_back(Variant(user.ptr()));
	lapsed.push_back(lapse_args);
	SIGNAL_CHECK(String(KeshGameSignal::device_reconnection_wait_expired()), lapsed);
	game->advance_device_reconnection_waits(); // exactly once: the second tick says nothing
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::device_reconnection_wait_expired()));

	// A wait that ENDS announces nothing: fresh record, window back on, then
	// the pad goes into hand mid-span - no lapse ever fires for it.
	game->get_director()->set_device_reconnect_window(60.0);
	user->clear_last_used_device(); // retire the lapsed record before re-arming
	REQUIRE(connect_pad(12, guid).is_valid());
	user->activate(live_pad(12));
	user->deactivate(KeshUserDeactivationReason::DEVICE_LOST); // re-armed wait, inside the window
	REQUIRE(user->is_waiting_for_device_reconnection());
	user->activate(live_pad(12)); // seating ends the wait...
	CHECK_FALSE(user->is_waiting_for_device_reconnection());
	game->get_director()->set_device_reconnect_window(0.0); // ...and the window running out afterwards is not a lapse
	game->advance_device_reconnection_waits();
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::device_reconnection_wait_expired()));
	SIGNAL_UNWATCH(game.ptr(), String(KeshGameSignal::device_reconnection_wait_expired()));

	user->deactivate(); // active on the pad: voluntary leave clears the last news
	tree->set_current_game(hosted);
	registry().disconnect_device(12);
}

} // namespace TestKeshClaimDoor
