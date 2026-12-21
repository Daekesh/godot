// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_device_instance.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

class Engine;

// How an active User came to leave, carrying one law: the reason decides the
// Last-Used history's fate. Future reasons (kick, timeout, sign-out) each pick
// their own policy.
enum class KeshUserDeactivationReason : uint8_t
{
	LEFT_SESSION, // Voluntary: history ERASED, the device is genuinely new for the next person
	DEVICE_LOST,  // Involuntary: history RECORDED, the returning device carries its User home
};
VARIANT_ENUM_CAST(KeshUserDeactivationReason); // scripts speak it as ints today; named constants are not bound yet

// The broadcast has more than one listener (a seated Player's dirty-wake
// subscription, forwarded copies, watchers): the name is defined once here,
// SNAME caching the one program-wide instance.
namespace KeshUserSignal {
inline const StringName &input_device_changed() { return SNAME("input_device_changed"); }
} // namespace KeshUserSignal

// One person in the process: ACTIVE means holding a Device Instance - the
// invariant active ⟺ holds a device, read by is_active(). Three verbs, one
// precondition each, violations REFUSE as dev errors: activate() (inactive →
// active, device REQUIRED), set_input_device() (the UPDATE verb, active only:
// old released, new obeys Fresh Press), deactivate() (active → inactive, the
// engine performing every consequence through the broadcast's Reconciliation
// wake). Every change fires input_device_changed (null on deactivation).
// DEVICE_LOST records the departed device's hardware-stable identity so the
// Reconnect and Restore lanes can carry this User home when it returns;
// voluntary leave erases that memory and seating a device anywhere overwrites
// it. The Deactivation reason persists on the User (R57): get_deactivation_reason()
// and is_waiting_for_device_reconnection() answer prompts, and the Game's
// input-process tick announces a lapsed wait once. A fresh User is
// inactive: activation is the door into being heard. Engine::create_user() is
// the creator consumers see: the Engine list is what gets consulted, and it
// lives for the process, outliving games, scene trees and device departures.
// A raw script-constructed instance is unlisted and therefore never consulted.
class KeshUser : public RefCounted
{
	GDCLASS(KeshUser, RefCounted)

public:
	Ref<KeshDeviceInstance> get_input_device() const { return input_device; }
	bool is_active() const { return input_device.is_valid(); }

	// Inactive -> active. Refused on an active User: set_input_device() is that door.
	Error activate(const Ref<KeshDeviceInstance> &p_device);

	// Active -> active with a different instance. Refused on an inactive User
	// (and on null - deactivate() leaves): activation is the only way in.
	void set_input_device(const Ref<KeshDeviceInstance> &p_device);

	// Active -> inactive. The reason decides the Last-Used history's fate, and
	// it persists: the last Deactivation stays readable for prompts (R57).
	void deactivate(KeshUserDeactivationReason p_reason = KeshUserDeactivationReason::LEFT_SESSION);

	// The reason of this User's last Deactivation. A User never deactivated
	// answers LEFT_SESSION: the neutral value - nothing waits.
	KeshUserDeactivationReason get_deactivation_reason() const { return deactivation_reason; }

	// Last-Used history: the hardware-stable identity remembered from an
	// involuntary exit ("" = none). Stamp 0 = no record, else the msec tick
	// recorded at: the latest binding wins when stale records collide, and the
	// Reconnect window ages the record by it.
	String get_last_used_device_identity() const { return last_used_identity; }
	uint64_t get_last_used_stamp() const { return last_used_stamp; }

	// Prompt law (R57): true while this seat could ride a returning device -
	// the lane question below asked of the CURRENT Director's window. No current
	// Game or Director: no lane policy is present, so no wait.
	bool is_waiting_for_device_reconnection() const;

	// The lane question with the window in hand (engine-internal): inactive,
	// DEVICE_LOST news on record, and the record inside p_window_seconds. The
	// door's Restore and the Reconnect lane ask their own Director's window,
	// so the lanes answer wherever the Game is hosted.
	bool is_device_reconnection_waiter(double p_window_seconds) const;

	// Sign-out hygiene for a User whose device was already lost (deactivate's
	// precondition is active-only): forget the remembered device.
	void clear_last_used_device();

	// Engine-internal (the Game's input-process tick, R57): answers true ONCE
	// when this User's Reconnect wait LAPSES - window out with the DEVICE_LOST
	// record still standing. A wait that ended (seated elsewhere, history
	// cleared) never lapses, and a lapse announces nothing twice.
	bool take_device_reconnection_wait_lapse();

protected:
	static void _bind_methods();

private:
	Ref<KeshDeviceInstance> input_device;
	String last_used_identity;
	uint64_t last_used_stamp = 0;
	KeshUserDeactivationReason deactivation_reason = KeshUserDeactivationReason::LEFT_SESSION; // persists across games: the last news out
	bool reconnect_lapse_announced = true; // false arms the wait: the DEVICE_LOST record awaits its lapse notice

	friend class Engine; // sole creator behind the consumer-visible list

	void commit_device_swap(const Ref<KeshDeviceInstance> &p_device); // the ONLY state write: clears stale history, then broadcasts
	void record_lost_identity(const String &p_identity);

	KeshUser() = default;
};
