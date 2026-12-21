// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// The Director's policy knobs (spec: Device Claiming, R57/R58): the defaults
// of a fresh tenure, and THE LANE GATE - multi_local decides which lanes
// breathe, never the live headcount. The lane machinery itself lives in
// test_kesh_claim_door.cpp; this file asks the opt-in question with the
// seated count frozen at one, and pins the round #7 visibility surface.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_game_director)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_game_director.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/kesh_device_registry.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"

namespace TestKeshGameDirector {

static KeshDeviceRegistry &registry() {
	return Input::get_singleton()->get_device_registry();
}

static Ref<KeshDeviceInstance> connect_pad(int p_id) {
	return registry().connect_device(p_id, KeshDeviceType::GAMEPAD, "Director Pad");
}

static Ref<InputEventJoypadButton> pad_press(int p_id, int p_button = 0) {
	Ref<InputEventJoypadButton> ev = memnew(InputEventJoypadButton);
	ev->set_device(p_id);
	ev->set_button_index(static_cast<JoyButton>(p_button));
	ev->set_pressed(true);
	return ev;
}

TEST_CASE("[Kesh][Game] the Director defaults to a single-local, sixty-second, pause-intending tenure") {
	Ref<KeshGameDirector> director;
	director.instantiate();

	CHECK_FALSE(director->is_multi_local()); // the resting tenure opens one local seat: Restore and Join sleep
	CHECK_EQ(director->get_device_reconnect_window(), KeshGameDirector::DEFAULT_DEVICE_RECONNECT_WINDOW); // 60 s (R56)
	CHECK(director->get_pause_on_device_lost()); // pause INTENT travels with the announcement (R58)
	CHECK(director->get_auto_switch_input_device());
	CHECK(director->get_restore_last_used_devices());
	CHECK(director->get_join_codes().is_empty());

	// Negative spans are refused (the error print is the expected other half
	// of this check): the window is a span of seconds, never a countdown debt.
	director->set_device_reconnect_window(-1.0);
	CHECK_EQ(director->get_device_reconnect_window(), KeshGameDirector::DEFAULT_DEVICE_RECONNECT_WINDOW);
	director->set_device_reconnect_window(0.0); // zero is legal: it times every wait out at once
	CHECK_EQ(director->get_device_reconnect_window(), 0.0);

	// The script surface: the three round #7 knobs, the two R57 announcements,
	// and the User's visibility getters.
	CHECK(ClassDB::has_property("KeshGameDirector", "multi_local"));
	CHECK(ClassDB::has_property("KeshGameDirector", "device_reconnect_window"));
	CHECK(ClassDB::has_property("KeshGameDirector", "pause_on_device_lost"));
	CHECK(ClassDB::has_signal("KeshGame", KeshGameSignal::user_deactivated(), true));
	CHECK(ClassDB::has_signal("KeshGame", KeshGameSignal::device_reconnection_wait_expired(), true));
	CHECK(ClassDB::has_method("KeshGameDirector", "is_multi_local"));
	CHECK(ClassDB::has_method("KeshUser", "get_deactivation_reason"));
	CHECK(ClassDB::has_method("KeshUser", "is_waiting_for_device_reconnection"));
}

TEST_CASE("[Kesh][SceneTree][Game] the lane gate is the Director's opt-in, never the live headcount") {
	REQUIRE(connect_pad(15).is_valid());
	REQUIRE(connect_pad(16).is_valid());

	Ref<KeshGame> game;
	game.instantiate();
	Ref<KeshUser> person = Engine::get_singleton()->create_user();
	Ref<KeshPlayer> seat = game->create_player(0);
	seat->set_user(person); // one person seated, before, during and after both legs

	// Control leg: the default single-local tenure runs Auto-Switch alone -
	// the press darkens the door and the seat rides the fresh pad.
	game->device_claim_step(pad_press(15));
	REQUIRE(person->is_active());
	CHECK(person->get_input_device() == registry().find_instance(15));

	// The SAME Game on a multi-local Director, the headcount frozen at one:
	// Auto-Switch is dead under the opt-in (switching where others may join
	// is theft), Restore has no record to answer, Join has no row - silence.
	// The live headcount never picked a lane: the Director did (R58).
	game->get_director()->set_multi_local(true);
	person->deactivate(); // back to an empty seat on the same occupied Player
	REQUIRE_FALSE(person->is_active());
	game->device_claim_step(pad_press(16));
	CHECK_FALSE(person->is_active()); // no lane breathed: the opt-in gates them
	CHECK(person->get_input_device().is_null());
	CHECK(game->get_players().size() == 1); // the headcount never moved the gate either way

	registry().disconnect_device(15);
	registry().disconnect_device(16);
}

} // namespace TestKeshGameDirector
