// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/user/kesh_user.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

namespace {

// 0 stays reserved for "no record", so the first binding gets 1; a process-wide
// sequence makes "latest binding wins" a plain numeric comparison.
uint64_t next_last_used_stamp() {
	static uint64_t counter = 0;
	return ++counter;
}

} // namespace

Error KeshUser::activate(const Ref<KeshDeviceInstance> &p_device) {
	ERR_FAIL_COND_V_MSG(p_device.is_null(), ERR_INVALID_PARAMETER,
			"KeshUser: activate() requires a Device Instance - activation IS the seating of a device.");
	ERR_FAIL_COND_V_MSG(input_device.is_valid(), FAILED,
			"KeshUser: already active - update the device with set_input_device(), or deactivate() first.");
	commit_device_swap(p_device);
	return OK;
}

void KeshUser::set_input_device(const Ref<KeshDeviceInstance> &p_device) {
	ERR_FAIL_COND_MSG(p_device.is_null(),
			"KeshUser: set_input_device() requires a Device Instance - deactivate() is the way out.");
	ERR_FAIL_COND_MSG(input_device.is_null(),
			"KeshUser: set_input_device() updates an ACTIVE User's device - activate() is the only way in.");
	commit_device_swap(p_device);
}

void KeshUser::deactivate(KeshUserDeactivationReason p_reason) {
	ERR_FAIL_COND_MSG(input_device.is_null(),
			"KeshUser: deactivate() acts on an ACTIVE User - an inactive one already hears nothing.");
	// The history law lives here, at the one door out: the reason decides.
	if (p_reason == KeshUserDeactivationReason::DEVICE_LOST && !input_device->get_identity().is_empty()) {
		record_lost_identity(input_device->get_identity());
	} else {
		last_used_identity = String();
		last_used_stamp = 0;
	}
	commit_device_swap(Ref<KeshDeviceInstance>());
}

void KeshUser::clear_last_used_device() {
	last_used_identity = String();
	last_used_stamp = 0;
}

void KeshUser::commit_device_swap(const Ref<KeshDeviceInstance> &p_device) {
	input_device = p_device;
	// Seating a device retires its history EVERYWHERE: only the latest holder
	// of an identity can be the returning device's person.
	if (p_device.is_valid() && !p_device->get_identity().is_empty() && Engine::get_singleton() != nullptr) {
		for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
			if (user.is_valid() && user->last_used_identity == p_device->get_identity()) {
				user->last_used_identity = String();
				user->last_used_stamp = 0;
			}
		}
	}
	emit_signal(KeshUserSignal::input_device_changed(), p_device);
}

void KeshUser::record_lost_identity(const String &p_identity) {
	last_used_identity = p_identity;
	last_used_stamp = next_last_used_stamp();
}

void KeshUser::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_input_device"), &KeshUser::get_input_device);
	ClassDB::bind_method(D_METHOD("is_active"), &KeshUser::is_active);
	ClassDB::bind_method(D_METHOD("activate", "device"), &KeshUser::activate);
	ClassDB::bind_method(D_METHOD("set_input_device", "device"), &KeshUser::set_input_device);
	ClassDB::bind_method(D_METHOD("deactivate", "reason"), &KeshUser::deactivate, DEFVAL(KeshUserDeactivationReason::LEFT_SESSION));
	ClassDB::bind_method(D_METHOD("get_last_used_device_identity"), &KeshUser::get_last_used_device_identity);
	ClassDB::bind_method(D_METHOD("clear_last_used_device"), &KeshUser::clear_last_used_device);
	// Read-only: the three verbs are the only doors, and a property write would
	// skip the precondition the update verb guards.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "input_device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance"),
			"", "get_input_device");
	ADD_SIGNAL(MethodInfo(KeshUserSignal::input_device_changed(), PropertyInfo(Variant::OBJECT, "device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance")));
}
