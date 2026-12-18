// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_action_registry.h"

#include "core/error/error_macros.h"
#include "core/input/input_map.h"
#include "core/io/resource_loader.h"

namespace KeshActionRegistryPrivate {

bool same_asset_data(const Ref<KeshInputAction> &p_a, const Ref<KeshInputAction> &p_b) {
	return p_a->get_type() == p_b->get_type() &&
			p_a->get_filter() == p_b->get_filter() &&
			p_a->get_axis_range() == p_b->get_axis_range() &&
			p_a->get_axis_magnitude() == p_b->get_axis_magnitude() &&
			p_a->is_responder() == p_b->is_responder() &&
			p_a->is_active_if_any_contribution() == p_b->is_active_if_any_contribution();
}

struct StringNameAlphabetical {
	bool operator()(const StringName &p_a, const StringName &p_b) const {
		// StringName's operator< is pool-pointer order; callers need names.
		return String(p_a) < String(p_b);
	}
};

} // namespace KeshActionRegistryPrivate

KeshActionRegistry::RegisterResult KeshActionRegistry::register_action(const Ref<KeshInputAction> &p_asset, const String &p_origin, String *r_error) {
	ERR_FAIL_COND_V_MSG(p_asset.is_null(), RegisterResult::CONFLICT, "Cannot register a null action asset.\n");
	ERR_FAIL_COND_V_MSG(p_asset->get_action_name() == StringName(), RegisterResult::CONFLICT,
			"Cannot register an action asset with an empty action_name.\n");

	const StringName name = p_asset->get_action_name();
	Entry *existing = actions.getptr(name);
	if (existing == nullptr) {
		Entry entry;
		entry.asset = p_asset;
		entry.origin = p_origin;
		actions.insert(name, entry);
		return RegisterResult::REGISTERED;
	}

	if (KeshActionRegistryPrivate::same_asset_data(existing->asset, p_asset)) {
		return RegisterResult::IDENTICAL_NOOP; // the same truth told twice changes nothing
	}

	if (r_error != nullptr) {
		*r_error = vformat("Action '%s' is registered twice with different data (first from '%s', now from '%s').", name, existing->origin, p_origin);
	}
	return RegisterResult::CONFLICT;
}

void KeshActionRegistry::load_builtin() {
	ERR_FAIL_NULL_MSG(InputMap::get_singleton(), "The InputMap singleton must exist before action builtins load.\n");

	// The ui_* names come from the same source the legacy editor map loads, so
	// the two name sets cannot drift apart. Builtins are ordinary entries: a
	// project asset contradicting one conflicts like any other registration.
	const HashMap<String, List<Ref<InputEvent>>> &builtins = InputMap::get_singleton()->get_builtins_with_feature_overrides_applied();
	for (const KeyValue<String, List<Ref<InputEvent>>> &E : builtins) {
		Ref<KeshInputAction> asset;
		asset.instantiate();
		asset->set_action_name(E.key);
		asset->set_type(KeshInputAction::Type::BOOL);
		asset->set_filter(KeshInputAction::Filter::UI);
		register_action(asset, "engine builtins", nullptr);
	}
}

bool KeshActionRegistry::scan(const PackedStringArray &p_dirs, String &r_error) {
	for (const String &dir : p_dirs) {
		if (dir.is_empty()) {
			continue;
		}

		// Flat listing of relative names; directory entries fail the type probe and drop out.
		const Vector<String> entries = ResourceLoader::list_directory(dir);
		for (const String &entry : entries) {
			const String path = dir.path_join(entry); // 4.8 list_directory returns names, not paths
			if (ResourceLoader::get_resource_type(path) != "KeshInputAction") {
				continue; // probe the type before loading anything else whole
			}

			Ref<KeshInputAction> asset = ResourceLoader::load(path);
			if (asset.is_null()) {
				r_error = vformat("Failed to load action asset '%s'.", path);
				return false;
			}
			if (asset->get_action_name() == StringName()) {
				r_error = vformat("Action asset '%s' declares no action_name.", path);
				return false;
			}
			if (register_action(asset, path, &r_error) == RegisterResult::CONFLICT) {
				return false;
			}
		}
	}
	return true;
}

Ref<KeshInputAction> KeshActionRegistry::find_action(const StringName &p_name) const {
	const Entry *entry = actions.getptr(p_name);
	return entry == nullptr ? Ref<KeshInputAction>() : entry->asset;
}

Vector<StringName> KeshActionRegistry::get_action_names() const {
	Vector<StringName> names;
	names.resize(actions.size());
	int64_t i = 0;
	for (const KeyValue<StringName, Entry> &E : actions) {
		names.write[i] = E.key; // 4.8 Vector: writes go through write[]
		i++;
	}
	names.sort_custom<KeshActionRegistryPrivate::StringNameAlphabetical>();
	return names;
}
