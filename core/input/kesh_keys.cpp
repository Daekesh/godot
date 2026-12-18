// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_keys.h"

#include "core/error/error_macros.h"
#include "core/input/kesh_gamepad_keys.h"
#include "core/input/kesh_keyboard_keys.h"
#include "core/input/kesh_mouse_keys.h"
#include "core/string/ustring.h"

KeshKeys *KeshKeys::singleton = nullptr;

KeshKeys::KeshKeys()
{
	KeshKeyboardKeys::register_keys(*this);
	KeshMouseKeys::register_keys(*this);
	KeshGamepadKeys::register_keys(*this);
}

KeshKeys *KeshKeys::get_singleton()
{
	// Intentionally never freed: the key strings outlive every consumer, the
	// data is static anyway, and late shutdown paths still ask for labels.
	if (singleton == nullptr) {
		singleton = new KeshKeys();
	}
	return singleton;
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
