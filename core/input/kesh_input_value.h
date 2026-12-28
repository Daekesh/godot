// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/error/error_macros.h"
#include "core/input/kesh_device_type.h"
#include "core/math/vector2.h"
#include "core/object/ref_counted.h"
#include "core/templates/hashfuncs.h"
#include "core/templates/vector.h"
#include "core/typedefs.h"

class KeshInputAction; // the action asset; lives outside the value primitives

// The device-side index space a Source code numbers: the gamepad answers from
// two spaces at once, so an index alone is not an identity. Single-space
// devices (keyboard+mouse, touch) carry upstream's own codes directly; the
// encoding belongs to multi-space devices (gamepad now, joystick when it lands).
enum class KeshInputDeviceSet : int64_t
{
	AXIS   = 0, // pollable; keeps upstream numbering so authored Axes never move
	BUTTON = 1,
};
VARIANT_ENUM_CAST(KeshInputDeviceSet); // scripts speak it as ints; KeshKeys binds the named constants

// Which part of the axis an AXIS-set source is: the whole axis, or one end of it.
// FULL owns zeros in the extent bits, so every code written before this facet exists
// reads as FULL bit-for-bit - stored configs need no migration.
enum class KeshInputAxisExtent : int64_t
{
	FULL     = 0,
	POSITIVE = 1,
	NEGATIVE = 2,
	MAX,
};
VARIANT_ENUM_CAST(KeshInputAxisExtent); // scripts speak it as ints; KeshKeys binds the named constants

// The encoding's one home: the Set owns the code's high byte, the index its low
// byte, the Axis Extent two bits above the Set. Producers encode, the pumps decode
// - nothing else does bit arithmetic.
constexpr int64_t KESH_SOURCE_SET_SHIFT = 8;
constexpr int64_t KESH_SOURCE_INDEX_MASK = 0xFF;
constexpr int64_t KESH_SOURCE_EXTENT_SHIFT = 16;
constexpr int64_t KESH_SOURCE_EXTENT_MASK = 0x3;

static _FORCE_INLINE_ int64_t kesh_encode_source_code(KeshInputDeviceSet p_set, int64_t p_index, KeshInputAxisExtent p_extent = KeshInputAxisExtent::FULL) {
	return (static_cast<int64_t>(p_extent) << KESH_SOURCE_EXTENT_SHIFT) |
			(static_cast<int64_t>(p_set) << KESH_SOURCE_SET_SHIFT) | (p_index & KESH_SOURCE_INDEX_MASK);
}

static _FORCE_INLINE_ KeshInputDeviceSet kesh_decode_source_set(int64_t p_code) {
	return static_cast<KeshInputDeviceSet>((p_code >> KESH_SOURCE_SET_SHIFT) & KESH_SOURCE_INDEX_MASK);
}

static _FORCE_INLINE_ int64_t kesh_decode_source_index(int64_t p_code) {
	return p_code & KESH_SOURCE_INDEX_MASK;
}

static _FORCE_INLINE_ KeshInputAxisExtent kesh_decode_source_axis_extent(int64_t p_code) {
	return static_cast<KeshInputAxisExtent>((p_code >> KESH_SOURCE_EXTENT_SHIFT) & KESH_SOURCE_EXTENT_MASK);
}

// The whole-axis identity. Producers that speak no direction (the Game door's trigger
// codes, as_text, the key tables) keep encoding FULL and their consumers strip here,
// so an extent never leaks into a lane that has no direction to answer.
static _FORCE_INLINE_ int64_t kesh_strip_source_axis_extent(int64_t p_code) {
	return p_code & ~(KESH_SOURCE_EXTENT_MASK << KESH_SOURCE_EXTENT_SHIFT);
}

// The Input Source noun: physical identity only (keycode, mouse button, encoded
// gamepad Set+index). NEVER a DeviceInstance id - sources outlive devices.
struct KeshInputSource
{
	KeshDeviceType type = KeshDeviceType::NONE;
	int64_t code = 0;
};

// Physical identity is two integers: bit-identical means the same input.
static _FORCE_INLINE_ bool operator==(const KeshInputSource &p_a, const KeshInputSource &p_b) {
	return p_a.type == p_b.type && p_a.code == p_b.code;
}
static _FORCE_INLINE_ bool operator!=(const KeshInputSource &p_a, const KeshInputSource &p_b) {
	return !(p_a == p_b);
}

// The script-visible Dictionary spelling of a source: Binding configs and the
// Director's join codes share this shape, so the key names are defined once.
// Keys stay Strings (script dictionaries arrive with String keys, and a
// StringName key hashes differently and would miss); the inline functions keep
// each static String a single program-wide instance.
namespace KeshSourceDict {
inline const String &source_type() {
	static const String key("source_type");
	return key;
}
inline const String &source_code() {
	static const String key("source_code");
	return key;
}
} // namespace KeshSourceDict

// (Input Source + exact modifier set): the unit of binding identity.
// Canonical form - modifiers sorted by (type, code), duplicates
// collapsed - is KeshBindingConfig::compute_chord()'s job; the eq/hash below
// compare what they hold, so non-canonical chords only ever meet non-equality
// (canonicalization is the producer's job, not the hasher's).
struct KeshInputChord
{
	KeshInputSource source;
	Vector<KeshInputSource> required_modifiers;
};

// Canonical chords meet canonically; see the note above.
static _FORCE_INLINE_ bool operator==(const KeshInputChord &p_a, const KeshInputChord &p_b) {
	if (!(p_a.source == p_b.source) || p_a.required_modifiers.size() != p_b.required_modifiers.size()) {
		return false;
	}
	for (int i = 0; i < p_a.required_modifiers.size(); i++) {
		if (p_a.required_modifiers[i] != p_b.required_modifiers[i]) {
			return false;
		}
	}
	return true;
}
static _FORCE_INLINE_ bool operator!=(const KeshInputChord &p_a, const KeshInputChord &p_b) {
	return !(p_a == p_b);
}

// The one collision law of Binding Uniqueness: a chord collides with itself, and a
// whole axis collides with either end of that same axis - one promise covers the same
// ground. The two ends never collide (Up and Down are distinct promises), and a
// modifier difference keeps the promises in separate slots, exactly as it does for
// exact chords at establishment.
static _FORCE_INLINE_ bool kesh_chords_collide(const KeshInputChord &p_a, const KeshInputChord &p_b) {
	if (p_a == p_b) {
		return true;
	}
	if (p_a.required_modifiers != p_b.required_modifiers) {
		return false;
	}
	if (p_a.source.type != KeshDeviceType::GAMEPAD || p_b.source.type != KeshDeviceType::GAMEPAD) {
		return false;
	}
	if (kesh_decode_source_set(p_a.source.code) != KeshInputDeviceSet::AXIS ||
			kesh_decode_source_set(p_b.source.code) != KeshInputDeviceSet::AXIS) {
		return false;
	}
	if (kesh_decode_source_index(p_a.source.code) != kesh_decode_source_index(p_b.source.code)) {
		return false;
	}
	return kesh_decode_source_axis_extent(p_a.source.code) == KeshInputAxisExtent::FULL ||
			kesh_decode_source_axis_extent(p_b.source.code) == KeshInputAxisExtent::FULL;
}

// Participation gate + response shape. Closed set: growth is new FIELDS,
// never methods.
struct KeshBindingSettings
{
	// Copy of the engine's legacy action deadzone default, NOT a reference to
	// InputMap (the new system never consults it).
	static constexpr real_t DEFAULT_DEADZONE = static_cast<real_t>(0.2);

	real_t deadzone = DEFAULT_DEADZONE; // participation gate only
	real_t sensitivity = static_cast<real_t>(1.0);
};

// One logical-axis input with its signed contribution.
struct KeshAxisInput
{
	KeshInputSource input;
	Vector2 vector;
};

// A named small group of axis inputs moving one Action together. Value class:
// an editor-asset-shaped definition, so it carries accessors (POD test fails).
class KeshLogicalAxis
{
public:
	int get_input_count() const { return inputs.size(); }

	const KeshAxisInput &get_input(int p_index) const
	{
		static const KeshAxisInput empty;
		ERR_FAIL_INDEX_V(p_index, inputs.size(), empty);
		return inputs[p_index];
	}

	void add_input(const KeshInputSource &p_input, const Vector2 &p_vector)
	{
		KeshAxisInput ai;
		ai.input = p_input;
		ai.vector = p_vector;
		inputs.push_back(ai);
	}

	void clear() { inputs.clear(); }

private:
	Vector<KeshAxisInput> inputs;
};

// One binding as authored/effective: a single Input Source or a Logical Axis
// (see is_axis()), plus exact modifiers, owner index and settings. VALUE class
// on purpose: stored by value in asset defaults and InputBindings rows alike,
// a stored row changes only by REPLACEMENT, so shared-mutable config is
// impossible by construction.
class KeshBindingConfig
{
public:
	bool is_axis() const { return axis.get_input_count() > 0; } // axis form iff the Logical Axis carries inputs

	const KeshInputSource &get_source() const { return source; }
	const KeshLogicalAxis &get_axis() const { return axis; }
	const Vector<KeshInputSource> &get_required_modifiers() const { return required_modifiers; }
	int get_player_index() const { return player_index; } // 0 == "player 1"
	const KeshBindingSettings &get_settings() const { return settings; }

	void set_source(const KeshInputSource &p_source) { source = p_source; }
	void set_axis(const KeshLogicalAxis &p_axis) { axis = p_axis; }
	void set_required_modifiers(const Vector<KeshInputSource> &p_modifiers) { required_modifiers = p_modifiers; }
	void set_player_index(int p_index) { player_index = p_index; }
	void set_settings(const KeshBindingSettings &p_settings) { settings = p_settings; }

	// Stored-value identity: every field compared exactly, because rows are
	// immutable once stored and change only by replacement - no computed
	// floats meet here, only a value meeting the copy that was stored.
	bool operator==(const KeshBindingConfig &p_other) const {
		if (!(source == p_other.source) || player_index != p_other.player_index ||
				required_modifiers.size() != p_other.required_modifiers.size() ||
				axis.get_input_count() != p_other.axis.get_input_count()) {
			return false;
		}
		for (int i = 0; i < required_modifiers.size(); i++) {
			if (required_modifiers[i] != p_other.required_modifiers[i]) {
				return false;
			}
		}
		for (int i = 0; i < axis.get_input_count(); i++) {
			const KeshAxisInput &a = axis.get_input(i);
			const KeshAxisInput &b = p_other.axis.get_input(i);
			if (!(a.input == b.input) || a.vector != b.vector) {
				return false;
			}
		}
		return settings.deadzone == p_other.settings.deadzone && settings.sensitivity == p_other.settings.sensitivity;
	}
	bool operator!=(const KeshBindingConfig &p_other) const { return !(*this == p_other); }

	// The canonical InputChord of this config (see KeshInputChord above).
	KeshInputChord compute_chord() const
	{
		KeshInputChord chord;
		chord.source = source;
		chord.required_modifiers = required_modifiers;
		Vector<KeshInputSource> &mods = chord.required_modifiers;

		// Canonical form: sorted by (type, code) via insertion sort - modifier
		// lists are a handful long by construction, and the engine's Vector::sort
		// wants a comparator type, not this lambda. Then collapse duplicates.
		// Element writes go through Vector's write proxy (operator[] is const).
		auto less = [](const KeshInputSource &p_a, const KeshInputSource &p_b) {
			if (p_a.type != p_b.type) {
				return static_cast<int>(p_a.type) < static_cast<int>(p_b.type);
			}
			return p_a.code < p_b.code;
		};
		for (int i = 1; i < mods.size(); i++) {
			const KeshInputSource cur = mods[i];
			int j = i - 1;
			while (j >= 0 && less(cur, mods[j])) {
				chord.required_modifiers.write[j + 1] = mods[j];
				j--;
			}
			chord.required_modifiers.write[j + 1] = cur;
		}
		for (int i = 1; i < mods.size(); i++) {
			if (mods[i].type == mods[i - 1].type && mods[i].code == mods[i - 1].code) {
				mods.remove_at(i);
				i--;
			}
		}
		return chord;
	}

	// The InputChords this config actually presses: one for a source config,
	// one per Logical Axis input - each leg counts as its own chord, in
	// Binding Uniqueness and in Resolution alike.
	Vector<KeshInputChord> compute_chords() const
	{
		Vector<KeshInputChord> chords;
		if (!is_axis()) {
			chords.push_back(compute_chord());
			return chords;
		}
		for (int i = 0; i < axis.get_input_count(); i++) {
			KeshBindingConfig leg;
			leg.source = axis.get_input(i).input;
			leg.required_modifiers = required_modifiers;
			chords.push_back(leg.compute_chord());
		}
		return chords;
	}

private:
	KeshInputSource source;
	KeshLogicalAxis axis;
	Vector<KeshInputSource> required_modifiers;
	int player_index = 0;
	KeshBindingSettings settings;
};

// The exposed {Action, config} link - what the Binding Resolution Table hands
// out; a pass-through pair.
struct KeshBinding
{
	Ref<KeshInputAction> action; // asset ref: shared lifetime is real
	KeshBindingConfig config; // by value
};

// External equality/hash for the POD pieces; the structs stay pure data, so
// eq/hash live outside them. HashMap keys consume these directly.
template <>
struct HashMapHasherDefaultImpl<KeshInputSource> {
	static _FORCE_INLINE_ uint32_t hash(const KeshInputSource &p_value) {
		uint32_t hash = hash_murmur3_one_32(static_cast<uint32_t>(p_value.type));
		hash = hash_murmur3_one_64(static_cast<uint64_t>(p_value.code), hash);
		return hash_fmix32(hash);
	}
};

template <>
struct HashMapHasherDefaultImpl<KeshInputChord> {
	static _FORCE_INLINE_ uint32_t hash(const KeshInputChord &p_value) {
		uint32_t hash = HashMapHasherDefault::hash(p_value.source);
		for (int i = 0; i < p_value.required_modifiers.size(); i++) {
			hash = hash_murmur3_one_64(HashMapHasherDefault::hash(p_value.required_modifiers[i]), hash);
		}
		hash = hash_murmur3_one_32(static_cast<uint32_t>(p_value.required_modifiers.size()), hash);
		return hash_fmix32(hash);
	}
};

template <>
struct HashMapComparatorDefault<KeshInputChord> {
	static _FORCE_INLINE_ bool compare(const KeshInputChord &p_a, const KeshInputChord &p_b) {
		if (p_a.source.type != p_b.source.type || p_a.source.code != p_b.source.code) {
			return false;
		}
		if (p_a.required_modifiers.size() != p_b.required_modifiers.size()) {
			return false;
		}
		for (int i = 0; i < p_a.required_modifiers.size(); i++) {
			const KeshInputSource &a = p_a.required_modifiers[i];
			const KeshInputSource &b = p_b.required_modifiers[i];
			if (a.type != b.type || a.code != b.code) {
				return false;
			}
		}
		return true;
	}
};
