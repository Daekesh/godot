// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_axis_fold)

#include "core/input/kesh_axis_fold.h"

namespace TestKeshAxisFold {

static KeshAxisContribution contribution(real_t p_raw, real_t p_deadzone = 0.0, const Vector2 &p_multiplier = Vector2(1.0, 0.0),
		real_t p_sensitivity = 1.0) {
	KeshAxisContribution axis;
	axis.raw = p_raw;
	axis.deadzone = p_deadzone;
	axis.multiplier = p_multiplier;
	axis.sensitivity = p_sensitivity;
	return axis;
}

TEST_CASE("[Kesh][AxisFold] the empty fold composes the zero vector") {
	const Vector2 composed = kesh_fold_axis_values(Vector<KeshAxisContribution>());
	CHECK(composed.x == doctest::Approx(0.0));
	CHECK(composed.y == doctest::Approx(0.0));
}

TEST_CASE("[Kesh][AxisFold] same-signed contributions never add: each sign's extreme represents them all") {
	const Vector<KeshAxisContribution> positives { contribution(1.0), contribution(0.5) };
	CHECK(kesh_fold_axis_values(positives).x == doctest::Approx(1.0)); // the key's +1 represents the riding stick too, never 1.5

	const Vector<KeshAxisContribution> negatives { contribution(-0.3), contribution(-0.7) };
	CHECK(kesh_fold_axis_values(negatives).x == doctest::Approx(-0.7));
}

TEST_CASE("[Kesh][AxisFold] opposite extremes sum") {
	const Vector<KeshAxisContribution> opposed { contribution(-1.0), contribution(1.0), contribution(0.5) }; // A, D, and a stick riding along
	const Vector2 composed = kesh_fold_axis_values(opposed);
	CHECK(composed.x == doctest::Approx(0.0)); // -1 + 1: a zero composition is inactive on signed Axes (R23)
}

TEST_CASE("[Kesh][AxisFold] a value of exactly zero is never live whatever the deadzone") {
	const Vector<KeshAxisContribution> only_zero { contribution(0.0) }; // deadzone 0: exact zero still dies
	CHECK(kesh_fold_axis_values(only_zero).x == doctest::Approx(0.0));

	const Vector<KeshAxisContribution> with_live { contribution(0.0), contribution(1.0) };
	CHECK(kesh_fold_axis_values(with_live).x == doctest::Approx(1.0)); // the zero answer casts no vote
}

TEST_CASE("[Kesh][AxisFold] the deadzone gates on its boundary: at-deadzone is still rest") {
	const Vector<KeshAxisContribution> at_gate { contribution(0.3, 0.3) };
	CHECK(kesh_fold_axis_values(at_gate).x == doctest::Approx(0.0));

	const Vector<KeshAxisContribution> past_gate { contribution(0.35, 0.3) };
	CHECK(kesh_fold_axis_values(past_gate).x == doctest::Approx(0.35));
}

TEST_CASE("[Kesh][AxisFold] sensitivity scales the answer after the gate") {
	const Vector<KeshAxisContribution> rescued { contribution(0.25, 0.3, Vector2(1.0, 0.0), 10.0) };
	CHECK(kesh_fold_axis_values(rescued).x == doctest::Approx(0.0)); // a gain never drags a dead value into participation

	const Vector<KeshAxisContribution> scaled { contribution(0.5, 0.3, Vector2(1.0, 0.0), 2.0) };
	CHECK(kesh_fold_axis_values(scaled).x == doctest::Approx(1.0)); // raw compose: no clamp - normalization is the consumer's
}

TEST_CASE("[Kesh][AxisFold] the Multiplier aims each component") {
	const Vector<KeshAxisContribution> up { contribution(1.0, 0.0, Vector2(0.0, 1.0)) };
	const Vector2 up_composed = kesh_fold_axis_values(up);
	CHECK(up_composed.x == doctest::Approx(0.0));
	CHECK(up_composed.y == doctest::Approx(1.0));

	const Vector<KeshAxisContribution> diagonal { contribution(1.0, 0.0, Vector2(1.0, 1.0)) }; // R24: diagonals at full magnitude
	const Vector2 diagonal_composed = kesh_fold_axis_values(diagonal);
	CHECK(diagonal_composed.x == doctest::Approx(1.0));
	CHECK(diagonal_composed.y == doctest::Approx(1.0));

	const Vector<KeshAxisContribution> reversed { contribution(1.0, 0.0, Vector2(-1.0, 0.0)) };
	CHECK(kesh_fold_axis_values(reversed).x == doctest::Approx(-1.0));

	const Vector<KeshAxisContribution> source_form { contribution(0.8) }; // a source-form row aims raw at x only
	const Vector2 source_composed = kesh_fold_axis_values(source_form);
	CHECK(source_composed.x == doctest::Approx(0.8));
	CHECK(source_composed.y == doctest::Approx(0.0));
}

} // namespace TestKeshAxisFold
