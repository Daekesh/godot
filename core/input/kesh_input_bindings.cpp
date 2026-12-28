// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_bindings.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_input_action.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/input_map.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "core/templates/vector.h"

#include "servers/display/display_server.h"

namespace KeshInputBindingsPrivate {

// Every InputChord the config claims: one from a single source, one per
// Logical Axis input (each counts with the config's modifiers), all in
// canonical form. Uniqueness scans these, never the raw fields.
Vector<KeshInputChord> chords_of(const KeshBindingConfig &p_config) {
	return p_config.compute_chords();
}

String describe_source(const KeshInputSource &p_source) {
	if (p_source.type == KeshDeviceType::GAMEPAD) {
		const KeshInputDeviceSet set = kesh_decode_source_set(p_source.code);
		if (set == KeshInputDeviceSet::BUTTON) {
			return vformat("gamepad button %d", kesh_decode_source_index(p_source.code));
		}
		// Uniqueness errors must tell a whole-axis row and an end row apart - the
		// two are the collision a rebind most often stumbles into.
		const KeshInputAxisExtent extent = kesh_decode_source_axis_extent(p_source.code);
		if (extent == KeshInputAxisExtent::POSITIVE || extent == KeshInputAxisExtent::NEGATIVE) {
			return vformat("gamepad axis %d %s end", kesh_decode_source_index(p_source.code),
					extent == KeshInputAxisExtent::POSITIVE ? "positive" : "negative");
		}
		return vformat("gamepad axis %d", kesh_decode_source_index(p_source.code));
	}
	return vformat("type %d code %d", static_cast<int>(p_source.type), p_source.code);
}

String describe_chord(const KeshInputChord &p_chord) {
	String text = describe_source(p_chord.source);
	for (const KeshInputSource &mod : p_chord.required_modifiers) {
		text += vformat(" + %s", describe_source(mod));
	}
	return text;
}

// A Multiplier that can drive an UNSIGNED Axis negative is refused at
// every validation door (settings check, unvalidated add, config load, default
// materialize). Source-form rows carry no Multiplier - a bipolar raw floors at the
// Action's clamp - so nothing here ever refuses them.
String unsigned_axis_refusal(const Ref<KeshInputAction> &p_action, const KeshBindingConfig &p_config) {
	if (!p_action.is_valid() || p_action->get_axis_range() != KeshInputAction::AxisRange::UNSIGNED) {
		return String();
	}
	const KeshInputAction::Type type = p_action->get_type();
	if (type != KeshInputAction::Type::AXIS_1D && type != KeshInputAction::Type::AXIS_2D) {
		return String(); // presence-domain answers carry no range to violate
	}
	const KeshLogicalAxis &legs = p_config.get_axis();
	for (int i = 0; i < legs.get_input_count(); i++) {
		const Vector2 &vector = legs.get_input(i).vector;
		if (vector.x < 0.0 || vector.y < 0.0) {
			return vformat("Axis range: in action '%s', the Multiplier (%s, %s) of leg %d can drive an UNSIGNED Axis negative; the binding is refused.",
					String(p_action->get_action_name()), String::num_real(vector.x), String::num_real(vector.y), i + 1);
		}
	}
	return String();
}

// The shape law: the Input Source's shape must match the Action's registered type.
// A Logical Axis row (Multiplier entries) answers only Axis-shaped Actions - on a
// Bool or Stateless asset its entries could never be read, so authoring one is a
// registration error refused at the same doors as the range law. Source-form
// rows answer every shape (a key is a lawful Virtual Contribution to an Axis).
String axis_shape_refusal(const Ref<KeshInputAction> &p_action, const KeshBindingConfig &p_config) {
	if (!p_action.is_valid() || !p_config.is_axis()) {
		return String();
	}
	const KeshInputAction::Type type = p_action->get_type();
	if (type == KeshInputAction::Type::STATELESS || type == KeshInputAction::Type::BOOL) {
		return vformat("Binding shape: in action '%s', the Logical Axis row answers only Axis1D and Axis2D Actions; the binding is refused.",
				String(p_action->get_action_name()));
	}
	return String();
}

// The axis grain law: a source-form end row answers "the stick moves toward this end",
// which is presence-shaped. An Axis-shaped Action needs a signed value, and a one-sided
// raw is lawful only behind a Multiplier leg that authors the direction - so an end row
// on an Axis asset must be authored as a Logical Axis (coercion is never implicit).
String axis_end_shape_refusal(const Ref<KeshInputAction> &p_action, const KeshBindingConfig &p_config) {
	if (!p_action.is_valid() || p_config.is_axis()) {
		return String();
	}
	const KeshInputSource &source = p_config.get_source();
	if (source.type != KeshDeviceType::GAMEPAD || kesh_decode_source_set(source.code) != KeshInputDeviceSet::AXIS) {
		return String();
	}
	const KeshInputAxisExtent extent = kesh_decode_source_axis_extent(source.code);
	if (extent != KeshInputAxisExtent::POSITIVE && extent != KeshInputAxisExtent::NEGATIVE) {
		return String();
	}
	const KeshInputAction::Type type = p_action->get_type();
	if (type == KeshInputAction::Type::AXIS_1D || type == KeshInputAction::Type::AXIS_2D) {
		return vformat("Binding shape: in action '%s', the %s end of gamepad axis %d answers an Axis Action only through a "
				"Multiplier leg; the binding is refused.",
				String(p_action->get_action_name()), extent == KeshInputAxisExtent::POSITIVE ? "positive" : "negative",
				kesh_decode_source_index(source.code));
	}
	return String();
}

// The combined authoring refusal every door speaks: the range law first, then the
// shape laws. Empty = the row is lawful.
String row_refusal(const Ref<KeshInputAction> &p_action, const KeshBindingConfig &p_config) {
	const String range = unsigned_axis_refusal(p_action, p_config);
	if (!range.is_empty()) {
		return range;
	}
	const String shape = axis_shape_refusal(p_action, p_config);
	return shape.is_empty() ? axis_end_shape_refusal(p_action, p_config) : shape;
}

Vector<String> alphabetical_builtin_names(const HashMap<String, List<Ref<InputEvent>>> &p_builtins) {
	Vector<String> names;
	for (const KeyValue<String, List<Ref<InputEvent>>> &E : p_builtins) {
		names.push_back(E.key);
	}
	names.sort();
	return names;
}

} // namespace KeshInputBindingsPrivate

Dictionary KeshInputBindings::config_to_dict(const KeshBindingConfig &p_config) {
	Dictionary dict;
	dict[KeshSourceDict::source_type()] = static_cast<int>(p_config.get_source().type);
	dict[KeshSourceDict::source_code()] = static_cast<int64_t>(p_config.get_source().code);
	Array modifiers;
	for (const KeshInputSource &mod : p_config.get_required_modifiers()) {
		Dictionary entry;
		entry["type"] = static_cast<int>(mod.type);
		entry["code"] = static_cast<int64_t>(mod.code);
		modifiers.push_back(entry);
	}
	dict["modifiers"] = modifiers;
	dict["player_index"] = p_config.get_player_index();
	dict["deadzone"] = static_cast<double>(p_config.get_settings().deadzone);
	dict["sensitivity"] = static_cast<double>(p_config.get_settings().sensitivity);
	Array axis;
	const KeshLogicalAxis &logical_axis = p_config.get_axis();
	for (int i = 0; i < logical_axis.get_input_count(); i++) {
		const KeshAxisInput &input = logical_axis.get_input(i);
		Dictionary entry;
		entry["type"] = static_cast<int>(input.input.type);
		entry["code"] = static_cast<int64_t>(input.input.code);
		entry["x"] = static_cast<double>(input.vector.x);
		entry["y"] = static_cast<double>(input.vector.y);
		axis.push_back(entry);
	}
	dict["axis"] = axis;
	return dict;
}

bool KeshInputBindings::config_from_dict(const Dictionary &p_dict, KeshBindingConfig &r_config) {
	for (const String &key : { KeshSourceDict::source_type(), KeshSourceDict::source_code(), String("modifiers"), String("player_index"), String("deadzone"), String("sensitivity"), String("axis") }) {
		ERR_FAIL_COND_V_MSG(!p_dict.has(key), false, vformat("Binding config is missing the '%s' field.", key));
	}
	const Variant source_type = p_dict[KeshSourceDict::source_type()];
	const Variant source_code = p_dict[KeshSourceDict::source_code()];
	const Variant modifiers = p_dict["modifiers"];
	const Variant player_index = p_dict["player_index"];
	const Variant deadzone = p_dict["deadzone"];
	const Variant sensitivity = p_dict["sensitivity"];
	const Variant axis = p_dict["axis"];
	ERR_FAIL_COND_V_MSG(source_type.get_type() != Variant::INT || source_code.get_type() != Variant::INT || modifiers.get_type() != Variant::ARRAY ||
								player_index.get_type() != Variant::INT || deadzone.get_type() != Variant::FLOAT ||
				sensitivity.get_type() != Variant::FLOAT || axis.get_type() != Variant::ARRAY,
			false, "Binding config fields have the wrong types.");

	const KeshDeviceType source_device = static_cast<KeshDeviceType>(static_cast<int>(source_type));
	const int64_t source_code_int = static_cast<int64_t>(source_code);
	const KeshInputDeviceSet source_set = kesh_decode_source_set(source_code_int);
	const bool gamepad_set_known = source_device != KeshDeviceType::GAMEPAD ||
			source_set == KeshInputDeviceSet::AXIS || source_set == KeshInputDeviceSet::BUTTON;
	ERR_FAIL_COND_V_MSG(!gamepad_set_known, false,
			vformat("Binding config gamepad source code %d names no known Index Set.", source_code_int));

	// The extent bits belong to the gamepad's encoding only: single-space devices
	// carry upstream's own codes, whose high bits are theirs. Garbage extent (the
	// MAX pattern) and end grains on non-AXIS sets are authoring errors, refused
	// like an unknown Set.
	const KeshInputAxisExtent source_extent = kesh_decode_source_axis_extent(source_code_int);
	const bool extent_known = source_extent == KeshInputAxisExtent::FULL ||
			source_extent == KeshInputAxisExtent::POSITIVE || source_extent == KeshInputAxisExtent::NEGATIVE;
	const bool extent_fits_its_set = source_extent == KeshInputAxisExtent::FULL || source_set == KeshInputDeviceSet::AXIS;
	const bool extent_lawful = source_device != KeshDeviceType::GAMEPAD || (extent_known && extent_fits_its_set);
	ERR_FAIL_COND_V_MSG(!extent_lawful, false,
			vformat("Binding config gamepad source code %d carries an Axis Extent its Index Set cannot hold.", source_code_int));

	KeshBindingConfig config;
	config.set_source(KeshInputSource { source_device, source_code_int });
	config.set_player_index(static_cast<int>(player_index));

	KeshBindingSettings settings;
	settings.deadzone = static_cast<real_t>(static_cast<double>(deadzone));
	settings.sensitivity = static_cast<real_t>(static_cast<double>(sensitivity));
	config.set_settings(settings);

	Vector<KeshInputSource> parsed_modifiers;
	const Array modifier_array = modifiers;
	for (int i = 0; i < modifier_array.size(); i++) {
		Variant entry_variant = modifier_array[i];
		if (entry_variant.get_type() != Variant::DICTIONARY) {
			ERR_FAIL_V_MSG(false, "Binding config modifier entry is not a dictionary.");
		}
		const Dictionary entry = entry_variant;
		const Variant &type = entry["type"];
		const Variant &code = entry["code"];
		if (type.get_type() != Variant::INT || code.get_type() != Variant::INT) {
			ERR_FAIL_V_MSG(false, "Binding config modifier entry has non-integer fields.");
		}
		parsed_modifiers.push_back(KeshInputSource { static_cast<KeshDeviceType>(static_cast<int>(type)), static_cast<int64_t>(code) });
	}
	config.set_required_modifiers(parsed_modifiers);

	KeshLogicalAxis logical_axis;
	const Array axis_array = axis;
	for (int i = 0; i < axis_array.size(); i++) {
		Variant entry_variant = axis_array[i];
		if (entry_variant.get_type() != Variant::DICTIONARY) {
			ERR_FAIL_V_MSG(false, "Binding config logical axis entry is not a dictionary.");
		}
		const Dictionary entry = entry_variant;
		const Variant &type = entry["type"];
		const Variant &code = entry["code"];
		const Variant &x = entry["x"];
		const Variant &y = entry["y"];
		if (type.get_type() != Variant::INT || code.get_type() != Variant::INT || x.get_type() != Variant::FLOAT || y.get_type() != Variant::FLOAT) {
			ERR_FAIL_V_MSG(false, "Binding config logical axis entry has wrongly typed fields.");
		}
		const KeshDeviceType entry_device = static_cast<KeshDeviceType>(static_cast<int>(type));
		const int64_t entry_code = static_cast<int64_t>(code);
		// A gamepad button in an Axis slot would pump a value that never moves -
		// authoring refuses it here rather than the pump silently polling nothing.
		const bool button_in_axis = entry_device == KeshDeviceType::GAMEPAD &&
				kesh_decode_source_set(entry_code) != KeshInputDeviceSet::AXIS;
		if (button_in_axis) {
			ERR_FAIL_V_MSG(false, "Binding config logical axis entry claims a gamepad button; only Axes compose an Axis.");
		}
		logical_axis.add_input(KeshInputSource { entry_device, entry_code },
				Vector2(static_cast<real_t>(static_cast<double>(x)), static_cast<real_t>(static_cast<double>(y))));
	}
	config.set_axis(logical_axis);

	r_config = config;
	return true;
}

StringName KeshInputBindings::ui_list_name() {
	static const StringName name("ui");
	return name;
}

const String &KeshInputBindings::get_default_config_path() {
	static const String path = "user://config/input_bindings.cfg";
	return path;
}

KeshInputBindings::~KeshInputBindings() = default;

void KeshInputBindings::set_registry(KeshActionRegistry *p_registry) {
	registry_override = p_registry;
}

KeshActionRegistry &KeshInputBindings::registry() const {
	if (registry_override != nullptr) {
		return *registry_override;
	}
	return Input::get_singleton()->get_action_registry();
}

StringName KeshInputBindings::list_name_of(const Ref<KeshActionList> &p_list) const {
	if (p_list == ui_list) {
		return ui_list_name();
	}
	return p_list.is_valid() ? StringName(p_list->get_path()) : StringName();
}

void KeshInputBindings::load_builtin() {
	ERR_FAIL_NULL_MSG(InputMap::get_singleton(), "The InputMap singleton must exist before the ui action list loads.\n");
	if (ui_list.is_valid()) {
		return; // builtins load once; repeating is safe
	}

	// The same builtin name set the action registry loaded; alphabetical order
	// keeps the authored entry order stable across boots. Defaults land at
	// index 0 only - on every Window, whoever owns the keyboard.
	const HashMap<String, List<Ref<InputEvent>>> &builtins = InputMap::get_singleton()->get_builtins_with_feature_overrides_applied();
	Ref<KeshActionList> list;
	list.instantiate();
	Vector<String> unsupported_kinds; // builtin names whose analog legs have no config form
	for (const String &builtin_name : KeshInputBindingsPrivate::alphabetical_builtin_names(builtins)) {
		if (registry().find_action(builtin_name).is_null()) {
			WARN_PRINT(vformat("Builtin ui action '%s' is not in the action registry; its list entry is skipped.", builtin_name));
			continue;
		}

		Array defaults;
		const List<Ref<InputEvent>> *events = builtins.getptr(builtin_name);
		ERR_CONTINUE(events == nullptr);
		for (const Ref<InputEvent> &event : *events) {
			KeshBindingConfig config;
			config.set_player_index(0);

			const Ref<InputEventKey> key = event;
			const Ref<InputEventJoypadButton> pad_button = event;
			const Ref<InputEventJoypadMotion> pad_motion = event;
			if (key.is_valid()) {
				Key physical = key->get_physical_keycode();
				config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE,
						static_cast<int64_t>(physical != Key::NONE ? physical : key->get_keycode()) });
				// The modifiers come from the event's own accessors, stored as
				// their Key codes. Never mask arithmetic: the mask carries MD_*
				// bits, Key::CTRL et al. live in the code space and never meet
				// one - a mask & code cast silently drops every modifier.
				Vector<KeshInputSource> parsed_modifiers;
				auto add_modifier = [&parsed_modifiers](bool p_held, Key p_code) {
					if (p_held) {
						parsed_modifiers.push_back(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(p_code) });
					}
				};
				add_modifier(key->is_ctrl_pressed(), Key::CTRL);
				add_modifier(key->is_alt_pressed(), Key::ALT);
				add_modifier(key->is_shift_pressed(), Key::SHIFT);
				add_modifier(key->is_meta_pressed(), Key::META);
				config.set_required_modifiers(parsed_modifiers);
			} else if (pad_button.is_valid()) {
				const int64_t button_index = static_cast<int64_t>(pad_button->get_button_index());
				config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, button_index) });
			} else if (pad_motion.is_valid() && pad_motion->get_axis_value() != 0.0) {
				// Upstream's analog legs carry their direction in the sign; that direction
				// is a grain of the Source identity, so each leg lands as an Axis End row
				// on the Bool ui actions (an end answers presence; the strength rides the
				// value layer).
				const int64_t axis_index = static_cast<int64_t>(pad_motion->get_axis());
				const KeshInputAxisExtent extent = pad_motion->get_axis_value() < 0.0
						? KeshInputAxisExtent::NEGATIVE
						: KeshInputAxisExtent::POSITIVE;
				config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD,
						kesh_encode_source_code(KeshInputDeviceSet::AXIS, axis_index, extent) });
			} else {
				if (!unsupported_kinds.has(builtin_name)) {
					unsupported_kinds.push_back(builtin_name); // every analog leg of this action is skipped
				}
				continue;
			}
			defaults.push_back(config_to_dict(config));
		}
		list->add_entry(builtin_name, defaults);
	}

	if (!unsupported_kinds.is_empty()) {
		const String names = String(", ").join(unsupported_kinds);
		WARN_PRINT(vformat("Builtin ui actions '%s' carry event kinds with no binding config form (no signed axis value); "
				"their analog legs are skipped.", names));
	}

	ui_list = list;
	String error;
	const bool registered = register_list(ui_list, error);
	ui_list = registered ? list : Ref<KeshActionList>();
	ERR_FAIL_COND_MSG(!registered, vformat("The engine ui action list failed to register: %s", error));
}

Ref<KeshActionList> KeshInputBindings::get_ui_list() const {
	return ui_list;
}

bool KeshInputBindings::register_list(const Ref<KeshActionList> &p_list, String &r_error) {
	ERR_FAIL_COND_V_MSG(p_list.is_null(), false, "Cannot register a null action list.");
	if (is_list_registered(p_list)) {
		return true; // same object, same truth
	}

	const StringName name = list_name_of(p_list);
	if (name != StringName() && find_list_by_name(name).is_valid()) {
		r_error = vformat("An action list is already registered under the name '%s'.", name);
		return false;
	}

	// Dangling action names warn and their rows skip: a data error, never a
	// fatal one. The list still registers and its live rows keep working.
	for (const KeshActionEntry &entry : p_list->get_action_entries()) {
		if (registry().find_action(entry.action).is_null()) {
			WARN_PRINT(vformat("Action list '%s' references action '%s', which is not registered; its rows are skipped.",
					name == StringName() ? String("(in-memory list)") : String(name), entry.action));
		}
	}

	ListRows rows;
	rows.list = p_list;
	lists.push_back(rows);
	return true;
}

bool KeshInputBindings::is_list_registered(const Ref<KeshActionList> &p_list) const {
	return find_list_rows(p_list) != nullptr;
}

Ref<KeshActionList> KeshInputBindings::find_list_by_name(const StringName &p_name) const {
	if (p_name == StringName()) {
		return Ref<KeshActionList>();
	}
	for (const ListRows &rows : lists) {
		if (list_name_of(rows.list) == p_name) {
			return rows.list;
		}
	}
	return Ref<KeshActionList>();
}

Vector<Ref<KeshActionList>> KeshInputBindings::get_registered_lists() const {
	Vector<Ref<KeshActionList>> result;
	result.resize(lists.size());
	for (int i = 0; i < lists.size(); i++) {
		result.write[i] = lists[i].list;
	}
	return result;
}

KeshInputBindings::ListRows *KeshInputBindings::find_list_rows(const Ref<KeshActionList> &p_list) {
	for (ListRows &rows : lists) {
		if (rows.list == p_list) {
			return &rows;
		}
	}
	return nullptr;
}

const KeshInputBindings::ListRows *KeshInputBindings::find_list_rows(const Ref<KeshActionList> &p_list) const {
	for (const ListRows &rows : lists) {
		if (rows.list == p_list) {
			return &rows;
		}
	}
	return nullptr;
}

KeshInputBindings::ActionRows *KeshInputBindings::find_action_rows(ListRows &p_rows, const StringName &p_action) {
	for (ActionRows &rows : p_rows.actions) {
		if (rows.action == p_action) {
			return &rows;
		}
	}
	return nullptr;
}

const KeshInputBindings::ActionRows *KeshInputBindings::find_action_rows(const ListRows &p_rows, const StringName &p_action) const {
	for (const ActionRows &rows : p_rows.actions) {
		if (rows.action == p_action) {
			return &rows;
		}
	}
	return nullptr;
}

void KeshInputBindings::materialize_index(ListRows &p_rows, ActionRows &p_action_rows, int p_index) {
	if (pair_materialized(p_action_rows, p_index)) {
		return;
	}
	p_action_rows.materialized_indices.insert(p_index);
	const Vector<KeshBindingConfig> *defaults = p_rows.list->find_default_bindings(p_action_rows.action);
	if (defaults != nullptr) {
		for (const KeshBindingConfig &config : *defaults) {
			if (config.get_player_index() != p_index) {
				continue;
			}
			const String refusal = KeshInputBindingsPrivate::row_refusal(registry().find_action(p_action_rows.action), config);
			if (!refusal.is_empty()) {
				WARN_PRINT(vformat("%s Asset default row skipped.", refusal));
				continue; // authored default contradicts the Action's range or shape: log and continue, the other rows stand
			}
			p_action_rows.bindings.push_back(config);
		}
	}
}

Vector<KeshBindingConfig> KeshInputBindings::get_bindings(const Ref<KeshActionList> &p_list, const StringName &p_action, int p_player_index) const {
	ERR_FAIL_NULL_V(p_list, Vector<KeshBindingConfig>());
	const ListRows *rows = find_list_rows(p_list);
	ERR_FAIL_COND_V_MSG(rows == nullptr, Vector<KeshBindingConfig>(), "Cannot read bindings of an action list that was never registered.");

	const ActionRows *action_rows = find_action_rows(*rows, p_action);
	if (action_rows != nullptr && pair_materialized(*action_rows, p_player_index)) {
		Vector<KeshBindingConfig> result;
		for (const KeshBindingConfig &config : action_rows->bindings) {
			if (config.get_player_index() == p_player_index) {
				result.push_back(config);
			}
		}
		return result;
	}

	Vector<KeshBindingConfig> result;
	const Vector<KeshBindingConfig> *defaults = p_list->find_default_bindings(p_action);
	if (defaults != nullptr) {
		for (const KeshBindingConfig &config : *defaults) {
			if (config.get_player_index() != p_player_index) {
				continue;
			}
			if (!KeshInputBindingsPrivate::row_refusal(registry().find_action(p_action), config).is_empty()) {
				continue; // the read door never surfaces a refused asset default (materialize warns once; this path is hot)
			}
			result.push_back(config);
		}
	}
	return result;
}

bool KeshInputBindings::check_binding_unique(const Ref<KeshActionList> &p_list, const StringName &p_action,
		const KeshBindingConfig &p_config, String &r_error) const {
	ERR_FAIL_COND_V_MSG(p_list.is_null(), false, "Cannot check a binding against a null action list.");
	if (!p_list->has_action(p_action)) {
		r_error = vformat("Action '%s' is not in the given action list.", p_action);
		return false;
	}
	const String refusal = KeshInputBindingsPrivate::row_refusal(registry().find_action(p_action), p_config);
	if (!refusal.is_empty()) {
		r_error = refusal; // the rebind never passes this door
		return false;
	}
	const ListRows *rows = find_list_rows(p_list);
	ERR_FAIL_COND_V_MSG(rows == nullptr, false, "Cannot check a binding of an action list that was never registered.");

	const Vector<KeshInputChord> candidates = KeshInputBindingsPrivate::chords_of(p_config);
	const String list_label = String(list_name_of(p_list));
	for (const ActionRows &other : rows->actions) {
		if (other.action == p_action) {
			continue; // re-using one action's own chord is not a collision
		}
		for (const KeshBindingConfig &stored : other.bindings) {
			if (stored.get_player_index() != p_config.get_player_index()) {
				continue; // the same chord at another index is a feature
			}
			for (const KeshInputChord &stored_chord : KeshInputBindingsPrivate::chords_of(stored)) {
				for (const KeshInputChord &candidate : candidates) {
					if (kesh_chords_collide(stored_chord, candidate)) {
						r_error = vformat("Binding Uniqueness: in action list '%s' at Player Index %d, the InputChord (%s) is already "
					"carried by action '%s'; it cannot also carry '%s'.",
								list_label, p_config.get_player_index(), KeshInputBindingsPrivate::describe_chord(candidate), other.action, p_action);
						return false;
					}
				}
			}
		}
	}
	return true;
}

void KeshInputBindings::add_binding(const Ref<KeshActionList> &p_list, const StringName &p_action, const KeshBindingConfig &p_config) {
	ERR_FAIL_NULL(p_list);
	ListRows *rows = find_list_rows(p_list);
	ERR_FAIL_COND_MSG(rows == nullptr, "Cannot add a binding to an action list that was never registered.");
	ERR_FAIL_COND_MSG(!p_list->has_action(p_action), vformat("Cannot add a binding: action '%s' is not in the given action list.", p_action));

	ActionRows *action_rows = find_action_rows(*rows, p_action);

	String error;
	if (!check_binding_unique(p_list, p_action, p_config, error)) {
		// The engine check fires only where a caller stored an unvalidated
		// rebind (the settings-page workflow checks availability first): a
		// developer error. Loud, stored as nothing, and the process fails at
		// exit. The modal alert belongs to a real windowing display only: it
		// would block a headless boot forever, and --test runs with no
		// DisplayServer at all.
		const DisplayServer *display_server = DisplayServer::get_singleton();
		if (display_server != nullptr && display_server->get_name() != "headless" && display_server->get_name() != "mock") {
			OS::get_singleton()->alert(error);
		}
		ERR_PRINT(error);
		OS::get_singleton()->set_exit_code(1);
		return; // a refused add must leave the pair exactly as it was
	}

	if (action_rows == nullptr) {
		ActionRows fresh;
		fresh.action = p_action;
		rows->actions.push_back(fresh);
		action_rows = &rows->actions.write[rows->actions.size() - 1];
	}
	materialize_index(*rows, *action_rows, p_config.get_player_index());

	action_rows->bindings.push_back(p_config);
	String save_error;
	save(save_error);
}

void KeshInputBindings::remove_binding(const Ref<KeshActionList> &p_list, const StringName &p_action, const KeshBindingConfig &p_config) {
	ERR_FAIL_NULL(p_list);
	ListRows *rows = find_list_rows(p_list);
	ERR_FAIL_COND_MSG(rows == nullptr, "Cannot remove a binding from an action list that was never registered.");

	ActionRows *action_rows = find_action_rows(*rows, p_action);
	if (action_rows == nullptr || !pair_materialized(*action_rows, p_config.get_player_index())) {
		WARN_PRINT(vformat("Cannot remove a binding for action '%s': that (action, Player Index) pair carries no stored rows.", p_action));
		return;
	}
	for (int i = 0; i < action_rows->bindings.size(); i++) {
		if (action_rows->bindings[i] == p_config) {
			action_rows->bindings.remove_at(i);
			String save_error;
			save(save_error);
			return;
		}
	}
	WARN_PRINT(vformat("Cannot remove a binding for action '%s': the given config is not stored.", p_action));
}

void KeshInputBindings::restore_binding_defaults(const Ref<KeshActionList> &p_list, const StringName &p_action, int p_player_index) {
	ERR_FAIL_NULL(p_list);
	ListRows *rows = find_list_rows(p_list);
	ERR_FAIL_COND_MSG(rows == nullptr, "Cannot restore bindings of an action list that was never registered.");

	ActionRows *action_rows = find_action_rows(*rows, p_action);
	if (action_rows == nullptr || !pair_materialized(*action_rows, p_player_index)) {
		return; // already following the defaults
	}
	action_rows->materialized_indices.erase(p_player_index);
	for (int i = 0; i < action_rows->bindings.size(); i++) {
		if (action_rows->bindings[i].get_player_index() == p_player_index) {
			action_rows->bindings.remove_at(i);
			i--;
		}
	}
	String save_error;
	save(save_error);
}

void KeshInputBindings::restore_list_defaults(const Ref<KeshActionList> &p_list) {
	ERR_FAIL_NULL(p_list);
	ListRows *rows = find_list_rows(p_list);
	ERR_FAIL_COND_MSG(rows == nullptr, "Cannot restore bindings of an action list that was never registered.");

	rows->actions.clear();
	String save_error;
	save(save_error);
}

void KeshInputBindings::clear_rows() {
	for (ListRows &rows : lists) {
		rows.actions.clear();
	}
}

void KeshInputBindings::save(String &r_error) {
	const String &path = get_default_config_path();
	const String dir = path.rsplit("/", true, 1)[0]; // "user://config"; ConfigFile::save creates no directories
	const Error dir_error = DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(dir));
	ERR_FAIL_COND_MSG(dir_error != OK, vformat("Could not create the input config directory for '%s'.", path));

	ConfigFile config;
	for (const ListRows &rows : lists) {
		const StringName name = list_name_of(rows.list);
		if (name == StringName()) {
			continue; // anonymous in-memory lists never reach the file
		}
		for (const ActionRows &action_rows : rows.actions) {
			if (action_rows.materialized_indices.is_empty()) {
				continue; // defaults stay in the asset
			}
			Dictionary pairs;
			for (const int index : action_rows.materialized_indices) {
				Array configs;
				for (const KeshBindingConfig &config : action_rows.bindings) {
					if (config.get_player_index() == index) {
						configs.push_back(config_to_dict(config));
					}
				}
				pairs[index] = configs;
			}
			config.set_value(String(name), String(action_rows.action), pairs);
		}
	}

	const Error error = config.save(path);
	if (error != OK) {
		r_error = vformat("Could not save the input bindings to '%s'; the changes live for this run only.", path);
		ERR_PRINT(r_error);
	}
}

Ref<KeshInputRegistration> KeshInputBindings::add_pre_ui_hook(KeshInputConsumer *p_consumer, int p_priority) {
	return hook_registrations.register_consumer(p_consumer, KeshInputSeat::PRE_UI_HOOK, p_priority);
}

Ref<KeshInputRegistration> KeshInputBindings::add_post_ui_hook(KeshInputConsumer *p_consumer, int p_priority) {
	return hook_registrations.register_consumer(p_consumer, KeshInputSeat::POST_UI_HOOK, p_priority);
}

Ref<KeshInputRegistration> KeshInputBindings::add_post_game_hook(KeshInputConsumer *p_consumer, int p_priority) {
	return hook_registrations.register_consumer(p_consumer, KeshInputSeat::POST_GAME_HOOK, p_priority);
}

bool KeshInputBindings::scan_list_assets(const PackedStringArray &p_dirs, String &r_error) {
	for (const String &dir : p_dirs) {
		if (dir.is_empty()) {
			continue;
		}

		const Vector<String> entries = ResourceLoader::list_directory(dir);
		for (const String &entry : entries) {
			const String path = dir.path_join(entry);
			if (ResourceLoader::get_resource_type(path) != "KeshActionList") {
				continue;
			}

			Ref<KeshActionList> list = ResourceLoader::load(path);
			if (list.is_null()) {
				r_error = vformat("Failed to load action list '%s'.", path);
				return false;
			}
			if (!register_list(list, r_error)) {
				return false;
			}
		}
	}
	return true;
}

bool KeshInputBindings::load(const PackedStringArray &p_scan_dirs, String &r_error) {
	return load_from_file(get_default_config_path(), p_scan_dirs, r_error);
}

bool KeshInputBindings::load_from_file(const String &p_path, const PackedStringArray &p_scan_dirs, String &r_error) {
	if (!scan_list_assets(p_scan_dirs, r_error)) {
		return false;
	}

	ConfigFile config;
	const Error load_error = config.load(p_path);
	if (load_error == ERR_FILE_NOT_FOUND) {
		clear_rows(); // first run: everyone lives on defaults, and so does a wiped file
		return true;
	}
	if (load_error != OK) {
		// Corrupted user state is a data error, never fatal: warn, rebuild
		// from the lists' defaults, and let the next save rewrite the file.
		// (ConfigFile::load has already logged the specific reason.)
		WARN_PRINT(vformat("Input bindings config '%s' is unreadable; rebuilding from action list defaults.", p_path));
		clear_rows();
		return true;
	}

	clear_rows();
	for (const String &section : config.get_sections()) {
		const StringName list_name(section);
		Ref<KeshActionList> list = find_list_by_name(list_name);
		if (list.is_null()) {
			WARN_PRINT(vformat("Input bindings config carries rows for action list '%s', which is not registered; the section is skipped.", section));
			continue;
		}

		ListRows *rows = find_list_rows(list);
		for (const String &key : config.get_section_keys(section)) {
			const StringName action(key);
			if (!list->has_action(action)) {
				// Drift law: the action left the List, so its keybinds go.
				WARN_PRINT(vformat("Input bindings config carries rows for action '%s', which has left action list '%s'; the rows are dropped.", key, section));
				continue;
			}

			const Dictionary stored_pairs = config.get_value(section, key);
			for (const KeyValue<Variant, Variant> &pair : stored_pairs) {
				ERR_CONTINUE_MSG(pair.key.get_type() != Variant::INT || pair.value.get_type() != Variant::ARRAY,
						vformat("Input bindings config for action '%s' has a malformed Player Index section; skipped.", key));
				const int index = pair.key;
				ActionRows *action_rows = find_action_rows(*rows, action);
				if (action_rows == nullptr) {
					ActionRows fresh;
					fresh.action = action;
					rows->actions.push_back(fresh);
					action_rows = &rows->actions.write[rows->actions.size() - 1];
				}
				action_rows->materialized_indices.insert(index);

				const Array configs = pair.value;
				for (int c = 0; c < configs.size(); c++) {
					Variant config_variant = configs[c];
					KeshBindingConfig stored;
					if (config_variant.get_type() != Variant::DICTIONARY || !config_from_dict(config_variant, stored)) {
						ERR_PRINT(vformat("Input bindings config for action '%s' has a malformed binding at Player Index %d; skipped.", key, index));
						continue;
					}
					stored.set_player_index(index); // the file's pair key is the authority
					const String refusal = KeshInputBindingsPrivate::row_refusal(registry().find_action(action), stored);
					if (!refusal.is_empty()) {
						WARN_PRINT(vformat("%s Configured row skipped.", refusal));
						continue; // stale config data after an author flips the range or shape is a data error: log and continue, never kill the boot
					}
					action_rows->bindings.push_back(stored);
				}
			}
		}
	}

	for (const ListRows &rows : lists) {
		if (!validate_loaded_rows(rows, r_error)) {
			clear_rows();
			return false; // boot fails fatally upstream; the rows stay untrusted
		}
	}
	return true;
}

bool KeshInputBindings::validate_loaded_rows(const ListRows &p_rows, String &r_error) const {
	const String list_label = String(list_name_of(p_rows.list));
	for (const ActionRows &candidate : p_rows.actions) {
		for (const KeshBindingConfig &candidate_config : candidate.bindings) {
			const Vector<KeshInputChord> chords = KeshInputBindingsPrivate::chords_of(candidate_config);
			for (const ActionRows &other : p_rows.actions) {
				if (other.action == candidate.action) {
					continue;
				}
				for (const KeshBindingConfig &other_config : other.bindings) {
					if (other_config.get_player_index() != candidate_config.get_player_index()) {
						continue;
					}
					for (const KeshInputChord &other_chord : KeshInputBindingsPrivate::chords_of(other_config)) {
						for (const KeshInputChord &chord : chords) {
							if (kesh_chords_collide(other_chord, chord)) {
								r_error = vformat("Binding Uniqueness: in action list '%s' at Player Index %d, the InputChord (%s) is carried by "
						"both action '%s' and action '%s'.",
										list_label, candidate_config.get_player_index(), KeshInputBindingsPrivate::describe_chord(chord), other.action, candidate.action);
								return false;
							}
						}
					}
				}
			}
		}
	}
	return true;
}
