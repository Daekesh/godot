// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// The claim door (spec: Device Claiming): the door step KeshGame answers for
// unclaimed-device input before the hearing gate. These cases drive
// claim_door_step directly (the Viewport seam is a one-line call exercised by
// the hosting suite), covering the lanes Restore > Join > Auto-Switch, Join
// Pending's lifecycle, Device-Loss Deactivation, and the Director's governance.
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
	game->claim_door_step(pad_press(12));
	CHECK(user->get_input_device() == composite); // null governance: the seat is untouched

	game->set_director(Ref<KeshGameDirector>(memnew(KeshGameDirector)));
	game->get_director()->set_auto_switch_input_device(false);
	game->get_director()->set_restore_last_used_devices(false);
	game->claim_door_step(pad_press(12));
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
	game->claim_door_step(mouse_motion());
	CHECK(user->is_active());
	CHECK(user->get_input_device() == composite);

	game->claim_door_step(pad_press(12)); // the pad press retargets...
	CHECK(user->get_input_device() == live_pad(12));
	CHECK(live_pad(12).is_valid());

	game->claim_door_step(pad_release(13)); // ...a release never darkens the door
	CHECK(user->get_input_device() == live_pad(12));

	game->claim_door_step(pad_motion(13, 0.1f)); // sub-deadzone motion stays sub-deadzone
	CHECK(user->get_input_device() == live_pad(12));

	game->claim_door_step(pad_motion(13, 0.5f)); // past the engine threshold: the stick speaks
	CHECK(user->get_input_device() == live_pad(13));

	game->claim_door_step(key_press()); // a keyboard press switches back: the kb chord space works too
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
	empty_game->claim_door_step(pad_press(12));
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
	two_game->claim_door_step(pad_press(12));
	CHECK(first->get_input_device() == composite);
	CHECK(second->get_input_device() == composite); // multi-local: auto-switch keeps its hands off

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
	game->get_director()->set_auto_switch_input_device(false); // join in isolation: the door may only ask
	game->get_director()->set_join_codes(rows);

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(composite);
	game->create_player(0)->set_user(user);

	SIGNAL_WATCH(game.ptr(), String(KeshGameSignal::join_requested()));

	game->claim_door_step(pad_press(12)); // the named code on an unclaimed device: the Game is asked
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(12), row)));

	game->claim_door_step(pad_press(12)); // Join Pending: one notice per device, not one per press
	game->claim_door_step(pad_motion(12, 0.9f)); // motion never joins
	game->claim_door_step(pad_press(12, 1)); // an unnamed code asks nothing
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::join_requested()));

	user->set_input_device(live_pad(12)); // the seat resolves the pending...
	game->claim_door_step(pad_press(12)); // ...and the claimed device never darkens the door again
	SIGNAL_CHECK_FALSE(String(KeshGameSignal::join_requested()));

	user->deactivate(); // and once nobody holds it, a fresh press may ask again
	game->claim_door_step(pad_press(12));
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(12), row)));

	// A loss clears the pending too: the re-asking pad is a genuinely new device.
	user->activate(live_pad(12)); // (resolve the just-emitted notice first, then lose the pad)
	game->claim_door_step(pad_press(13)); // new pending on 13
	SIGNAL_CHECK(String(KeshGameSignal::join_requested()), single(fire2(live_pad(13), row)));
	const Ref<KeshDeviceInstance> departed13 = registry().disconnect_device(13);
	game->handle_device_lost(departed13);
	REQUIRE(connect_pad(13).is_valid());
	game->claim_door_step(pad_press(13)); // pending cleared by the loss: the new instance may ask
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
	game.instantiate(); // default governance: restore ON and auto-switch ON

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

	game->claim_door_step(pad_press(12)); // ...but Restore runs first: the pad carries its person home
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
	game->get_director()->set_join_codes(Array()); // the Join row would answer this press first (it outranks the switch lane)
	game->create_player(0)->set_user(seated); // sole seated person for the fall-through switch
	game->claim_door_step(pad_press(14)); // Restore skips the active rememberer...
	CHECK(seated->is_active());
	CHECK(seated->get_input_device() == live_pad(14)); // ...and Auto-Switch answers as usual

	seated->deactivate();
	away->deactivate(); // both may hold guid records after the switch cleared 14's - sign them out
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
	CHECK(untouched->get_input_device() == composite); // other devices' seats are unaffected

	one->deactivate(); // sign out the records for the suites that follow
	two->deactivate();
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

	game->claim_door_step(pad_press(12)); // the claim question is pointer-true: the dead object is no claim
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

} // namespace TestKeshClaimDoor
