// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_registry.h"
#include "core/input/kesh_input_value.h"
#include "core/string/string_name.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"

class KeshActionList;
class KeshActionRegistry;

// The engine-side config: the single truth of effective keybinds - stored
// user choices over each registered list's asset-held defaults. Plain member
// of the Input singleton; loaded from and saved to the user config dir.
// Rows materialize per (action, Player Index): the first stored change to an
// (action, index) pair copies that index's current defaults in, and from then
// on the stored rows are the truth for that pair. Untouched pairs keep
// following the asset's defaults live - that is the drift law's
// "propagates only where the user never overrode". Every mutator validates
// against Binding Uniqueness first: within one (list, Player Index, chord)
// exactly one action; a violation refused here is a developer error, loudly
// logged, stored as nothing, and fails the process at exit.
class KeshInputBindings
{
public:
	// The canonical serialized form of one BindingConfig, shared by the
	// config file and the script-visible surface:
	// { source_type, source_code, modifiers: [{type, code}], player_index,
	//   deadzone, sensitivity, axis: [{type, code, x, y}] }.
	// An axis list with entries makes the Logical Axis form; empty = single source.
	static Dictionary config_to_dict(const KeshBindingConfig &p_config);
	static bool config_from_dict(const Dictionary &p_dict, KeshBindingConfig &r_config); // false = malformed

	static StringName ui_list_name();           // the implicit "ui" list's config name
	static const String &get_default_config_path(); // user://config/input_bindings.cfg

	// Declared here, defined in the cpp: completes the list Ref members here.
	~KeshInputBindings();

	// Test seam: validate against this registry instead of the Input
	// singleton's. Engine boot leaves it null.
	void set_registry(KeshActionRegistry *p_registry);

	// Builds the engine-owned "ui" list from the legacy builtin names (the
	// registry must hold them already) and registers it. Defaults exist at
	// index 0 only, on every Window, regardless of who owns the keyboard.
	void load_builtin();
	Ref<KeshActionList> get_ui_list() const;

	// Validates the list's action names against the registry (dangling names
	// warn and skip their rows; the list still registers), then records it.
	// Re-registering the same object is a silent no-op; a second object
	// claiming a used config name is refused as a conflict. Lists without a
	// resource path never reach the config file (only "ui" and scanned files
	// carry a name).
	bool register_list(const Ref<KeshActionList> &p_list, String &r_error);
	bool is_list_registered(const Ref<KeshActionList> &p_list) const;
	Ref<KeshActionList> find_list_by_name(const StringName &p_name) const; // null = unregistered
	Vector<Ref<KeshActionList>> get_registered_lists() const; // registration order

	// Stored rows for that (action, index) when materialized, the list's
	// defaults otherwise; empty for unknown actions and for pairs nobody
	// bound. Unregistered lists are a programming error.
	Vector<KeshBindingConfig> get_bindings(const Ref<KeshActionList> &p_list, const StringName &p_action, int p_player_index) const;

	// Settings-page pre-check (the rejection workflow): false fills r_error
	// naming the colliding row. Same-action re-use of a chord is not a
	// collision; chords of a Logical Axis count one by one.
	bool check_binding_unique(const Ref<KeshActionList> &p_list, const StringName &p_action, const KeshBindingConfig &p_config, String &r_error) const;

	// Mutators validate first (check_binding_unique over the would-be stored
	// set), then replace rows and save; each is a full store, never partial.
	// add_binding materializes the pair from its current defaults on first
	// touch; identical stored values are a silent no-op.
	void add_binding(const Ref<KeshActionList> &p_list, const StringName &p_action, const KeshBindingConfig &p_config);
	// Value identity; unbound value = loud no-op
	void remove_binding(const Ref<KeshActionList> &p_list, const StringName &p_action, const KeshBindingConfig &p_config);
	void restore_binding_defaults(const Ref<KeshActionList> &p_list, const StringName &p_action, int p_player_index);       // un-materialize that pair
	// Un-materialize every pair
	void restore_list_defaults(const Ref<KeshActionList> &p_list);

	// Loads scanned KeshActionList assets from the boot scan dirs (a changed
	// or unreadable list file fails the boot), then the config file: missing
	// = fresh defaults, corrupt = warn and rebuild from defaults, chord
	// collision or action-name drift against the loaded lists fails the load
	// with r_error naming the row (unknown list sections warn and skip).
	bool load(const PackedStringArray &p_scan_dirs, String &r_error);
	bool load_from_file(const String &p_path, const PackedStringArray &p_scan_dirs, String &r_error);

	// Writes stored rows only (defaults stay in the asset); creates the
	// config directory on first save. Mutators call it after each change.
	void save(String &r_error);

	// The central hook seats (round #7): the one home of the pre-UI, post-UI
	// and post-game hook Consumers - the central dispatcher's own seats, one
	// table for every Window. Registrations mint the same Consumer-owned
	// handles; entries registered mid-pass join at the next pass head.
	Ref<KeshInputRegistration> add_pre_ui_hook(const Ref<KeshInputConsumer> &p_consumer, int p_priority);
	Ref<KeshInputRegistration> add_post_ui_hook(const Ref<KeshInputConsumer> &p_consumer, int p_priority);
	Ref<KeshInputRegistration> add_post_game_hook(const Ref<KeshInputConsumer> &p_consumer, int p_priority);

	KeshInputBindingHolder &get_input_registrations() { return hook_registrations; } // engine-internal: the center's seats; the pass head applies and dispatches them

private:
	struct ActionRows
	{
		StringName action;
		Vector<KeshBindingConfig> bindings;        // stored configs of all materialized indices
		HashSet<int> materialized_indices;         // pair override; empty set = pure defaults
	};
	struct ListRows
	{
		Ref<KeshActionList> list; // asset ref identifies WHICH list
		Vector<ActionRows> actions;
	};

	StringName list_name_of(const Ref<KeshActionList> &p_list) const; // config name; empty = anonymous

	KeshActionRegistry *registry_override = nullptr;
	KeshInputBindingHolder hook_registrations; // the global hook seats (round #7): PRE_UI, POST_UI, POST_GAME
	Ref<KeshActionList> ui_list;
	Vector<ListRows> lists; // linear at both levels: these tables are small by construction

	KeshActionRegistry &registry() const;
	ListRows *find_list_rows(const Ref<KeshActionList> &p_list);
	const ListRows *find_list_rows(const Ref<KeshActionList> &p_list) const;
	ActionRows *find_action_rows(ListRows &p_rows, const StringName &p_action);
	const ActionRows *find_action_rows(const ListRows &p_rows, const StringName &p_action) const;
	static bool pair_materialized(const ActionRows &p_rows, int p_index) { return p_rows.materialized_indices.has(p_index); }
	void materialize_index(ListRows &p_rows, ActionRows &p_actions, int p_index);
	void clear_rows();
	bool scan_list_assets(const PackedStringArray &p_dirs, String &r_error);
	bool validate_loaded_rows(const ListRows &p_rows, String &r_error) const;
};
