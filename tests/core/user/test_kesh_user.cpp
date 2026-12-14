// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_user)

#include "core/config/engine.h"
#include "core/input/kesh_device_registry.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"

namespace TestKeshUser {

static Ref<KeshDeviceInstance> none() {
	return Ref<KeshDeviceInstance>();
}

TEST_CASE("[Kesh][User] a user holds exactly one instance or none") {
	KeshDeviceRegistry registry; // fresh stack registry: pad slots can be driven directly
	Ref<KeshDeviceInstance> pad_a = registry.connect_device(3, KeshDeviceType::GAMEPAD, "Pad A");
	Ref<KeshDeviceInstance> pad_b = registry.connect_device(4, KeshDeviceType::GAMEPAD, "Pad B");
	REQUIRE(pad_a.is_valid());
	REQUIRE(pad_b.is_valid());

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	REQUIRE(user.is_valid());
	CHECK(user->get_input_device().is_null()); // None is the default: hears nothing

	user->set_input_device(pad_a);
	CHECK(user->get_input_device() == pad_a);

	user->set_input_device(pad_b); // replacement, not accumulation
	CHECK(user->get_input_device() == pad_b);

	user->set_input_device(none());
	CHECK(user->get_input_device().is_null()); // None is reachable again
}

TEST_CASE("[Kesh][User] many users hold one instance and replacement is per user") {
	KeshDeviceRegistry registry;
	Ref<KeshDeviceInstance> composite = registry.get_keyboard_mouse();
	REQUIRE(composite.is_valid());

	Ref<KeshUser> first = Engine::get_singleton()->create_user();
	Ref<KeshUser> second = Engine::get_singleton()->create_user();
	Ref<KeshUser> third = Engine::get_singleton()->create_user();
	first->set_input_device(composite);
	second->set_input_device(composite);
	third->set_input_device(composite);
	CHECK(first->get_input_device() == composite);
	CHECK(second->get_input_device() == composite);
	CHECK(third->get_input_device() == composite); // one instance drives all three

	second->set_input_device(none());
	CHECK(first->get_input_device() == composite); // unsetting one user leaves the others holding
	CHECK(third->get_input_device() == composite);
}

TEST_CASE("[Kesh][User] a departed instance stays in hand and reports its departure") {
	KeshDeviceRegistry registry;
	Ref<KeshDeviceInstance> pad = registry.connect_device(7, KeshDeviceType::GAMEPAD, "Pad G");
	REQUIRE(pad.is_valid());

	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	user->set_input_device(pad);

	Ref<KeshDeviceInstance> departed = registry.disconnect_device(7);
	CHECK(departed == pad); // the very object in hand, not a copy
	CHECK(user->get_input_device() == pad); // the choice stays with the user: idle, not erased
	CHECK_FALSE(pad->is_connected_to_host()); // it reports the departure itself
	CHECK(registry.find_instance(7).is_null()); // the registry lists only live entries

	Ref<KeshDeviceInstance> replug = registry.connect_device(7, KeshDeviceType::GAMEPAD, "Pad G");
	REQUIRE(replug.is_valid());
	CHECK(replug != pad); // replug is a new object under the same id
	// Re-binding users onto the new object belongs to reconciliation; until it
	// runs, the user waits idle in hand rather than losing the choice.
	CHECK(user->get_input_device() == pad);

	registry.disconnect_device(7); // leave no live slot behind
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

TEST_CASE("[Kesh][User] the script surface is bound and identity classes stay out of tooling") {
	CHECK(ClassDB::has_method("Engine", "create_user"));
	CHECK(ClassDB::has_method("Engine", "get_user_instances"));
	CHECK(ClassDB::has_method("KeshUser", "get_input_device"));
	CHECK(ClassDB::has_method("KeshUser", "set_input_device"));
	CHECK(ClassDB::has_property("KeshUser", "input_device"));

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
