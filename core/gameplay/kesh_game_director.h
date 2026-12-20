// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_device_type.h"
#include "core/object/ref_counted.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"

class KeshPlayer;
class Viewport;

// The Game's claiming governance: the one object the claim door consults, so a
// Game that governs nothing (null Director) hears unclaimed devices as silence
// and a Game never asks its Players to join. Every knob is policy, not state:
// the door re-reads them per event, and the Reconnect lane's window is re-read
// per question (R56/R57). join_codes rows are {source_type, source_code} ints
// in exactly the source space KeshPlayer chords carry
// (gamepad codes go through kesh_encode_source_code, keyboard/mouse stay in
// the event's own space), so an authored join code names a real press.
class KeshGameDirector : public RefCounted
{
	GDCLASS(KeshGameDirector, RefCounted)

public:
	// The Reconnect window's default, in seconds: the span inside which a
	// DEVICE_LOST record still drives the Reconnect and Restore lanes.
	inline static constexpr double DEFAULT_DEVICE_RECONNECT_WINDOW = 60.0;

	// Multi-local: this Director's tenure opens more than one local seat.
	// THE LANE GATE, never the live headcount (R58): Restore and Join run only
	// under it, Auto-Switch only without it - switching where others may join
	// is theft even while only one is seated now. OFF by default.
	bool is_multi_local() const { return multi_local; }
	void set_multi_local(bool p_multi_local);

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

	// Seconds bounding Reconnect and Restore (R57): a record older than this
	// wakes no lane, and a Reconnect wait lapses past it. 60 s by default;
	// 0 times every wait out at once.
	double get_device_reconnect_window() const { return device_reconnect_window; }
	void set_device_reconnect_window(double p_seconds);

	// Pause INTENT on Device-Loss news (R58): the engine carries the setting
	// and the announcement, never the pause - pausing is game-side. ON by
	// default, and applicable to every Game type.
	bool get_pause_on_device_lost() const { return pause_on_device_lost; }
	void set_pause_on_device_lost(bool p_enabled);

	// The view slot (R54): pairing is the Director's to manage and the Player's
	// to carry - optional, default null, usually never set: nothing structural
	// links a Viewport to a Player, and the input law consults the slot for
	// nothing. The set queues like every Player mutation and lands at the
	// Game's drain; the read answers with the APPLIED slot.
	void set_player_view_slot(const Ref<KeshPlayer> &p_player, Viewport *p_viewport);
	Viewport *get_player_view_slot(const Ref<KeshPlayer> &p_player) const;

protected:
	static void _bind_methods();

private:
	bool multi_local = false;
	bool auto_switch_input_device = true;
	bool restore_last_used_devices = true;
	Array join_codes; // validated rows only: set_join_codes is the writer
	double device_reconnect_window = DEFAULT_DEVICE_RECONNECT_WINDOW;
	bool pause_on_device_lost = true;
};
