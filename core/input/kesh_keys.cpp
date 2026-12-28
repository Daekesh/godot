// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_keys.h"

#include "core/error/error_macros.h"
#include "core/input/kesh_gamepad_keys.h"
#include "core/input/kesh_keyboard_keys.h"
#include "core/input/kesh_mouse_keys.h"
#include "core/object/class_db.h"
#include "core/string/ustring.h"

namespace {

// The grain law the name doors speak: an Axis End is a nameable grain, so a gamepad
// AXIS code carrying an extent resolves on its whole-axis record - the registered
// half-display where the axis has halves, the base display plus a generic direction
// word where it has none (a known axis must never read as Unknown). Empty return =
// not an end code (or the axis is unregistered): the caller reads the exact code as
// always. The exact-code doors (is_registered, get_key) skip this law: the tables
// register whole axes.
String axis_end_text(const KeshKeys &p_keys, int64_t p_code, bool p_for_label) {
	const KeshInputAxisExtent extent = kesh_decode_source_axis_extent(p_code);
	if (extent != KeshInputAxisExtent::POSITIVE && extent != KeshInputAxisExtent::NEGATIVE) {
		return String();
	}
	const KeshKeyData *key = p_keys.find(KeshKeyDevice::GAMEPAD, kesh_strip_source_axis_extent(p_code));
	if (key == nullptr) {
		return String();
	}
	if (key->axis_halves != nullptr) {
		const char *half = key->axis_halves[extent == KeshInputAxisExtent::POSITIVE ? 1 : 0];
		return p_for_label ? String::utf8(half) : RTR(half);
	}
	const char *base = key->label;
	if (!p_for_label && key->description != nullptr) {
		base = key->description;
	}
	const char *direction = extent == KeshInputAxisExtent::POSITIVE ? "positive end" : "negative end";
	const String word = p_for_label ? String(direction) : RTR(direction); // labels stay source text, descriptions read translated
	return String::utf8(base) + " (" + word + ")";
}

Dictionary make_key_dictionary(const KeshKeyData &p_data)
{
	Dictionary key;
	key["device"] = (int)p_data.device;
	key["set"] = (int)p_data.set;
	key["code"] = p_data.code;
	key["name"] = String::utf8(p_data.name);
	key["label"] = String::utf8(p_data.label);
	key["description"] = p_data.description != nullptr ? RTR(p_data.description) : String();

	Array halves;
	if (p_data.axis_halves != nullptr) {
		for (int i = 0; i < 2; i++) { // the struct's contract: exactly the negative and positive half
			halves.push_back(String::utf8(p_data.axis_halves[i]));
		}
	}
	key["axis_halves"] = halves;

	Array aliases;
	if (p_data.aliases != nullptr) {
		for (int i = 0; p_data.aliases[i] != nullptr; i++) {
			aliases.push_back(String::utf8(p_data.aliases[i]));
		}
	}
	key["aliases"] = aliases;

	return key;
}

} // namespace

KeshKeys *KeshKeys::singleton = nullptr;

KeshKeys::KeshKeys()
{
	KeshKeyboardKeys::register_keys(*this);
	KeshMouseKeys::register_keys(*this);
	KeshGamepadKeys::register_keys(*this);
}

KeshKeys *KeshKeys::get_singleton()
{
	// Lazy so the tables exist for any asker (test binary, pre-Input code);
	// freed by free_singleton() while ClassDB is still alive.
	if (singleton == nullptr) {
		singleton = memnew(KeshKeys);
	}
	return singleton;
}

void KeshKeys::free_singleton()
{
	memdelete(singleton);
	singleton = nullptr;
}

void KeshKeys::register_key(const KeshKeyData &p_data)
{
	ERR_FAIL_COND(p_data.device < KeshKeyDevice::KEYBOARD || p_data.device >= KeshKeyDevice::MAX);
	ERR_FAIL_COND(p_data.name == nullptr || p_data.name[0] == '\0');
	ERR_FAIL_COND(p_data.label == nullptr || p_data.label[0] == '\0');

	DeviceTable &table = tables[(int)p_data.device];
	const bool fits_slots = p_data.code >= 0 && p_data.code < CODE_CAPACITY;
	const KeshKeyData *existing = find(p_data.device, p_data.code);
	if (existing != nullptr) {
		ERR_PRINT(vformat("KeshKeys: device %d code %d is already '%s'; the new claimant '%s' aborts the run.",
				(int)p_data.device, p_data.code, existing->name, p_data.name));
		CRASH_NOW_MSG("KeshKeys: duplicate key registration");
	}

	if (fits_slots) {
		table.slots[p_data.code] = p_data;
		table.slot_used[p_data.code] = true;
		table.ordered.push_back(&table.slots[p_data.code]);
	} else {
		table.overflow[p_data.code] = p_data;
		table.ordered.push_back(table.overflow.getptr(p_data.code));
	}
}

const KeshKeyData *KeshKeys::find(KeshKeyDevice p_device, int64_t p_code) const
{
	if (p_device < KeshKeyDevice::KEYBOARD || p_device >= KeshKeyDevice::MAX) {
		return nullptr;
	}
	const DeviceTable &table = tables[(int)p_device];
	if (p_code >= 0 && p_code < CODE_CAPACITY) {
		return table.slot_used[p_code] ? &table.slots[p_code] : nullptr;
	}
	return table.overflow.getptr(p_code);
}

bool KeshKeys::is_registered(KeshKeyDevice p_device, int64_t p_code) const
{
	return find(p_device, p_code) != nullptr;
}

Vector<const KeshKeyData *> KeshKeys::get_keys() const
{
	Vector<const KeshKeyData *> keys;
	for (int d = 0; d < (int)KeshKeyDevice::MAX; d++) {
		keys.append_array(tables[d].ordered);
	}
	return keys;
}

Vector<const KeshKeyData *> KeshKeys::get_keys(KeshKeyDevice p_device) const
{
	ERR_FAIL_INDEX_V((int)p_device, (int)KeshKeyDevice::MAX, Vector<const KeshKeyData *>());
	return tables[(int)p_device].ordered;
}

Vector<const KeshKeyData *> KeshKeys::get_keys(KeshKeyDevice p_device, KeshInputDeviceSet p_set) const
{
	Vector<const KeshKeyData *> keys;
	for (const KeshKeyData *key : get_keys(p_device)) {
		if (key->set == p_set) {
			keys.push_back(key);
		}
	}
	return keys;
}

int KeshKeys::get_key_count(KeshKeyDevice p_device) const
{
	ERR_FAIL_INDEX_V((int)p_device, (int)KeshKeyDevice::MAX, 0);
	return tables[(int)p_device].ordered.size();
}

const KeshKeyData *KeshKeys::get_key_by_index(KeshKeyDevice p_device, int p_index) const
{
	ERR_FAIL_INDEX_V((int)p_device, (int)KeshKeyDevice::MAX, nullptr);
	ERR_FAIL_INDEX_V(p_index, tables[(int)p_device].ordered.size(), nullptr);
	return tables[(int)p_device].ordered[p_index];
}

bool KeshKeys::is_key_registered(int p_device, int64_t p_code) const
{
	return find((KeshKeyDevice)p_device, p_code) != nullptr;
}

Dictionary KeshKeys::get_key(int p_device, int64_t p_code) const
{
	const KeshKeyData *key = find((KeshKeyDevice)p_device, p_code);
	if (key == nullptr) {
		return Dictionary();
	}
	return make_key_dictionary(*key);
}

String KeshKeys::get_key_label(int p_device, int64_t p_code) const
{
	if ((KeshKeyDevice)p_device == KeshKeyDevice::GAMEPAD) {
		const String grain = axis_end_text(*this, p_code, true);
		if (!grain.is_empty()) {
			return grain;
		}
	}
	const KeshKeyData *key = find((KeshKeyDevice)p_device, p_code);
	return key != nullptr ? String::utf8(key->label) : String();
}

String KeshKeys::get_key_description(int p_device, int64_t p_code) const
{
	if ((KeshKeyDevice)p_device == KeshKeyDevice::GAMEPAD) {
		const String grain = axis_end_text(*this, p_code, false);
		if (!grain.is_empty()) {
			return grain;
		}
	}
	const KeshKeyData *key = find((KeshKeyDevice)p_device, p_code);
	if (key == nullptr || key->description == nullptr) {
		return String();
	}
	return RTR(key->description);
}

Array KeshKeys::get_keys_for_device(int p_device) const
{
	Array keys;
	for (const KeshKeyData *key : get_keys((KeshKeyDevice)p_device)) {
		keys.push_back(make_key_dictionary(*key));
	}
	return keys;
}

Array KeshKeys::get_keys_in_set(int p_device, int p_set) const
{
	Array keys;
	for (const KeshKeyData *key : get_keys((KeshKeyDevice)p_device, (KeshInputDeviceSet)p_set)) {
		keys.push_back(make_key_dictionary(*key));
	}
	return keys;
}

Array KeshKeys::get_all_keys() const
{
	Array keys;
	for (const KeshKeyData *key : get_keys()) {
		keys.push_back(make_key_dictionary(*key));
	}
	return keys;
}

void KeshKeys::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("is_registered", "device", "code"), &KeshKeys::is_key_registered);
	ClassDB::bind_method(D_METHOD("get_key", "device", "code"), &KeshKeys::get_key);
	ClassDB::bind_method(D_METHOD("get_key_label", "device", "code"), &KeshKeys::get_key_label);
	ClassDB::bind_method(D_METHOD("get_key_description", "device", "code"), &KeshKeys::get_key_description);
	ClassDB::bind_method(D_METHOD("get_keys", "device"), &KeshKeys::get_keys_for_device);
	ClassDB::bind_method(D_METHOD("get_keys_in_set", "device", "set"), &KeshKeys::get_keys_in_set);
	ClassDB::bind_method(D_METHOD("get_all_keys"), &KeshKeys::get_all_keys);

	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::KEYBOARD, KEYBOARD);
	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::MOUSE, MOUSE);
	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::GAMEPAD, GAMEPAD);
	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::JOYSTICK, JOYSTICK);
	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::TOUCH, TOUCH);
	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::REMOTE, REMOTE);
	BIND_ENUM_CONSTANT_EXT(KeshKeyDevice::MAX, MAX); // the exposure law: an exposed family is exposed whole, MAX included

	BIND_ENUM_CONSTANT_EXT(KeshInputDeviceSet::AXIS, AXIS);
	BIND_ENUM_CONSTANT_EXT(KeshInputDeviceSet::BUTTON, BUTTON);

	BIND_ENUM_CONSTANT_EXT(KeshInputAxisExtent::FULL, AXIS_EXTENT_FULL);
	BIND_ENUM_CONSTANT_EXT(KeshInputAxisExtent::POSITIVE, AXIS_EXTENT_POSITIVE);
	BIND_ENUM_CONSTANT_EXT(KeshInputAxisExtent::NEGATIVE, AXIS_EXTENT_NEGATIVE);
	BIND_ENUM_CONSTANT_EXT(KeshInputAxisExtent::MAX, AXIS_EXTENT_MAX); // the exposure law: an exposed family is exposed whole, MAX included
}
