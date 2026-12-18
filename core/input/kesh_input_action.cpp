// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_action.h"

#include "core/object/class_db.h"

StringName KeshInputAction::get_action_name() const {
	return action_name;
}

void KeshInputAction::set_action_name(const StringName &p_name) {
	action_name = p_name;
}

KeshInputAction::Type KeshInputAction::get_type() const {
	return type;
}

void KeshInputAction::set_type(Type p_type) {
	type = p_type;
}

KeshInputAction::Filter KeshInputAction::get_filter() const {
	return filter;
}

void KeshInputAction::set_filter(Filter p_filter) {
	filter = p_filter;
}

KeshInputAction::AxisRange KeshInputAction::get_axis_range() const {
	return axis_range;
}

void KeshInputAction::set_axis_range(AxisRange p_axis_range) {
	axis_range = p_axis_range;
}

real_t KeshInputAction::get_axis_magnitude() const {
	return axis_magnitude;
}

void KeshInputAction::set_axis_magnitude(real_t p_axis_magnitude) {
	ERR_FAIL_COND_MSG(p_axis_magnitude < 0.0, "An Axis Action's magnitude is never negative.");
	axis_magnitude = p_axis_magnitude;
}

bool KeshInputAction::is_responder() const {
	return responder;
}

void KeshInputAction::set_responder(bool p_responder) {
	responder = p_responder;
}

bool KeshInputAction::is_active_if_any_contribution() const {
	return active_if_any_contribution;
}

void KeshInputAction::set_active_if_any_contribution(bool p_active_if_any_contribution) {
	active_if_any_contribution = p_active_if_any_contribution;
}

void KeshInputAction::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_action_name"), &KeshInputAction::get_action_name);
	ClassDB::bind_method(D_METHOD("set_action_name", "name"), &KeshInputAction::set_action_name);

	ClassDB::bind_method(D_METHOD("get_type"), &KeshInputAction::get_type);
	ClassDB::bind_method(D_METHOD("set_type", "type"), &KeshInputAction::set_type);

	ClassDB::bind_method(D_METHOD("get_filter"), &KeshInputAction::get_filter);
	ClassDB::bind_method(D_METHOD("set_filter", "filter"), &KeshInputAction::set_filter);

	ClassDB::bind_method(D_METHOD("is_active_if_any_contribution"), &KeshInputAction::is_active_if_any_contribution);
	ClassDB::bind_method(D_METHOD("set_active_if_any_contribution", "active_if_any_contribution"), &KeshInputAction::set_active_if_any_contribution);

	ClassDB::bind_method(D_METHOD("get_axis_range"), &KeshInputAction::get_axis_range);
	ClassDB::bind_method(D_METHOD("set_axis_range", "axis_range"), &KeshInputAction::set_axis_range);

	ClassDB::bind_method(D_METHOD("get_axis_magnitude"), &KeshInputAction::get_axis_magnitude);
	ClassDB::bind_method(D_METHOD("set_axis_magnitude", "axis_magnitude"), &KeshInputAction::set_axis_magnitude);

	ClassDB::bind_method(D_METHOD("is_responder"), &KeshInputAction::is_responder);
	ClassDB::bind_method(D_METHOD("set_responder", "responder"), &KeshInputAction::set_responder);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_name"), "set_action_name", "get_action_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "type", PROPERTY_HINT_ENUM, "Stateless,Bool,Axis1D,Axis2D"), "set_type", "get_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "filter", PROPERTY_HINT_ENUM, "None,UI,Game,Both"), "set_filter", "get_filter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "active_if_any_contribution"), "set_active_if_any_contribution", "is_active_if_any_contribution");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "axis_range", PROPERTY_HINT_ENUM, "Signed,Unsigned"), "set_axis_range", "get_axis_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "axis_magnitude", PROPERTY_HINT_RANGE, "0.0,16.0,0.001,or_greater"),
			"set_axis_magnitude", "get_axis_magnitude");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "responder"), "set_responder", "is_responder");
}
