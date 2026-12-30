// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_action_list.h"

#include "core/error/error_macros.h"
#include "core/input/kesh_input_bindings.h"
#include "core/object/class_db.h"

void KeshActionList::rebuild_cache() const {
	cache.clear();
	for (int i = 0; i < entries.size(); i++) {
		Variant row_variant = entries[i];
		if (row_variant.get_type() != Variant::DICTIONARY) {
			ERR_PRINT("Action list entry is not a dictionary; skipped.");
			continue;
		}
		const Dictionary row = row_variant;
		const StringName action = row.get("action", StringName());
		if (action == StringName()) {
			ERR_PRINT("Action list entry carries no action name; skipped.");
			continue;
		}

		KeshActionEntry entry;
		entry.action = action;
		const Array bindings = row.get("bindings", Array());
		for (int b = 0; b < bindings.size(); b++) {
			Variant binding_variant = bindings[b];
			if (binding_variant.get_type() != Variant::DICTIONARY) {
				ERR_PRINT(vformat("Action '%s' has a default binding that is not a dictionary; skipped.", action));
				continue;
			}
			KeshBindingConfig config;
			if (!KeshInputBindings::config_from_dict(binding_variant, config)) {
				ERR_PRINT(vformat("Action '%s' has a malformed default binding; skipped.", action));
				continue;
			}
			entry.default_bindings.push_back(config);
		}
		cache.push_back(entry);
	}
	cache_dirty = false;
}
int KeshActionList::find_entry_index(const StringName &p_action) const {
	for (int i = 0; i < entries.size(); i++) {
		Variant row_variant = entries[i];
		if (row_variant.get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary row = row_variant;
		if ((StringName)row.get("action", StringName()) == p_action) {
			return i;
		}
	}
	return -1;
}

bool KeshActionList::has_action(const StringName &p_action) const {
	if (cache_dirty) {
		rebuild_cache();
	}
	for (const KeshActionEntry &entry : cache) {
		if (entry.action == p_action) {
			return true;
		}
	}
	return false;
}

PackedStringArray KeshActionList::get_action_names() const {
	if (cache_dirty) {
		rebuild_cache();
	}
	PackedStringArray names;
	for (const KeshActionEntry &entry : cache) {
		names.push_back(String(entry.action));
	}
	return names;
}

static bool validate_binding_array(const Array &p_bindings, const StringName &p_action) {
	for (int i = 0; i < p_bindings.size(); i++) {
		Variant binding_variant = p_bindings[i];
		KeshBindingConfig config;
		if (binding_variant.get_type() != Variant::DICTIONARY || !KeshInputBindings::config_from_dict(binding_variant, config)) {
			ERR_FAIL_V_MSG(false, vformat("Default bindings for action '%s' contain a malformed entry (position %d).", p_action, i));
		}
	}
	return true;
}

bool KeshActionList::add_entry(const StringName &p_action, const Array &p_default_bindings) {
	ERR_FAIL_COND_V_MSG(p_action == StringName(), false, "Cannot add an action list entry without an action name.");
	if (find_entry_index(p_action) >= 0) {
		WARN_PRINT(vformat("Action list already carries action '%s'; entries are added once per action - "
				"use set_default_bindings to change it.", p_action));
		return false;
	}
	if (!validate_binding_array(p_default_bindings, p_action)) {
		return false;
	}

	Dictionary row;
	row["action"] = p_action;
	row["bindings"] = p_default_bindings;
	entries.push_back(row);
	invalidate_cache();
	return true;
}

bool KeshActionList::set_default_bindings(const StringName &p_action, const Array &p_default_bindings) {
	const int index = find_entry_index(p_action);
	if (index < 0) {
		WARN_PRINT(vformat("Cannot set default bindings: action '%s' is not in this list.", p_action));
		return false;
	}
	if (!validate_binding_array(p_default_bindings, p_action)) {
		return false;
	}

	// Round-trip through a copy: the stored handle copy-on-writes, and the
	// replaced row goes back through Array::set.
	Dictionary row = entries[index];
	if (row["bindings"] == p_default_bindings) {
		return true;
	}
	row["bindings"] = p_default_bindings;
	entries.set(index, row);
	invalidate_cache();
	return true;
}

bool KeshActionList::remove_entry(const StringName &p_action) {
	const int index = find_entry_index(p_action);
	if (index < 0) {
		WARN_PRINT(vformat("Cannot remove action '%s': it is not in this list.", p_action));
		return false;
	}
	entries.remove_at(index);
	invalidate_cache();
	return true;
}

int KeshActionList::get_default_binding_count(const StringName &p_action) const {
	const Vector<KeshBindingConfig> *bindings = find_default_bindings(p_action);
	return bindings == nullptr ? 0 : bindings->size();
}

const Vector<KeshActionEntry> &KeshActionList::get_action_entries() const {
	if (cache_dirty) {
		rebuild_cache();
	}
	return cache;
}

const Vector<KeshBindingConfig> *KeshActionList::find_default_bindings(const StringName &p_action) const {
	if (cache_dirty) {
		rebuild_cache();
	}
	for (const KeshActionEntry &entry : cache) {
		if (entry.action == p_action) {
			return &entry.default_bindings;
		}
	}
	return nullptr;
}

Array KeshActionList::get_entries() const {
	return entries.duplicate(false); // outer copy: callers cannot mutate the stored rows behind the mutators
}

void KeshActionList::set_entries(const Array &p_entries) {
	if (entries == p_entries) {
		return;
	}
	entries = p_entries;
	invalidate_cache();
}

String KeshActionList::get_display_name() const {
	return display_name;
}

void KeshActionList::set_display_name(const String &p_display_name) {
	display_name = p_display_name;
}

void KeshActionList::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_display_name"), &KeshActionList::get_display_name);
	ClassDB::bind_method(D_METHOD("set_display_name", "display_name"), &KeshActionList::set_display_name);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "display_name"), "set_display_name", "get_display_name");
	ClassDB::bind_method(D_METHOD("get_entries"), &KeshActionList::get_entries);
	ClassDB::bind_method(D_METHOD("set_entries", "entries"), &KeshActionList::set_entries);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "entries", PROPERTY_HINT_ARRAY_TYPE, "Dictionary"), "set_entries", "get_entries");
	ClassDB::bind_method(D_METHOD("has_action", "action"), &KeshActionList::has_action);
	ClassDB::bind_method(D_METHOD("get_action_names"), &KeshActionList::get_action_names);
	ClassDB::bind_method(D_METHOD("add_entry", "action", "default_bindings"), &KeshActionList::add_entry);
	ClassDB::bind_method(D_METHOD("set_default_bindings", "action", "default_bindings"), &KeshActionList::set_default_bindings);
	ClassDB::bind_method(D_METHOD("remove_entry", "action"), &KeshActionList::remove_entry);
	ClassDB::bind_method(D_METHOD("get_default_binding_count", "action"), &KeshActionList::get_default_binding_count);
}
