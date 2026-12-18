// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_value.h"
#include "core/typedefs.h"

// How a Device Input becomes active and how it ends (spec:349-359). The classes speak
// of the Source, never the Action: one KeshInputSource tells the whole system one fact.
enum class KeshInputActivityType : uint8_t
{
	// Keys, mouse buttons, pad and stick axes: leaving rest activates (rest = released, zero, or inside the
	// deadzone) and returning to it deactivates
	ACTIVATE_BY_VALUE,
	// Stateful with no rest: no value can end it - releases come only from Reconciliation or required-modifier
	// release (spec:351-353). No member yet: the mouse round brings its screenspace-position code into the
	// KEYBOARD_MOUSE code space (owner steer 2026-12-16) and the table takes it here
	ALWAYS_ACTIVE,
	// The wheel (MB indices 4-7): nothing is retained, each tick is an activation pulse carrying its value,
	// and polling such an Action is an error (R20, mirror lands S8d)
	INSTANTANEOUS,
};

KeshInputActivityType kesh_activity_type_of(const KeshInputSource &p_source);

// The one retirement law shared by KeshPlayer's release lanes and carries_release:
// a pressed reading retires restful and pulse Sources, and a Source with no rest never
// retires to a value reading. The axis-vs-button pressed reading itself stays in
// chord_from_event - this consumes its verdict, so no second copy of the reading exists.
bool kesh_retires_on(const KeshInputSource &p_source, bool p_pressed);
