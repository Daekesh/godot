// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_device_registry.h"

#include "core/error/error_macros.h"

Ref<KeshDeviceInstance> KeshDeviceRegistry::make_instance(int p_id, KeshDeviceType p_type, const String &p_description, const String &p_identity) {
	Ref<KeshDeviceInstance> inst = memnew(KeshDeviceInstance); // 4.8 memnew yields Ref for RefCounted types
	inst->id = p_id;
	inst->device_type = p_type;
	inst->connected = true;
	inst->description = p_description;
	inst->identity = p_identity;
	return inst;
}

KeshDeviceRegistry::KeshDeviceRegistry() {
	// The composite is the map's permanent entry from process start -
	// ordinary lookup, ordinary enumeration, never special-cased by consumers.
	instances.insert(KB_MOUSE_ID, make_instance(KB_MOUSE_ID, KeshDeviceType::KEYBOARD_MOUSE, "Keyboard and Mouse", String(KB_MOUSE_IDENTITY)));
}

Ref<KeshDeviceInstance> KeshDeviceRegistry::find_instance(int p_id) const {
	const Ref<KeshDeviceInstance> *entry = instances.getptr(p_id);
	return entry != nullptr ? *entry : Ref<KeshDeviceInstance>();
}

Ref<KeshDeviceInstance> KeshDeviceRegistry::get_keyboard_mouse() const {
	return find_instance(KB_MOUSE_ID);
}

Vector<Ref<KeshDeviceInstance>> KeshDeviceRegistry::get_connected_devices(KeshDeviceType p_type) const {
	Vector<Ref<KeshDeviceInstance>> result;
	for (const KeyValue<int, Ref<KeshDeviceInstance>> &E : instances) {
		if (E.value->get_device_type() == p_type && E.value->is_connected_to_host()) {
			result.push_back(E.value);
		}
	}
	return result;
}

Ref<KeshDeviceInstance> KeshDeviceRegistry::connect_device(int p_id, KeshDeviceType p_type, const String &p_description, const String &p_identity) {
	if (p_id == KB_MOUSE_ID) {
		ERR_PRINT("KeshDeviceRegistry: connect issued for the composite kb+mouse id; ignored.");
		return Ref<KeshDeviceInstance>();
	}
	if (p_id < 0) {
		ERR_PRINT(vformat("KeshDeviceRegistry: connect issued for invalid device id %d; ignored.", p_id));
		return Ref<KeshDeviceInstance>();
	}
	if (instances.has(p_id)) {
		// Funnel invariant violation (connect over a live slot): the live
		// instance is kept, the duplicate is rejected.
		ERR_PRINT(vformat("KeshDeviceRegistry: connect issued for live device id %d; existing instance kept.", p_id));
		return Ref<KeshDeviceInstance>();
	}

	Ref<KeshDeviceInstance> inst = make_instance(p_id, p_type, p_description, p_identity);
	instances.insert(p_id, inst);
	return inst;
}

Ref<KeshDeviceInstance> KeshDeviceRegistry::disconnect_device(int p_id) {
	if (p_id == KB_MOUSE_ID) {
		ERR_PRINT("KeshDeviceRegistry: disconnect issued for the composite kb+mouse id; the composite is permanent.");
		return Ref<KeshDeviceInstance>();
	}

	Ref<KeshDeviceInstance> *entry = instances.getptr(p_id);
	if (entry == nullptr) {
		return Ref<KeshDeviceInstance>(); // unknown slot: silent no-op, nothing departed
	}

	Ref<KeshDeviceInstance> inst = *entry;
	instances.erase(p_id); // the map keeps only live entries
	inst->connected = false; // the departed instance reports its state to holders
	return inst;
}
