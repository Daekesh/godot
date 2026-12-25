// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_game_director.h"

#include "core/error/error_macros.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_input_value.h"
#include "core/object/class_db.h"
#include "core/variant/variant.h"
#include "scene/main/viewport.h" // complete type for the view-slot bind's method traits (the T2 precedent: a core cpp may include for binding purposes)

void KeshGameDirector::set_multi_local(bool p_multi_local) {
	multi_local = p_multi_local;
}

void KeshGameDirector::set_auto_switch_input_device(bool p_enabled) {
	auto_switch_input_device = p_enabled;
}

void KeshGameDirector::set_restore_last_used_devices(bool p_enabled) {
	restore_last_used_devices = p_enabled;
}

void KeshGameDirector::set_join_codes(const Array &p_join_codes) {
	// The comparison rides the stored rows, so re-setting the sound batch you already hold is
	// no work; a batch still carrying bad rows keeps re-warned until the data is fixed.
	if (join_codes == p_join_codes) {
		return;
	}
	// Authored data, so a bad row is a logged-and-skipped data error, never a
	// refused assignment: the door must keep answering from the sound rows.
	Array sound;
	for (int i = 0; i < p_join_codes.size(); ++i) {
		const Variant row = p_join_codes[i];
		bool valid = row.get_type() == Variant::DICTIONARY;
		if (valid) {
			const Dictionary dict = row;
			valid = dict.has(KeshSourceDict::source_type()) && dict.has(KeshSourceDict::source_code()) &&
					dict[KeshSourceDict::source_type()].get_type() == Variant::INT && dict[KeshSourceDict::source_code()].get_type() == Variant::INT;
		}
		if (!valid) {
			WARN_PRINT(vformat("KeshGameDirector: join code entry %d is not a {source_type, source_code} dict of ints - skipped.", i));
			continue;
		}
		sound.push_back(row);
	}
	join_codes = sound;
}

bool KeshGameDirector::matches_join_code(KeshDeviceType p_type, int64_t p_code, Dictionary *r_join_code) const {
	for (int i = 0; i < join_codes.size(); ++i) {
		const Dictionary dict = join_codes[i];
		if (static_cast<KeshDeviceType>(static_cast<int>(static_cast<int64_t>(dict[KeshSourceDict::source_type()]))) == p_type &&
				static_cast<int64_t>(dict[KeshSourceDict::source_code()]) == p_code) {
			if (r_join_code != nullptr) {
				*r_join_code = dict;
			}
			return true;
		}
	}
	return false;
}

void KeshGameDirector::set_device_reconnect_window(double p_seconds) {
	ERR_FAIL_COND_MSG(p_seconds < 0.0, "KeshGameDirector: the device-reconnect window is a span of seconds and never negative.");
	device_reconnect_window = p_seconds;
}

void KeshGameDirector::set_pause_on_device_lost(bool p_enabled) {
	pause_on_device_lost = p_enabled;
}

void KeshGameDirector::set_player_view_slot(const Ref<KeshPlayer> &p_player, Viewport *p_viewport) {
	ERR_FAIL_COND_MSG(p_player.is_null(), "KeshGameDirector: no Player given, so no view slot was queued. Pass the Player whose pairing you mean to set.");
	p_player->set_viewport(p_viewport);
}

Viewport *KeshGameDirector::get_player_view_slot(const Ref<KeshPlayer> &p_player) const {
	ERR_FAIL_NULL_V_MSG(p_player.ptr(), nullptr, "KeshGameDirector: no Player given, so no view slot can be read. Pass the Player whose pairing you mean to read.");
	return p_player->get_viewport();
}

void KeshGameDirector::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_multi_local"), &KeshGameDirector::is_multi_local);
	ClassDB::bind_method(D_METHOD("set_multi_local", "enabled"), &KeshGameDirector::set_multi_local);
	ClassDB::bind_method(D_METHOD("get_auto_switch_input_device"), &KeshGameDirector::get_auto_switch_input_device);
	ClassDB::bind_method(D_METHOD("set_auto_switch_input_device", "enabled"), &KeshGameDirector::set_auto_switch_input_device);
	ClassDB::bind_method(D_METHOD("get_restore_last_used_devices"), &KeshGameDirector::get_restore_last_used_devices);
	ClassDB::bind_method(D_METHOD("set_restore_last_used_devices", "enabled"), &KeshGameDirector::set_restore_last_used_devices);
	ClassDB::bind_method(D_METHOD("get_join_codes"), &KeshGameDirector::get_join_codes);
	ClassDB::bind_method(D_METHOD("set_join_codes", "join_codes"), &KeshGameDirector::set_join_codes);
	ClassDB::bind_method(D_METHOD("get_device_reconnect_window"), &KeshGameDirector::get_device_reconnect_window);
	ClassDB::bind_method(D_METHOD("set_device_reconnect_window", "seconds"), &KeshGameDirector::set_device_reconnect_window);
	ClassDB::bind_method(D_METHOD("get_pause_on_device_lost"), &KeshGameDirector::get_pause_on_device_lost);
	ClassDB::bind_method(D_METHOD("set_pause_on_device_lost", "enabled"), &KeshGameDirector::set_pause_on_device_lost);
	ClassDB::bind_method(D_METHOD("set_player_view_slot", "player", "viewport"), &KeshGameDirector::set_player_view_slot);
	ClassDB::bind_method(D_METHOD("get_player_view_slot", "player"), &KeshGameDirector::get_player_view_slot);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "multi_local"), "set_multi_local", "is_multi_local");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_switch_input_device"), "set_auto_switch_input_device", "get_auto_switch_input_device");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "restore_last_used_devices"), "set_restore_last_used_devices", "get_restore_last_used_devices");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "join_codes"), "set_join_codes", "get_join_codes");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "device_reconnect_window"), "set_device_reconnect_window", "get_device_reconnect_window");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pause_on_device_lost"), "set_pause_on_device_lost", "get_pause_on_device_lost");
}
