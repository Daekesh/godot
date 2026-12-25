// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/user/kesh_user.h"

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/object/class_db.h"
#include "core/os/time.h"
#include "scene/main/scene_tree.h" // the wait consults the hosted Game's Director (the T2 precedent, and Input's own dispatch reaches the tree the same way)

namespace {

// 0 stays reserved for "no record"; the stamp is the wall-clock msec tick so
// the Reconnect window can age the record (R57), and "latest binding wins"
// stays a plain numeric comparison.
uint64_t kesh_now_msec() {
	return Time::get_singleton() != nullptr ? Time::get_singleton()->get_ticks_msec() : 0;
}

uint64_t next_last_used_stamp() {
	return MAX<uint64_t>(1, kesh_now_msec());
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
	if (input_device == p_device) {
		return;
	}
	commit_device_swap(p_device);
}

void KeshUser::deactivate(KeshUserDeactivationReason p_reason) {
	ERR_FAIL_COND_MSG(input_device.is_null(),
			"KeshUser: deactivate() acts on an ACTIVE User - an inactive one already hears nothing.");
	// The reason persists (R57): prompts read the last news out, and the Reconnect
	// wait is keyed to it. The history law lives here too, at the one door out.
	deactivation_reason = p_reason;
	if (p_reason == KeshUserDeactivationReason::DEVICE_LOST && !input_device->get_identity().is_empty()) {
		record_lost_identity(input_device->get_identity());
		reconnect_lapse_announced = false; // the wait is armed: its lapse gets one notice at the tick
	} else {
		last_used_identity = String();
		last_used_stamp = 0;
	}
	commit_device_swap(Ref<KeshDeviceInstance>());
	// Every Deactivation announces itself on the current Game with its reason
	// (R57): the prompt law's news - "Reconnect Device", not "Press Start".
	if (SceneTree::get_singleton() != nullptr) {
		const Ref<KeshGame> game = SceneTree::get_singleton()->get_current_game();
		if (game.is_valid()) {
			game->emit_signal(KeshGameSignal::user_deactivated(), Ref<KeshUser>(this), (int)p_reason);
		}
	}
}

bool KeshUser::is_device_reconnection_waiter(double p_window_seconds) const {
	if (is_active() || deactivation_reason != KeshUserDeactivationReason::DEVICE_LOST || last_used_identity.is_empty() || last_used_stamp == 0) {
		return false; // the wait needs an empty seat and DEVICE_LOST news still on record
	}
	if (p_window_seconds <= 0.0) {
		return false; // a zeroed window times every wait out at once
	}
	const uint64_t now = kesh_now_msec();
	return now >= last_used_stamp && (now - last_used_stamp) < static_cast<uint64_t>(p_window_seconds * 1000.0);
}

bool KeshUser::is_waiting_for_device_reconnection() const {
	Ref<KeshGameDirector> director;
	if (SceneTree::get_singleton() != nullptr) {
		const Ref<KeshGame> game = SceneTree::get_singleton()->get_current_game();
		if (game.is_valid()) {
			director = game->get_director();
		}
	}
	if (director.is_null()) {
		return false; // no lane policy present: nothing could receive the device, so nothing waits
	}
	return is_device_reconnection_waiter(director->get_device_reconnect_window());
}

bool KeshUser::take_device_reconnection_wait_lapse() {
	if (reconnect_lapse_announced || is_waiting_for_device_reconnection()) {
		return false; // no wait armed, or the window still stands
	}
	// A wait that ENDED (seated elsewhere, history cleared) is not a lapse:
	// only the still-standing DEVICE_LOST record lapses, and it says so once.
	if (is_active() || deactivation_reason != KeshUserDeactivationReason::DEVICE_LOST || last_used_identity.is_empty()) {
		return false;
	}
	reconnect_lapse_announced = true;
	return true;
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
	ClassDB::bind_method(D_METHOD("get_deactivation_reason"), &KeshUser::get_deactivation_reason);
	ClassDB::bind_method(D_METHOD("get_last_used_device_identity"), &KeshUser::get_last_used_device_identity);
	ClassDB::bind_method(D_METHOD("is_waiting_for_device_reconnection"), &KeshUser::is_waiting_for_device_reconnection);
	ClassDB::bind_method(D_METHOD("clear_last_used_device"), &KeshUser::clear_last_used_device);
	// The reason words script speaks with: the deactivate() default and the
	// user_deactivated announcement both ride this enum (R57).
	BIND_ENUM_CONSTANT_EXT(KeshUserDeactivationReason::LEFT_SESSION, LEFT_SESSION);
	BIND_ENUM_CONSTANT_EXT(KeshUserDeactivationReason::DEVICE_LOST, DEVICE_LOST);
	// Read-only: the three verbs are the only doors, and a property write would
	// skip the precondition the update verb guards.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "input_device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance"),
			"", "get_input_device");
	ADD_SIGNAL(MethodInfo(KeshUserSignal::input_device_changed(), PropertyInfo(Variant::OBJECT, "device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance")));
}
