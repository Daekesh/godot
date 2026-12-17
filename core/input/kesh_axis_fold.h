// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/templates/vector.h"

// The aggregation law as pure data: one live Binding's answer as the fold
// sees it - the device's raw value, the Binding's participation gate and
// sensitivity, and the key's own Multiplier (a digital press answers with
// raw 1, unit sensitivity, unit Multiplier).
struct KeshAxisContribution {
	real_t raw = 0.0;
	real_t deadzone = 0.0;
	real_t sensitivity = 1.0;
	// A source-form row aims its raw value at the first component: 1D Actions
	// read x, and a Vec2 Action must be answered through axis-form legs.
	Vector2 multiplier = Vector2(1.0, 0.0);

	// A value of exactly zero is never live whatever the deadzone; the
	// deadzone gates on its boundary (at-deadzone is still rest).
	bool is_live() const { return raw != 0.0 && Math::abs(raw) > deadzone; }

	// The Binding's own shaping - the doctrine's "raw at the Binding":
	// participation gates on raw, sensitivity scales the answer, the
	// Multiplier aims it at its Axis components.
	Vector2 scaled_value() const { return (raw * sensitivity) * multiplier; }
};

// The extremes-only fold: per component, the furthest-negative live value
// plus the furthest-positive one - same-signed contributions never add,
// each sign's extreme represents them all. The composed value is raw:
// normalization and any magnitude decision belong to the consumer. No live
// contribution composes the zero vector (inactive).
Vector2 kesh_fold_axis_values(const Vector<KeshAxisContribution> &p_contributions);
