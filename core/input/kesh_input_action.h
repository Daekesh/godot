// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/io/resource.h"
#include "core/string/string_name.h"
#include "core/variant/binder_common.h"

// Static asset describing one action of the layered input system: the value
// shape its answers carry, which notification loops see them, and whether
// repeats are answered. Identity is the name; registration happens once at
// boot and is never undone.
class KeshInputAction : public Resource
{
	GDCLASS(KeshInputAction, Resource)

public:
	enum class Type : uint8_t { STATELESS, BOOL, AXIS_1D, AXIS_2D }; // value shape
	enum class Filter : uint8_t { NONE, UI, GAME, BOTH };            // notification gate; NONE = action blocker
	enum class AxisRange : uint8_t { SIGNED, UNSIGNED };             // declared value range; Axis types only

	StringName get_action_name() const;
	void set_action_name(const StringName &p_name);

	Type get_type() const;
	void set_type(Type p_type);

	Filter get_filter() const;
	void set_filter(Filter p_filter);

	// The declared value range of an Axis answer (R24). UNSIGNED keeps the presence
	// law: press may activate, release may deactivate, never the reverse, and
	// negative Multipliers against it are refused at validation. SIGNED derives
	// activation from the composed value (a zero sum deactivates unless the flag below says otherwise).
	AxisRange get_axis_range() const;
	void set_axis_range(AxisRange p_axis_range);

	// The Action's declared full-deflection amount: the composed value never
	// exceeds it per component (SIGNED floors at minus it, UNSIGNED at zero).
	real_t get_axis_magnitude() const;
	void set_axis_magnitude(real_t p_axis_magnitude);

	bool is_responder() const;
	void set_responder(bool p_responder);

	// Active while ANY contribution is active even when their summed value is
	// zero - the opt-in covering summed-zero input. Default false: signed Axes
	// are value-derived (a zero sum deactivates); Bool and unsigned Actions
	// already answer by presence and ignore this.
	bool is_active_if_any_contribution() const;
	void set_active_if_any_contribution(bool p_active_if_any_contribution);

protected:
	static void _bind_methods();

private:
	StringName action_name;
	Type type = Type::BOOL;
	Filter filter = Filter::GAME;
	AxisRange axis_range = AxisRange::SIGNED;
	real_t axis_magnitude = 1.0;
	bool responder = false;
	bool active_if_any_contribution = false;
};

VARIANT_ENUM_CAST(KeshInputAction::Type);
VARIANT_ENUM_CAST(KeshInputAction::Filter);
VARIANT_ENUM_CAST(KeshInputAction::AxisRange);
