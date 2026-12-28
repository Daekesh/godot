// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_input_bindings)

#include "core/config/project_settings.h"
#include "core/input/input_enums.h" // JoyButton::A for the Index Set door
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/os/keyboard.h" // Key::CTRL for the built-in-modifiers guard

namespace TestKeshInputBindings {

static Ref<KeshInputAction> make_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	return asset;
}

static KeshBindingConfig make_config(int p_code, int p_player_index = 0) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(p_player_index);
	return config;
}

static KeshBindingConfig make_axis_config(int p_code_a, int p_code_b, int p_player_index = 0) {
	KeshBindingConfig config;
	KeshLogicalAxis axis;
	axis.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code_a }, Vector2(-1, 0));
	axis.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code_b }, Vector2(1, 0));
	config.set_axis(axis);
	config.set_player_index(p_player_index);
	return config;
}

static Ref<KeshActionList> make_list(const String &p_action, const Vector<KeshBindingConfig> &p_defaults = Vector<KeshBindingConfig>()) {
	Array bindings;
	for (const KeshBindingConfig &config : p_defaults) {
		bindings.push_back(KeshInputBindings::config_to_dict(config));
	}
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

static int source_code_at(const Vector<KeshBindingConfig> &p_configs, int p_position) {
	REQUIRE(p_configs.size() > p_position);
	return static_cast<int>(p_configs[p_position].get_source().code);
}

TEST_CASE("[Kesh][InputBindings] defaults serve an untouched pair; the first change freezes exactly that pair") {
	KeshActionRegistry registry;
	REQUIRE(registry.register_action(make_action("kesh_ib_fire"), "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	Ref<KeshActionList> list = make_list("kesh_ib_fire", { make_config(1, 0), make_config(2, 1) });

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	REQUIRE(bindings.register_list(list, error));

	// Untouched pairs answer from the asset, sliced per Player Index.
	CHECK(bindings.get_bindings(list, "kesh_ib_fire", 0).size() == 1);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 0) == 1);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 1), 0) == 2);

	// The first stored change copies the pair's current defaults in, then the
	// new binding joins them: the stored rows are the truth for (fire, index 0).
	bindings.add_binding(list, "kesh_ib_fire", make_config(9, 0));
	REQUIRE(bindings.get_bindings(list, "kesh_ib_fire", 0).size() == 2);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 0) == 1);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 1) == 9);

	// Index 1 is untouched: asset default edits propagate there, not to index 0.
	Array new_defaults;
	new_defaults.push_back(KeshInputBindings::config_to_dict(make_config(3, 0)));
	new_defaults.push_back(KeshInputBindings::config_to_dict(make_config(7, 1)));
	REQUIRE(list->set_default_bindings("kesh_ib_fire", new_defaults));
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 1), 0) == 7);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 0) == 1); // the frozen copy, not 3
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 1) == 9);

	// Restore re-attaches index 0 to the (current) defaults; list restore covers all pairs.
	bindings.restore_binding_defaults(list, "kesh_ib_fire", 0);
	REQUIRE(bindings.get_bindings(list, "kesh_ib_fire", 0).size() == 1);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 0) == 3);
	bindings.add_binding(list, "kesh_ib_fire", make_config(8, 0));
	REQUIRE(bindings.get_bindings(list, "kesh_ib_fire", 0).size() == 2);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 1) == 8);
	bindings.restore_list_defaults(list);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 0), 0) == 3);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_fire", 1), 0) == 7);
}

TEST_CASE("[Kesh][InputBindings] removing to nothing stays unbound; only restore revives defaults") {
	KeshActionRegistry registry;
	REQUIRE(registry.register_action(make_action("kesh_ib_unbound"), "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	Ref<KeshActionList> list = make_list("kesh_ib_unbound", { make_config(1, 0) });

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	REQUIRE(bindings.register_list(list, error));

	// Touching the pair copies the default in; emptying the stored rows again
	// leaves the pair materialized-but-empty - UNBOUND, no defaults served.
	bindings.add_binding(list, "kesh_ib_unbound", make_config(9, 0));
	REQUIRE(bindings.get_bindings(list, "kesh_ib_unbound", 0).size() == 2); // copied [1] joined by [9]
	bindings.remove_binding(list, "kesh_ib_unbound", make_config(1, 0));
	bindings.remove_binding(list, "kesh_ib_unbound", make_config(9, 0));
	CHECK(bindings.get_bindings(list, "kesh_ib_unbound", 0).is_empty());
	bindings.add_binding(list, "kesh_ib_unbound", make_config(9, 0));
	REQUIRE(bindings.get_bindings(list, "kesh_ib_unbound", 0).size() == 1); // defaults did not sneak back

	// Removing a value that is not stored, or a pair never stored, changes nothing.
	bindings.remove_binding(list, "kesh_ib_unbound", make_config(123, 0));
	REQUIRE(bindings.get_bindings(list, "kesh_ib_unbound", 0).size() == 1);
	bindings.remove_binding(list, "kesh_ib_unbound", make_config(123, 5)); // never materialized: a warned no-op
	bindings.restore_binding_defaults(list, "kesh_ib_unbound", 0);
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_unbound", 0), 0) == 1);
}

TEST_CASE("[Kesh][InputBindings] Binding Uniqueness: one chord, one action, per (list, index)") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> asset_a = make_action("kesh_ib_a");
	asset_a->set_type(KeshInputAction::Type::AXIS_1D); // shape law: the case's axis row at line below needs an Axis-shaped asset
	REQUIRE(registry.register_action(asset_a, "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	REQUIRE(registry.register_action(make_action("kesh_ib_b"), "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	Ref<KeshActionList> first = make_list("kesh_ib_a");
	first->add_entry("kesh_ib_b", Array());
	Ref<KeshActionList> second = make_list("kesh_ib_a"); // same action, different list

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	REQUIRE(bindings.register_list(first, error));
	REQUIRE(bindings.register_list(second, error));

	bindings.add_binding(first, "kesh_ib_a", make_config(5, 0));

	// The taken chord at the same (list, index) is refused for another action...
	CHECK_FALSE(bindings.check_binding_unique(first, "kesh_ib_b", make_config(5, 0), error));
	CHECK(error.contains("Binding Uniqueness"));
	CHECK(error.contains("kesh_ib_a")); // the error names the row that holds the chord
	// ...while the owning action may re-use its own chord, and other indices are a feature.
	CHECK(bindings.check_binding_unique(first, "kesh_ib_a", make_config(5, 0), error));
	CHECK(bindings.check_binding_unique(first, "kesh_ib_b", make_config(5, 1), error));
	// Two lists sharing one chord is legal data (Priority arbitrates at Resolution).
	CHECK(bindings.check_binding_unique(second, "kesh_ib_a", make_config(5, 0), error));

	// A refused add leaves the action exactly as it was: still on pure defaults.
	bindings.add_binding(first, "kesh_ib_b", make_config(5, 0));
	CHECK(bindings.get_bindings(first, "kesh_ib_b", 0).is_empty());

	// A Logical Axis counts each of its inputs: one shared input is one collision.
	bindings.add_binding(first, "kesh_ib_a", make_axis_config(40, 41, 1));
	CHECK_FALSE(bindings.check_binding_unique(first, "kesh_ib_b", make_config(41, 1), error));
	CHECK(bindings.check_binding_unique(first, "kesh_ib_b", make_config(42, 1), error));
}

TEST_CASE("[Kesh][InputBindings] the config file round-trips stored pairs only") {
	const String list_dir = "user://kesh_bindings_test";
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(list_dir));
	const String list_path = list_dir.path_join("fight.tres");
	const String &cfg_path = KeshInputBindings::get_default_config_path();

	Ref<KeshActionList> saved_list = make_list("kesh_ib_fire", { make_config(1, 0), make_config(2, 1) });
	REQUIRE(ResourceSaver::save(saved_list, list_path) == OK);

	KeshActionRegistry registry;
	REQUIRE(registry.register_action(make_action("kesh_ib_fire"), "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	Ref<KeshActionList> list = ResourceLoader::load(list_path);
	REQUIRE(list.is_valid());

	KeshInputBindings first;
	first.set_registry(&registry);
	String error;
	REQUIRE(first.register_list(list, error));
	first.add_binding(list, "kesh_ib_fire", make_config(9, 0)); // copies [1], joins [1, 9]; saves through the default path
	first.save(error);
	CHECK(error.is_empty());

	// A fresh object loads the file back: stored pair from the file, untouched pair from the asset.
	// (Registration first: the drift law can only judge rows of lists it knows.)
	KeshInputBindings second;
	second.set_registry(&registry);
	REQUIRE(second.register_list(list, error));
	REQUIRE(second.load_from_file(cfg_path, PackedStringArray(), error));
	REQUIRE(second.get_bindings(list, "kesh_ib_fire", 0).size() == 2);
	CHECK(source_code_at(second.get_bindings(list, "kesh_ib_fire", 0), 0) == 1); // the copied default rode along
	CHECK(source_code_at(second.get_bindings(list, "kesh_ib_fire", 0), 1) == 9);
	CHECK(second.get_bindings(list, "kesh_ib_fire", 1).size() == 1); // the untouched pair was never written

	// An emptied pair survives the round-trip as UNBOUND, not as defaults.
	second.remove_binding(list, "kesh_ib_fire", make_config(9, 0));
	second.remove_binding(list, "kesh_ib_fire", make_config(1, 0)); // saves the empty pair
	KeshInputBindings third;
	third.set_registry(&registry);
	REQUIRE(third.register_list(list, error));
	REQUIRE(third.load_from_file(cfg_path, PackedStringArray(), error));
	CHECK(third.get_bindings(list, "kesh_ib_fire", 0).is_empty());
	CHECK(third.get_bindings(list, "kesh_ib_fire", 1).size() == 1);

	// Leave the user config dir as it was found.
	Ref<DirAccess> dir = DirAccess::open("user://");
	if (dir.is_valid()) {
		dir->remove("config/input_bindings.cfg");
		dir->make_dir_recursive("kesh_bindings_test"); // no-op if present; keeps remove_file scoping simple
		dir->remove(list_path.replace_first("user://", ""));
	}
}

TEST_CASE("[Kesh][InputBindings] the drift law prunes loaded rows; unknown lists and corruption never burn the boot") {
	const String list_dir = "user://kesh_bindings_test";
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(list_dir));
	const String list_path = list_dir.path_join("drift.tres");
	const String cfg_path = list_dir.path_join("drift.cfg");

	Ref<KeshActionList> saved_list = make_list("kesh_ib_live");
	REQUIRE(ResourceSaver::save(saved_list, list_path) == OK);

	KeshActionRegistry registry;
	REQUIRE(registry.register_action(make_action("kesh_ib_live"), "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	Ref<KeshActionList> list = ResourceLoader::load(list_path);
	REQUIRE(list.is_valid());

	// A hand-written file: one live pair, one action that left the List, one foreign list section.
	ConfigFile config;
	Dictionary live_pairs;
	Array live_configs;
	live_configs.push_back(KeshInputBindings::config_to_dict(make_config(9, 0)));
	live_pairs[0] = live_configs;
	config.set_value(list_path, "kesh_ib_live", live_pairs);
	Dictionary gone_pairs;
	gone_pairs[0] = Array();
	config.set_value(list_path, "kesh_ib_gone", gone_pairs);
	Dictionary foreign_pairs;
	foreign_pairs[0] = Array();
	config.set_value("res://lists/left_the_project.tres", "kesh_ib_live", foreign_pairs);
	REQUIRE(config.save(cfg_path) == OK);

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	REQUIRE(bindings.register_list(list, error));
	REQUIRE(bindings.load_from_file(cfg_path, PackedStringArray(), error)); // warnings, not failure
	CHECK(source_code_at(bindings.get_bindings(list, "kesh_ib_live", 0), 0) == 9);
	CHECK(bindings.find_list_by_name("res://lists/left_the_project.tres").is_null());

	// Unreadable user state: warn, rebuild from defaults, keep booting.
	Ref<FileAccess> garbage = FileAccess::open(cfg_path, FileAccess::WRITE);
	REQUIRE(garbage.is_valid());
	garbage->store_string("]]not a config file[[");
	garbage.unref();
	REQUIRE(bindings.load_from_file(cfg_path, PackedStringArray(), error));
	CHECK(bindings.get_bindings(list, "kesh_ib_live", 0).is_empty()); // back on the asset defaults (empty here)

	Ref<DirAccess> dir = DirAccess::open("user://");
	if (dir.is_valid()) {
		dir->remove(list_dir.replace_first("user://", "") + "/drift.cfg");
		dir->remove(list_dir.replace_first("user://", "") + "/drift.tres");
	}
}

TEST_CASE("[Kesh][SceneTree][InputBindings] a stored chord collision fails the load, naming the rows") {
	const String list_dir = "user://kesh_bindings_test";
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(list_dir));
	const String cfg_path = list_dir.path_join("clash.cfg");

	// Write against the ui list's fixed name: it exists in every fresh bindings object after load_builtin.
	KeshActionRegistry registry;
	registry.load_builtin(); // ui_* registered, so the ui list holds them

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	bindings.load_builtin();
	const String ui_name = String(KeshInputBindings::ui_list_name());

	// One chord, two actions, one (list, index): exactly what Binding Uniqueness forbids.
	ConfigFile clashing;
	Dictionary accept_pairs;
	Array accept_configs;
	accept_configs.push_back(KeshInputBindings::config_to_dict(make_config(5, 0)));
	accept_pairs[0] = accept_configs;
	clashing.set_value(ui_name, "ui_use", accept_pairs);
	Dictionary cancel_pairs;
	Array cancel_configs;
	cancel_configs.push_back(KeshInputBindings::config_to_dict(make_config(5, 0)));
	cancel_pairs[0] = cancel_configs;
	clashing.set_value(ui_name, "ui_cancel", cancel_pairs);
	REQUIRE(clashing.save(cfg_path) == OK);

	String error;
	CHECK_FALSE(bindings.load_from_file(cfg_path, PackedStringArray(), error));
	CHECK(error.contains("Binding Uniqueness"));
	CHECK(error.contains("ui_use"));
	CHECK(error.contains("ui_cancel"));
	// A failed load leaves the rows untrusted: pure defaults.
	Ref<KeshActionList> ui = bindings.get_ui_list();
	REQUIRE(ui.is_valid());
	CHECK(bindings.get_bindings(ui, "ui_use", 0).size() >= 1); // the asset default, not the stored code 5
	CHECK(source_code_at(bindings.get_bindings(ui, "ui_use", 0), 0) != 5);

	Ref<DirAccess> dir = DirAccess::open("user://");
	if (dir.is_valid()) {
		dir->remove(list_dir.replace_first("user://", "") + "/clash.cfg");
	}
}

TEST_CASE("[Kesh][SceneTree][InputBindings] the engine ui list defaults to index 0 only") {
	KeshActionRegistry registry;
	registry.load_builtin(); // the ui_* set, engine builtins first

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	bindings.load_builtin();

	Ref<KeshActionList> ui = bindings.get_ui_list();
	REQUIRE(ui.is_valid());
	CHECK(bindings.find_list_by_name(KeshInputBindings::ui_list_name()) == ui);
	CHECK(ui->has_action("ui_use"));
	CHECK(ui->has_action("ui_cancel"));

	const Vector<KeshBindingConfig> accept_at_zero = bindings.get_bindings(ui, "ui_use", 0);
	CHECK_FALSE(accept_at_zero.is_empty()); // engine-defaulted: Enter and friends
	for (const KeshBindingConfig &config : accept_at_zero) {
		CHECK(config.get_player_index() == 0); // index 0 only, regardless of Window
		CHECK(config.get_required_modifiers().is_empty()); // Enter presses bare
	}

	// Built-in modifiers must survive into the rows: a mask is MD_* bits and
	// Key::CTRL is a code, and an old bug met the two - every modifier row
	// arrived bare and silently hijacked plain keys in game towers.
	bool select_all_seen = false;
	for (const KeshBindingConfig &config : bindings.get_bindings(ui, "ui_text_select_all", 0)) {
		select_all_seen = true;
		CHECK(config.get_required_modifiers().size() == 1); // exactly the one Ctrl
		CHECK(config.get_required_modifiers()[0].code == static_cast<int64_t>(Key::CTRL));
	}
	CHECK(select_all_seen); // ui_text_select_all rows exist to check
	CHECK(bindings.get_bindings(ui, "ui_use", 1).is_empty()); // a second seat drives no UI with these

	bindings.load_builtin(); // repeated boot-path load keeps the same list object
	CHECK(bindings.get_ui_list() == ui);
}

TEST_CASE("[Kesh][InputBindings] registration: one object one seat, order kept, null refused") {
	KeshActionRegistry registry;
	REQUIRE(registry.register_action(make_action("kesh_ib_x"), "test") == KeshActionRegistry::RegisterResult::REGISTERED);

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> none;
	CHECK_FALSE(bindings.register_list(none, error));

	Ref<KeshActionList> first = make_list("kesh_ib_x");
	Ref<KeshActionList> second = make_list("kesh_ib_x"); // anonymous lists carry no name to collide over
	CHECK_FALSE(bindings.is_list_registered(first));
	REQUIRE(bindings.register_list(first, error));
	REQUIRE(bindings.register_list(first, error)); // same object again: silent no-op, still one seat
	REQUIRE(bindings.register_list(second, error));
	CHECK(bindings.is_list_registered(second));

	const Vector<Ref<KeshActionList>> registered = bindings.get_registered_lists();
	REQUIRE(registered.size() == 2);
	CHECK(registered.get(0) == first); // registration order kept
	CHECK(registered.get(1) == second);

	// Reading or writing an unregistered list is a programming error: loud, empty, no crash.
	CHECK(bindings.get_bindings(second, "kesh_ib_x", 0).size() == 0); // registered again is fine
	Ref<KeshActionList> outsider = make_list("kesh_ib_x");
	bindings.add_binding(outsider, "kesh_ib_x", make_config(1, 0)); // refused
	CHECK(bindings.get_registered_lists().size() == 2);
}

TEST_CASE("[Kesh][InputBindings] R24: a negative Multiplier never meets an UNSIGNED Axis") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> throttle = make_action("kesh_ib_throttle");
	throttle->set_type(KeshInputAction::Type::AXIS_1D);
	throttle->set_axis_range(KeshInputAction::AxisRange::UNSIGNED);
	REQUIRE(registry.register_action(throttle, "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	Ref<KeshInputAction> steer = make_action("kesh_ib_steer");
	steer->set_type(KeshInputAction::Type::AXIS_1D); // SIGNED by default: the full range is lawful
	REQUIRE(registry.register_action(steer, "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	REQUIRE(registry.register_action(make_action("kesh_ib_plain"), "test") == KeshActionRegistry::RegisterResult::REGISTERED); // Bool

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_ib_throttle", Array());
	list->add_entry("kesh_ib_steer", Array());
	list->add_entry("kesh_ib_plain", Array());

	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	REQUIRE(bindings.register_list(list, error));

	KeshBindingConfig negative;
	KeshLogicalAxis legs;
	legs.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 70 }, Vector2(-1, 0));
	negative.set_axis(legs);

	CHECK_FALSE(bindings.check_binding_unique(list, "kesh_ib_throttle", negative, error)); // the settings door refuses
	CHECK(error.contains("kesh_ib_throttle")); // the message names the action...
	CHECK(error.contains("refused")); // ...and the law it broke
	CHECK(bindings.check_binding_unique(list, "kesh_ib_steer", negative, error)); // the SIGNED domain accepts the same leg
	KeshBindingConfig plain_row;
	plain_row.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 77 }); // source form: no Multiplier, and shape-lawful on any asset
	CHECK(bindings.check_binding_unique(list, "kesh_ib_plain", plain_row, error)); // presence answers carry no range to violate

	// The config-load door: the violating row is skipped with a warning, siblings stand.
	const String list_dir = "user://kesh_bindings_test";
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(list_dir));
	const String list_path = list_dir.path_join("r24.tres");
	const String cfg_path = list_dir.path_join("r24.cfg");
	Ref<KeshActionList> saved = make_list("kesh_ib_throttle");
	REQUIRE(ResourceSaver::save(saved, list_path) == OK);

	ConfigFile config;
	Dictionary pairs;
	Array configs;
	KeshBindingConfig good;
	good.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 88 }); // source form: no Multiplier, never refused
	configs.push_back(KeshInputBindings::config_to_dict(good));
	configs.push_back(KeshInputBindings::config_to_dict(negative));
	pairs[0] = configs;
	config.set_value(list_path, "kesh_ib_throttle", pairs);
	REQUIRE(config.save(cfg_path) == OK);

	Ref<KeshActionList> reloaded_list = ResourceLoader::load(list_path);
	REQUIRE(reloaded_list.is_valid());
	KeshInputBindings reloaded;
	reloaded.set_registry(&registry);
	REQUIRE(reloaded.register_list(reloaded_list, error));
	REQUIRE(reloaded.load_from_file(cfg_path, PackedStringArray(), error)); // warnings, not failure
	const Vector<KeshBindingConfig> rows = reloaded.get_bindings(reloaded_list, "kesh_ib_throttle", 0);
	REQUIRE(rows.size() == 1); // the refused row never reached the ledger
	CHECK(source_code_at(rows, 0) == 88);

	// The asset-default door: a violating authored default is skipped at materialize.
	Ref<KeshActionList> defaulted;
	defaulted.instantiate();
	defaulted->add_entry("kesh_ib_throttle", Array { KeshInputBindings::config_to_dict(negative) });
	KeshInputBindings materialized;
	materialized.set_registry(&registry);
	REQUIRE(materialized.register_list(defaulted, error));
	CHECK(materialized.get_bindings(defaulted, "kesh_ib_throttle", 0).is_empty());
}

TEST_CASE("[Kesh][InputBindings] R18: a Logical Axis row never meets a presence-shaped Action") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> pulse;
	pulse.instantiate();
	pulse->set_action_name("kesh_ib_pulse");
	pulse->set_type(KeshInputAction::Type::STATELESS);
	pulse->set_filter(KeshInputAction::Filter::BOTH);
	REQUIRE(registry.register_action(pulse, "test") == KeshActionRegistry::RegisterResult::REGISTERED);
	REQUIRE(registry.register_action(make_action("kesh_ib_press"), "test") == KeshActionRegistry::RegisterResult::REGISTERED); // Bool by default
	Ref<KeshInputAction> axis;
	axis.instantiate();
	axis->set_action_name("kesh_ib_axis");
	axis->set_type(KeshInputAction::Type::AXIS_1D);
	axis->set_filter(KeshInputAction::Filter::BOTH);
	REQUIRE(registry.register_action(axis, "test") == KeshActionRegistry::RegisterResult::REGISTERED);

	KeshBindingConfig axis_form;
	KeshLogicalAxis legs;
	legs.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 70 }, Vector2(1, 0));
	axis_form.set_axis(legs);
	KeshBindingConfig source_form;
	source_form.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 71 });

	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry("kesh_ib_pulse", Array());
	list->add_entry("kesh_ib_press", Array());
	list->add_entry("kesh_ib_axis", Array());
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;
	REQUIRE(bindings.register_list(list, error));

	// The settings door: the shape mismatch is a registration error, both presence types.
	CHECK_FALSE(bindings.check_binding_unique(list, "kesh_ib_press", axis_form, error));
	CHECK(error.contains("kesh_ib_press")); // the message names the action...
	CHECK(error.contains("refused")); // ...and the law it broke
	CHECK_FALSE(bindings.check_binding_unique(list, "kesh_ib_pulse", axis_form, error));
	CHECK(bindings.check_binding_unique(list, "kesh_ib_axis", axis_form, error)); // an Axis Action answers the row
	CHECK(bindings.check_binding_unique(list, "kesh_ib_press", source_form, error)); // a source-form key answers every shape

	// The asset-default door: the violating authored default is skipped at
	// materialize and the lawful sibling row stands (data error, not fatal).
	Ref<KeshActionList> defaulted;
	defaulted.instantiate();
	defaulted->add_entry("kesh_ib_press", Array { KeshInputBindings::config_to_dict(axis_form), KeshInputBindings::config_to_dict(source_form) });
	KeshInputBindings materialized;
	materialized.set_registry(&registry);
	REQUIRE(materialized.register_list(defaulted, error));
	const Vector<KeshBindingConfig> rows = materialized.get_bindings(defaulted, "kesh_ib_press", 0);
	REQUIRE(rows.size() == 1);
	CHECK(source_code_at(rows, 0) == 71);
}

TEST_CASE("[Kesh][InputBindings] the dict door refuses half-spoken gamepad codes") {
	auto pad_row = [](int64_t p_source_code, Array p_axis) {
		Dictionary row;
		row[KeshSourceDict::source_type()] = static_cast<int>(KeshDeviceType::GAMEPAD);
		row[KeshSourceDict::source_code()] = p_source_code;
		row["modifiers"] = Array();
		row["player_index"] = 0;
		row["deadzone"] = 0.2;
		row["sensitivity"] = 1.0;
		row["axis"] = p_axis;
		return row;
	};
	KeshBindingConfig config;

	// A Set number no device answers to (2) is malformed, not silently an axis.
	CHECK_FALSE(KeshInputBindings::config_from_dict(pad_row(2 << KESH_SOURCE_SET_SHIFT, Array()), config));

	Dictionary button_entry;
	button_entry["type"] = static_cast<int>(KeshDeviceType::GAMEPAD);
	button_entry["code"] = kesh_encode_source_code(KeshInputDeviceSet::BUTTON, static_cast<int64_t>(JoyButton::A));
	button_entry["x"] = 1.0;
	button_entry["y"] = 0.0;
	Array axis_entries;
	axis_entries.push_back(button_entry);

	// The pump could never poll a button: the Axis map refuses it at the door.
	CHECK_FALSE(KeshInputBindings::config_from_dict(pad_row(0, axis_entries), config));

	const int64_t jump_code = kesh_encode_source_code(KeshInputDeviceSet::BUTTON, static_cast<int64_t>(JoyButton::A));
	CHECK(KeshInputBindings::config_from_dict(pad_row(jump_code, Array()), config));

	// The guard's own edge: a lawful keyboard Axis row still passes the door
	// (the refusal is gamepad-shaped, not every axis map).
	Dictionary leg_entry;
	leg_entry["type"] = static_cast<int>(KeshDeviceType::KEYBOARD_MOUSE);
	leg_entry["code"] = 68; // D
	leg_entry["x"] = 1.0;
	leg_entry["y"] = 0.0;
	Array leg_entries;
	leg_entries.push_back(leg_entry);

	Dictionary leg_row;
	leg_row[KeshSourceDict::source_type()] = static_cast<int>(KeshDeviceType::KEYBOARD_MOUSE);
	leg_row[KeshSourceDict::source_code()] = 68;
	leg_row["modifiers"] = Array();
	leg_row["player_index"] = 0;
	leg_row["deadzone"] = 0.2;
	leg_row["sensitivity"] = 1.0;
	leg_row["axis"] = leg_entries;
	CHECK(KeshInputBindings::config_from_dict(leg_row, config));
	CHECK(config.is_axis());
}

TEST_CASE("[Kesh][InputBindings] the dict door refuses impossible Axis Extents") {
	auto pad_row = [](int64_t p_source_code) {
		Dictionary row;
		row[KeshSourceDict::source_type()] = static_cast<int>(KeshDeviceType::GAMEPAD);
		row[KeshSourceDict::source_code()] = p_source_code;
		row["modifiers"] = Array();
		row["player_index"] = 0;
		row["deadzone"] = 0.2;
		row["sensitivity"] = 1.0;
		row["axis"] = Array();
		return row;
	};
	KeshBindingConfig config;

	// An End grain belongs to the AXIS set only: a BUTTON code wearing a grain
	// speaks a shape the pump can never poll.
	const int64_t button = kesh_encode_source_code(KeshInputDeviceSet::BUTTON, static_cast<int64_t>(JoyButton::A));
	const int64_t button_as_end = button | (static_cast<int64_t>(KeshInputAxisExtent::POSITIVE) << KESH_SOURCE_EXTENT_SHIFT);
	CHECK_FALSE(KeshInputBindings::config_from_dict(pad_row(button_as_end), config));

	// The MAX pattern squeezed into the extent bits is garbage, not a fourth grain.
	const int64_t axis_garbage = static_cast<int64_t>(JoyAxis::LEFT_Y) | (static_cast<int64_t>(KeshInputAxisExtent::MAX) << KESH_SOURCE_EXTENT_SHIFT);
	CHECK_FALSE(KeshInputBindings::config_from_dict(pad_row(axis_garbage), config));

	// The lawful grains: an End of the AXIS set loads, and its code round-trips
	// the door without moving.
	const int64_t axis_end = kesh_encode_source_code(KeshInputDeviceSet::AXIS, static_cast<int64_t>(JoyAxis::LEFT_Y), KeshInputAxisExtent::NEGATIVE);
	REQUIRE(KeshInputBindings::config_from_dict(pad_row(axis_end), config));
	CHECK(config.get_source().code == axis_end);
	CHECK(!config.is_axis()); // source-form: the End row answers presence

	// The extent bits are the gamepad's encoding only: a keyboard code owns its
	// high bits, so the same bit pattern arrives as a legal code there.
	Dictionary key_row;
	key_row[KeshSourceDict::source_type()] = static_cast<int>(KeshDeviceType::KEYBOARD_MOUSE);
	key_row[KeshSourceDict::source_code()] = 65 | (3 << 16); // the MAX pattern, worn by a keyboard
	key_row["modifiers"] = Array();
	key_row["player_index"] = 0;
	key_row["deadzone"] = 0.2;
	key_row["sensitivity"] = 1.0;
	key_row["axis"] = Array();
	CHECK(KeshInputBindings::config_from_dict(key_row, config));
}

TEST_CASE("[Kesh][InputBindings] Binding Uniqueness: a whole axis and its ends are one promise") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_ib_up"), "test");
	registry.register_action(make_action("kesh_ib_move"), "test");
	registry.register_action(make_action("kesh_ib_down"), "test");
	registry.register_action(make_action("kesh_ib_carry"), "test");
	registry.register_action(make_action("kesh_ib_carry_end"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	auto pad_config = [](int64_t p_code) {
		KeshBindingConfig config;
		config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, p_code });
		config.set_player_index(0);
		return config;
	};
	const int64_t left_y = static_cast<int64_t>(JoyAxis::LEFT_Y);
	const int64_t whole = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_y);
	const int64_t up = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_y, KeshInputAxisExtent::NEGATIVE);
	const int64_t down = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_y, KeshInputAxisExtent::POSITIVE);

	// The door reads STORED rows, and a pair is stored only once it is touched:
	// an authored default alone leaves it reading an empty list, where every
	// refusal below would pass vacuously. add_binding is the idiom the one-chord
	// case uses to put a row where the door can see it.
	Ref<KeshActionList> list = make_list("kesh_ib_up");
	list->add_entry("kesh_ib_move", Array());
	list->add_entry("kesh_ib_down", Array());
	REQUIRE(bindings.register_list(list, error));
	bindings.add_binding(list, "kesh_ib_up", pad_config(up));
	REQUIRE(bindings.get_bindings(list, "kesh_ib_up", 0).size() == 1); // the incumbent is really there

	// Binding the whole axis to a second action is the duplicated promise the
	// refusal law speaks: rejected, naming the incumbent row and the candidate's
	// chord - which now says which grain it is.
	CHECK_FALSE(bindings.check_binding_unique(list, "kesh_ib_move", pad_config(whole), error));
	CHECK(error.contains("kesh_ib_up"));
	CHECK(error.contains("gamepad axis 1"));

	// The reverse direction speaks the same law: with the whole axis held, the
	// End is the duplicated promise, and the refusal names the grain it carries.
	Ref<KeshActionList> holds_whole = make_list("kesh_ib_carry");
	holds_whole->add_entry("kesh_ib_carry_end", Array());
	REQUIRE(bindings.register_list(holds_whole, error));
	bindings.add_binding(holds_whole, "kesh_ib_carry", pad_config(whole));
	REQUIRE(bindings.get_bindings(holds_whole, "kesh_ib_carry", 0).size() == 1);
	CHECK_FALSE(bindings.check_binding_unique(holds_whole, "kesh_ib_carry_end", pad_config(up), error));
	CHECK(error.contains("kesh_ib_carry"));
	CHECK(error.contains("gamepad axis 1 negative end"));

	// The two ends of one axis coexist: distinct promises (the ui_up/ui_down
	// shape the engine's own list now carries).
	CHECK(bindings.check_binding_unique(list, "kesh_ib_down", pad_config(down), error));

	// And a grain on a different axis is a different slot entirely.
	CHECK(bindings.check_binding_unique(list, "kesh_ib_move",
			pad_config(kesh_encode_source_code(KeshInputDeviceSet::AXIS, static_cast<int64_t>(JoyAxis::LEFT_X), KeshInputAxisExtent::NEGATIVE)), error));
}

TEST_CASE("[Kesh][SceneTree][InputBindings] the engine ui list carries the sticks") {
	KeshActionRegistry registry;
	registry.load_builtin(); // the ui_* set, engine builtins first
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	bindings.load_builtin();

	Ref<KeshActionList> ui = bindings.get_ui_list();
	REQUIRE(ui.is_valid());

	struct GrainLeg {
		const char *action;
		int64_t axis;
		KeshInputAxisExtent extent;
	};
	const GrainLeg legs[] = {
		{ "ui_up", (int64_t)JoyAxis::LEFT_Y, KeshInputAxisExtent::NEGATIVE },
		{ "ui_down", (int64_t)JoyAxis::LEFT_Y, KeshInputAxisExtent::POSITIVE },
		{ "ui_left", (int64_t)JoyAxis::LEFT_X, KeshInputAxisExtent::NEGATIVE },
		{ "ui_right", (int64_t)JoyAxis::LEFT_X, KeshInputAxisExtent::POSITIVE },
	};
	for (const GrainLeg &leg : legs) {
		// The analog leg is no longer skipped: each ui direction carries key,
		// d-pad and stick, the stick leg as its Axis End row.
		const Vector<KeshBindingConfig> rows = bindings.get_bindings(ui, StringName(leg.action), 0);
		REQUIRE(rows.size() == 3);
		bool grain_seen = false;
		for (const KeshBindingConfig &config : rows) {
			const KeshInputSource &source = config.get_source();
			if (source.type != KeshDeviceType::GAMEPAD || kesh_decode_source_set(source.code) != KeshInputDeviceSet::AXIS) {
				continue; // the key and d-pad legs ride their own spaces
			}
			grain_seen = true;
			CHECK(kesh_decode_source_index(source.code) == leg.axis);
			CHECK(kesh_decode_source_axis_extent(source.code) == leg.extent);
			CHECK(config.get_player_index() == 0); // ui defaults stay index-0
		}
		CHECK(grain_seen);
	}
}

} // namespace TestKeshInputBindings
