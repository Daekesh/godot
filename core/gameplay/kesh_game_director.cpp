// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_game_director.h"

#include "core/error/error_macros.h"
#include "core/input/kesh_input_value.h"
#include "core/object/class_db.h"
#include "core/variant/variant.h"

void KeshGameDirector::set_auto_switch_input_device(bool p_enabled) {
	auto_switch_input_device = p_enabled;
}

void KeshGameDirector::set_restore_last_used_devices(bool p_enabled) {
	restore_last_used_devices = p_enabled;
}

void KeshGameDirector::set_join_codes(const Array &p_join_codes) {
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

void KeshGameDirector::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_auto_switch_input_device"), &KeshGameDirector::get_auto_switch_input_device);
	ClassDB::bind_method(D_METHOD("set_auto_switch_input_device", "enabled"), &KeshGameDirector::set_auto_switch_input_device);
	ClassDB::bind_method(D_METHOD("get_restore_last_used_devices"), &KeshGameDirector::get_restore_last_used_devices);
	ClassDB::bind_method(D_METHOD("set_restore_last_used_devices", "enabled"), &KeshGameDirector::set_restore_last_used_devices);
	ClassDB::bind_method(D_METHOD("get_join_codes"), &KeshGameDirector::get_join_codes);
	ClassDB::bind_method(D_METHOD("set_join_codes", "join_codes"), &KeshGameDirector::set_join_codes);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_switch_input_device"), "set_auto_switch_input_device", "get_auto_switch_input_device");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "restore_last_used_devices"), "set_restore_last_used_devices", "get_restore_last_used_devices");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "join_codes"), "set_join_codes", "get_join_codes");
}
