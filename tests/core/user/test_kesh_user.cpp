// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_user)

#include "core/config/engine.h"
#include "core/input/kesh_device_registry.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "tests/signal_watcher.h"

namespace TestKeshUser {

// One emission's argument vector; SIGNAL_CHECK wants a vector of these, one
// per emission (built imperatively - brace-init commas would split macro args).
// A deactivation carries the null device, which crosses as a nil Variant.
static Array emission(const Ref<KeshDeviceInstance> &p_device) {
	Array args;
	args.push_back(Variant(p_device.ptr()));
	return args;
}

TEST_CASE("[Kesh][User] activation is the door in and the three verbs hold their preconditions") {
	KeshDeviceRegistry registry; // fresh stack registry: pad slots can be driven directly
	Ref<KeshDeviceInstance> pad_a = registry.connect_device(3, KeshDeviceType::GAMEPAD, "Pad A");
	Ref<KeshDeviceInstance> pad_b = registry.connect_device(4, KeshDeviceType::GAMEPAD, "Pad B");
	REQUIRE(pad_a.is_valid());
	REQUIRE(pad_b.is_valid());

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	REQUIRE(user.is_valid());
	CHECK(user->get_input_device().is_null()); // a fresh User is inactive: hears nothing
	CHECK_FALSE(user->is_active());

	SIGNAL_WATCH(user.ptr(), String(KeshUserSignal::input_device_changed()));

	CHECK(user->activate(Ref<KeshDeviceInstance>()) == ERR_INVALID_PARAMETER); // activation IS the seating of a device
	CHECK_FALSE(user->is_active());

	user->set_input_device(pad_a); // the UPDATE verb refuses an inactive User: activate() is the way in
	CHECK_FALSE(user->is_active());

	CHECK(user->activate(pad_a) == OK);
	CHECK(user->is_active());
	CHECK(user->get_input_device() == pad_a);

	CHECK(user->activate(pad_b) == FAILED); // active: set_input_device() is that door, and refusal changes nothing
	CHECK(user->get_input_device() == pad_a);

	user->set_input_device(Ref<KeshDeviceInstance>()); // null exits belong to deactivate(); the device stays
	CHECK(user->get_input_device() == pad_a);

	user->set_input_device(pad_b); // the update verb: replacement, not accumulation
	CHECK(user->get_input_device() == pad_b);

	user->deactivate();
	CHECK_FALSE(user->is_active());
	CHECK(user->get_input_device().is_null());

	user->deactivate(); // already inactive: refused, still silent
	CHECK_FALSE(user->is_active());

	// The broadcast rides every successful change and no refusal: three records.
	// (Assembled imperatively: braced commas would split the SIGNAL_CHECK macro arguments.)
	Array broadcasts;
	broadcasts.push_back(emission(pad_a));
	broadcasts.push_back(emission(pad_b));
	broadcasts.push_back(emission(Ref<KeshDeviceInstance>()));
	SIGNAL_CHECK(String(KeshUserSignal::input_device_changed()), broadcasts);
	SIGNAL_UNWATCH(user.ptr(), String(KeshUserSignal::input_device_changed()));
}

TEST_CASE("[Kesh][User] many users hold one instance and leaving is per user") {
	KeshDeviceRegistry registry;
	Ref<KeshDeviceInstance> composite = registry.get_keyboard_mouse();
	REQUIRE(composite.is_valid());

	Ref<KeshUser> first = Engine::get_singleton()->create_user();
	Ref<KeshUser> second = Engine::get_singleton()->create_user();
	Ref<KeshUser> third = Engine::get_singleton()->create_user();
	first->activate(composite);
	second->activate(composite);
	third->activate(composite);
	CHECK(first->get_input_device() == composite);
	CHECK(second->get_input_device() == composite);
	CHECK(third->get_input_device() == composite); // one instance drives all three

	second->deactivate();
	CHECK(first->get_input_device() == composite); // one User leaving leaves the others holding
	CHECK(third->get_input_device() == composite);

	first->deactivate(); // leave no active holders behind for the suites that follow
	third->deactivate();
}

TEST_CASE("[Kesh][User] a departed instance stays in hand and reports its departure") {
	KeshDeviceRegistry registry;
	Ref<KeshDeviceInstance> pad = registry.connect_device(7, KeshDeviceType::GAMEPAD, "Pad G");
	REQUIRE(pad.is_valid());

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->activate(pad);

	Ref<KeshDeviceInstance> departed = registry.disconnect_device(7);
	CHECK(departed == pad); // the very object in hand, not a copy
	CHECK(user->get_input_device() == pad); // the User layer never auto-unseats: the loss door is the Game's
	CHECK_FALSE(pad->is_connected_to_host()); // it reports the departure itself
	CHECK(registry.find_instance(7).is_null()); // the registry lists only live entries

	Ref<KeshDeviceInstance> replug = registry.connect_device(7, KeshDeviceType::GAMEPAD, "Pad G");
	REQUIRE(replug.is_valid());
	CHECK(replug != pad); // replug is a new object under the same id
	CHECK(user->get_input_device() == pad);

	// Identity-less instances can never be restored, so DEVICE_LOST keeps nothing.
	user->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	CHECK(user->get_last_used_device_identity() == "");

	registry.disconnect_device(7); // leave no live slot behind
}

TEST_CASE("[Kesh][User] the Last-Used history follows the reason and the seat") {
	KeshDeviceRegistry registry;
	Ref<KeshDeviceInstance> pad_x = registry.connect_device(9, KeshDeviceType::GAMEPAD, "Pad X", "kesh.test.guid.x");
	Ref<KeshDeviceInstance> pad_y = registry.connect_device(10, KeshDeviceType::GAMEPAD, "Pad Y", "kesh.test.guid.y");
	REQUIRE(pad_x.is_valid());
	REQUIRE(pad_y.is_valid());

	Ref<KeshUser> carrier = Engine::get_singleton()->create_user();
	Ref<KeshUser> stranger = Engine::get_singleton()->create_user();

	carrier->activate(pad_x);
	CHECK(carrier->get_last_used_device_identity() == ""); // seating is not remembering

	// Voluntary leave erases: the device is genuinely new for the next person.
	carrier->deactivate(KeshUserDeactivationReason::LEFT_SESSION);
	CHECK(carrier->get_last_used_device_identity() == "");
	CHECK(carrier->get_last_used_stamp() == 0);

	// Involuntary leave records the hardware-stable identity.
	carrier->activate(pad_x);
	carrier->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	CHECK(carrier->get_last_used_device_identity() == "kesh.test.guid.x");
	CHECK(carrier->get_last_used_stamp() > 0);
	const uint64_t carrier_stamp = carrier->get_last_used_stamp();

	// Seating a device retires its history EVERYWHERE, the original owner's included.
	stranger->activate(pad_x);
	CHECK(carrier->get_last_used_device_identity() == "");
	CHECK(stranger->get_last_used_stamp() == 0); // a seat never plants a record
	stranger->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	CHECK(stranger->get_last_used_device_identity() == "kesh.test.guid.x");

	// Re-seat then lose again: the stamp is the msec tick of the record, so
	// latest binding wins never goes backwards - a re-record inside the same
	// millisecond keeps the stamp, it never rolls it back.
	carrier->activate(pad_x);
	carrier->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	CHECK(carrier->get_last_used_device_identity() == "kesh.test.guid.x");
	CHECK(carrier->get_last_used_stamp() >= carrier_stamp);

	// Seating a DIFFERENT identity leaves the X record standing (and vice versa).
	stranger->activate(pad_y);
	CHECK(carrier->get_last_used_device_identity() == "kesh.test.guid.x");
	stranger->deactivate(KeshUserDeactivationReason::LEFT_SESSION);

	// Sign-out hygiene: the clear op reaches an inactive User, deactivate's door cannot.
	carrier->clear_last_used_device();
	CHECK(carrier->get_last_used_device_identity() == "");
	CHECK(carrier->get_last_used_stamp() == 0);

	registry.disconnect_device(9);
	registry.disconnect_device(10);
}

TEST_CASE("[Kesh][User] the Deactivation reason persists and the Reconnect wait answers from the record") {
	KeshDeviceRegistry registry;
	Ref<KeshDeviceInstance> pad = registry.connect_device(11, KeshDeviceType::GAMEPAD, "Pad W", "kesh.test.guid.w");
	REQUIRE(pad.is_valid());

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	// A User never deactivated answers the neutral value: nothing waits.
	CHECK(user->get_deactivation_reason() == KeshUserDeactivationReason::LEFT_SESSION);
	CHECK_FALSE(user->is_device_reconnection_waiter(60.0));
	CHECK_FALSE(user->is_waiting_for_device_reconnection()); // and with no Director in sight the prompt says the same

	user->activate(pad);
	CHECK_FALSE(user->is_device_reconnection_waiter(60.0)); // an active seat waits for nothing
	user->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	CHECK(user->get_deactivation_reason() == KeshUserDeactivationReason::DEVICE_LOST); // the news stays on record
	CHECK(user->is_device_reconnection_waiter(60.0)); // fresh record: inside the span
	CHECK_FALSE(user->is_device_reconnection_waiter(0.0)); // a zeroed window times every wait out at once

	// Seating ends the wait WITHOUT any lapse: the record retires with the pairing.
	user->activate(pad);
	CHECK_FALSE(user->is_device_reconnection_waiter(60.0));

	// Voluntary leave overwrites the last news and keeps no record.
	user->deactivate(KeshUserDeactivationReason::LEFT_SESSION);
	CHECK(user->get_deactivation_reason() == KeshUserDeactivationReason::LEFT_SESSION);
	CHECK_FALSE(user->is_device_reconnection_waiter(60.0));

	// Sign-out hygiene retires a standing wait (deactivate's door only opens for active Users).
	user->activate(pad);
	user->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
	REQUIRE(user->is_device_reconnection_waiter(60.0));
	user->clear_last_used_device();
	CHECK_FALSE(user->is_device_reconnection_waiter(60.0));

	registry.disconnect_device(11);
}

TEST_CASE("[Kesh][User] Engine creates users and appends them to the process-wide list") {
	const int before = Engine::get_singleton()->get_users().size(); // process-wide list: assert by delta

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	REQUIRE(user.is_valid());
	CHECK(Engine::get_singleton()->get_users().size() == before + 1);
	CHECK(Engine::get_singleton()->get_users()[before] == user); // the very object returned is listed

	Ref<KeshUser> other = Engine::get_singleton()->create_user();
	CHECK(other != user); // distinct people get distinct identities
	CHECK(Engine::get_singleton()->get_users().size() == before + 2);
}

TEST_CASE("[Kesh][User] the script surface carries the verbs, the signal, and the read-only device") {
	CHECK(ClassDB::has_method("Engine", "create_user"));
	CHECK(ClassDB::has_method("Engine", "get_user_instances"));
	CHECK(ClassDB::has_method("KeshUser", "get_input_device"));
	CHECK(ClassDB::has_method("KeshUser", "activate"));
	CHECK(ClassDB::has_method("KeshUser", "set_input_device"));
	CHECK(ClassDB::has_method("KeshUser", "deactivate"));
	CHECK(ClassDB::has_method("KeshUser", "is_active"));
	CHECK(ClassDB::has_method("KeshUser", "get_last_used_device_identity"));
	CHECK(ClassDB::has_method("KeshUser", "get_deactivation_reason")); // the visibility surface
	CHECK(ClassDB::has_method("KeshUser", "is_waiting_for_device_reconnection"));
	CHECK(ClassDB::has_method("KeshUser", "clear_last_used_device"));
	CHECK(ClassDB::has_property("KeshUser", "input_device")); // read-only: the three verbs are the only doors
	CHECK(ClassDB::has_method("KeshDeviceInstance", "get_identity"));

	// The reason words are script-visible (the deactivate default and the
	// user_deactivated announcement both speak this enum).
	CHECK(ClassDB::has_integer_constant("KeshUser", "LEFT_SESSION"));
	CHECK(ClassDB::has_integer_constant("KeshUser", "DEVICE_LOST"));

	CHECK(ClassDB::has_signal("KeshUser", KeshUserSignal::input_device_changed(), true));

	// Virtual registration hides the identity classes from editor creation
	// tooling and docs; the engine offers no runtime block on `.new()`, so the
	// real law is inertness instead: an unlisted user is never consulted, and
	// an unlisted device identity reports the invalid id and a disconnected
	// state, so neither can masquerade as a listed one.
	CHECK(ClassDB::is_virtual("KeshUser"));
	CHECK(ClassDB::is_virtual("KeshDeviceInstance"));
	CHECK_FALSE(ClassDB::is_virtual("KeshInputAction")); // assets stay creatable by editor tooling
}

} // namespace TestKeshUser
