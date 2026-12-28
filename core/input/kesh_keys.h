// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/object/object.h"
#include "core/input/kesh_key_data.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"

// The engine's global key registry: every bindable code's static identity,
// seeded once on first use from the per-device Kesh*Keys registration classes
// (keyboard, mouse, gamepad). Lookup by (device, code) rides a per-device slot
// array; codes past capacity (the keyboard's SPECIAL-range keycodes live far
// above it) meet a per-device overflow map behind the same interface.
// Registered as the KeshKeys Engine singleton, so scripts reach it under the
// same name; the script door takes ints (every engine code fits a GDScript
// int) and translates descriptions at read. Virtual registration hides the
// class from editor creation tooling; a script-built ghost is a private second
// table that nothing consults. Main thread only, and reads are safe from any
// code that can run before Input exists (the test binary, shutdown paths) -
// seeding is lazy on access.
class KeshKeys : public Object
{
	GDCLASS(KeshKeys, Object)

public:
	static constexpr int64_t CODE_CAPACITY = 512; // slots per device

	static KeshKeys *get_singleton();
	static void free_singleton(); // dies with the core singletons; only orderly shutdown reaches it

	// Fatal on any collision: a code claimed twice means the seed ran twice or
	// two device tables stepped on one space - a registration bug either way,
	// even when the data matches byte for byte.
	void register_key(const KeshKeyData &p_data);

	// Null when the code carries no entry; unregistered hardware indices
	// (Android-only buttons, unknown axes) land here and their consumers
	// fall back as upstream did.
	const KeshKeyData *find(KeshKeyDevice p_device, int64_t p_code) const;
	bool is_registered(KeshKeyDevice p_device, int64_t p_code) const;

	// Registration order per device; the ordered list is the index API's spine
	// (upstream's keycode_get_count/name_by_index lane).
	Vector<const KeshKeyData *> get_keys() const;
	Vector<const KeshKeyData *> get_keys(KeshKeyDevice p_device) const;
	Vector<const KeshKeyData *> get_keys(KeshKeyDevice p_device, KeshInputDeviceSet p_set) const;
	int get_key_count(KeshKeyDevice p_device) const;
	const KeshKeyData *get_key_by_index(KeshKeyDevice p_device, int p_index) const;

	// Script surface (bound under the short names; the C++ surface above stays
	// the engine-side lane). get_key's Dictionary carries device, set, code,
	// name, label, description, axis_halves and aliases; empty when the code
	// is unregistered. Descriptions read translated, labels and names stay
	// source text - upstream's own split for these strings. The name doors
	// speak the axis grains: an extent-bearing gamepad AXIS code reads as its
	// half (the registered half-display, or the base name plus a generic
	// direction word). is_registered and get_key keep exact-code semantics:
	// the tables register whole axes.
	bool is_key_registered(int p_device, int64_t p_code) const; // bound as is_registered
	Dictionary get_key(int p_device, int64_t p_code) const;
	String get_key_label(int p_device, int64_t p_code) const;
	String get_key_description(int p_device, int64_t p_code) const;
	Array get_keys_for_device(int p_device) const; // bound as get_keys
	Array get_keys_in_set(int p_device, int p_set) const;
	Array get_all_keys() const;

protected:
	static void _bind_methods();

private:
	struct DeviceTable
	{
		KeshKeyData slots[CODE_CAPACITY]; // values, not pointers: registrants own nothing
		bool slot_used[CODE_CAPACITY] = {};
		HashMap<int64_t, KeshKeyData> overflow; // codes >= CODE_CAPACITY
		Vector<const KeshKeyData *> ordered; // into slots/overflow; stable because seeding never repeats
	};

	static KeshKeys *singleton;

	DeviceTable tables[(int)KeshKeyDevice::MAX];

	KeshKeys(); // seeds every device table
};
