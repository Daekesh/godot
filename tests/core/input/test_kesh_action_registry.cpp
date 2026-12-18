// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_action_registry)

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/kesh_action_registry.h"
#include "core/io/dir_access.h"
#include "core/io/resource_saver.h"
#include "scene/resources/style_box_flat.h"
#include "tests/test_tools.h"

namespace TestKeshActionRegistry {

static Ref<KeshInputAction> make_asset(const String &p_name, KeshInputAction::Type p_type = KeshInputAction::Type::BOOL,
		KeshInputAction::Filter p_filter = KeshInputAction::Filter::GAME, bool p_responder = false,
		bool p_active_if_any = false, KeshInputAction::AxisRange p_axis_range = KeshInputAction::AxisRange::SIGNED,
		real_t p_axis_magnitude = 1.0) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_type(p_type);
	asset->set_filter(p_filter);
	asset->set_responder(p_responder);
	asset->set_active_if_any_contribution(p_active_if_any);
	asset->set_axis_range(p_axis_range);
	asset->set_axis_magnitude(p_axis_magnitude);
	return asset;
}

static void prepare_dir(const String &p_user_dir) {
	const String absolute = ProjectSettings::get_singleton()->globalize_path(p_user_dir);
	DirAccess::make_dir_recursive_absolute(absolute);
}

TEST_CASE("[Kesh][ActionRegistry] asset defaults and accessors round-trip") {
	Ref<KeshInputAction> asset;
	asset.instantiate();

	CHECK(asset->get_action_name() == StringName()); // empty name = cannot register
	CHECK(asset->get_type() == KeshInputAction::Type::BOOL);
	CHECK(asset->get_filter() == KeshInputAction::Filter::GAME);
	CHECK_FALSE(asset->is_responder());
	CHECK_FALSE(asset->is_active_if_any_contribution()); // default: value-derived on signed Axes
	CHECK(asset->get_axis_range() == KeshInputAction::AxisRange::SIGNED); // the value-derived domain ships as the default
	CHECK(asset->get_axis_magnitude() == doctest::Approx(1.0)); // full deflection

	asset->set_action_name("kesh_asset_roundtrip");
	asset->set_type(KeshInputAction::Type::AXIS_2D);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	asset->set_responder(true);
	asset->set_active_if_any_contribution(true);
	asset->set_axis_range(KeshInputAction::AxisRange::UNSIGNED);
	asset->set_axis_magnitude(3.0);
	CHECK(asset->get_action_name() == StringName("kesh_asset_roundtrip"));
	CHECK(asset->get_type() == KeshInputAction::Type::AXIS_2D);
	CHECK(asset->get_filter() == KeshInputAction::Filter::BOTH);
	CHECK(asset->is_responder());
	CHECK(asset->is_active_if_any_contribution());
	CHECK(asset->get_axis_range() == KeshInputAction::AxisRange::UNSIGNED);
	CHECK(asset->get_axis_magnitude() == doctest::Approx(3.0));
}

TEST_CASE("[Kesh][ActionRegistry] register, find and enumerate with one truth per name") {
	KeshActionRegistry registry;

	Ref<KeshInputAction> first = make_asset("kesh_dup");
	REQUIRE(registry.register_action(first, "origin_a") == KeshActionRegistry::RegisterResult::REGISTERED);
	CHECK(registry.find_action("kesh_dup") == first); // identity, not a copy

	// Re-registering identical data is a silent no-op and the first object stays the truth.
	Ref<KeshInputAction> twin = make_asset("kesh_dup");
	REQUIRE(registry.register_action(twin, "origin_b") == KeshActionRegistry::RegisterResult::IDENTICAL_NOOP);
	CHECK(registry.find_action("kesh_dup") == first);
	CHECK_FALSE(registry.find_action("kesh_dup") == twin);

	// Every differing field makes it a conflict; the registry keeps the first.
	struct Rival {
		KeshInputAction::Type type;
		KeshInputAction::Filter filter;
		bool responder;
		bool active_any;
		KeshInputAction::AxisRange axis_range;
		real_t axis_magnitude;
	};
	const Rival rivals[] = {
		{ KeshInputAction::Type::AXIS_1D, KeshInputAction::Filter::GAME, false, false, KeshInputAction::AxisRange::SIGNED, 1.0 },
		{ KeshInputAction::Type::BOOL, KeshInputAction::Filter::UI, false, false, KeshInputAction::AxisRange::SIGNED, 1.0 },
		{ KeshInputAction::Type::BOOL, KeshInputAction::Filter::GAME, true, false, KeshInputAction::AxisRange::SIGNED, 1.0 },
		// The presence opt-in alone divides assets
		{ KeshInputAction::Type::BOOL, KeshInputAction::Filter::GAME, false, true, KeshInputAction::AxisRange::SIGNED, 1.0 },
		// As does the declared range
		{ KeshInputAction::Type::BOOL, KeshInputAction::Filter::GAME, false, false, KeshInputAction::AxisRange::UNSIGNED, 1.0 },
		{ KeshInputAction::Type::BOOL, KeshInputAction::Filter::GAME, false, false, KeshInputAction::AxisRange::SIGNED, 2.0 }, // and the declared magnitude
	};
	for (const Rival &rival : rivals) {
		String error;
		Ref<KeshInputAction> challenged = make_asset("kesh_dup", rival.type, rival.filter, rival.responder, rival.active_any,
			rival.axis_range, rival.axis_magnitude);
		CHECK(registry.register_action(challenged, "origin_rival", &error) == KeshActionRegistry::RegisterResult::CONFLICT);
		CHECK(error.contains("kesh_dup")); // the message names the action for the developer
		CHECK(error.contains("origin_rival")); // and both origins
		CHECK(error.contains("origin_a"));
		CHECK(registry.find_action("kesh_dup") == first); // refused registrations change nothing
	}

	// Second name lands; enumeration is alphabetical and complete.
	Ref<KeshInputAction> second = make_asset("a_kesh_before");
	REQUIRE(registry.register_action(second, "origin_c") == KeshActionRegistry::RegisterResult::REGISTERED);
	const Vector<StringName> names = registry.get_action_names();
	REQUIRE(names.size() == 2);
	CHECK(names[0] == StringName("a_kesh_before")); // sorted by string content
	CHECK(names[1] == StringName("kesh_dup"));
}

TEST_CASE("[Kesh][ActionRegistry] null and nameless assets are refused with an error print") {
	KeshActionRegistry registry;
	ErrorDetector detector;

	CHECK(registry.register_action(Ref<KeshInputAction>(), "nowhere") == KeshActionRegistry::RegisterResult::CONFLICT);
	CHECK(registry.register_action(make_asset(""), "nowhere") == KeshActionRegistry::RegisterResult::CONFLICT);
	CHECK(detector.has_error); // both are programmer misuse and say so
	CHECK(registry.get_action_names().is_empty());
}

TEST_CASE("[Kesh][SceneTree][ActionRegistry] load_builtin registers the ui_* set, twice clean, privileged by nothing") {
	KeshActionRegistry registry;
	registry.load_builtin();

	Ref<KeshInputAction> accept = registry.find_action("ui_accept");
	REQUIRE(accept.is_valid());
	CHECK(accept->get_type() == KeshInputAction::Type::BOOL);
	CHECK(accept->get_filter() == KeshInputAction::Filter::UI); // ui_* belong to the UI notification loop
	CHECK_FALSE(accept->is_responder());
	CHECK(registry.find_action("ui_cancel").is_valid());
	CHECK(registry.find_action("ui_focus_next").is_valid());
	CHECK(registry.find_action("ui_text_caret_left").is_valid());
	CHECK(registry.find_action("ui_toggle_fullscreen").is_valid());

	const int count = registry.get_action_names().size();
	CHECK(count > 40); // the full engine set, not a hand-picked few

	registry.load_builtin(); // repeated boot-path load stays a clean no-op
	CHECK(registry.get_action_names().size() == count);

	// Builtins are ordinary entries: a contradicting asset conflicts like any other.
	String error;
	CHECK(registry.register_action(make_asset("ui_accept", KeshInputAction::Type::AXIS_1D), "project_asset", &error) ==
			KeshActionRegistry::RegisterResult::CONFLICT);
	CHECK(error.contains("ui_accept"));
	CHECK(registry.find_action("ui_accept")->get_type() == KeshInputAction::Type::BOOL);
}

TEST_CASE("[Kesh][ActionRegistry] scan loads action assets, skips other types, re-scans clean") {
	const String dir = "user://kesh_action_scan_ok";
	prepare_dir(dir);

	REQUIRE(ResourceSaver::save(make_asset("kesh_scan_one", KeshInputAction::Type::AXIS_1D, KeshInputAction::Filter::GAME, true),
			dir + "/one.tres") == OK);
	REQUIRE(ResourceSaver::save(make_asset("kesh_scan_two", KeshInputAction::Type::BOOL, KeshInputAction::Filter::UI), dir + "/two.tres") == OK);
	Ref<StyleBoxFlat> not_an_action;
	not_an_action.instantiate();
	REQUIRE(ResourceSaver::save(not_an_action, dir + "/style.tres") == OK);

	KeshActionRegistry registry;
	PackedStringArray dirs;
	dirs.push_back(dir);
	String error;

	REQUIRE(registry.scan(dirs, error));
	CHECK(error.is_empty());
	Ref<KeshInputAction> one = registry.find_action("kesh_scan_one");
	REQUIRE(one.is_valid());
	CHECK(one->get_type() == KeshInputAction::Type::AXIS_1D); // data survives the .tres round-trip
	CHECK(one->is_responder());
	CHECK(registry.find_action("kesh_scan_two").is_valid());
	CHECK(registry.get_action_names().size() == 2); // the style box was probed out, never loaded as an action

	// Re-scan is a lifecycle no-op; empty dir entries are ignored.
	CHECK(registry.scan(dirs, error));
	CHECK(registry.get_action_names().size() == 2);
	dirs.push_back("");
	CHECK(registry.scan(dirs, error));
}

TEST_CASE("[Kesh][ActionRegistry] scan stops at conflicting and nameless assets, naming both") {
	const String clash_dir = "user://kesh_action_scan_clash";
	const String nameless_dir = "user://kesh_action_scan_nameless";
	prepare_dir(clash_dir);
	prepare_dir(nameless_dir);

	REQUIRE(ResourceSaver::save(make_asset("kesh_scan_clash", KeshInputAction::Type::BOOL, KeshInputAction::Filter::UI),
			clash_dir + "/clash_a.tres") == OK);
	REQUIRE(ResourceSaver::save(make_asset("kesh_scan_clash", KeshInputAction::Type::BOOL, KeshInputAction::Filter::GAME),
			clash_dir + "/clash_b.tres") == OK);
	// A well-formed asset that declares no name: the type probe passes it, the
	// name check must not.
	Ref<KeshInputAction> nameless;
	nameless.instantiate();
	REQUIRE(ResourceSaver::save(nameless, nameless_dir + "/nameless.tres") == OK);

	KeshActionRegistry clash_registry;
	PackedStringArray clash_dirs;
	clash_dirs.push_back(clash_dir);
	String error;
	CHECK_FALSE(clash_registry.scan(clash_dirs, error));
	CHECK(error.contains("kesh_scan_clash")); // the message names the clashing action
	CHECK(clash_registry.find_action("kesh_scan_clash").is_valid()); // the first registration stood

	KeshActionRegistry nameless_registry;
	PackedStringArray nameless_dirs;
	nameless_dirs.push_back(nameless_dir);
	CHECK_FALSE(nameless_registry.scan(nameless_dirs, error));
	CHECK(error.contains("nameless.tres")); // and the offending file
	CHECK(nameless_registry.get_action_names().is_empty());
}

TEST_CASE("[Kesh][SceneTree][Input] action registry hosted on Input with a script-visible slice") {
	Input *input = Input::get_singleton();
	REQUIRE(input != nullptr);

	KeshActionRegistry &registry = input->get_action_registry();
	Ref<KeshInputAction> asset = make_asset("kesh_host_probe");
	REQUIRE(registry.register_action(asset, "host test") == KeshActionRegistry::RegisterResult::REGISTERED);

	CHECK(input->get_action_instance("kesh_host_probe") == asset); // the slice agrees with the registry
	CHECK(input->get_action_instance("kesh_absent").is_null());
	bool host_probe_listed = false;
	const TypedArray<StringName> listed = input->get_registered_action_names();
	for (int64_t i = 0; i < listed.size(); i++) {
		if (StringName(listed[i]) == StringName("kesh_host_probe")) {
			host_probe_listed = true;
		}
	}
	CHECK(host_probe_listed);
	CHECK(ProjectSettings::get_singleton()->has_setting("kesh_input/action_scan_dirs")); // ctor seeds the default
}

} // namespace TestKeshActionRegistry
