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

	StringName get_action_name() const;
	void set_action_name(const StringName &p_name);

	Type get_type() const;
	void set_type(Type p_type);

	Filter get_filter() const;
	void set_filter(Filter p_filter);

	bool is_responder() const;
	void set_responder(bool p_responder);

protected:
	static void _bind_methods();

private:
	StringName action_name;
	Type type = Type::BOOL;
	Filter filter = Filter::GAME;
	bool responder = false;
};

VARIANT_ENUM_CAST(KeshInputAction::Type);
VARIANT_ENUM_CAST(KeshInputAction::Filter);
