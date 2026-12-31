/**************************************************************************/
/*  input.cpp                                                             */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "input.h"
#include "input.compat.inc"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/default_controller_mappings.h"
#include "core/input/input_map.h"
#include "core/object/class_db.h"
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: callable_mp for the funnel lifecycle link
#include "core/object/callable_mp.h"
// @KESH_CHANGE - END
#include "core/os/os.h"
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: the script poll mirrors call the Player and the pass transaction
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_action_context.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/user/kesh_user.h"
// @KESH_CHANGE - END
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: Central Dispatch resolves the current Game and names its carrier window
#include "scene/main/scene_tree.h"
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: the focus path's Window Widget finder
#include "scene/main/kesh_window_widget.h"
// @KESH_CHANGE - END
#include "scene/main/window.h"
// @KESH_CHANGE - END

#ifdef DEV_ENABLED
#include "core/os/thread.h"
#endif

#include <thirdparty/gamepadmotionhelpers/GamepadMotion.hpp>

#define STANDARD_GRAVITY 9.80665f

static const GamepadMotionHelpers::CalibrationMode CALIBRATION_MODE_AUTO = GamepadMotionHelpers::CalibrationMode::Stillness | GamepadMotionHelpers::CalibrationMode::SensorFusion;
static const GamepadMotionHelpers::CalibrationMode CALIBRATION_MODE_MANUAL = GamepadMotionHelpers::CalibrationMode::Manual;

static const char *_joy_buttons[(size_t)JoyButton::SDL_MAX] = {
	"a",
	"b",
	"x",
	"y",
	"back",
	"guide",
	"start",
	"leftstick",
	"rightstick",
	"leftshoulder",
	"rightshoulder",
	"dpup",
	"dpdown",
	"dpleft",
	"dpright",
	"misc1",
	"paddle1",
	"paddle2",
	"paddle3",
	"paddle4",
	"touchpad",
	"misc2",
	"misc3",
	"misc4",
	"misc5",
	"misc6",
};

static const char *_joy_axes[(size_t)JoyAxis::SDL_MAX] = {
	"leftx",
	"lefty",
	"rightx",
	"righty",
	"lefttrigger",
	"righttrigger",
};

void (*Input::set_mouse_mode_func)(Input::MouseMode) = nullptr;
Input::MouseMode (*Input::get_mouse_mode_func)() = nullptr;
void (*Input::set_mouse_mode_override_func)(Input::MouseMode) = nullptr;
Input::MouseMode (*Input::get_mouse_mode_override_func)() = nullptr;
void (*Input::set_mouse_mode_override_enabled_func)(bool) = nullptr;
bool (*Input::is_mouse_mode_override_enabled_func)() = nullptr;
void (*Input::warp_mouse_func)(const Vector2 &p_position) = nullptr;
Input::CursorShape (*Input::get_current_cursor_shape_func)() = nullptr;
void (*Input::set_custom_mouse_cursor_func)(const Ref<Resource> &, Input::CursorShape, const Vector2 &) = nullptr;

Input *Input::get_singleton() {
	return singleton;
}

void Input::set_mouse_mode(MouseMode p_mode) {
	ERR_FAIL_INDEX(p_mode, MouseMode::MOUSE_MODE_MAX);
	set_mouse_mode_func(p_mode);
}

Input::MouseMode Input::get_mouse_mode() const {
	return get_mouse_mode_func();
}

void Input::set_mouse_mode_override(MouseMode p_mode) {
	ERR_FAIL_INDEX(p_mode, MouseMode::MOUSE_MODE_MAX);
	set_mouse_mode_override_func(p_mode);
}

Input::MouseMode Input::get_mouse_mode_override() const {
	return get_mouse_mode_override_func();
}

void Input::set_mouse_mode_override_enabled(bool p_override_enabled) {
	set_mouse_mode_override_enabled_func(p_override_enabled);
}

bool Input::is_mouse_mode_override_enabled() {
	return is_mouse_mode_override_enabled_func();
}

void Input::_bind_methods() {
	using namespace InputClassEnums;

	ClassDB::bind_method(D_METHOD("is_anything_pressed"), &Input::is_anything_pressed);
	ClassDB::bind_method(D_METHOD("is_key_pressed", "keycode"), &Input::is_key_pressed);
	ClassDB::bind_method(D_METHOD("is_physical_key_pressed", "keycode"), &Input::is_physical_key_pressed);
	ClassDB::bind_method(D_METHOD("is_key_label_pressed", "keycode"), &Input::is_key_label_pressed);
	ClassDB::bind_method(D_METHOD("is_mouse_button_pressed", "button"), &Input::is_mouse_button_pressed);
	ClassDB::bind_method(D_METHOD("is_joy_button_pressed", "device", "button"), &Input::is_joy_button_pressed);
// CODE REMOVED: legacy action script API - game action truth lives per-Player in the Kesh pipeline; a script query would read state the game never writes
	ClassDB::bind_method(D_METHOD("add_joy_mapping", "mapping", "update_existing"), &Input::add_joy_mapping, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("remove_joy_mapping", "guid"), &Input::remove_joy_mapping);
	ClassDB::bind_method(D_METHOD("is_joy_known", "device"), &Input::is_joy_known);
	ClassDB::bind_method(D_METHOD("get_joy_axis", "device", "axis"), &Input::get_joy_axis);
	ClassDB::bind_method(D_METHOD("get_joy_name", "device"), &Input::get_joy_name);
	ClassDB::bind_method(D_METHOD("get_joy_guid", "device"), &Input::get_joy_guid);
	ClassDB::bind_method(D_METHOD("get_joy_info", "device"), &Input::get_joy_info);
	ClassDB::bind_method(D_METHOD("should_ignore_device", "vendor_id", "product_id"), &Input::should_ignore_device);
	ClassDB::bind_method(D_METHOD("get_connected_joypads"), &Input::get_connected_joypads);
	ClassDB::bind_method(D_METHOD("get_joy_vibration_strength", "device"), &Input::get_joy_vibration_strength);
	ClassDB::bind_method(D_METHOD("get_joy_vibration_duration", "device"), &Input::get_joy_vibration_duration);
	ClassDB::bind_method(D_METHOD("get_joy_vibration_remaining_duration", "device"), &Input::get_joy_vibration_remaining_duration);
	ClassDB::bind_method(D_METHOD("is_joy_vibrating", "device"), &Input::is_joy_vibrating);
	ClassDB::bind_method(D_METHOD("has_joy_vibration", "device"), &Input::has_joy_vibration);
	ClassDB::bind_method(D_METHOD("start_joy_vibration", "device", "weak_magnitude", "strong_magnitude", "duration"), &Input::start_joy_vibration, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("stop_joy_vibration", "device"), &Input::stop_joy_vibration);
	ClassDB::bind_method(D_METHOD("vibrate_handheld", "duration_ms", "amplitude"), &Input::vibrate_handheld, DEFVAL(500), DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("set_ignore_joypad_on_unfocused_application", "enable"), &Input::set_ignore_joypad_on_unfocused_application);
	ClassDB::bind_method(D_METHOD("is_ignoring_joypad_on_unfocused_application"), &Input::is_ignoring_joypad_on_unfocused_application);
	ClassDB::bind_method(D_METHOD("get_gravity"), &Input::get_gravity);
	ClassDB::bind_method(D_METHOD("get_accelerometer"), &Input::get_accelerometer);
	ClassDB::bind_method(D_METHOD("get_magnetometer"), &Input::get_magnetometer);
	ClassDB::bind_method(D_METHOD("get_gyroscope"), &Input::get_gyroscope);
	ClassDB::bind_method(D_METHOD("get_device_orientation"), &Input::get_device_orientation);
	ClassDB::bind_method(D_METHOD("get_joy_accelerometer", "device"), &Input::get_joy_accelerometer);
	ClassDB::bind_method(D_METHOD("get_joy_gravity", "device"), &Input::get_joy_gravity);
	ClassDB::bind_method(D_METHOD("get_joy_gyroscope", "device"), &Input::get_joy_gyroscope);
	ClassDB::bind_method(D_METHOD("get_joy_motion_sensors_rate", "device"), &Input::get_joy_motion_sensors_rate);
	ClassDB::bind_method(D_METHOD("is_joy_motion_sensors_enabled", "device"), &Input::is_joy_motion_sensors_enabled);
	ClassDB::bind_method(D_METHOD("set_joy_motion_sensors_enabled", "device", "enable"), &Input::set_joy_motion_sensors_enabled);
	ClassDB::bind_method(D_METHOD("has_joy_motion_sensors", "device"), &Input::has_joy_motion_sensors);
	ClassDB::bind_method(D_METHOD("start_joy_motion_sensors_calibration", "device"), &Input::start_joy_motion_sensors_calibration);
	ClassDB::bind_method(D_METHOD("stop_joy_motion_sensors_calibration", "device"), &Input::stop_joy_motion_sensors_calibration);
	ClassDB::bind_method(D_METHOD("clear_joy_motion_sensors_calibration", "device"), &Input::clear_joy_motion_sensors_calibration);
	ClassDB::bind_method(D_METHOD("get_joy_motion_sensors_calibration", "device"), &Input::get_joy_motion_sensors_calibration);
	ClassDB::bind_method(D_METHOD("set_joy_motion_sensors_calibration", "device", "calibration_info"), &Input::set_joy_motion_sensors_calibration);
	ClassDB::bind_method(D_METHOD("is_joy_motion_sensors_calibrated", "device"), &Input::is_joy_motion_sensors_calibrated);
	ClassDB::bind_method(D_METHOD("is_joy_motion_sensors_calibrating", "device"), &Input::is_joy_motion_sensors_calibrating);
	ClassDB::bind_method(D_METHOD("set_joy_motion_sensors_auto_calibration_enabled", "device", "enable"), &Input::set_joy_motion_sensors_auto_calibration_enabled);
	ClassDB::bind_method(D_METHOD("is_joy_motion_sensors_auto_calibration_enabled", "device"), &Input::is_joy_motion_sensors_auto_calibration_enabled);
	ClassDB::bind_method(D_METHOD("get_joy_touchpad_finger_position", "device", "finger", "touchpad"), &Input::get_joy_touchpad_finger_position, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_joy_touchpad_finger_pressure", "device", "finger", "touchpad"), &Input::get_joy_touchpad_finger_pressure, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_joy_touchpad_fingers", "device", "touchpad"), &Input::get_joy_touchpad_fingers, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_joy_num_touchpads", "device"), &Input::get_joy_num_touchpads);
	ClassDB::bind_method(D_METHOD("set_gravity", "value"), &Input::set_gravity);
	ClassDB::bind_method(D_METHOD("set_accelerometer", "value"), &Input::set_accelerometer);
	ClassDB::bind_method(D_METHOD("set_magnetometer", "value"), &Input::set_magnetometer);
	ClassDB::bind_method(D_METHOD("set_gyroscope", "value"), &Input::set_gyroscope);
	ClassDB::bind_method(D_METHOD("set_device_orientation", "value"), &Input::set_device_orientation);
	ClassDB::bind_method(D_METHOD("set_joy_light", "device", "color"), &Input::set_joy_light);
	ClassDB::bind_method(D_METHOD("has_joy_light", "device"), &Input::has_joy_light);
	ClassDB::bind_method(D_METHOD("get_last_mouse_velocity"), &Input::get_last_mouse_velocity);
	ClassDB::bind_method(D_METHOD("get_last_mouse_screen_velocity"), &Input::get_last_mouse_screen_velocity);
	ClassDB::bind_method(D_METHOD("get_mouse_button_mask"), &Input::get_mouse_button_mask);
	ClassDB::bind_method(D_METHOD("set_mouse_mode", "mode"), &Input::set_mouse_mode);
	ClassDB::bind_method(D_METHOD("get_mouse_mode"), &Input::get_mouse_mode);
	ClassDB::bind_method(D_METHOD("warp_mouse", "position"), &Input::warp_mouse);
// CODE REMOVED: legacy action writes from scripts - Action State is written by Resolution and Injection only, never scripted (the split-brain law)
	ClassDB::bind_method(D_METHOD("set_default_cursor_shape", "shape"), &Input::set_default_cursor_shape, DEFVAL(CURSOR_ARROW));
	ClassDB::bind_method(D_METHOD("get_current_cursor_shape"), &Input::get_current_cursor_shape);
	ClassDB::bind_method(D_METHOD("set_custom_mouse_cursor", "image", "shape", "hotspot"), &Input::set_custom_mouse_cursor, DEFVAL(CURSOR_ARROW), DEFVAL(Vector2()));
	ClassDB::bind_method(D_METHOD("parse_input_event", "event"), &Input::parse_input_event);
	ClassDB::bind_method(D_METHOD("set_use_accumulated_input", "enable"), &Input::set_use_accumulated_input);
	ClassDB::bind_method(D_METHOD("is_using_accumulated_input"), &Input::is_using_accumulated_input);
	ClassDB::bind_method(D_METHOD("flush_buffered_events"), &Input::flush_buffered_events);
	ClassDB::bind_method(D_METHOD("set_emulate_mouse_from_touch", "enable"), &Input::set_emulate_mouse_from_touch);
	ClassDB::bind_method(D_METHOD("is_emulating_mouse_from_touch"), &Input::is_emulating_mouse_from_touch);
	ClassDB::bind_method(D_METHOD("set_emulate_touch_from_mouse", "enable"), &Input::set_emulate_touch_from_mouse);
	ClassDB::bind_method(D_METHOD("is_emulating_touch_from_mouse"), &Input::is_emulating_touch_from_mouse);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mouse_mode"), "set_mouse_mode", "get_mouse_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_accumulated_input"), "set_use_accumulated_input", "is_using_accumulated_input");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emulate_mouse_from_touch"), "set_emulate_mouse_from_touch", "is_emulating_mouse_from_touch");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emulate_touch_from_mouse"), "set_emulate_touch_from_mouse", "is_emulating_touch_from_mouse");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ignore_joypad_on_unfocused_application"), "set_ignore_joypad_on_unfocused_application", "is_ignoring_joypad_on_unfocused_application");

	BIND_ENUM_CONSTANT(MOUSE_MODE_VISIBLE);
	BIND_ENUM_CONSTANT(MOUSE_MODE_HIDDEN);
	BIND_ENUM_CONSTANT(MOUSE_MODE_CAPTURED);
	BIND_ENUM_CONSTANT(MOUSE_MODE_CONFINED);
	BIND_ENUM_CONSTANT(MOUSE_MODE_CONFINED_HIDDEN);
	BIND_ENUM_CONSTANT(MOUSE_MODE_MAX);

	BIND_ENUM_CONSTANT(CURSOR_ARROW);
	BIND_ENUM_CONSTANT(CURSOR_IBEAM);
	BIND_ENUM_CONSTANT(CURSOR_POINTING_HAND);
	BIND_ENUM_CONSTANT(CURSOR_CROSS);
	BIND_ENUM_CONSTANT(CURSOR_WAIT);
	BIND_ENUM_CONSTANT(CURSOR_BUSY);
	BIND_ENUM_CONSTANT(CURSOR_DRAG);
	BIND_ENUM_CONSTANT(CURSOR_CAN_DROP);
	BIND_ENUM_CONSTANT(CURSOR_FORBIDDEN);
	BIND_ENUM_CONSTANT(CURSOR_VSIZE);
	BIND_ENUM_CONSTANT(CURSOR_HSIZE);
	BIND_ENUM_CONSTANT(CURSOR_BDIAGSIZE);
	BIND_ENUM_CONSTANT(CURSOR_FDIAGSIZE);
	BIND_ENUM_CONSTANT(CURSOR_MOVE);
	BIND_ENUM_CONSTANT(CURSOR_VSPLIT);
	BIND_ENUM_CONSTANT(CURSOR_HSPLIT);
	BIND_ENUM_CONSTANT(CURSOR_HELP);

	ADD_SIGNAL(MethodInfo("joy_connection_changed", PropertyInfo(Variant::INT, "device"), PropertyInfo(Variant::BOOL, "connected")));
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: device-instance lifecycle signals and script-visible surface
	ADD_SIGNAL(MethodInfo(KeshInputSignal::device_connected(), PropertyInfo(Variant::OBJECT, "device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance")));
	ADD_SIGNAL(MethodInfo(KeshInputSignal::device_disconnected(), PropertyInfo(Variant::OBJECT, "device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance")));
	ClassDB::bind_method(D_METHOD("get_device_instance", "id"), &Input::get_device_instance);
	ClassDB::bind_method(D_METHOD("get_keyboard_mouse_instance"), &Input::get_keyboard_mouse_instance);
	ClassDB::bind_method(D_METHOD("get_connected_device_instances", "device_type"), &Input::get_connected_device_instances);
// @KESH_CHANGE - END
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: action layer script-visible surface
	ClassDB::bind_method(D_METHOD("get_action_instance", "action_name"), &Input::get_action_instance);
	ClassDB::bind_method(D_METHOD("get_registered_action_names"), &Input::get_registered_action_names);
	ClassDB::bind_method(D_METHOD("get_action_value", "action_name"), &Input::get_action_value);
	ClassDB::bind_method(D_METHOD("get_action_vector", "action_name"), &Input::get_action_vector);
	ClassDB::bind_method(D_METHOD("get_action_axis_value", "action_name", "axis"), &Input::get_action_axis_value);
// @KESH_CHANGE - END
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: config layer script-visible surface
	ClassDB::bind_method(D_METHOD("get_action_list", "list_name"), &Input::get_action_list);
	ClassDB::bind_method(D_METHOD("get_registered_action_lists"), &Input::get_registered_action_lists);
	ClassDB::bind_method(D_METHOD("register_action_list", "list"), &Input::register_action_list);
	ClassDB::bind_method(D_METHOD("get_action_bindings", "list", "action", "player_index"), &Input::get_action_bindings);
	ClassDB::bind_method(D_METHOD("is_action_binding_available", "list", "action", "config"), &Input::is_action_binding_available);
	ClassDB::bind_method(D_METHOD("add_action_binding", "list", "action", "config"), &Input::add_action_binding);
	ClassDB::bind_method(D_METHOD("remove_action_binding", "list", "action", "config"), &Input::remove_action_binding);
	ClassDB::bind_method(D_METHOD("restore_action_binding_defaults", "list", "action", "player_index"), &Input::restore_action_binding_defaults);
	ClassDB::bind_method(D_METHOD("restore_action_list_defaults", "list"), &Input::restore_action_list_defaults);
	ADD_SIGNAL(MethodInfo(KeshInputSignal::input_bindings_changed()));
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #ConsumerLedger - BEGIN: global hook doors binds; script eyes ride the resolver doors
	ClassDB::bind_method(D_METHOD("add_pre_ui_hook", "consumer", "priority"), &Input::script_add_pre_ui_hook);
	ClassDB::bind_method(D_METHOD("add_post_ui_hook", "consumer", "priority"), &Input::script_add_post_ui_hook);
	ClassDB::bind_method(D_METHOD("add_post_game_hook", "consumer", "priority"), &Input::script_add_post_game_hook);
// @KESH_CHANGE - END
}

#ifdef TOOLS_ENABLED
void Input::get_argument_options(const StringName &p_function, int p_idx, List<String> *r_options) const {
// CODE REMOVED: legacy action-name completion - the unbound methods can no longer be called; Kesh action completion rides the API finish
	Object::get_argument_options(p_function, p_idx, r_options);
}
#endif

void Input::VelocityTrack::update(const Vector2 &p_delta_p, const Vector2 &p_screen_delta_p) {
	uint64_t tick = OS::get_singleton()->get_ticks_usec();
	uint32_t tdiff = tick - last_tick;
	float delta_t = tdiff / 1000000.0;
	last_tick = tick;

	if (delta_t > max_ref_frame) {
		// First movement in a long time, reset and start again.
		velocity = Vector2();
		screen_velocity = Vector2();
		accum = p_delta_p;
		screen_accum = p_screen_delta_p;
		accum_t = 0;
		return;
	}

	accum += p_delta_p;
	screen_accum += p_screen_delta_p;
	accum_t += delta_t;

	if (accum_t < min_ref_frame) {
		// Not enough time has passed to calculate speed precisely.
		return;
	}

	velocity = accum / accum_t;
	screen_velocity = screen_accum / accum_t;
	accum = Vector2();
	screen_accum = Vector2();
	accum_t = 0;
}

void Input::VelocityTrack::reset() {
	last_tick = OS::get_singleton()->get_ticks_usec();
	velocity = Vector2();
	screen_velocity = Vector2();
	accum = Vector2();
	screen_accum = Vector2();
	accum_t = 0;
}

Input::VelocityTrack::VelocityTrack() {
	min_ref_frame = 0.1;
	max_ref_frame = 3.0;
	reset();
}

bool Input::is_anything_pressed() const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	if (!keys_pressed.is_empty() || !joy_buttons_pressed.is_empty() || !mouse_button_mask.is_empty()) {
		return true;
	}

	for (const KeyValue<StringName, Input::ActionState> &E : action_states) {
		if (E.value.cache.pressed) {
			return true;
		}
	}

	return false;
}

bool Input::is_any_key_pressed() const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	return !keys_pressed.is_empty();
}

bool Input::is_key_pressed(Key p_keycode) const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	return keys_pressed.has(p_keycode);
}

bool Input::is_physical_key_pressed(Key p_keycode) const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	return physical_keys_pressed.has(p_keycode);
}

bool Input::is_key_label_pressed(Key p_keycode) const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	return key_label_pressed.has(p_keycode);
}

bool Input::is_mouse_button_pressed(MouseButton p_button) const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	return mouse_button_mask.has_flag(mouse_button_to_mask(p_button));
}

bool Input::_should_ignore_joypad_events() const {
	return ignore_joypad_on_unfocused_application && !application_focused && !embedder_focused;
}

static JoyAxis _combine_device(JoyAxis p_value, int p_device) {
	return JoyAxis((int)p_value | (p_device << 20));
}

static JoyButton _combine_device(JoyButton p_value, int p_device) {
	return JoyButton((int)p_value | (p_device << 20));
}

bool Input::is_joy_button_pressed(int p_device, JoyButton p_button) const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return false;
	}

	return joy_buttons_pressed.has(_combine_device(p_button, p_device));
}

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: the mid-pass query lane - while a consume pass is open the pass Player's Action State answers the legacy singleton queries; reading the global map mid-pass is the split-brain this system exists to kill
static bool lane_active(KeshPlayer *p_player, const KeshActionStateTransaction *p_pass, const StringName &p_action) {
	if (p_pass != nullptr && p_pass->queries_activation(p_player, p_action)) {
		return true; // provisional union: an activation committing later this pass reads pressed now
	}
	return p_player->is_state_pressed(p_action);
}

static bool lane_just_pressed(KeshPlayer *p_player, const KeshActionStateTransaction *p_pass, const StringName &p_action) {
	if (p_pass != nullptr && p_pass->queries_activation(p_player, p_action)) {
		return true; // an activation provisioned this pass is by definition this frame's press
	}
	const KeshActionState *state = p_player->find_action_state(p_action);
	return state != nullptr && state->is_just_pressed(Engine::get_singleton()->get_frames_drawn());
}

static bool lane_just_released(KeshPlayer *p_player, const StringName &p_action) {
	const KeshActionState *state = p_player->find_action_state(p_action);
	return state != nullptr && state->is_just_released(Engine::get_singleton()->get_frames_drawn());
}

// Exact-match is moot in every lane here: a Kesh press exists only if a fully
// matched chord caused it, so there is no half-matched state to distinguish.
static double lane_strength(KeshPlayer *p_player, const KeshActionStateTransaction *p_pass, const StringName &p_action) {
	if (!lane_active(p_player, p_pass, p_action)) {
		return 0.0;
	}
	const KeshActionState *state = p_player->find_action_state(p_action);
	if (state == nullptr) {
		return 1.0; // provisional activation whose state commits at the boundary: pressed, no value yet
	}
	const Ref<KeshInputAction> asset = Input::get_singleton()->get_action_registry().find_action(p_action);
	const KeshInputAction::Type type = asset.is_valid() ? asset->get_type() : KeshInputAction::Type::BOOL;
	if (type == KeshInputAction::Type::AXIS_1D) {
		return Math::abs(state->value.x); // RAW: normalization is the consumer's; strength and raw share this answer - Kesh composes once
	}
	if (type == KeshInputAction::Type::AXIS_2D) {
		return state->value.length();
	}
	return 1.0;
}

static void _kesh_report_dropped_action_write() {
	static bool s_reported = false;
	if (!s_reported) {
		s_reported = true;
		ERR_PRINT("A legacy action write ran while a Kesh query context was open. Action State is written by Resolution and Injection only, so the write was dropped and the global action map is unchanged.");
	}
}
// @KESH_CHANGE - END

bool Input::is_action_pressed(const StringName &p_action, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: mid-pass the pass Player answers; the global map would be a split-brain read
	if (KeshPlayer *ctx = query_player) {
		return !disable_input && lane_active(ctx, query_transaction, p_action);
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), false, InputMap::get_singleton()->suggest_actions(p_action));

	if (disable_input) {
		return false;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return false;
	}

	return E->value.cache.pressed && (p_exact ? E->value.exact : true);
}

bool Input::is_action_just_pressed(const StringName &p_action, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: the pass's own frame stamp answers mid-pass; legacy frame semantics collapse onto the single Kesh transition clock
	if (KeshPlayer *ctx = query_player) {
		return !disable_input && lane_just_pressed(ctx, query_transaction, p_action);
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), false, InputMap::get_singleton()->suggest_actions(p_action));

	if (disable_input) {
		return false;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return false;
	}

	if (p_exact && E->value.exact == false) {
		return false;
	}

	// Backward compatibility for legacy behavior, only return true if currently pressed.
	bool pressed_requirement = legacy_just_pressed_behavior ? E->value.cache.pressed : true;

	if (Engine::get_singleton()->is_in_physics_frame()) {
		return pressed_requirement && E->value.pressed_physics_frame == Engine::get_singleton()->get_physics_frames();
	} else {
		return pressed_requirement && E->value.pressed_process_frame == Engine::get_singleton()->get_process_frames();
	}
}

bool Input::is_action_just_pressed_by_event(const StringName &p_action, RequiredParam<InputEvent> p_event, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: mid-pass the event resolves against the pass Player and the pass's frame stamp answers; a null event fails like upstream
	if (KeshPlayer *ctx = query_player) {
		EXTRACT_PARAM_OR_FAIL_V(ctx_event, p_event, false);
		return !disable_input && ctx->resolves_event_to(ctx_event, p_action) && lane_just_pressed(ctx, query_transaction, p_action);
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), false, InputMap::get_singleton()->suggest_actions(p_action));
	EXTRACT_PARAM_OR_FAIL_V(event, p_event, false);

	if (disable_input) {
		return false;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return false;
	}

	if (p_exact && E->value.exact == false) {
		return false;
	}

	if (E->value.pressed_event_id != event->get_instance_id()) {
		return false;
	}

	// Backward compatibility for legacy behavior, only return true if currently pressed.
	bool pressed_requirement = legacy_just_pressed_behavior ? E->value.cache.pressed : true;

	if (Engine::get_singleton()->is_in_physics_frame()) {
		return pressed_requirement && E->value.pressed_physics_frame == Engine::get_singleton()->get_physics_frames();
	} else {
		return pressed_requirement && E->value.pressed_process_frame == Engine::get_singleton()->get_process_frames();
	}
}

bool Input::is_action_just_released(const StringName &p_action, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: release bypasses the transaction (it is information, never contended): the state's transition stamp answers
	if (KeshPlayer *ctx = query_player) {
		return !disable_input && lane_just_released(ctx, p_action);
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), false, InputMap::get_singleton()->suggest_actions(p_action));

	if (disable_input) {
		return false;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return false;
	}

	if (p_exact && E->value.exact == false) {
		return false;
	}

	// Backward compatibility for legacy behavior, only return true if currently released.
	bool released_requirement = legacy_just_pressed_behavior ? !E->value.cache.pressed : true;

	if (Engine::get_singleton()->is_in_physics_frame()) {
		return released_requirement && E->value.released_physics_frame == Engine::get_singleton()->get_physics_frames();
	} else {
		return released_requirement && E->value.released_process_frame == Engine::get_singleton()->get_process_frames();
	}
}

bool Input::is_action_just_released_by_event(const StringName &p_action, RequiredParam<InputEvent> p_event, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: mid-pass the event resolves against the pass Player and the state's transition stamp answers; a null event fails like upstream
	if (KeshPlayer *ctx = query_player) {
		EXTRACT_PARAM_OR_FAIL_V(ctx_event, p_event, false);
		return !disable_input && ctx->resolves_event_to(ctx_event, p_action) && lane_just_released(ctx, p_action);
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), false, InputMap::get_singleton()->suggest_actions(p_action));
	EXTRACT_PARAM_OR_FAIL_V(event, p_event, false);

	if (disable_input) {
		return false;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return false;
	}

	if (p_exact && E->value.exact == false) {
		return false;
	}

	if (E->value.released_event_id != event->get_instance_id()) {
		return false;
	}

	// Backward compatibility for legacy behavior, only return true if currently released.
	bool released_requirement = legacy_just_pressed_behavior ? !E->value.cache.pressed : true;

	if (Engine::get_singleton()->is_in_physics_frame()) {
		return released_requirement && E->value.released_physics_frame == Engine::get_singleton()->get_physics_frames();
	} else {
		return released_requirement && E->value.released_process_frame == Engine::get_singleton()->get_process_frames();
	}
}

float Input::get_action_strength(const StringName &p_action, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: mid-pass the pass Player's raw composed magnitude answers (strength is the active-state value, read raw)
	if (KeshPlayer *ctx = query_player) {
		return !disable_input ? (float)lane_strength(ctx, query_transaction, p_action) : 0.0f;
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), 0.0, InputMap::get_singleton()->suggest_actions(p_action));

	if (disable_input) {
		return 0.0f;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return 0.0f;
	}

	if (p_exact && E->value.exact == false) {
		return 0.0f;
	}

	return E->value.cache.strength;
}

float Input::get_action_raw_strength(const StringName &p_action, bool p_exact) const {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: same answer as get_action_strength - Kesh composes once, so raw and composed share the stored value
	if (KeshPlayer *ctx = query_player) {
		return !disable_input ? (float)lane_strength(ctx, query_transaction, p_action) : 0.0f;
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_V_MSG(!InputMap::get_singleton()->has_action(p_action), 0.0, InputMap::get_singleton()->suggest_actions(p_action));

	if (disable_input) {
		return 0.0f;
	}

	HashMap<StringName, ActionState>::ConstIterator E = action_states.find(p_action);
	if (!E) {
		return 0.0f;
	}

	if (p_exact && E->value.exact == false) {
		return 0.0f;
	}

	return E->value.cache.raw_strength;
}

float Input::get_axis(const StringName &p_negative_action, const StringName &p_positive_action) const {
	return get_action_strength(p_positive_action) - get_action_strength(p_negative_action);
}

Vector2 Input::get_vector(const StringName &p_negative_x, const StringName &p_positive_x, const StringName &p_negative_y, const StringName &p_positive_y, float p_deadzone) const {
	Vector2 vector = Vector2(
			get_action_raw_strength(p_positive_x) - get_action_raw_strength(p_negative_x),
			get_action_raw_strength(p_positive_y) - get_action_raw_strength(p_negative_y));

	if (p_deadzone < 0.0f) {
		// If the deadzone isn't specified, get it from the average of the actions.
		p_deadzone = 0.25 *
				(InputMap::get_singleton()->action_get_deadzone(p_positive_x) +
						InputMap::get_singleton()->action_get_deadzone(p_negative_x) +
						InputMap::get_singleton()->action_get_deadzone(p_positive_y) +
						InputMap::get_singleton()->action_get_deadzone(p_negative_y));
	}

	// Circular length limiting and deadzone.
	float length = vector.length();
	if (length <= p_deadzone) {
		return Vector2();
	} else if (length > 1.0f) {
		return vector / length;
	} else {
		// Inverse lerp length to map (p_deadzone, 1) to (0, 1).
		return vector * (Math::inverse_lerp(p_deadzone, 1.0f, length) / length);
	}
}

float Input::get_joy_axis(int p_device, JoyAxis p_axis) const {
	_THREAD_SAFE_METHOD_

	if (disable_input) {
		return 0;
	}

	JoyAxis c = _combine_device(p_axis, p_device);
	if (_joy_axis.has(c)) {
		return _joy_axis[c];
	} else {
		return 0;
	}
}

String Input::get_joy_name(int p_idx) {
	_THREAD_SAFE_METHOD_
	return joy_names[p_idx].name;
}

Vector2 Input::get_joy_vibration_strength(int p_device) {
	if (joy_vibration.has(p_device)) {
		return Vector2(joy_vibration[p_device].weak_magnitude, joy_vibration[p_device].strong_magnitude);
	} else {
		return Vector2(0, 0);
	}
}

uint64_t Input::get_joy_vibration_timestamp(int p_device) {
	if (joy_vibration.has(p_device)) {
		return joy_vibration[p_device].timestamp;
	} else {
		return 0;
	}
}

float Input::get_joy_vibration_duration(int p_device) {
	if (joy_vibration.has(p_device)) {
		return joy_vibration[p_device].duration;
	} else {
		return 0.f;
	}
}

float Input::get_joy_vibration_remaining_duration(int p_device) {
	_THREAD_SAFE_METHOD_
	const Joypad *joypad = joy_names.getptr(p_device);
	if (joypad == nullptr || !joypad->has_vibration) {
		return 0.f;
	}
	const VibrationInfo *vibration = joy_vibration.getptr(p_device);
	if (vibration == nullptr || (vibration->weak_magnitude == 0.f && vibration->strong_magnitude == 0.f) || vibration->duration < 0.f) {
		return 0.f;
	}
	float vibration_duration = vibration->duration;
	if (vibration_duration > 0xFFFF / 1000.f || vibration_duration == 0.f) {
		vibration_duration = 0xFFFF / 1000.f; // SDL_MAX_RUMBLE_DURATION_MS / 1000.f
	}
	return MAX(vibration_duration - (OS::get_singleton()->get_ticks_usec() - vibration->timestamp) / 1e6, 0.f);
}

bool Input::is_joy_vibrating(int p_device) {
	return get_joy_vibration_remaining_duration(p_device) > 0.0f;
}

bool Input::has_joy_vibration(int p_device) const {
	_THREAD_SAFE_METHOD_
	const Joypad *joypad = joy_names.getptr(p_device);
	return joypad != nullptr && joypad->has_vibration;
}

static String _hex_str(uint8_t p_byte) {
	static const char *dict = "0123456789abcdef";
	char ret[3];
	ret[2] = 0;

	ret[0] = dict[p_byte >> 4];
	ret[1] = dict[p_byte & 0xf];

	return ret;
}

void Input::joy_connection_changed(int p_idx, bool p_connected, const String &p_name, const String &p_guid, const Dictionary &p_joypad_info) {
	_THREAD_SAFE_METHOD_

	// Clear the pressed status if a Joypad gets disconnected.
	if (!p_connected) {
		for (KeyValue<StringName, ActionState> &E : action_states) {
			HashMap<int, ActionState::DeviceState>::Iterator it = E.value.device_states.find(p_idx);
			if (it) {
				E.value.device_states.remove(it);
				_update_action_cache(E.key, E.value);
			}
		}
	}

	Joypad js;
	js.name = p_connected ? p_name : "";
	js.uid = p_connected ? p_guid : "";
	js.info = p_connected ? p_joypad_info : Dictionary();

	if (p_connected) {
		String uidname = p_guid;
		if (p_guid.is_empty()) {
			int uidlen = MIN(p_name.length(), 16);
			for (int i = 0; i < uidlen; i++) {
				uidname = uidname + _hex_str(p_name[i]);
			}
		}
		js.uid = uidname;
		js.connected = true;
		int mapping = fallback_mapping;
		// Bypass the mapping system if the joypad's mapping is already handled by its driver
		// (for example, the SDL joypad driver).
		if (p_joypad_info.get("mapping_handled", false)) {
			js.is_known = true;
		} else {
			for (int i = 0; i < map_db.size(); i++) {
				if (js.uid == map_db[i].uid) {
					mapping = i;
					if (mapping != fallback_mapping) {
						js.is_known = true;
					}
					break;
				}
			}
		}
		// We don't want this setting to be exposed to the user, because it's not very useful outside of this method.
		js.info.erase("mapping_handled");

		_set_joypad_mapping(js, mapping);
	} else {
		js.connected = false;
		for (int i = 0; i < (int)JoyButton::MAX; i++) {
			JoyButton c = _combine_device((JoyButton)i, p_idx);
			joy_buttons_pressed.erase(c);
		}
		for (int i = 0; i < (int)JoyAxis::MAX; i++) {
			set_joy_axis(p_idx, (JoyAxis)i, 0.0f);
		}
		MotionInfo *motion = joy_motion.getptr(p_idx);
		if (motion != nullptr && motion->gamepad_motion != nullptr) {
			delete motion->gamepad_motion;
		}
		joy_motion.erase(p_idx);
		joy_touch.erase(p_idx);
	}
	joy_names[p_idx] = js;

	// Ensure this signal is emitted on the main thread, as some platforms (e.g. Linux) call this from a different thread.
	call_deferred("emit_signal", SNAME("joy_connection_changed"), p_idx, p_connected);
}

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: device layer - hosting accessors, funnel lifecycle slot, arrival stamping
KeshDeviceRegistry &Input::get_device_registry() {
	return device_registry;
}

void Input::on_joy_connection_changed(int p_idx, bool p_connected) {
	// Deferred slot of the thread-safe funnel, so main thread here; the
	// registry is only ever mutated from this lane.
	if (p_connected) {
		String pad_name;
		const Joypad *joy = joy_names.getptr(p_idx);
		if (joy != nullptr) {
			pad_name = joy->name;
		}
		Ref<KeshDeviceInstance> inst = device_registry.connect_device(p_idx, KeshDeviceType::GAMEPAD, pad_name, get_joy_guid(p_idx)); // the GUID is the hardware-stable identity the Last-Used history keys on
		if (inst.is_valid()) {
			emit_signal(KeshInputSignal::device_connected(), inst);
		}
	} else {
		Ref<KeshDeviceInstance> inst = device_registry.disconnect_device(p_idx);
		if (inst.is_valid()) {
			emit_signal(KeshInputSignal::device_disconnected(), inst);
		}
	}
}

void Input::stamp_game_device(const Ref<InputEvent> &p_event) {
	if (p_event.is_null()) {
		return;
	}
	const int raw = p_event->get_device();
	if (raw == InputEvent::DEVICE_ID_KEYBOARD || raw == InputEvent::DEVICE_ID_MOUSE || raw == InputEvent::DEVICE_ID_EMULATION) {
		// Keyboard/mouse (and mouse-derived emulated touch) arrive as ONE
		// composite instance id. Pad slots (0-15) already ARE registry ids;
		// everything else, -2 internal included, passes through untouched.
		p_event->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	}
}

Ref<KeshDeviceInstance> Input::get_device_instance(int p_id) const {
	return device_registry.find_instance(p_id);
}

Ref<KeshDeviceInstance> Input::get_keyboard_mouse_instance() const {
	return device_registry.get_keyboard_mouse();
}

TypedArray<KeshDeviceInstance> Input::get_connected_device_instances(KeshDeviceType p_device_type) const {
	TypedArray<KeshDeviceInstance> result;
	for (const Ref<KeshDeviceInstance> &inst : device_registry.get_connected_devices(p_device_type)) {
		result.push_back(inst);
	}
	return result;
}

KeshPlayer *Input::heard_seat(const Ref<InputEvent> &p_event) const {
	if (p_event.is_null()) {
		return nullptr;
	}
	const Ref<KeshGame> game = KeshGame::get_current(); // process law: hearing belongs to the seats, and the seats live in the Current Game
	if (game.is_null()) {
		return nullptr; // no Game, no seat
	}
	const int device = p_event->get_device();
	for (const Ref<KeshPlayer> &player : game->get_players()) {
		const Ref<KeshUser> user = player->get_user();
		if (user.is_null()) {
			continue; // an unseated Player holds no device
		}
		const Ref<KeshDeviceInstance> device_instance = user->get_input_device();
		if (device_instance.is_null() || device_instance->get_id() != device) {
			continue; // never dereference a null device: an active User is its seat's precondition
		}
		return player.ptr();
	}
	return nullptr;
}

bool Input::is_device_heard(const Ref<InputEvent> &p_event) const {
	return heard_seat(p_event) != nullptr;
}
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: action layer hosting and script slice
KeshActionRegistry &Input::get_action_registry() {
	return action_registry;
}

Ref<KeshInputAction> Input::get_action_instance(const StringName &p_name) const {
	return action_registry.find_action(p_name);
}

TypedArray<StringName> Input::get_registered_action_names() const {
	TypedArray<StringName> result;
	for (const StringName &name : action_registry.get_action_names()) {
		result.push_back(name);
	}
	return result;
}
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #InputDrag - BEGIN: the drag session repository lives beside the registries
KeshDragRepository &Input::get_drag_repository() {
	return drag_repository;
}
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: config layer hosting and script slice
KeshInputBindings &Input::get_input_bindings() {
	return input_bindings;
}

Ref<KeshActionList> Input::get_action_list(const StringName &p_name) const {
	return input_bindings.find_list_by_name(p_name);
}

TypedArray<KeshActionList> Input::get_registered_action_lists() const {
	TypedArray<KeshActionList> result;
	for (const Ref<KeshActionList> &list : input_bindings.get_registered_lists()) {
		result.push_back(list);
	}
	return result;
}

bool Input::register_action_list(const Ref<KeshActionList> &p_list) {
	String error;
	const bool registered = input_bindings.register_list(p_list, error);
	ERR_FAIL_COND_V_MSG(!registered, false, error);
	return true;
}

TypedArray<Dictionary> Input::get_action_bindings(const Ref<KeshActionList> &p_list, const StringName &p_action, int p_player_index) const {
	TypedArray<Dictionary> result;
	for (const KeshBindingConfig &config : input_bindings.get_bindings(p_list, p_action, p_player_index)) {
		result.push_back(KeshInputBindings::config_to_dict(config));
	}
	return result;
}

bool Input::is_action_binding_available(const Ref<KeshActionList> &p_list, const StringName &p_action, const Dictionary &p_config) const {
	KeshBindingConfig config;
	ERR_FAIL_COND_V_MSG(!KeshInputBindings::config_from_dict(p_config, config), false, "Cannot check a malformed binding config.");
	String error; // the query stays silent: the settings page owns what a rejection means
	return input_bindings.check_binding_unique(p_list, p_action, config, error);
}

void Input::add_action_binding(const Ref<KeshActionList> &p_list, const StringName &p_action, const Dictionary &p_config) {
	KeshBindingConfig config;
	ERR_FAIL_COND_MSG(!KeshInputBindings::config_from_dict(p_config, config), "Cannot add a malformed binding config.");
	input_bindings.add_binding(p_list, p_action, config);
	// Wake the tower hosts (same wake below for remove and restore): a
	// refused store rebuilds to the same tables anyway, so the wake is safe
	// whether or not the mutation landed.
	emit_signal(KeshInputSignal::input_bindings_changed());
}

void Input::remove_action_binding(const Ref<KeshActionList> &p_list, const StringName &p_action, const Dictionary &p_config) {
	KeshBindingConfig config;
	ERR_FAIL_COND_MSG(!KeshInputBindings::config_from_dict(p_config, config), "Cannot remove a malformed binding config.");
	input_bindings.remove_binding(p_list, p_action, config);
	emit_signal(KeshInputSignal::input_bindings_changed());
}

void Input::restore_action_binding_defaults(const Ref<KeshActionList> &p_list, const StringName &p_action, int p_player_index) {
	input_bindings.restore_binding_defaults(p_list, p_action, p_player_index);
	emit_signal(KeshInputSignal::input_bindings_changed());
}

void Input::restore_action_list_defaults(const Ref<KeshActionList> &p_list) {
	input_bindings.restore_list_defaults(p_list);
	emit_signal(KeshInputSignal::input_bindings_changed());
}
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #ConsumerLedger - BEGIN: global hook doors - the binding layer holds the one home of the hook seats; these doors only forward to it. The C++ doors take the bare interface; script eyes pass any Object through the resolver
namespace KeshInputHookDoorPrivate {
// The script hook-door gate, written once: resolve or refuse naming what was found.
KeshInputConsumer *resolve(Object *p_object, const char *p_method) {
	if (p_object == nullptr) {
		WARN_PRINT(vformat("Input.%s() refused: no Consumer given.", p_method));
		return nullptr;
	}
	KeshInputConsumer *consumer = KeshInputConsumer::resolve(p_object);
	if (consumer == nullptr) {
		WARN_PRINT(vformat("Input.%s() refused: '%s' does not implement the Consumer interface.", p_method, p_object->get_class()));
	}
	return consumer;
}
} // namespace KeshInputHookDoorPrivate

Ref<KeshInputRegistration> Input::add_pre_ui_hook(KeshInputConsumer *p_consumer, int p_priority) {
	return input_bindings.add_pre_ui_hook(p_consumer, p_priority);
}

Ref<KeshInputRegistration> Input::add_post_ui_hook(KeshInputConsumer *p_consumer, int p_priority) {
	return input_bindings.add_post_ui_hook(p_consumer, p_priority);
}

Ref<KeshInputRegistration> Input::add_post_game_hook(KeshInputConsumer *p_consumer, int p_priority) {
	return input_bindings.add_post_game_hook(p_consumer, p_priority);
}

Ref<KeshInputRegistration> Input::script_add_pre_ui_hook(Object *p_object, int p_priority) {
	KeshInputConsumer *consumer = KeshInputHookDoorPrivate::resolve(p_object, "add_pre_ui_hook");
	return consumer != nullptr ? add_pre_ui_hook(consumer, p_priority) : Ref<KeshInputRegistration>();
}

Ref<KeshInputRegistration> Input::script_add_post_ui_hook(Object *p_object, int p_priority) {
	KeshInputConsumer *consumer = KeshInputHookDoorPrivate::resolve(p_object, "add_post_ui_hook");
	return consumer != nullptr ? add_post_ui_hook(consumer, p_priority) : Ref<KeshInputRegistration>();
}

Ref<KeshInputRegistration> Input::script_add_post_game_hook(Object *p_object, int p_priority) {
	KeshInputConsumer *consumer = KeshInputHookDoorPrivate::resolve(p_object, "add_post_game_hook");
	return consumer != nullptr ? add_post_game_hook(consumer, p_priority) : Ref<KeshInputRegistration>();
}
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: script poll mirrors and the mid-pass query context
void Input::set_query_context(KeshPlayer *p_player, KeshActionStateTransaction *p_transaction) {
	// All-or-nothing: the value lanes deref the transaction whenever a Player is
	// pinned, so a half-set context is refused here rather than read downstream.
	ERR_FAIL_COND_MSG((p_player == nullptr) != (p_transaction == nullptr),
			"The Kesh query context sets a Player and its transaction together: pass both or neither.");
	query_player = p_player;
	query_transaction = p_transaction;
}

KeshPlayer *Input::get_query_player() const {
	return query_player;
}

KeshActionStateTransaction *Input::get_query_transaction() const {
	return query_transaction;
}

double Input::get_action_value(const StringName &p_action) const {
	if (query_player == nullptr) {
		ERR_PRINT(vformat("Input::get_action_value('%s'): no routing pass is resolving a Player, so no context answers the poll; NAN is returned and never a lying 0. Poll the Action through its KeshPlayer mirror.", String(p_action)));
		return NAN;
	}
	return query_player->get_pass_action_value(p_action, *query_transaction);
}

Vector2 Input::get_action_vector(const StringName &p_action) const {
	if (query_player == nullptr) {
		ERR_PRINT(vformat("Input::get_action_vector('%s'): no routing pass is resolving a Player, so no context answers the poll; NAN is returned and never a lying zero vector. Poll the Action through its KeshPlayer mirror.", String(p_action)));
		return Vector2(NAN, NAN);
	}
	return query_player->get_pass_action_vector(p_action, *query_transaction);
}

double Input::get_action_axis_value(const StringName &p_action, int p_axis) const {
	if (query_player == nullptr) {
		ERR_PRINT(vformat("Input::get_action_axis_value('%s', %d): no routing pass is resolving a Player, so no context answers the poll; NAN is returned and never a lying 0. Poll the Action through its KeshPlayer mirror.", String(p_action), p_axis));
		return NAN;
	}
	return query_player->get_pass_action_axis_value(p_action, p_axis, *query_transaction);
}
// @KESH_CHANGE - END

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: Central Dispatch - the Routing Sequence's one home: drain, door, global hooks, focus path, sweep, legs, barrier, Commit and broadcast run here as the pass's single body
bool Input::dispatch_routing_pass(const Ref<InputEvent> &p_event, Window *p_window) {
	ERR_FAIL_COND_V_MSG(p_event.is_null(), false, "Central Dispatch needs a real event to open a pass.");
	if (p_event->is_pass_head_run()) {
		return false; // event-object identity: one central pass per event. A stamped re-entry is
					  // a chain-fed arrival answered by the receiving tower's focus path, not a second pass.
	}
	p_event->set_pass_head_run(true);
	p_event->set_pass_carrier((p_window != nullptr) ? p_window->get_instance_id() : ObjectID());

	// @KESH_CHANGE [IMPROVEMENT] [Feature: drag session] #InputDrag: passes nest whenever in-pass law pushes an engine event (the drop's cursor refresh rides push_input back onto these lanes while the pass that triggered it is still on the stack). The enclosing sweep is the outer pass's live ledger - it is never freed by a nested head, and each nested pass retires its own ledger at its own tail, restoring the outer one to the global.
	KeshPassSweep *const enclosing_sweep = pass_sweep;
	const bool nested = ++pass_depth > 1;

	SceneTree *tree = (p_window != nullptr) ? p_window->get_tree() : SceneTree::get_singleton();
	if (tree == nullptr) {
		if (!nested) {
			memdelete(pass_sweep);
			pass_sweep = nullptr; // no tree and no outer pass: nothing to drain, no Director to ask, and the last event's sweep is retired
		}
		--pass_depth;
		return false;
	}

	// Dispatch resolves the carrier's pinned host first and the process Current Game otherwise; there is no fallback to lean on -
	// no Game means nothing drains, claims or sweeps, and the device-agnostic legs answer exactly as they do in a game.
	const Ref<KeshGame> game = (p_window != nullptr && p_window->get_host_game().is_valid()) ? p_window->get_host_game() : KeshGame::get_current();
	KeshInputBindingHolder *hooks = nullptr;
	if (game.is_valid()) {
		game->drain_pending_player_mutations(); // the drain's one home (start of the next pass): stacks, default edits, InputBindings edits, seat changes
		game->device_claim_step(p_event);  // the door's one home: once per event, before any hearing

		KeshInputBindings *const bindings = game->get_input_bindings();
		if (bindings != nullptr) {
			hooks = &bindings->get_input_registrations(); // the GLOBAL hook seats
			hooks->apply_pending();                        // registrations made mid-last-pass join the seats at the pass head
		}
	}

	if (!nested) {
		memdelete(pass_sweep); // the base pass retires the last pass's sweep at its head; a nested pass must never touch the outer ledger
	}
	KeshPassSweep *const sweep = memnew(KeshPassSweep);
	pass_sweep = sweep;

	// The global sweep: the seated Players are visited EXACTLY ONCE, whatever links or Windows exist - the device
	// filter replaces every hearing gate. Releases retire at once (nothing can swallow them); presses provision the
	// shared transaction until the Commit or the discard.
	const auto sweep_seats = [&]() {
		if (!game.is_valid()) {
			return;
		}
		const int device = p_event->get_device();
		for (const Ref<KeshPlayer> &player : game->get_players()) {
			const Ref<KeshUser> user = player->get_user();
			if (user.is_null()) {
				continue; // an unseated Player holds no device
			}
			const Ref<KeshDeviceInstance> device_instance = user->get_input_device();
			if (device_instance.is_null() || device_instance->get_id() != device) {
				continue; // the device filter: this seat does not answer to the arriving Index
			}
			p_event->set_routing_player(player.ptr());
			set_query_context(player.ptr(), &sweep->transaction); // the mid-pass query context rides the sweep
			for (const Ref<KeshActionEvent> &action_event : player->resolve_event(p_event, sweep->transaction)) {
				sweep->action_events.push_back(action_event);
			}
		}
	};

	// Nothing can swallow a release (Releases law): the release lane resolves
	// above every step that can halt, so a halt anywhere below still retires -
	// what a halt may take is the release's notification legs alone.
	const bool release_lane = KeshPlayer::carries_release(p_event);
	if (release_lane) {
		sweep_seats();
	}

	bool consumed = false;
	if (hooks != nullptr && hooks->dispatch_raw(KeshInputSeat::PRE_UI_HOOK, p_event, p_window)) {
		consumed = true; // a pre hook halted the event
	}
	if (!consumed && p_window != nullptr) {
		// The focus path rides the provided Window only; a null carrier skips exactly this step - synthetic input still
		// runs door, hooks and sweep. The Window Widget holding the window takes the input when one is seated; with
		// none, the Window's canvas - its Viewport-ness - is the chain's root, which is the same chain.
		KeshWindowWidget *widget = KeshWindowWidget::find_for(p_window);
		consumed = (widget != nullptr) ? widget->propagate_input(p_event) : p_window->routing_focus_path(p_event); // the hand-off is the Consumer verb
	}
	if (!consumed && hooks != nullptr && hooks->dispatch_raw(KeshInputSeat::POST_UI_HOOK, p_event, p_window)) {
		consumed = true; // a post hook halted the event
	}
	if (!consumed && !release_lane) {
		sweep_seats(); // the press lane resolves below the raw steps, where a halt provisions nothing
	}

// @KESH_CHANGE [DIVERGENCE] #ActionChain #ConsumerLedger - BEGIN: game-ness gates the notice, never the deactivation
	// Game notification is what the carrier tower's declaration gates: a plain tower resolves, claims and notifies UI like
	// everyone else, and Game mechanics answer only where its host stamped game-ness (game boot stamps its root).
	const bool game_legs_open = (p_window == nullptr) || p_window->is_game_viewport();
// @KESH_CHANGE - END

	if (!consumed) {
		// The UI notification loop: each UI|Both event is offered the hook
		// seats' consume_action verb until one halts (the seats are the
		// loop's only Consumers) - an answered event is marked processed, so
		// the game loop skips it. The loop rides the provided Window's UI lane:
		// no Window, no UI; ui_* stays the index-0 row set the sweep
		// resolved.
		struct OpenedSpan {
			Ref<KeshPlayer> player;
			StringName action;
		};
		Vector<OpenedSpan> opened_spans; // the records this pass opened: the barrier's discard takes them back with the transaction

		const bool ui_enabled = (p_window != nullptr) && (p_window->get_ui_input_mode() == Viewport::UI_INPUT_MODE_ENABLED);
		bool ui_responded = false;
		if (ui_enabled) {
			for (const Ref<KeshActionEvent> &action_event : sweep->action_events) {
				if (action_event->is_processed()) {
					continue;
				}
				const Ref<KeshInputAction> action = action_event->get_binding().action;
				const bool ui_eligible = action.is_valid() &&
						(action->get_filter() == KeshInputAction::Filter::UI || action->get_filter() == KeshInputAction::Filter::BOTH);
				if (!ui_eligible) {
					continue; // Filter is notification eligibility, never a halt
				}
				const Ref<KeshPlayer> owner = action_event->get_player();
				Ref<KeshActionContext> context;
				if (owner.is_valid()) {
					// several swept Players leave the last one pinned: re-pin so polls answer from this event's Player
					set_query_context(owner.ptr(), &sweep->transaction);
					// The context is never null on an Action delivery: it is where a Consumer writes for the system or for the links
					// later in the order, and its registration list is only the first thing it carries. A press opens the span's record
					// here so every leg hands out the same object; a retirement carries that record frozen - freezing at the door is
					// what stops a widget from enlisting for a callback on a span that is already ending.
					const StringName action_name = action_event->get_action_name();
					const bool opens_span = action_event->is_pressed() && !owner->is_activation_held(action_name);
					context = owner->open_activation_context(action_name, action_event->is_pressed());
					if (opens_span) {
						opened_spans.push_back(OpenedSpan { owner, action_name });
					}
				}
				// The legs, in the owner's order: hooks, the widget chain, the game. The chain is asked on the carrier tower, whose
				// focus owner is this event's Player's seat, and its halt is a consumption answer like any other leg's.
				const bool hook_answer = hooks->dispatch_action(KeshInputSeat::PRE_UI_HOOK, action_event, context);
				const bool chain_answer = (hook_answer || context.is_null()) ? false : p_window->routing_action_chain(action_event, context);
				const bool post_answer = (hook_answer || chain_answer) ? false : hooks->dispatch_action(KeshInputSeat::POST_UI_HOOK, action_event, context);
				if (hook_answer || chain_answer || post_answer) {
					ui_responded = true;
				}
			}
		}

		// The post-game hook barrier: only when no UI Consumer responded, it
		// may consume the raw event itself (the typing lane). Its halt is the
		// SOLE discard - the sweep's provisional activations die here, never
		// applied - and it consumes without Commit or game notification.
		// Committed retirements survive because releases are always immediate.
		if (!ui_responded && hooks != nullptr && hooks->dispatch_state(KeshInputSeat::POST_GAME_HOOK, p_event)) {
			sweep->discard();
			for (const OpenedSpan &opened : opened_spans) {
				opened.player->abandon_activation_context(opened.action); // the ledger rolls back with the transaction: a discarded activation opens no ledger
			}
			consumed = true;
		}

		if (!consumed) {
			sweep->commit(Engine::get_singleton()->get_frames_drawn()); // the one boundary, unconditional, all-or-nothing

			// The game notification broadcast: each Game|Both event reaches its
			// own Player's seats. A DISABLED seat's leg is skipped: its
			// events committed like everyone else's and nothing notifies it -
			// game-input disabling is the Player's own property, no Viewport
			// is consulted. game_legs_open is the tower's declaration, hoisted because the pass tail must read it too: a
			// towerless dispatch is the Frame Refresh pump's carrier form, the tick born of the resolved Game's own Players,
			// so no declaration exists to consult and the legs answer.
			if (game_legs_open) {
				for (const Ref<KeshActionEvent> &action_event : sweep->action_events) {
					if (!action_event->is_pressed()) {
						continue; // a Retirement closes its span at the pass tail, where no gate of this leg reaches it
					}
					if (action_event->is_processed()) {
						continue; // answered by the UI loop above
					}
					const Ref<KeshInputAction> action = action_event->get_binding().action;
					if (action.is_null()) {
						continue;
					}
					const KeshInputAction::Filter filter = action->get_filter();
					if (filter != KeshInputAction::Filter::GAME && filter != KeshInputAction::Filter::BOTH) {
						continue; // Filter is notification eligibility, never a halt
					}
					const Ref<KeshPlayer> player = action_event->get_player();
					if (player.is_valid() && !player->is_game_input_disabled()) {
						set_query_context(player.ptr(), &sweep->transaction); // broadcast polls answer from the announcing Player, never a sibling
						player->broadcast_notify(action_event); // shotgun broadcast; the holder already marked an answered event
					}
				}
			}
		}
	}

// @KESH_CHANGE [DIVERGENCE] #ActionChain #ConsumerLedger - BEGIN: a release always deactivates, so the span closes at the pass tail
	// Every Retirement this pass resolved ends its own Player's span here, where no notification gate reaches it: an answered
	// Retirement, a raw halt, a discarded transaction or a tower that declares no game withholds the GAME_BROADCAST notice,
	// never the deactivation. Each event carries the Player its device resolved on, so two Players holding one Action on
	// different devices never end each other's spans.
	for (const Ref<KeshActionEvent> &action_event : sweep->action_events) {
		if (action_event->is_pressed()) {
			continue; // presses open spans; only a release ends one
		}
		const Ref<KeshPlayer> player = action_event->get_player();
		if (player.is_null()) {
			continue;
		}
		const bool notice_allowed = !consumed && !action_event->is_processed() && game_legs_open && !player->is_game_input_disabled();
		set_query_context(player.ptr(), &sweep->transaction); // the drain polls this Player's state, never a sibling's
		player->close_activation(action_event, notice_allowed);
	}
// @KESH_CHANGE - END

	p_event->set_routing_player(nullptr);
	set_query_context(nullptr, nullptr); // the query context lives exactly as long as the pass

	const bool consumed_pass = consumed || !sweep->action_events.is_empty(); // even a no-op Action Event consumes, per Window

// @KESH_CHANGE [DIVERGENCE] [Feature: input answer] #InputAnswer - BEGIN: the pass owes an answer for every halt it reports - a hook or chain halt that named no acceptor (and the no-op consume of a resolved Action Event) is answered by the carrier tower; FIRST-WINS keeps any identity that already stamped
	if (consumed_pass && !p_event->is_consumed() && p_window != nullptr) {
		p_event->consume(p_window);
	}
// @KESH_CHANGE - END
	if (nested) {
		memdelete(pass_sweep); // this pass's ledger dies at its own tail (nothing below it reads it: the outer pass reads its own)
		pass_sweep = enclosing_sweep; // the outer pass resumes with its ledger intact
	}
	--pass_depth;
	return consumed_pass;
}
// @KESH_CHANGE - END

Vector3 Input::get_gravity() const {
	_THREAD_SAFE_METHOD_

#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!gravity_enabled) {
		WARN_PRINT_ONCE("`input_devices/sensors/enable_gravity` is not enabled in project settings.");
	}
#endif

	return gravity;
}

Vector3 Input::get_accelerometer() const {
	_THREAD_SAFE_METHOD_

#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!accelerometer_enabled) {
		WARN_PRINT_ONCE("`input_devices/sensors/enable_accelerometer` is not enabled in project settings.");
	}
#endif

	return accelerometer;
}

Vector3 Input::get_magnetometer() const {
	_THREAD_SAFE_METHOD_

#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!magnetometer_enabled) {
		WARN_PRINT_ONCE("`input_devices/sensors/enable_magnetometer` is not enabled in project settings.");
	}
#endif

	return magnetometer;
}

Vector3 Input::get_gyroscope() const {
	_THREAD_SAFE_METHOD_

#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!gyroscope_enabled) {
		WARN_PRINT_ONCE("`input_devices/sensors/enable_gyroscope` is not enabled in project settings.");
	}
#endif

	return gyroscope;
}

Quaternion Input::get_device_orientation() const {
	_THREAD_SAFE_METHOD_

#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!device_orientation_enabled) {
		WARN_PRINT_ONCE("`input_devices/sensors/enable_device_orientation` is not enabled in project settings.");
	}
#endif

	return device_orientation;
}

Vector2 Input::get_joy_touchpad_finger_position(int p_device, int p_finger, int p_touchpad) const {
	_THREAD_SAFE_METHOD_
	const TouchpadInfo *touch = joy_touch.getptr(p_device);
	if (touch == nullptr) {
		return Vector2(-1, -1);
	}

	uint16_t index = p_finger | (p_touchpad << 8);
	const TouchpadFingerInfo *finger_info = touch->finger_info.getptr(index);
	if (finger_info == nullptr) {
		return Vector2(-1, -1);
	}

	return finger_info->position;
}

float Input::get_joy_touchpad_finger_pressure(int p_device, int p_finger, int p_touchpad) const {
	_THREAD_SAFE_METHOD_
	const TouchpadInfo *touch = joy_touch.getptr(p_device);
	if (touch == nullptr) {
		return -1.0f;
	}

	uint16_t index = p_finger | (p_touchpad << 8);
	const TouchpadFingerInfo *finger_info = touch->finger_info.getptr(index);
	if (finger_info == nullptr) {
		return -1.0f;
	}

	return finger_info->pressure;
}

PackedInt32Array Input::get_joy_touchpad_fingers(int p_device, int p_touchpad) const {
	_THREAD_SAFE_METHOD_
	const TouchpadInfo *touch = joy_touch.getptr(p_device);
	if (touch == nullptr) {
		return PackedInt32Array();
	}

	PackedInt32Array result;
	for (const KeyValue<uint16_t, TouchpadFingerInfo> &index : touch->finger_info) {
		int touchpad = index.key >> 8;
		if (touchpad == p_touchpad) {
			result.append(index.key & 0xFF);
		}
	}
	return result;
}

int Input::get_joy_num_touchpads(int p_device) const {
	_THREAD_SAFE_METHOD_
	const TouchpadInfo *touch = joy_touch.getptr(p_device);
	if (touch == nullptr) {
		return 0;
	}
	return touch->num_touchpads;
}

void Input::_parse_input_event_impl(const Ref<InputEvent> &p_event, bool p_is_emulated) {
	// This function does the final delivery of the input event to user land.
	// Regardless where the event came from originally, this has to happen on the main thread.
	DEV_ASSERT(Thread::get_caller_id() == Thread::get_main_id());

	// Notes on mouse-touch emulation:
	// - Emulated mouse events are parsed, that is, re-routed to this method, so they make the same effects
	//   as true mouse events. The only difference is the situation is flagged as emulated so they are not
	//   emulated back to touch events in an endless loop.
	// - Emulated touch events are handed right to the main loop (i.e., the SceneTree) because they don't
	//   require additional handling by this class.

	Ref<InputEventKey> k = p_event;
	if (k.is_valid() && !k->is_echo() && k->get_keycode() != Key::NONE) {
		if (k->is_pressed()) {
			keys_pressed.insert(k->get_keycode());
		} else {
			keys_pressed.erase(k->get_keycode());
		}
	}
	if (k.is_valid() && !k->is_echo() && k->get_physical_keycode() != Key::NONE) {
		if (k->is_pressed()) {
			physical_keys_pressed.insert(k->get_physical_keycode());
		} else {
			physical_keys_pressed.erase(k->get_physical_keycode());
		}
	}
	if (k.is_valid() && !k->is_echo() && k->get_key_label() != Key::NONE) {
		if (k->is_pressed()) {
			key_label_pressed.insert(k->get_key_label());
		} else {
			key_label_pressed.erase(k->get_key_label());
		}
	}

	Ref<InputEventMouseButton> mb = p_event;

	if (mb.is_valid()) {
		if (mb->is_pressed()) {
			mouse_button_mask.set_flag(mouse_button_to_mask(mb->get_button_index()));
		} else {
			mouse_button_mask.clear_flag(mouse_button_to_mask(mb->get_button_index()));
		}

		Point2 pos = mb->get_global_position();
		if (mouse_pos != pos) {
			set_mouse_position(pos);
		}

		if (event_dispatch_function && emulate_touch_from_mouse && !p_is_emulated && mb->get_button_index() == MouseButton::LEFT) {
			Ref<InputEventScreenTouch> touch_event;
			touch_event.instantiate();
			touch_event->set_pressed(mb->is_pressed());
			touch_event->set_canceled(mb->is_canceled());
			touch_event->set_position(mb->get_position());
			touch_event->set_double_tap(mb->is_double_click());
			touch_event->set_window_id(mb->get_window_id());
			touch_event->set_device(InputEvent::DEVICE_ID_EMULATION);
			_THREAD_SAFE_UNLOCK_
			event_dispatch_function(touch_event);
			_THREAD_SAFE_LOCK_
		}
	}

	Ref<InputEventMouseMotion> mm = p_event;

	if (mm.is_valid()) {
		Point2 position = mm->get_global_position();
		if (mouse_pos != position) {
			set_mouse_position(position);
		}
		Vector2 relative = mm->get_relative();
		Vector2 screen_relative = mm->get_relative_screen_position();
		mouse_velocity_track.update(relative, screen_relative);

		if (event_dispatch_function && emulate_touch_from_mouse && !p_is_emulated && mm->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
			Ref<InputEventScreenDrag> drag_event;
			drag_event.instantiate();

			drag_event->set_position(position);
			drag_event->set_relative(relative);
			drag_event->set_relative_screen_position(screen_relative);
			drag_event->set_tilt(mm->get_tilt());
			drag_event->set_pen_inverted(mm->get_pen_inverted());
			drag_event->set_pressure(mm->get_pressure());
			drag_event->set_window_id(mm->get_window_id());
			drag_event->set_velocity(get_last_mouse_velocity());
			drag_event->set_screen_velocity(get_last_mouse_screen_velocity());
			drag_event->set_device(InputEvent::DEVICE_ID_EMULATION);

			_THREAD_SAFE_UNLOCK_
			event_dispatch_function(drag_event);
			_THREAD_SAFE_LOCK_
		}
	}

	Ref<InputEventScreenTouch> st = p_event;

	if (st.is_valid()) {
		if (st->is_pressed()) {
			VelocityTrack &track = touch_velocity_track[st->get_index()];
			track.reset();
		} else {
			// Since a pointer index may not occur again (OSs may or may not reuse them),
			// imperatively remove it from the map to keep no fossil entries in it
			touch_velocity_track.erase(st->get_index());
		}

		if (emulate_mouse_from_touch) {
			bool translate = false;
			if (st->is_pressed()) {
				if (mouse_from_touch_index == -1) {
					translate = true;
					mouse_from_touch_index = st->get_index();
				}
			} else {
				if (st->get_index() == mouse_from_touch_index) {
					translate = true;
					mouse_from_touch_index = -1;
				}
			}

			if (translate) {
				Ref<InputEventMouseButton> button_event;
				button_event.instantiate();

				button_event->set_device(InputEvent::DEVICE_ID_EMULATION);
				button_event->set_position(st->get_position());
				button_event->set_global_position(st->get_position());
				button_event->set_pressed(st->is_pressed());
				button_event->set_canceled(st->is_canceled());
				button_event->set_button_index(MouseButton::LEFT);
				button_event->set_double_click(st->is_double_tap());
				button_event->set_window_id(st->get_window_id());

				BitField<MouseButtonMask> ev_bm = mouse_button_mask;
				if (st->is_pressed()) {
					ev_bm.set_flag(MouseButtonMask::LEFT);
				} else {
					ev_bm.clear_flag(MouseButtonMask::LEFT);
				}
				button_event->set_button_mask(ev_bm);

				_parse_input_event_impl(button_event, true);
			}
		}
	}

	Ref<InputEventScreenDrag> sd = p_event;

	if (sd.is_valid()) {
		VelocityTrack &track = touch_velocity_track[sd->get_index()];
		track.update(sd->get_relative(), sd->get_relative_screen_position());
		sd->set_velocity(track.velocity);
		sd->set_screen_velocity(track.screen_velocity);

		if (emulate_mouse_from_touch && sd->get_index() == mouse_from_touch_index) {
			Ref<InputEventMouseMotion> motion_event;
			motion_event.instantiate();

			motion_event->set_device(InputEvent::DEVICE_ID_EMULATION);
			motion_event->set_tilt(sd->get_tilt());
			motion_event->set_pen_inverted(sd->get_pen_inverted());
			motion_event->set_pressure(sd->get_pressure());
			motion_event->set_position(sd->get_position());
			motion_event->set_global_position(sd->get_position());
			motion_event->set_relative(sd->get_relative());
			motion_event->set_relative_screen_position(sd->get_relative_screen_position());
			motion_event->set_velocity(sd->get_velocity());
			motion_event->set_screen_velocity(sd->get_screen_velocity());
			motion_event->set_button_mask(mouse_button_mask);
			motion_event->set_window_id(sd->get_window_id());

			_parse_input_event_impl(motion_event, true);
		}
	}

	Ref<InputEventJoypadButton> jb = p_event;

	if (jb.is_valid()) {
		JoyButton c = _combine_device(jb->get_button_index(), jb->get_device());

		if (jb->is_pressed()) {
			joy_buttons_pressed.insert(c);
		} else {
			joy_buttons_pressed.erase(c);
		}
	}

	Ref<InputEventJoypadMotion> jm = p_event;

	if (jm.is_valid()) {
		set_joy_axis(jm->get_device(), jm->get_axis(), jm->get_axis_value());
	}

	Ref<InputEventGesture> ge = p_event;

	if (ge.is_valid()) {
		if (event_dispatch_function) {
			_THREAD_SAFE_UNLOCK_
			event_dispatch_function(ge);
			_THREAD_SAFE_LOCK_
		}
	}

	for (const KeyValue<StringName, InputMap::Action> &E : InputMap::get_singleton()->get_action_map()) {
		const int event_index = InputMap::get_singleton()->event_get_index(p_event, E.key);
		if (event_index == -1) {
			continue;
		}
		ERR_FAIL_COND_MSG(event_index >= (int)MAX_EVENT, vformat("Input singleton does not support more than %d events assigned to an action.", MAX_EVENT));

		int device_id = p_event->get_device();
		bool is_pressed = p_event->is_action_pressed(E.key, true);
		ActionState &action_state = action_states[E.key];

		// Update the action's per-device state.
		ActionState::DeviceState &device_state = action_state.device_states[device_id];
		device_state.pressed[event_index] = is_pressed;
		device_state.strength[event_index] = p_event->get_action_strength(E.key);
		device_state.raw_strength[event_index] = p_event->get_action_raw_strength(E.key);
		device_state.event_type[event_index] = p_event->get_type();

		// Update the action's global state and cache.
		if (!is_pressed) {
			action_state.api_pressed = false; // Always release the event from action_press() method.
			action_state.api_strength = 0.0;
		}
		action_state.exact = InputMap::get_singleton()->event_is_action(p_event, E.key, true);

		bool was_pressed = action_state.cache.pressed;
		_update_action_cache(E.key, action_state);
		// As input may come in part way through a physics tick, the earliest we can react to it is the next physics tick.
		if (action_state.cache.pressed && !was_pressed) {
			action_state.pressed_event_id = p_event->get_instance_id();
			action_state.pressed_physics_frame = Engine::get_singleton()->get_physics_frames() + 1;
			action_state.pressed_process_frame = Engine::get_singleton()->get_process_frames();
		}
		if (!action_state.cache.pressed && was_pressed) {
			action_state.released_event_id = p_event->get_instance_id();
			action_state.released_physics_frame = Engine::get_singleton()->get_physics_frames() + 1;
			action_state.released_process_frame = Engine::get_singleton()->get_process_frames();
		}
	}

	if (event_dispatch_function) {
		_THREAD_SAFE_UNLOCK_
		event_dispatch_function(p_event);
		_THREAD_SAFE_LOCK_
	}
}

void Input::set_joy_axis(int p_device, JoyAxis p_axis, float p_value) {
	_THREAD_SAFE_METHOD_
	JoyAxis c = _combine_device(p_axis, p_device);
	_joy_axis[c] = p_value;
}

void Input::set_joy_features(int p_device, JoypadFeatures *p_features) {
	Joypad *joypad = joy_names.getptr(p_device);
	if (!joypad) {
		return;
	}
	joypad->features = p_features;
	_update_joypad_features(p_device);
}

void Input::set_joy_light(int p_device, const Color &p_color) {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return;
	}

	Joypad *joypad = joy_names.getptr(p_device);
	if (!joypad || !joypad->has_light || joypad->features == nullptr) {
		return;
	}
	Color linear = p_color.srgb_to_linear();
	joypad->features->set_joy_light(linear);
}

bool Input::has_joy_light(int p_device) const {
	const Joypad *joypad = joy_names.getptr(p_device);
	return joypad && joypad->has_light;
}

Vector3 Input::get_joy_accelerometer(int p_device) const {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return Vector3();
	}

	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return Vector3();
	}

	float joy_acceleration_data[3];
	motion->gamepad_motion->GetProcessedAcceleration(joy_acceleration_data[0], joy_acceleration_data[1], joy_acceleration_data[2]);
	Vector3 joy_acceleration(joy_acceleration_data[0], joy_acceleration_data[1], joy_acceleration_data[2]);

	float joy_gravity_data[3];
	motion->gamepad_motion->GetGravity(joy_gravity_data[0], joy_gravity_data[1], joy_gravity_data[2]);
	Vector3 joy_gravity(joy_gravity_data[0], joy_gravity_data[1], joy_gravity_data[2]);

	return (-joy_acceleration + joy_gravity) * STANDARD_GRAVITY;
}

Vector3 Input::get_joy_gravity(int p_device) const {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return Vector3();
	}

	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return Vector3();
	}

	float joy_gravity_data[3];
	motion->gamepad_motion->GetGravity(joy_gravity_data[0], joy_gravity_data[1], joy_gravity_data[2]);
	Vector3 joy_gravity(joy_gravity_data[0], joy_gravity_data[1], joy_gravity_data[2]);

	return joy_gravity.normalized() * STANDARD_GRAVITY;
}

Vector3 Input::get_joy_gyroscope(int p_device) const {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return Vector3();
	}

	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return Vector3();
	}

	float joy_gyro_data[3];
	motion->gamepad_motion->GetCalibratedGyro(joy_gyro_data[0], joy_gyro_data[1], joy_gyro_data[2]);
	Vector3 joy_gyro(joy_gyro_data[0], joy_gyro_data[1], joy_gyro_data[2]);

	return joy_gyro * M_PI / 180.0;
}

void Input::set_joy_motion_sensors_enabled(int p_device, bool p_enable) {
	_THREAD_SAFE_METHOD_
	Joypad *joypad = joy_names.getptr(p_device);
	if (joypad == nullptr || joypad->features == nullptr) {
		return;
	}
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}
	joypad->features->set_joy_motion_sensors_enabled(p_enable);
	motion->sensors_enabled = p_enable;
}

bool Input::is_joy_motion_sensors_enabled(int p_device) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(p_device);
	return motion != nullptr && motion->sensors_enabled;
}

bool Input::has_joy_motion_sensors(int p_device) const {
	_THREAD_SAFE_METHOD_
	return joy_motion.has(p_device);
}

float Input::get_joy_motion_sensors_rate(int p_device) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return 0.0f;
	}
	return motion->sensor_data_rate;
}

void Input::start_joy_motion_sensors_calibration(int p_device) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	ERR_FAIL_COND_MSG(!motion->sensors_enabled, "Motion sensors are not enabled on the joypad.");
	ERR_FAIL_COND_MSG(motion->calibrating, "Calibration already in progress.");

	motion->gamepad_motion->ResetContinuousCalibration();
	motion->gamepad_motion->StartContinuousCalibration();

	motion->calibrating = true;
	motion->calibrated = false;
}

void Input::stop_joy_motion_sensors_calibration(int p_device) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	ERR_FAIL_COND_MSG(!motion->sensors_enabled, "Motion sensors are not enabled on the joypad.");
	ERR_FAIL_COND_MSG(!motion->calibrating, "Calibration hasn't been started.");

	motion->gamepad_motion->PauseContinuousCalibration();

	motion->calibrating = false;
	motion->calibrated = true;
}

void Input::clear_joy_motion_sensors_calibration(int p_device) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	// Calibration might be in progress and the developer or the user might want to reset it,
	// so no need to stop the calibration.

	motion->gamepad_motion->ResetContinuousCalibration();
}

Dictionary Input::get_joy_motion_sensors_calibration(int p_device) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return Dictionary();
	}

	if (!motion->calibrated) {
		return Dictionary();
	}

	float joy_gyro_offset_data[3];
	motion->gamepad_motion->GetCalibrationOffset(joy_gyro_offset_data[0], joy_gyro_offset_data[1], joy_gyro_offset_data[2]);
	Vector3 joy_gyro_offset(joy_gyro_offset_data[0], joy_gyro_offset_data[1], joy_gyro_offset_data[2]);

	Dictionary result;
	result["gyroscope_offset"] = joy_gyro_offset * M_PI / 180.0;
	return result;
}

void Input::set_joy_motion_sensors_calibration(int p_device, const Dictionary &p_calibration_info) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	ERR_FAIL_COND_MSG(motion->calibrating, "Calibration is currently in progress.");

	Vector3 gyro_offset = p_calibration_info.get("gyroscope_offset", Vector3()).operator Vector3() * 180.0 / M_PI;

	motion->gamepad_motion->SetCalibrationOffset(gyro_offset.x, gyro_offset.y, gyro_offset.z, 1);
	motion->calibrating = false;
	motion->calibrated = true;
}

bool Input::is_joy_motion_sensors_calibrating(int p_device) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return false;
	}
	return motion->calibrating;
}

bool Input::is_joy_motion_sensors_calibrated(int p_device) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return false;
	}
	return motion->calibrated;
}

void Input::set_joy_motion_sensors_auto_calibration_enabled(int p_device, bool p_enable) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	motion->auto_calibration_enabled = p_enable;
	motion->gamepad_motion->SetCalibrationMode(p_enable ? CALIBRATION_MODE_AUTO : CALIBRATION_MODE_MANUAL);
}

bool Input::is_joy_motion_sensors_auto_calibration_enabled(int p_device) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(p_device);
	return motion != nullptr && motion->auto_calibration_enabled;
}

void Input::set_joy_motion_sensors_rate(int p_device, float p_rate) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	motion->sensor_data_rate = p_rate;
}

void Input::start_joy_vibration(int p_device, float p_weak_magnitude, float p_strong_magnitude, float p_duration) {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return;
	}

	if (p_weak_magnitude < 0.f || p_weak_magnitude > 1.f || p_strong_magnitude < 0.f || p_strong_magnitude > 1.f) {
		return;
	}
	VibrationInfo vibration;
	vibration.weak_magnitude = p_weak_magnitude;
	vibration.strong_magnitude = p_strong_magnitude;
	vibration.duration = p_duration;
	vibration.timestamp = OS::get_singleton()->get_ticks_usec();
	joy_vibration[p_device] = vibration;
}

void Input::stop_joy_vibration(int p_device) {
	_THREAD_SAFE_METHOD_
	VibrationInfo vibration;
	vibration.weak_magnitude = 0;
	vibration.strong_magnitude = 0;
	vibration.duration = 0;
	vibration.timestamp = OS::get_singleton()->get_ticks_usec();
	joy_vibration[p_device] = vibration;
}

void Input::vibrate_handheld(int p_duration_ms, float p_amplitude) {
	OS::get_singleton()->vibrate_handheld(p_duration_ms, p_amplitude);
}

void Input::set_ignore_joypad_on_unfocused_application(bool p_ignore) {
	ignore_joypad_on_unfocused_application = p_ignore;
	if (_should_ignore_joypad_events()) {
		release_pressed_events();
	}
}

bool Input::is_ignoring_joypad_on_unfocused_application() const {
	return ignore_joypad_on_unfocused_application;
}

void Input::set_gravity(const Vector3 &p_gravity) {
	_THREAD_SAFE_METHOD_

	gravity = p_gravity;
}

void Input::set_accelerometer(const Vector3 &p_accel) {
	_THREAD_SAFE_METHOD_

	accelerometer = p_accel;
}

void Input::set_magnetometer(const Vector3 &p_magnetometer) {
	_THREAD_SAFE_METHOD_

	magnetometer = p_magnetometer;
}

void Input::set_gyroscope(const Vector3 &p_gyroscope) {
	_THREAD_SAFE_METHOD_

	gyroscope = p_gyroscope;
}

void Input::set_device_orientation(const Quaternion &p_orientation) {
	_THREAD_SAFE_METHOD_

	device_orientation = p_orientation;
}

void Input::set_mouse_position(const Point2 &p_posf) {
	mouse_pos = p_posf;
}

Point2 Input::get_mouse_position() const {
	return mouse_pos;
}

Point2 Input::get_last_mouse_velocity() {
	mouse_velocity_track.update(Vector2(), Vector2());
	return mouse_velocity_track.velocity;
}

Point2 Input::get_last_mouse_screen_velocity() {
	mouse_velocity_track.update(Vector2(), Vector2());
	return mouse_velocity_track.screen_velocity;
}

BitField<MouseButtonMask> Input::get_mouse_button_mask() const {
	return mouse_button_mask; // do not trust OS implementation, should remove it - OS::get_singleton()->get_mouse_button_state();
}

void Input::warp_mouse(const Vector2 &p_position) {
	warp_mouse_func(p_position);
}

Point2 Input::warp_mouse_motion(const Ref<InputEventMouseMotion> &p_motion, const Rect2 &p_rect) {
	// The relative distance reported for the next event after a warp is in the boundaries of the
	// size of the rect on that axis, but it may be greater, in which case there's no problem as fmod()
	// will warp it, but if the pointer has moved in the opposite direction between the pointer relocation
	// and the subsequent event, the reported relative distance will be less than the size of the rect
	// and thus fmod() will be disabled for handling the situation.
	// And due to this mouse warping mechanism being stateless, we need to apply some heuristics to
	// detect the warp: if the relative distance is greater than the half of the size of the relevant rect
	// (checked per each axis), it will be considered as the consequence of a former pointer warp.

	const Point2 rel_sign(p_motion->get_relative().x >= 0.0f ? 1 : -1, p_motion->get_relative().y >= 0.0 ? 1 : -1);
	const Size2 warp_margin = p_rect.size * 0.5f;
	const Point2 rel_warped(
			Math::fmod(p_motion->get_relative().x + rel_sign.x * warp_margin.x, p_rect.size.x) - rel_sign.x * warp_margin.x,
			Math::fmod(p_motion->get_relative().y + rel_sign.y * warp_margin.y, p_rect.size.y) - rel_sign.y * warp_margin.y);

	const Point2 pos_local = p_motion->get_global_position() - p_rect.position;
	const Point2 pos_warped(Math::fposmod(pos_local.x, p_rect.size.x), Math::fposmod(pos_local.y, p_rect.size.y));
	if (pos_warped != pos_local) {
		warp_mouse(pos_warped + p_rect.position);
	}

	return rel_warped;
}

void Input::action_press(const StringName &p_action, float p_strength) {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: a mid-pass write to the global map is the split-brain; the write is dropped (Action State is written by Resolution and Injection only)
	if (query_player != nullptr) {
		_kesh_report_dropped_action_write();
		return;
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_MSG(!InputMap::get_singleton()->has_action(p_action), InputMap::get_singleton()->suggest_actions(p_action));

	// Create or retrieve existing action.
	ActionState &action_state = action_states[p_action];

	// As input may come in part way through a physics tick, the earliest we can react to it is the next physics tick.
	if (!action_state.cache.pressed) {
		action_state.pressed_event_id = ObjectID();
		action_state.pressed_physics_frame = Engine::get_singleton()->get_physics_frames() + 1;
		action_state.pressed_process_frame = Engine::get_singleton()->get_process_frames();
	}
	action_state.exact = true;
	action_state.api_pressed = true;
	action_state.api_strength = CLAMP(p_strength, 0.0f, 1.0f);
	_update_action_cache(p_action, action_state);
}

void Input::action_release(const StringName &p_action) {
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input #D4 - BEGIN: a mid-pass write to the global map is the split-brain; the write is dropped (Action State is written by Resolution and Injection only)
	if (query_player != nullptr) {
		_kesh_report_dropped_action_write();
		return;
	}
// @KESH_CHANGE - END
	ERR_FAIL_COND_MSG(!InputMap::get_singleton()->has_action(p_action), InputMap::get_singleton()->suggest_actions(p_action));

	// Create or retrieve existing action.
	ActionState &action_state = action_states[p_action];
	action_state.cache.pressed = false;
	action_state.cache.strength = 0.0;
	action_state.cache.raw_strength = 0.0;
	// As input may come in part way through a physics tick, the earliest we can react to it is the next physics tick.
	action_state.released_event_id = ObjectID();
	action_state.released_physics_frame = Engine::get_singleton()->get_physics_frames() + 1;
	action_state.released_process_frame = Engine::get_singleton()->get_process_frames();
	action_state.device_states.clear();
	action_state.exact = true;
	action_state.api_pressed = false;
	action_state.api_strength = 0.0;
}

void Input::set_emulate_touch_from_mouse(bool p_emulate) {
	emulate_touch_from_mouse = p_emulate;
}

bool Input::is_emulating_touch_from_mouse() const {
	return emulate_touch_from_mouse;
}

// Calling this whenever the game window is focused helps unsticking the "touch mouse"
// if the OS or its abstraction class hasn't properly reported that touch pointers raised
void Input::ensure_touch_mouse_raised() {
	_THREAD_SAFE_METHOD_
	if (mouse_from_touch_index != -1) {
		mouse_from_touch_index = -1;

		Ref<InputEventMouseButton> button_event;
		button_event.instantiate();

		button_event->set_device(InputEvent::DEVICE_ID_EMULATION);
		button_event->set_position(mouse_pos);
		button_event->set_global_position(mouse_pos);
		button_event->set_pressed(false);
		button_event->set_button_index(MouseButton::LEFT);
		BitField<MouseButtonMask> ev_bm = mouse_button_mask;
		ev_bm.clear_flag(MouseButtonMask::LEFT);
		button_event->set_button_mask(ev_bm);

		_parse_input_event_impl(button_event, true);
	}
}

void Input::set_emulate_mouse_from_touch(bool p_emulate) {
	emulate_mouse_from_touch = p_emulate;
}

bool Input::is_emulating_mouse_from_touch() const {
	return emulate_mouse_from_touch;
}

Input::CursorShape Input::get_default_cursor_shape() const {
	return default_shape;
}

void Input::set_default_cursor_shape(CursorShape p_shape) {
	if (default_shape == p_shape) {
		return;
	}

	default_shape = p_shape;
// @KESH_CHANGE [DIVERGENCE] [Feature: input mouse lane] #InputMouse - BEGIN: upstream's comment named its removed dispatch monolith; this names today's real setters
	// The hover state is kept by Viewport::_update_mouse_over; cursor-shape
	// resolution returns with the mouse lane rebuild. To instantly see a
	// change in the viewport, we trigger a mouse motion event.
// @KESH_CHANGE - END
	Ref<InputEventMouseMotion> mm;
	mm.instantiate();
	mm->set_position(mouse_pos);
	mm->set_global_position(mouse_pos);
	mm->set_device(InputEvent::DEVICE_ID_INTERNAL);
	parse_input_event(mm);
}

Input::CursorShape Input::get_current_cursor_shape() const {
	return get_current_cursor_shape_func();
}

void Input::set_custom_mouse_cursor(const Ref<Resource> &p_cursor, CursorShape p_shape, const Vector2 &p_hotspot) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	ERR_FAIL_INDEX(p_shape, CursorShape::CURSOR_MAX);

	set_custom_mouse_cursor_func(p_cursor, p_shape, p_hotspot);
}

void Input::parse_input_event(RequiredParam<InputEvent> p_event) {
	_THREAD_SAFE_METHOD_

	EXTRACT_PARAM_OR_FAIL(event, p_event);

#ifdef DEBUG_ENABLED
	uint64_t curr_frame = Engine::get_singleton()->get_process_frames();
	if (curr_frame != last_parsed_frame) {
		frame_parsed_events.clear();
		last_parsed_frame = curr_frame;
		frame_parsed_events.insert(event);
	} else if (frame_parsed_events.has(event)) {
		// It would be technically safe to send the same event in cases such as:
		// - After an explicit flush.
		// - In platforms using buffering when agile flushing is enabled, after one of the mid-frame flushes.
		// - If platform doesn't use buffering and event accumulation is disabled.
		// - If platform doesn't use buffering and the event type is not accumulable.
		// However, it wouldn't be reasonable to ask users to remember the full ruleset and be aware at all times
		// of the possibilities of the target platform, project settings and engine internals, which may change
		// without prior notice.
		// Therefore, the guideline is, "don't send the same event object more than once per frame".
		WARN_PRINT_ONCE(
				"An input event object is being parsed more than once in the same frame, which is unsafe.\n"
				"If you are generating events in a script, you have to instantiate a new event instead of sending the same one more than once, unless the original one was sent on an earlier frame.\n"
				"You can call duplicate() on the event to get a new instance with identical values.");
	} else {
		frame_parsed_events.insert(event);
	}
#endif

	if (use_accumulated_input) {
		if (buffered_events.is_empty() || !buffered_events.back()->get()->accumulate(event)) {
			buffered_events.push_back(event);
		}
	} else if (agile_input_event_flushing) {
		buffered_events.push_back(event);
	} else {
		_parse_input_event_impl(event, false);
	}
}

#ifdef DEBUG_ENABLED
void Input::flush_frame_parsed_events() {
	_THREAD_SAFE_METHOD_

	frame_parsed_events.clear();
}
#endif

void Input::flush_buffered_events() {
	_THREAD_SAFE_METHOD_

	while (buffered_events.front()) {
		// The final delivery of the input event involves releasing the lock.
		// While the lock is released, another thread may lock it and add new events to the back.
		// Therefore, we get each event and pop it while we still have the lock,
		// to ensure the list is in a consistent state.
		List<Ref<InputEvent>>::Element *E = buffered_events.front();
		Ref<InputEvent> e = E->get();
		buffered_events.pop_front();

		_parse_input_event_impl(e, false);
	}
}

bool Input::is_agile_input_event_flushing() {
	return agile_input_event_flushing;
}

void Input::set_agile_input_event_flushing(bool p_enable) {
	agile_input_event_flushing = p_enable;
}

void Input::set_use_accumulated_input(bool p_enable) {
	use_accumulated_input = p_enable;
}

bool Input::is_using_accumulated_input() {
	return use_accumulated_input;
}

void Input::release_pressed_events() {
	// Don't release the events if the application (or the window it's embedded in) is still focused.
	if (application_focused || embedder_focused) {
		return;
	}

	flush_buffered_events(); // this is needed to release actions strengths

	keys_pressed.clear();
	physical_keys_pressed.clear();
	key_label_pressed.clear();
	if (ignore_joypad_on_unfocused_application) {
		joy_buttons_pressed.clear();
		_joy_axis.clear();

		for (KeyValue<StringName, Input::ActionState> &E : action_states) {
			if (E.value.cache.pressed) {
				action_release(E.key);
			}
		}

		for (int device : get_connected_joypads()) {
			stop_joy_vibration(device);

			TouchpadInfo &touch = joy_touch[device];
			touch.finger_info.clear();
		}
	} else {
		for (KeyValue<StringName, Input::ActionState> &E : action_states) {
			if (E.value.cache.pressed) {
				bool is_only_joypad_pressed = true;
				int max_event = InputMap::get_singleton()->action_get_events(E.key)->size() + 1; // +1 comes from InputEventAction.

				for (const KeyValue<int, ActionState::DeviceState> &kv : E.value.device_states) {
					const ActionState::DeviceState &device_state = kv.value;
					for (int i = 0; i < max_event; i++) {
						if (device_state.event_type[i] != InputEventType::JOY_MOTION && device_state.event_type[i] != InputEventType::JOY_BUTTON && device_state.strength[i] > 0.0f) {
							is_only_joypad_pressed = false;
							action_release(E.key);
							break;
						}
					}
					if (!is_only_joypad_pressed) {
						break;
					}
				}
			}
		}
	}
}

void Input::set_event_dispatch_function(EventDispatchFunc p_function) {
	event_dispatch_function = p_function;
}

void Input::joy_button(int p_device, JoyButton p_button, bool p_pressed) {
	_THREAD_SAFE_METHOD_;

	if (_should_ignore_joypad_events()) {
		return;
	}

	Joypad &joy = joy_names[p_device];
	ERR_FAIL_INDEX((int)p_button, (int)JoyButton::MAX);

	if (joy.last_buttons[(size_t)p_button] == p_pressed) {
		return;
	}
	joy.last_buttons[(size_t)p_button] = p_pressed;
	if (joy.mapping == -1) {
		_button_event(p_device, p_button, p_pressed);
		return;
	}

	JoyEvent map = _get_mapped_button_event(map_db[joy.mapping], p_button);

	if (map.type == TYPE_BUTTON) {
		_button_event(p_device, (JoyButton)map.index, p_pressed);
		return;
	}

	if (map.type == TYPE_AXIS) {
		_axis_event(p_device, (JoyAxis)map.index, p_pressed ? map.value : 0.0);
	}
	// no event?
}

void Input::joy_axis(int p_device, JoyAxis p_axis, float p_value) {
	_THREAD_SAFE_METHOD_;

	if (_should_ignore_joypad_events()) {
		return;
	}

	ERR_FAIL_INDEX((int)p_axis, (int)JoyAxis::MAX);

	Joypad &joy = joy_names[p_device];

	if (joy.last_axis[(size_t)p_axis] == p_value) {
		return;
	}

	joy.last_axis[(size_t)p_axis] = p_value;

	if (joy.mapping == -1) {
		_axis_event(p_device, p_axis, p_value);
		return;
	}

	JoyAxisRange range;
	JoyEvent map = _get_mapped_axis_event(map_db[joy.mapping], p_axis, p_value, range);

	if (map.type == TYPE_BUTTON) {
		bool pressed = map.value > 0.5;
		if (pressed != joy_buttons_pressed.has(_combine_device((JoyButton)map.index, p_device))) {
			_button_event(p_device, (JoyButton)map.index, pressed);
		}

		// Ensure opposite D-Pad button is also released.
		switch ((JoyButton)map.index) {
			case JoyButton::DPAD_UP:
				if (joy_buttons_pressed.has(_combine_device(JoyButton::DPAD_DOWN, p_device))) {
					_button_event(p_device, JoyButton::DPAD_DOWN, false);
				}
				break;
			case JoyButton::DPAD_DOWN:
				if (joy_buttons_pressed.has(_combine_device(JoyButton::DPAD_UP, p_device))) {
					_button_event(p_device, JoyButton::DPAD_UP, false);
				}
				break;
			case JoyButton::DPAD_LEFT:
				if (joy_buttons_pressed.has(_combine_device(JoyButton::DPAD_RIGHT, p_device))) {
					_button_event(p_device, JoyButton::DPAD_RIGHT, false);
				}
				break;
			case JoyButton::DPAD_RIGHT:
				if (joy_buttons_pressed.has(_combine_device(JoyButton::DPAD_LEFT, p_device))) {
					_button_event(p_device, JoyButton::DPAD_LEFT, false);
				}
				break;
			default:
				// Nothing to do.
				break;
		}
		return;
	}

	if (map.type == TYPE_AXIS) {
		JoyAxis axis = JoyAxis(map.index);
		float value = map.value;
#ifndef ANDROID_ENABLED // Android trigger values are already between 0.0f and 1.0f.
		if (range == FULL_AXIS && (axis == JoyAxis::TRIGGER_LEFT || axis == JoyAxis::TRIGGER_RIGHT)) {
			// Convert to a value between 0.0f and 1.0f.
			value = 0.5f + value / 2.0f;
		}
#endif
		_axis_event(p_device, axis, value);
		return;
	}
}

void Input::joy_hat(int p_device, BitField<HatMask> p_val) {
	_THREAD_SAFE_METHOD_;

	if (_should_ignore_joypad_events()) {
		return;
	}

	const Joypad &joy = joy_names[p_device];

	JoyEvent map[(size_t)HatDir::MAX];

	map[(size_t)HatDir::UP].type = TYPE_BUTTON;
	map[(size_t)HatDir::UP].index = (int)JoyButton::DPAD_UP;
	map[(size_t)HatDir::UP].value = 0;

	map[(size_t)HatDir::RIGHT].type = TYPE_BUTTON;
	map[(size_t)HatDir::RIGHT].index = (int)JoyButton::DPAD_RIGHT;
	map[(size_t)HatDir::RIGHT].value = 0;

	map[(size_t)HatDir::DOWN].type = TYPE_BUTTON;
	map[(size_t)HatDir::DOWN].index = (int)JoyButton::DPAD_DOWN;
	map[(size_t)HatDir::DOWN].value = 0;

	map[(size_t)HatDir::LEFT].type = TYPE_BUTTON;
	map[(size_t)HatDir::LEFT].index = (int)JoyButton::DPAD_LEFT;
	map[(size_t)HatDir::LEFT].value = 0;

	if (joy.mapping != -1) {
		_get_mapped_hat_events(map_db[joy.mapping], (HatDir)0, map);
	}

	int cur_val = joy_names[p_device].hat_current;

	for (int hat_direction = 0, hat_mask = 1; hat_direction < (int)HatDir::MAX; hat_direction++, hat_mask <<= 1) {
		if (((int)p_val & hat_mask) != (cur_val & hat_mask)) {
			if (map[hat_direction].type == TYPE_BUTTON) {
				_button_event(p_device, (JoyButton)map[hat_direction].index, (int)p_val & hat_mask);
			}
			if (map[hat_direction].type == TYPE_AXIS) {
				_axis_event(p_device, (JoyAxis)map[hat_direction].index, ((int)p_val & hat_mask) ? map[hat_direction].value : 0.0);
			}
		}
	}

	joy_names[p_device].hat_current = (int)p_val;
}

void Input::joy_motion_sensors(int p_device, const Vector3 &p_accelerometer, const Vector3 &p_gyroscope) {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return;
	}

	// TODO: events
	MotionInfo *motion = joy_motion.getptr(p_device);
	if (motion == nullptr) {
		return;
	}

	Vector3 gyro_degrees = p_gyroscope * 180.0 / M_PI;
	Vector3 accel_g = -p_accelerometer / STANDARD_GRAVITY;
	uint64_t new_timestamp = OS::get_singleton()->get_ticks_msec();
	float delta_time = (new_timestamp - motion->last_timestamp) / 1000.0f;
	motion->last_timestamp = new_timestamp;
	motion->gamepad_motion->ProcessMotion(gyro_degrees.x, gyro_degrees.y, gyro_degrees.z, accel_g.x, accel_g.y, accel_g.z, delta_time);

	if (motion->auto_calibration_enabled && motion->gamepad_motion->GetAutoCalibrationConfidence() > 0.0f) {
		motion->calibrated = true;
	}
}

void Input::joy_touchpad(int p_device, int p_touchpad, int p_finger, const Vector2 &p_position, float p_pressure, bool p_pressed) {
	_THREAD_SAFE_METHOD_

	if (_should_ignore_joypad_events()) {
		return;
	}

	TouchpadInfo &touch = joy_touch[p_device];
	uint16_t index = p_finger | (p_touchpad << 8);
	if (p_pressed) {
		touch.finger_info[index] = TouchpadFingerInfo{ p_position, p_pressure };
	} else {
		touch.finger_info.erase(index);
	}
}

void Input::_button_event(int p_device, JoyButton p_index, bool p_pressed) {
	Ref<InputEventJoypadButton> ievent;
	ievent.instantiate();
	ievent->set_device(p_device);
	ievent->set_button_index(p_index);
	ievent->set_pressed(p_pressed);

	parse_input_event(ievent);
}

void Input::_axis_event(int p_device, JoyAxis p_axis, float p_value) {
	Ref<InputEventJoypadMotion> ievent;
	ievent.instantiate();
	ievent->set_device(p_device);
	ievent->set_axis(p_axis);
	ievent->set_axis_value(p_value);

	parse_input_event(ievent);
}

void Input::_update_action_cache(const StringName &p_action_name, ActionState &r_action_state) {
	// Update the action cache, computed from the per-device and per-event states.
	r_action_state.cache.pressed = false;
	r_action_state.cache.strength = 0.0;
	r_action_state.cache.raw_strength = 0.0;

	int max_event = InputMap::get_singleton()->action_get_events(p_action_name)->size() + 1; // +1 comes from InputEventAction.
	for (const KeyValue<int, ActionState::DeviceState> &kv : r_action_state.device_states) {
		const ActionState::DeviceState &device_state = kv.value;
		for (int i = 0; i < max_event; i++) {
			r_action_state.cache.pressed = r_action_state.cache.pressed || device_state.pressed[i];
			r_action_state.cache.strength = MAX(r_action_state.cache.strength, device_state.strength[i]);
			r_action_state.cache.raw_strength = MAX(r_action_state.cache.raw_strength, device_state.raw_strength[i]);
		}
	}

	if (r_action_state.api_pressed) {
		r_action_state.cache.pressed = true;
		r_action_state.cache.strength = MAX(r_action_state.cache.strength, r_action_state.api_strength);
		r_action_state.cache.raw_strength = MAX(r_action_state.cache.raw_strength, r_action_state.api_strength); // Use the strength as raw_strength for API-pressed states.
	}
}

void Input::_update_joypad_features(int p_device) {
	Joypad *joypad = joy_names.getptr(p_device);
	if (!joypad || joypad->features == nullptr) {
		return;
	}
	if (joypad->features->has_joy_vibration()) {
		joypad->has_vibration = true;
	}
	if (joypad->features->has_joy_light()) {
		joypad->has_light = true;
	}
	if (joypad->features->has_joy_motion_sensors()) {
		MotionInfo &motion = joy_motion[p_device];

		if (!motion.gamepad_motion) {
			motion.gamepad_motion = new GamepadMotion();
		} else {
			motion.gamepad_motion->Reset();
		}
		motion.gamepad_motion->SetCalibrationMode(motion.auto_calibration_enabled ? CALIBRATION_MODE_AUTO : CALIBRATION_MODE_MANUAL);
		motion.last_timestamp = OS::get_singleton()->get_ticks_msec();
	}
	if (joypad->features->get_joy_num_touchpads() > 0) {
		joy_touch[p_device].num_touchpads = joypad->features->get_joy_num_touchpads();
	}
}

Input::JoyEvent Input::_get_mapped_button_event(const JoyDeviceMapping &p_mapping, JoyButton p_button) {
	JoyEvent event;

	for (int i = 0; i < p_mapping.bindings.size(); i++) {
		const JoyBinding binding = p_mapping.bindings[i];
		if (binding.inputType == TYPE_BUTTON && binding.input.button == p_button) {
			event.type = binding.outputType;
			switch (binding.outputType) {
				case TYPE_BUTTON:
					event.index = (int)binding.output.button;
					return event;
				case TYPE_AXIS:
					event.index = (int)binding.output.axis.axis;
					switch (binding.output.axis.range) {
						case POSITIVE_HALF_AXIS:
							event.value = 1;
							break;
						case NEGATIVE_HALF_AXIS:
							event.value = -1;
							break;
						case FULL_AXIS:
							// It doesn't make sense for a button to map to a full axis,
							// but keeping as a default for a trigger with a positive half-axis.
							event.value = 1;
							break;
					}
					return event;
				default:
					ERR_PRINT_ONCE("Joypad button mapping error.");
			}
		}
	}
	return event;
}

Input::JoyEvent Input::_get_mapped_axis_event(const JoyDeviceMapping &p_mapping, JoyAxis p_axis, float p_value, JoyAxisRange &r_range) {
	JoyEvent event;

	for (int i = 0; i < p_mapping.bindings.size(); i++) {
		const JoyBinding binding = p_mapping.bindings[i];
		if (binding.inputType == TYPE_AXIS && binding.input.axis.axis == p_axis) {
			float value = p_value;
			if (binding.input.axis.invert) {
				value = -value;
			}
			if (binding.input.axis.range == FULL_AXIS ||
					(binding.input.axis.range == POSITIVE_HALF_AXIS && value >= 0) ||
					(binding.input.axis.range == NEGATIVE_HALF_AXIS && value < 0)) {
				event.type = binding.outputType;
				float shifted_positive_value = 0;
				switch (binding.input.axis.range) {
					case POSITIVE_HALF_AXIS:
						shifted_positive_value = value;
						break;
					case NEGATIVE_HALF_AXIS:
						shifted_positive_value = value + 1;
						break;
					case FULL_AXIS:
						shifted_positive_value = (value + 1) / 2;
						break;
				}
				switch (binding.outputType) {
					case TYPE_BUTTON:
						event.index = (int)binding.output.button;
						switch (binding.input.axis.range) {
							case POSITIVE_HALF_AXIS:
								event.value = shifted_positive_value;
								break;
							case NEGATIVE_HALF_AXIS:
								event.value = 1 - shifted_positive_value;
								break;
							case FULL_AXIS:
								// It doesn't make sense for a full axis to map to a button,
								// but keeping as a default for a trigger with a positive half-axis.
								event.value = (shifted_positive_value * 2) - 1;
								break;
						}
						return event;
					case TYPE_AXIS:
						event.index = (int)binding.output.axis.axis;
						event.value = value;
						r_range = binding.output.axis.range;
						if (binding.output.axis.range != binding.input.axis.range) {
							switch (binding.output.axis.range) {
								case POSITIVE_HALF_AXIS:
									event.value = shifted_positive_value;
									break;
								case NEGATIVE_HALF_AXIS:
									event.value = shifted_positive_value - 1;
									break;
								case FULL_AXIS:
									event.value = (shifted_positive_value * 2) - 1;
									break;
							}
						}
						return event;
					default:
						ERR_PRINT_ONCE("Joypad axis mapping error.");
				}
			}
		}
	}
	return event;
}

void Input::_get_mapped_hat_events(const JoyDeviceMapping &p_mapping, HatDir p_hat, JoyEvent r_events[(size_t)HatDir::MAX]) {
	for (int i = 0; i < p_mapping.bindings.size(); i++) {
		const JoyBinding binding = p_mapping.bindings[i];
		if (binding.inputType == TYPE_HAT && binding.input.hat.hat == p_hat) {
			HatDir hat_direction;
			switch (binding.input.hat.hat_mask) {
				case HatMask::UP:
					hat_direction = HatDir::UP;
					break;
				case HatMask::RIGHT:
					hat_direction = HatDir::RIGHT;
					break;
				case HatMask::DOWN:
					hat_direction = HatDir::DOWN;
					break;
				case HatMask::LEFT:
					hat_direction = HatDir::LEFT;
					break;
				default:
					ERR_PRINT_ONCE("Joypad button mapping error.");
					continue;
			}

			r_events[(size_t)hat_direction].type = binding.outputType;
			switch (binding.outputType) {
				case TYPE_BUTTON:
					r_events[(size_t)hat_direction].index = (int)binding.output.button;
					break;
				case TYPE_AXIS:
					r_events[(size_t)hat_direction].index = (int)binding.output.axis.axis;
					switch (binding.output.axis.range) {
						case POSITIVE_HALF_AXIS:
							r_events[(size_t)hat_direction].value = 1;
							break;
						case NEGATIVE_HALF_AXIS:
							r_events[(size_t)hat_direction].value = -1;
							break;
						case FULL_AXIS:
							// It doesn't make sense for a hat direction to map to a full axis,
							// but keeping as a default for a trigger with a positive half-axis.
							r_events[(size_t)hat_direction].value = 1;
							break;
					}
					break;
				default:
					ERR_PRINT_ONCE("Joypad button mapping error.");
			}
		}
	}
}

JoyButton Input::_get_output_button(const String &p_output) {
	for (int i = 0; i < (int)JoyButton::SDL_MAX; i++) {
		if (p_output == _joy_buttons[i]) {
			return JoyButton(i);
		}
	}
	return JoyButton::INVALID;
}

JoyAxis Input::_get_output_axis(const String &p_output) {
	for (int i = 0; i < (int)JoyAxis::SDL_MAX; i++) {
		if (p_output == _joy_axes[i]) {
			return JoyAxis(i);
		}
	}
	return JoyAxis::INVALID;
}

void Input::parse_mapping(const String &p_mapping) {
	_THREAD_SAFE_METHOD_;
	JoyDeviceMapping mapping;

	Vector<String> entry = p_mapping.split(",");
	if (entry.size() < 2) {
		return;
	}

	mapping.uid = entry[0];
	mapping.name = entry[1];

	int idx = 1;
	while (++idx < entry.size()) {
		if (entry[idx].is_empty()) {
			continue;
		}

		String output = entry[idx].get_slicec(':', 0).remove_char(' ');
		String input = entry[idx].get_slicec(':', 1).remove_char(' ');
		if (output.length() < 1 || input.length() < 2) {
			continue;
		}

		if (output == "platform" || output == "hint") {
			continue;
		}

		JoyAxisRange output_range = FULL_AXIS;
		if (output[0] == '+' || output[0] == '-') {
			ERR_CONTINUE_MSG(output.length() < 2,
					vformat("Invalid output entry \"%s\" in mapping:\n%s", entry[idx], p_mapping));
			if (output[0] == '+') {
				output_range = POSITIVE_HALF_AXIS;
			} else if (output[0] == '-') {
				output_range = NEGATIVE_HALF_AXIS;
			}
			output = output.substr(1);
		}

		JoyAxisRange input_range = FULL_AXIS;
		if (input[0] == '+') {
			input_range = POSITIVE_HALF_AXIS;
			input = input.substr(1);
		} else if (input[0] == '-') {
			input_range = NEGATIVE_HALF_AXIS;
			input = input.substr(1);
		}
		bool invert_axis = false;
		if (input[input.length() - 1] == '~') {
			invert_axis = true;
			input = input.left(input.length() - 1);
		}

		JoyButton output_button = _get_output_button(output);
		JoyAxis output_axis = _get_output_axis(output);
		if (output_button == JoyButton::INVALID && output_axis == JoyAxis::INVALID) {
			print_verbose(vformat("Unrecognized output string \"%s\" in mapping:\n%s", output, p_mapping));
			continue;
		}
		ERR_CONTINUE_MSG(output_button != JoyButton::INVALID && output_axis != JoyAxis::INVALID,
				vformat("Output string \"%s\" matched both button and axis in mapping:\n%s", output, p_mapping));

		JoyBinding binding;
		if (output_button != JoyButton::INVALID) {
			binding.outputType = TYPE_BUTTON;
			binding.output.button = output_button;
		} else if (output_axis != JoyAxis::INVALID) {
			binding.outputType = TYPE_AXIS;
			binding.output.axis.axis = output_axis;
			binding.output.axis.range = output_range;
		}

		switch (input[0]) {
			case 'b':
				binding.inputType = TYPE_BUTTON;
				binding.input.button = (JoyButton)input.substr(1).to_int();
				break;
			case 'a':
				binding.inputType = TYPE_AXIS;
				binding.input.axis.axis = (JoyAxis)input.substr(1).to_int();
				binding.input.axis.range = input_range;
				binding.input.axis.invert = invert_axis;
				break;
			case 'h':
				ERR_CONTINUE_MSG(input.length() != 4 || input[2] != '.',
						vformat("Invalid had input \"%s\" in mapping:\n%s", input, p_mapping));
				binding.inputType = TYPE_HAT;
				binding.input.hat.hat = (HatDir)input.substr(1, 1).to_int();
				binding.input.hat.hat_mask = static_cast<HatMask>(input.substr(3).to_int());
				break;
			default:
				ERR_CONTINUE_MSG(true, vformat("Unrecognized input string \"%s\" in mapping:\n%s", input, p_mapping));
		}

		mapping.bindings.push_back(binding);
	}

	map_db.push_back(mapping);
}

void Input::add_joy_mapping(const String &p_mapping, bool p_update_existing) {
	parse_mapping(p_mapping);
	if (p_update_existing) {
		const String uid = p_mapping.get_slicec(',', 0);
		for (KeyValue<int, Joypad> &E : joy_names) {
			Joypad &joy = E.value;
			if (joy.uid == uid) {
				_set_joypad_mapping(joy, map_db.size() - 1);
			}
		}
	}
}

void Input::remove_joy_mapping(const String &p_guid) {
	// One GUID can exist multiple times in `map_db`, and
	// `add_joy_mapping` can choose not to update the existing mapping,
	// so the indices can be all over the place. Therefore we need to remember them.
	Vector<int> removed_idx;
	int min_removed_idx = -1;
	int max_removed_idx = -1;
	int fallback_mapping_offset = 0;

	for (int i = map_db.size() - 1; i >= 0; i--) {
		if (p_guid == map_db[i].uid) {
			map_db.remove_at(i);

			if (max_removed_idx == -1) {
				max_removed_idx = i;
			}
			min_removed_idx = i;
			removed_idx.push_back(i);

			if (i < fallback_mapping) {
				fallback_mapping_offset++;
			} else if (i == fallback_mapping) {
				fallback_mapping = -1;
				WARN_PRINT_ONCE(vformat("Removed fallback joypad input mapping \"%s\". This could lead to joypads not working as intended.", p_guid));
			}
		}
	}

	if (min_removed_idx == -1) {
		return; // Nothing removed.
	}

	if (fallback_mapping > 0) {
		// Fix the shifted index.
		fallback_mapping -= fallback_mapping_offset;
	}

	int removed_idx_size = removed_idx.size();

	// Update joypad mapping references: some
	// * should use the fallback_mapping (if set; if not, they get unmapped), or
	// * need their mapping reference fixed, because the deletion(s) offset them.
	for (KeyValue<int, Joypad> &E : joy_names) {
		Joypad &joy = E.value;
		if (joy.mapping < min_removed_idx) {
			continue; // Not affected.
		}

		if (joy.mapping > max_removed_idx) {
			_set_joypad_mapping(joy, joy.mapping - removed_idx_size);
			continue; // Simple offset fix.
		}

		// removed_idx is in reverse order (ie. high to low), because the first loop is in reverse order.
		for (int i = 0; i < removed_idx.size(); i++) {
			if (removed_idx[i] == joy.mapping) {
				// Set to fallback_mapping, if defined, else unmap the joypad.
				// Currently, the fallback_mapping is only set internally, and only for Android.
				_set_joypad_mapping(joy, fallback_mapping);
				break;
			}
			if (removed_idx[i] < joy.mapping) {
				// Complex offset fix:
				// This mapping was shifted by `(removed_idx_size - i)` deletions.
				_set_joypad_mapping(joy, joy.mapping - (removed_idx_size - i));
				break;
			}
		}
	}
}

void Input::_set_joypad_mapping(Joypad &p_js, int p_map_index) {
	if (p_map_index != fallback_mapping && p_map_index >= 0 && p_map_index < map_db.size() && p_js.uid != "__XINPUT_DEVICE__") {
		// Prefer the joypad name defined in the mapping.
		// Exceptions:
		// * On Windows for XInput devices the mapping would change the joypad's name to a collective name.
		// * A fallback mapping is not allowed to override the joypad's name.
		p_js.name = map_db[p_map_index].name;
	}
	p_js.mapping = p_map_index;
}

void Input::set_fallback_mapping(const String &p_guid) {
	for (int i = 0; i < map_db.size(); i++) {
		if (map_db[i].uid == p_guid) {
			fallback_mapping = i;
			return;
		}
	}
}

//platforms that use the remapping system can override and call to these ones
bool Input::is_joy_known(int p_device) {
	return joy_names.has(p_device) && joy_names[p_device].is_known;
}

String Input::get_joy_guid(int p_device) const {
	ERR_FAIL_COND_V(!joy_names.has(p_device), "");
	return joy_names[p_device].uid;
}

Dictionary Input::get_joy_info(int p_device) const {
	ERR_FAIL_COND_V(!joy_names.has(p_device), Dictionary());
	return joy_names[p_device].info;
}

bool Input::should_ignore_device(int p_vendor_id, int p_product_id) const {
	uint32_t full_id = (((uint32_t)p_vendor_id) << 16) | ((uint16_t)p_product_id);
	return ignored_device_ids.has(full_id);
}

TypedArray<int> Input::get_connected_joypads() {
	TypedArray<int> ret;
	HashMap<int, Joypad>::Iterator elem = joy_names.begin();
	while (elem) {
		if (elem->value.connected) {
			ret.push_back(elem->key);
		}
		++elem;
	}
	return ret;
}

int Input::get_unused_joy_id() {
	for (int i = 0; i < JOYPADS_MAX; i++) {
		if (!joy_names.has(i) || !joy_names[i].connected) {
			return i;
		}
	}
	return -1;
}

void Input::set_disable_input(bool p_disable) {
	disable_input = p_disable;
}

bool Input::is_input_disabled() const {
	return disable_input;
}

Input::Input() {
	singleton = this;

	// Parse default mappings.
	{
		int i = 0;
		while (DefaultControllerMappings::mappings[i]) {
			parse_mapping(DefaultControllerMappings::mappings[i++]);
		}
	}

	// If defined, parse SDL_GAMECONTROLLERCONFIG for possible new mappings/overrides.
	String env_mapping = OS::get_singleton()->get_environment("SDL_GAMECONTROLLERCONFIG");
	if (!env_mapping.is_empty()) {
		Vector<String> entries = env_mapping.split("\n");
		for (int i = 0; i < entries.size(); i++) {
			if (entries[i].is_empty()) {
				continue;
			}
			parse_mapping(entries[i]);
		}
	}

	String env_ignore_devices = OS::get_singleton()->get_environment("SDL_GAMECONTROLLER_IGNORE_DEVICES");
	if (!env_ignore_devices.is_empty()) {
		Vector<String> entries = env_ignore_devices.split(",");
		for (int i = 0; i < entries.size(); i++) {
			Vector<String> vid_pid = entries[i].split("/");

			if (vid_pid.size() < 2) {
				continue;
			}

			print_verbose(vformat("Device Ignored -- Vendor: %s Product: %s", vid_pid[0], vid_pid[1]));
			const uint16_t vid_unswapped = vid_pid[0].hex_to_int();
			const uint16_t pid_unswapped = vid_pid[1].hex_to_int();
			const uint16_t vid = BSWAP16(vid_unswapped);
			const uint16_t pid = BSWAP16(pid_unswapped);

			uint32_t full_id = (((uint32_t)vid) << 16) | ((uint16_t)pid);
			ignored_device_ids.insert(full_id);
		}
	}

	legacy_just_pressed_behavior = GLOBAL_DEF("input_devices/compatibility/legacy_just_pressed_behavior", false);
	if (Engine::get_singleton()->is_editor_hint()) {
		// Always use standard behavior in the editor.
		legacy_just_pressed_behavior = false;
	}

	accelerometer_enabled = GLOBAL_DEF_RST_BASIC("input_devices/sensors/enable_accelerometer", false);
	gravity_enabled = GLOBAL_DEF_RST_BASIC("input_devices/sensors/enable_gravity", false);
	gyroscope_enabled = GLOBAL_DEF_RST_BASIC("input_devices/sensors/enable_gyroscope", false);
	magnetometer_enabled = GLOBAL_DEF_RST_BASIC("input_devices/sensors/enable_magnetometer", false);
	device_orientation_enabled = GLOBAL_DEF_RST_BASIC("input_devices/sensors/enable_device_orientation", false);
	ignore_joypad_on_unfocused_application = GLOBAL_DEF_RST_BASIC("input_devices/joypads/ignore_joypad_on_unfocused_application", false);
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: action scan directories default
	GLOBAL_DEF("kesh_input/action_scan_dirs", PackedStringArray());
// @KESH_CHANGE - END
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Gameplay - BEGIN: the hosted Game's home classes, consulted at boot - Main::start reads the game pair in game mode and the editor pair for the Project Manager and the editor
	GLOBAL_DEF("kesh_game/game_class", "KeshGame");
	GLOBAL_DEF("kesh_game/director_class", "KeshGameDirector");
	GLOBAL_DEF("kesh_editor/game_class", "KeshEditorGame");
	GLOBAL_DEF("kesh_editor/director_class", "KeshEditorGameDirector");
// @KESH_CHANGE - END
// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: device lifecycle rides the legacy funnel's deferred emit to reach the main thread
	connect(SNAME("joy_connection_changed"), callable_mp(this, &Input::on_joy_connection_changed), CONNECT_DEFERRED);
// @KESH_CHANGE - END
}

Input::~Input() {
	memdelete(pass_sweep); // the last event's central sweep: the center owns that pointer until the next head
	singleton = nullptr;
}

//////////////////////////////////////////////////////////
