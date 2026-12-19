// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_device_type.h"
#include "core/object/ref_counted.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"

// The Game's claiming governance: the one object the claim door consults, so a
// Game that governs nothing (null Director) hears unclaimed devices as silence
// and a Game never asks its Players to join. Every knob is policy, not state:
// the door re-reads them per event. join_codes rows are {source_type,
// source_code} ints in exactly the source space KeshPlayer chords carry
// (gamepad codes go through kesh_encode_source_code, keyboard/mouse stay in
// the event's own space), so an authored join code names a real press.
class KeshGameDirector : public RefCounted
{
	GDCLASS(KeshGameDirector, RefCounted)

public:
	// Auto-Switch: unclaimed presses/motion retarget the sole seated person's
	// device. ON by default: a lone player expects the pad they just pressed
	// to work.
	bool get_auto_switch_input_device() const { return auto_switch_input_device; }
	void set_auto_switch_input_device(bool p_enabled);

	// Restore: an arriving instance whose identity a departed Active User
	// remembers re-seats that User ahead of the other lanes. ON by default.
	bool get_restore_last_used_devices() const { return restore_last_used_devices; }
	void set_restore_last_used_devices(bool p_enabled);

	// Which presses ask for a seat ({source_type, source_code} dicts). EMPTY by
	// default: silence is the door's resting answer, and a Game opts IN.
	Array get_join_codes() const { return join_codes; }
	void set_join_codes(const Array &p_join_codes); // validates rows: bad ones are logged and skipped

	// The door's lookup: does a press of (p_type, p_code) name a join code?
	// The matched row is echoed through *r_join_code when found.
	bool matches_join_code(KeshDeviceType p_type, int64_t p_code, Dictionary *r_join_code) const;

protected:
	static void _bind_methods();

private:
	bool auto_switch_input_device = true;
	bool restore_last_used_devices = true;
	Array join_codes; // validated rows only: set_join_codes is the writer
};
