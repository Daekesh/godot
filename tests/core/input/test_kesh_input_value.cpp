// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_input_value)

#include "core/input/input_enums.h"
#include "core/input/input_map.h"
#include "core/input/kesh_input_value.h"
#include "core/templates/hash_map.h"
#include "tests/test_tools.h"

namespace TestKeshInputValue {

static KeshInputSource make_source(KeshDeviceType p_type, int64_t p_code) {
	KeshInputSource source;
	source.type = p_type;
	source.code = p_code;
	return source;
}

TEST_CASE("[Kesh][InputValue] every primitive defaults as specified") {
	const KeshInputSource source;
	CHECK(source.type == KeshDeviceType::NONE);
	CHECK(source.code == 0);

	const KeshInputChord chord;
	CHECK(chord.source.type == KeshDeviceType::NONE);
	CHECK(chord.required_modifiers.is_empty());

	const KeshBindingSettings settings;
	CHECK(settings.deadzone == KeshBindingSettings::DEFAULT_DEADZONE);
	CHECK(settings.sensitivity == static_cast<real_t>(1.0));
	// Drift canary: the default mirrors the engine's legacy action deadzone by
	// value; if upstream moves its number the intent (not the number) stands, but
	// the mirror becomes a conscious choice again.
	CHECK(KeshBindingSettings::DEFAULT_DEADZONE == InputMap::DEFAULT_DEADZONE);

	const KeshAxisInput axis_input;
	CHECK(axis_input.input.type == KeshDeviceType::NONE);
	CHECK(axis_input.vector == Vector2());

	const KeshBindingConfig config;
	CHECK(config.get_player_index() == 0); // 0 == "player 1"
	CHECK_FALSE(config.is_axis()); // no axis inputs yet -> source form

	const KeshBinding binding;
	CHECK(binding.action.is_null());
	CHECK(binding.config.get_player_index() == 0);
}

TEST_CASE("[Kesh][InputValue] copies are independent values (stored by value)") {
	KeshInputChord original;
	original.source = make_source(KeshDeviceType::GAMEPAD, 7);
	original.required_modifiers.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 1));

	KeshInputChord copy = original;
	copy.required_modifiers.push_back(make_source(KeshDeviceType::TOUCH, 2));
	copy.source.code = 99;

	CHECK(original.required_modifiers.size() == 1); // copy never writes through
	CHECK(original.source.code == 7);

	KeshBindingConfig config_a;
	config_a.set_source(make_source(KeshDeviceType::GAMEPAD, 3));
	KeshBindingConfig config_b = config_a;
	config_b.set_player_index(2);
	config_b.set_source(make_source(KeshDeviceType::GAMEPAD, 4));

	CHECK(config_a.get_player_index() == 0);
	CHECK(config_a.get_source().code == 3);

	// The whole reason KeshBindingConfig is stored by value: two rows that
	// start identical must be mutable apart.
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(config_a.compute_chord(), config_b.compute_chord()));
}

TEST_CASE("[Kesh][InputChord] external eq/hash contract") {
	const KeshInputChord empty_a;
	const KeshInputChord empty_b;
	CHECK(HashMapComparatorDefault<KeshInputChord>::compare(empty_a, empty_b));
	CHECK(HashMapHasherDefault::hash(empty_a) == HashMapHasherDefault::hash(empty_b));

	KeshInputChord modded_a;
	modded_a.source = make_source(KeshDeviceType::KEYBOARD_MOUSE, 65);
	modded_a.required_modifiers.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 41)); // Shift

	const KeshInputChord modded_b = modded_a;
	CHECK(HashMapComparatorDefault<KeshInputChord>::compare(modded_a, modded_b));
	CHECK(HashMapHasherDefault::hash(modded_a) == HashMapHasherDefault::hash(modded_b));

	// Negative conditions: each difference kind must break equality.
	KeshInputChord diff_code = modded_a;
	diff_code.source.code = 66;
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(modded_a, diff_code));

	KeshInputChord diff_type = modded_a;
	diff_type.source.type = KeshDeviceType::GAMEPAD;
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(modded_a, diff_type));

	KeshInputChord diff_count = modded_a;
	diff_count.required_modifiers.push_back(make_source(KeshDeviceType::TOUCH, 0));
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(modded_a, diff_count));

	KeshInputChord no_mods = modded_a;
	no_mods.required_modifiers.clear();
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(modded_a, no_mods));
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(empty_a, modded_a));

	// Documented behaviour: eq is element-wise, so non-canonical (reordered)
	// inputs only ever meet NON-equality - canonicalization is compute_chord's
	// job (tested below), never the comparator's.
	KeshInputChord reordered;
	reordered.source = modded_a.source;
	reordered.required_modifiers.push_back(make_source(KeshDeviceType::TOUCH, 9));
	reordered.required_modifiers.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 41));
	KeshInputChord reordered_flip = reordered;
	reordered_flip.required_modifiers.clear();
	reordered_flip.required_modifiers.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 41));
	reordered_flip.required_modifiers.push_back(make_source(KeshDeviceType::TOUCH, 9));
	CHECK_FALSE(HashMapComparatorDefault<KeshInputChord>::compare(reordered, reordered_flip));

	// Hash must at least separate the obvious siblings.
	CHECK(HashMapHasherDefault::hash(modded_a) != HashMapHasherDefault::hash(no_mods));
	CHECK(HashMapHasherDefault::hash(modded_a) != HashMapHasherDefault::hash(diff_code));
	CHECK(HashMapHasherDefault::hash(empty_a) != HashMapHasherDefault::hash(modded_a));
}

TEST_CASE("[Kesh][InputChord] works as a HashMap key end to end") {
	HashMap<KeshInputChord, int> winners;

	KeshInputChord chord_a;
	chord_a.source = make_source(KeshDeviceType::GAMEPAD, 0);
	KeshInputChord chord_b;
	chord_b.source = make_source(KeshDeviceType::KEYBOARD_MOUSE, 49); // Space
	chord_b.required_modifiers.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 41));

	winners[chord_a] = 10;
	winners[chord_b] = 20;
	winners[chord_a] = 30; // equality replaces, never duplicates

	CHECK(winners.size() == 2);
	CHECK(winners[chord_a] == 30);

	// Boundary conditions: extreme int64 codes must key cleanly too.
	KeshInputChord chord_min;
	chord_min.source = make_source(KeshDeviceType::TOUCH, INT64_MIN);
	KeshInputChord chord_max;
	chord_max.source = make_source(KeshDeviceType::TOUCH, INT64_MAX);
	winners[chord_min] = 40;
	winners[chord_max] = 50;
	CHECK(winners[chord_min] == 40);
	CHECK(winners[chord_max] == 50);
	CHECK(winners.size() == 4);

	const KeshInputChord absent;
	CHECK_FALSE(winners.has(absent));
}

TEST_CASE("[Kesh][BindingConfig] compute_chord canonicalizes (sorted + deduped)") {
	KeshBindingConfig config;
	config.set_source(make_source(KeshDeviceType::KEYBOARD_MOUSE, 65));

	// Positive: no modifiers -> the source alone.
	const KeshInputChord bare = config.compute_chord();
	CHECK(bare.required_modifiers.is_empty());
	CHECK(bare.source.code == 65);

	// Sorted: insertion order must not survive into the canonical form.
	Vector<KeshInputSource> messy;
	messy.push_back(make_source(KeshDeviceType::JOYSTICK, 5));
	messy.push_back(make_source(KeshDeviceType::GAMEPAD, 3));
	messy.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 1));
	config.set_required_modifiers(messy);

	const KeshInputChord canon = config.compute_chord();
	REQUIRE(canon.required_modifiers.size() == 3);
	CHECK(canon.required_modifiers[0].type == KeshDeviceType::KEYBOARD_MOUSE);
	CHECK(canon.required_modifiers[1].type == KeshDeviceType::GAMEPAD);
	CHECK(canon.required_modifiers[2].type == KeshDeviceType::JOYSTICK);

	// Same members, different insertion order -> identical canonical chords
	// (this is the whole binding-identity property resolution will ride on).
	KeshBindingConfig other;
	other.set_source(make_source(KeshDeviceType::KEYBOARD_MOUSE, 65));
	Vector<KeshInputSource> flipped;
	flipped.push_back(make_source(KeshDeviceType::JOYSTICK, 5));
	flipped.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 1));
	flipped.push_back(make_source(KeshDeviceType::GAMEPAD, 3));
	other.set_required_modifiers(flipped);

	const KeshInputChord other_canon = other.compute_chord();
	CHECK(HashMapComparatorDefault<KeshInputChord>::compare(canon, other_canon));
	CHECK(HashMapHasherDefault::hash(canon) == HashMapHasherDefault::hash(other_canon));

	// Duplicates (both kinds: adjacent-after-sort and repeated-pair) collapse.
	Vector<KeshInputSource> dupes;
	dupes.push_back(make_source(KeshDeviceType::GAMEPAD, 3));
	dupes.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 1));
	dupes.push_back(make_source(KeshDeviceType::GAMEPAD, 3));
	dupes.push_back(make_source(KeshDeviceType::KEYBOARD_MOUSE, 1));
	dupes.push_back(make_source(KeshDeviceType::GAMEPAD, 4));
	config.set_required_modifiers(dupes);

	const KeshInputChord deduped = config.compute_chord();
	REQUIRE(deduped.required_modifiers.size() == 3);
	CHECK(deduped.required_modifiers[0].code == 1); // KEYBOARD_MOUSE first
	CHECK(deduped.required_modifiers[1].code == 3);
	CHECK(deduped.required_modifiers[2].code == 4);

	// Idempotence: canonicalizing an already-canonical config is stable.
	config.set_required_modifiers(deduped.required_modifiers);
	const KeshInputChord again = config.compute_chord();
	CHECK(HashMapComparatorDefault<KeshInputChord>::compare(deduped, again));

	// Boundary: empty modifiers canonicalize to empty (no crash, no growth).
	config.set_required_modifiers(Vector<KeshInputSource>());
	CHECK(config.compute_chord().required_modifiers.is_empty());
}

TEST_CASE("[Kesh][LogicalAxis] accessors round-trip; out-of-range errors surface") {
	KeshLogicalAxis axis;
	CHECK(axis.get_input_count() == 0);

	// Negative condition first: reading an empty axis is a logged error and an
	// empty default, not a crash and not silence.
	ErrorDetector detector;
	CHECK_FALSE(detector.has_error);
	const KeshAxisInput empty = axis.get_input(0);
	CHECK(detector.has_error);
	CHECK(empty.input.type == KeshDeviceType::NONE);
	detector.clear();

	axis.add_input(make_source(KeshDeviceType::GAMEPAD, 0), Vector2(1, 0));
	axis.add_input(make_source(KeshDeviceType::GAMEPAD, 1), Vector2(0, -1));
	CHECK(axis.get_input_count() == 2);

	CHECK(axis.get_input(0).input.code == 0);
	CHECK(axis.get_input(0).vector == Vector2(1, 0));
	CHECK(axis.get_input(1).vector == Vector2(0, -1));

	// Boundary: both sides of the last valid index.
	CHECK_FALSE(detector.has_error);
	axis.get_input(1);
	CHECK_FALSE(detector.has_error);
	axis.get_input(2);
	CHECK(detector.has_error);
	detector.clear();
	axis.get_input(-1);
	CHECK(detector.has_error); // negative index is an error, not a wrap
	detector.clear();

	axis.clear();
	CHECK(axis.get_input_count() == 0);
	axis.get_input(0);
	CHECK(detector.has_error); // clear() really emptied the storage
}

TEST_CASE("[Kesh][BindingConfig] setters/getters round-trip and is_axis tracks the axis") {
	KeshBindingConfig config;

	KeshInputSource source = make_source(KeshDeviceType::KEYBOARD_MOUSE, -1); // negative code survives
	config.set_source(source);
	CHECK(config.get_source().code == -1);
	CHECK(config.get_source().type == KeshDeviceType::KEYBOARD_MOUSE);

	config.set_player_index(2);
	CHECK(config.get_player_index() == 2);

	KeshBindingSettings settings;
	settings.deadzone = static_cast<real_t>(0.5);
	settings.sensitivity = static_cast<real_t>(2.0);
	config.set_settings(settings);
	CHECK(config.get_settings().deadzone == static_cast<real_t>(0.5));
	CHECK(config.get_settings().sensitivity == static_cast<real_t>(2.0));

	Vector<KeshInputSource> mods;
	mods.push_back(make_source(KeshDeviceType::TOUCH, 8));
	config.set_required_modifiers(mods);
	REQUIRE(config.get_required_modifiers().size() == 1);
	CHECK(config.get_required_modifiers()[0].code == 8);

	// is_axis() lifecycle: source form -> axis form -> back by replacement
	// with an emptied axis (rows change by REPLACEMENT, never in-place).
	CHECK_FALSE(config.is_axis());
	KeshLogicalAxis axis;
	axis.add_input(make_source(KeshDeviceType::GAMEPAD, 2), Vector2(-1, 0));
	config.set_axis(axis);
	CHECK(config.is_axis());
	CHECK(config.get_axis().get_input(0).vector == Vector2(-1, 0));

	KeshLogicalAxis emptied;
	config.set_axis(emptied);
	CHECK_FALSE(config.is_axis());
}

TEST_CASE("[Kesh][InputValue] gamepad Index Sets keep buttons and axes apart") {
	const int64_t button_code = kesh_encode_source_code(KeshInputDeviceSet::BUTTON, static_cast<int64_t>(JoyButton::A));
	const int64_t axis_code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, static_cast<int64_t>(JoyAxis::LEFT_X));

	CHECK(button_code != axis_code);
	CHECK(kesh_decode_source_set(button_code) == KeshInputDeviceSet::BUTTON);
	CHECK(kesh_decode_source_index(button_code) == static_cast<int64_t>(JoyButton::A));
	CHECK(axis_code == static_cast<int64_t>(JoyAxis::LEFT_X)); // authored Axes keep upstream numbers

	KeshInputChord button_chord;
	button_chord.source = KeshInputSource { KeshDeviceType::GAMEPAD, button_code };
	KeshInputChord axis_chord;
	axis_chord.source = KeshInputSource { KeshDeviceType::GAMEPAD, axis_code };
	CHECK_FALSE(button_chord == axis_chord); // A and left-stick X are no longer the same input
}

} // namespace TestKeshInputValue
