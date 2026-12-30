// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_value.h"
#include "core/io/resource.h"
#include "core/string/string_name.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h" // PackedStringArray arrives through this (typedef Vector<String>)

// One action + its default binds, kept TOGETHER so no parallel-structure
// length bugs can form. The internal read shape of the list asset.
struct KeshActionEntry
{
	StringName action;
	Vector<KeshBindingConfig> default_bindings;
};

// The list asset: declares which actions travel together and what their
// DEFAULT BindingConfigs are. Inert data - registering it (validating its
// action names against the registry) and overlaying user choices are the
// InputBindings object's jobs. The serialized `entries` array is the authoring
// surface; C++ readers go through the POD cache rebuilt from it.
class KeshActionList : public Resource
{
	GDCLASS(KeshActionList, Resource)

public:
	// The stable display name (R3: page == list): what a bind-keys screen
	// titles the list's page with. Identity stays the resource path; this is
	// presentation only, empty until a registrar gives the list its title.
	String get_display_name() const;
	void set_display_name(const String &p_display_name);

	bool has_action(const StringName &p_action) const;
	PackedStringArray get_action_names() const; // authored order

	// One entry per action: adding a name the list already carries is refused.
	// p_default_bindings is an array of BindingConfig dictionaries (the shape
	// KeshInputBindings::config_to_dict writes).
	bool add_entry(const StringName &p_action, const Array &p_default_bindings);
	bool set_default_bindings(const StringName &p_action, const Array &p_default_bindings); // false = unknown action
	bool remove_entry(const StringName &p_action);                                          // false = unknown action

	int get_default_binding_count(const StringName &p_action) const; // 0 also for unknown actions

	// The serialized authoring shape (one Dictionary per action, authored
	// order): { action: StringName, bindings: Array[BindingConfig dict] }.
	// get/set_entries are the resource I/O path; ordinary edits go through
	// the mutators, which keep the cache in step.
	Array get_entries() const;
	void set_entries(const Array &p_entries); // replaces the whole set; the load and duplicate path

	// C++ read surface (linear search: a list is small by construction;
	// dangling action names are the registrar's problem, not this class's).
	const Vector<KeshActionEntry> &get_action_entries() const;
	const Vector<KeshBindingConfig> *find_default_bindings(const StringName &p_action) const; // null = unknown action

protected:
	static void _bind_methods();

private:
	String display_name; // the page title, see get_display_name
	Array entries;       // Dictionary rows, see get_entries

	mutable Vector<KeshActionEntry> cache;
	mutable bool cache_dirty = true;

	void invalidate_cache() { cache_dirty = true; }
	void rebuild_cache() const; // parses entries into cache; skips malformed rows with an error log
	int find_entry_index(const StringName &p_action) const; // authored index into `entries`, -1 = unknown
};
