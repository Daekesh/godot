// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_player.h"

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/kesh_action_context.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/input/kesh_axis_fold.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_rest.h"
#include "core/object/class_db.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"

#include "servers/display/display_server.h"

namespace KeshPlayerPrivate {

// Index Exclusivity is a developer error, answered the way the config layer
// answers its own: a modal alert belongs to a real windowing display only (it
// would block a headless boot forever, and --test runs with no DisplayServer
// at all), the error prints, and the process fails at exit. The violated link
// is never stored.
void report_exclusivity_violation(const String &p_error) {
	const DisplayServer *display_server = DisplayServer::get_singleton();
	if (display_server != nullptr && display_server->get_name() != "headless" && display_server->get_name() != "mock") {
		OS::get_singleton()->alert(p_error);
	}
	ERR_PRINT(p_error);
	OS::get_singleton()->set_exit_code(1);
}

// The InputChord an arriving event presses: source = (hardware kind, the
// event's own code space), pressed = the event's own arrival truth, and the
// exact modifier set read off the event with the very accessors the builtin
// ui seeding uses, so rows and events canonicalize identically. Establishment
// of held multi-key combos lives in KeshPlayer::resolve_event's ledger,
// which reads the chord from here.
bool chord_from_event(const Ref<InputEvent> &p_event, KeshInputChord &r_chord, bool &r_pressed) {
	Ref<InputEventWithModifiers> with_mods = p_event;
	Vector<KeshInputSource> mods;
	if (with_mods.is_valid()) {
		auto add_modifier = [&mods](bool p_held, Key p_code) {
			if (p_held) {
				mods.push_back(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(p_code) });
			}
		};
		add_modifier(with_mods->is_ctrl_pressed(), Key::CTRL);
		add_modifier(with_mods->is_alt_pressed(), Key::ALT);
		add_modifier(with_mods->is_shift_pressed(), Key::SHIFT);
		add_modifier(with_mods->is_meta_pressed(), Key::META);
	}

	// KeshBindingConfig::compute_chord() owns canonicalization (sorted,
	// duplicates collapsed); routing through it keeps lookups meeting rows
	// in the table's own canonical form.
	KeshBindingConfig config;
	config.set_required_modifiers(mods);

	Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		const int64_t code = (key->get_keycode() != Key::NONE) ? static_cast<int64_t>(key->get_keycode())
			: static_cast<int64_t>(key->get_physical_keycode());
		config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, code });
		r_chord = config.compute_chord();
		r_pressed = key->is_pressed();
		return true;
	}
	Ref<InputEventMouseButton> mouse_button = p_event;
	if (mouse_button.is_valid()) {
		config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, static_cast<int64_t>(mouse_button->get_button_index()) });
		r_chord = config.compute_chord();
		r_pressed = mouse_button->is_pressed();
		return true;
	}
	Ref<InputEventJoypadButton> pad_button = p_event;
	if (pad_button.is_valid()) {
		const int64_t button_index = static_cast<int64_t>(pad_button->get_button_index());
		config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::BUTTON, button_index) });
		r_chord = config.compute_chord();
		r_pressed = pad_button->is_pressed();
		return true;
	}
	Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_valid()) {
		// AXIS encodes to the upstream number (a no-op by value) - spoken so
		// every producer of pad codes goes through the same law.
		const int64_t axis_index = static_cast<int64_t>(motion->get_axis());
		config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, kesh_encode_source_code(KeshInputDeviceSet::AXIS, axis_index) });
		r_chord = config.compute_chord();
		// The authored default; per-binding deadzones speak at the value layer
		r_pressed = Math::abs(motion->get_axis_value()) >= KeshBindingSettings::DEFAULT_DEADZONE;
		return true;
	}
	return false; // other event kinds carry no chord
}

// The delivery classification: does this arriving event redeliver
// unchanged state? Key echo is the OS repeat; Frame Refresh ticks carry their
// own stillness verdict on the pump's repeat-marker.
bool event_reads_as_repeat(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_echo()) {
		return true;
	}
	return p_event->is_pump_repeat();
}

// The contribution's value from the arriving event and the winning row: pad
// Motion is the only analog answer in this system - every other event kind
// presses with presence. The Binding shapes it - participation gates on raw,
// sensitivity scales, and the key's own Multiplier aims it at its Axis
// components.
KeshAxisContribution contribution_axis_from_event(const Ref<InputEvent> &p_event, const KeshInputChord &p_chord, const KeshBinding &p_binding) {
	KeshAxisContribution axis;
	axis.raw = 1.0; // digital press: presence is the answer
	Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_valid()) {
		// The value follows the grain the row promised: an Axis End answers with the
		// magnitude toward its end, always positive - direction belongs to the row's
		// authored Multiplier, so an invert-controls change stays a mapping edit.
		// The Whole Axis answers with the signed physical value verbatim.
		const bool end_grain = p_chord.source.type == KeshDeviceType::GAMEPAD &&
				kesh_decode_source_set(p_chord.source.code) == KeshInputDeviceSet::AXIS &&
				kesh_decode_source_axis_extent(p_chord.source.code) != KeshInputAxisExtent::FULL;
		axis.raw = end_grain ? Math::abs(motion->get_axis_value()) : motion->get_axis_value();
	}

	const KeshBindingSettings &settings = p_binding.config.get_settings();
	axis.deadzone = settings.deadzone;
	axis.sensitivity = settings.sensitivity;

	const KeshLogicalAxis &legs = p_binding.config.get_axis();
	for (int i = 0; i < legs.get_input_count(); i++) {
		if (legs.get_input(i).input == p_chord.source) {
			axis.multiplier = legs.get_input(i).vector; // this key's own Multiplier
			break;
		}
	}
	return axis;
}

// The value domain: an Axis asset's answer is its composed value. Edge derivation
// splits by declared range: SIGNED Axes are value-derived (a composed zero
// deactivates, a recomposed nonzero activates); UNSIGNED Axes keep the presence
// law - press may activate, release may deactivate, never the reverse. Bool and
// Stateless answers stay presence-driven, exactly as shipped.
bool is_value_asset(const Ref<KeshInputAction> &p_action) {
	if (!p_action.is_valid()) {
		return false;
	}
	const KeshInputAction::Type type = p_action->get_type();
	return type == KeshInputAction::Type::AXIS_1D || type == KeshInputAction::Type::AXIS_2D;
}

bool derives_edges_from_value(const Ref<KeshInputAction> &p_action) {
	return is_value_asset(p_action) && p_action->get_axis_range() == KeshInputAction::AxisRange::SIGNED;
}

// The declared range at the fold's output: values inside the range stay raw, only
// overshoot moves - a bipolar raw on an UNSIGNED row floors at zero, an over-driven
// Multiplier caps at the magnitude. Composed answers and departing event payloads
// both pass through here, so nothing on the wire exceeds the range the asset speaks.
Vector2 clamp_to_range(const Vector2 &p_value, const Ref<KeshInputAction> &p_asset) {
	if (!is_value_asset(p_asset)) {
		return p_value;
	}
	const real_t magnitude = MAX(p_asset->get_axis_magnitude(), 0.0);
	if (p_asset->get_axis_range() == KeshInputAction::AxisRange::UNSIGNED) {
		return Vector2(CLAMP(p_value.x, 0.0, magnitude), CLAMP(p_value.y, 0.0, magnitude));
	}
	return Vector2(CLAMP(p_value.x, -magnitude, magnitude), CLAMP(p_value.y, -magnitude, magnitude));
}

const char *action_type_name(KeshInputAction::Type p_type) {
	switch (p_type) {
		case KeshInputAction::Type::STATELESS:
			return "Stateless";
		case KeshInputAction::Type::BOOL:
			return "Bool";
		case KeshInputAction::Type::AXIS_1D:
			return "Axis1D";
		case KeshInputAction::Type::AXIS_2D:
			return "Axis2D";
	}
	return "Unknown";
}

} // namespace KeshPlayerPrivate

int KeshPlayer::get_player_index() const
{
	return player_index;
}

void KeshPlayer::set_player_index(int p_player_index)
{
	ERR_FAIL_COND_MSG(p_player_index < 0, "A Player Index is never negative.");
	const bool already_applied = (!index_pending && player_index == p_player_index);
	const bool already_pending = (index_pending && pending_player_index == p_player_index);
	if (already_applied || already_pending) {
		return;
	}
	// The Index law rides the effective values: a queued Index is checked as if
	// it had landed, against the Game's other seated Players.
	if (index_law_conflict(p_player_index, user.is_valid())) {
		KeshPlayerPrivate::report_exclusivity_violation(vformat("Two seated Players cannot share Player Index %d: "
																																 "the re-target was refused.", p_player_index));
		return;
	}
	pending_player_index = p_player_index;
	index_pending = true;
	mark_input_dirty();
}

Ref<KeshUser> KeshPlayer::get_user() const
{
	return user;
}

void KeshPlayer::set_user(const Ref<KeshUser> &p_user)
{
	// Re-seating the same person re-links nothing: no resubscribe, no wake.
	if (user == p_user) {
		return;
	}
	// Seating is the Index law's link point: no two seated Players ever
	// share an Index, whatever Window they view or device their User holds.
	// Unseating is never refused - a seat leaving can only free the law up.
	const int effective_index = index_pending ? pending_player_index : player_index;
	if (index_law_conflict(effective_index, p_user.is_valid())) {
		KeshPlayerPrivate::report_exclusivity_violation(vformat("Two seated Players cannot share Player Index %d: "
																																 "the User link was refused.", effective_index));
		return;
	}
	if (user.is_valid() && user_device_changed_callable.is_valid()) {
		user->disconnect(KeshUserSignal::input_device_changed(), user_device_changed_callable);
	}
	user = p_user;
	user_device_changed_callable = Callable();
	if (user.is_valid()) {
		// The seat listens to its person: device swaps dirty-wake through this
		// subscription, so a script-side verb needs no Game-side bookkeeping.
		user_device_changed_callable = callable_mp(this, &KeshPlayer::on_user_device_changed);
		user->connect(KeshUserSignal::input_device_changed(), user_device_changed_callable);
	}
	// A re-seated person changes who hears which devices: every Player in
	// the Game wakes one reconciliation pass, not just this one.
	if (game != nullptr) {
		game->mark_all_input_dirty();
	}
}

void KeshPlayer::on_user_device_changed(const Ref<KeshDeviceInstance> &p_device)
{
	mark_input_dirty();
	emit_signal(KeshUserSignal::input_device_changed(), p_device);
}

Viewport *KeshPlayer::get_viewport() const
{
	return viewport;
}

void KeshPlayer::set_viewport(Viewport *p_viewport)
{
	const bool already_applied = (!viewport_pending && viewport == p_viewport);
	const bool already_pending = (viewport_pending && pending_viewport == p_viewport);
	if (already_applied || already_pending) {
		return;
	}
	// The pairing slot is free: many Players may pair one Viewport and no
	// law consults the slot, so the queue carries it unexamined - a Director
	// convenience, not a seat.
	pending_viewport = p_viewport;
	viewport_pending = true;
}

void KeshPlayer::set_game_input_disabled(bool p_disable)
{
	const bool already_applied = (!game_input_disable_pending && game_input_disabled == p_disable);
	const bool already_pending = (game_input_disable_pending && pending_game_input_disabled == p_disable);
	if (already_applied || already_pending) {
		return;
	}
	// Disabling game input is a notification policy, not a seat change: it
	// queues with the rest but never wakes reconciliation - only the
	// broadcast leg reads it.
	pending_game_input_disabled = p_disable;
	game_input_disable_pending = true;
}

Ref<KeshInputStackEntry> KeshPlayer::add_action_list(const Ref<KeshActionList> &p_list, int p_priority)
{
	return stack.add_entry(p_list, p_priority);
}

void KeshPlayer::remove_action_list(const Ref<KeshActionList> &p_list)
{
	stack.remove_entry(p_list);
}

bool KeshPlayer::has_action_list(const Ref<KeshActionList> &p_list) const
{
	// True for still-pending adds too: the list is on its way onto the tower.
	return stack.find_entry(p_list).is_valid();
}

Array KeshPlayer::get_stack_entries() const
{
	Array entries;
	for (int i = 0; i < stack.get_entry_count(); i++) {
		entries.push_back(stack.get_entry_at(i));
	}
	return entries;
}

bool KeshPlayer::is_state_pressed(const StringName &p_action) const
{
	const KeshActionState *state = action_states.getptr(p_action);
	return state != nullptr && state->pressed;
}

const KeshActionState *KeshPlayer::find_action_state(const StringName &p_action) const
{
	return action_states.getptr(p_action);
}

Vector2 KeshPlayer::compose_action_value(const StringName &p_action) const
{
	Vector<KeshAxisContribution> live;
	Ref<KeshInputAction> asset;
	for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
		if (entry.value.binding.action.is_valid() && entry.value.binding.action->get_action_name() == p_action) {
			live.push_back(entry.value.axis);
			if (asset.is_null()) {
				asset = entry.value.binding.action; // same name is the same asset - one row declares the range
			}
		}
	}

	// The clamp is derivation at the Action: the composed value never
	// exceeds the range the asset declares.
	return KeshPlayerPrivate::clamp_to_range(kesh_fold_axis_values(live), asset);
}

const KeshInputAction *KeshPlayer::mirror_gate(const StringName &p_action, const char *p_reader, KeshInputAction::Type p_type_a,
		KeshInputAction::Type p_type_b, const KeshActionStateTransaction *p_pass, bool &r_active) const
{
	r_active = false;
	KeshActionRegistry *registry = (game != nullptr) ? game->get_action_registry() : nullptr;
	const Ref<KeshInputAction> asset = registry != nullptr ? registry->find_action(p_action) : Ref<KeshInputAction>();
	if (!asset.is_valid()) {
		ERR_PRINT(vformat("%s('%s'): the name is not in the Action Registry, so no answer exists to read; "
				"the read returns NAN and never fabricates a rest.", String(p_reader), String(p_action)));
		return nullptr;
	}
	const KeshInputAction::Type type = asset->get_type();
	if (type == KeshInputAction::Type::STATELESS) {
		ERR_PRINT(vformat("%s('%s'): Stateless Actions answer with pulses and retain nothing - polling one is an error; "
				"the read returns NAN.", String(p_reader), String(p_action)));
		return nullptr;
	}
	if (type != p_type_a && type != p_type_b) {
		ERR_PRINT(vformat("%s('%s'): the Action is %s, which this reader does not answer; the read returns NAN.",
				String(p_reader), String(p_action), String(KeshPlayerPrivate::action_type_name(type))));
		return nullptr;
	}
	if (type == KeshInputAction::Type::BOOL) {
		r_active = p_pass != nullptr ? p_pass->queries_activation(this, p_action) : is_state_pressed(p_action);
	}
	return asset.ptr();
}

double KeshPlayer::polled_action_value(const StringName &p_action, const KeshActionStateTransaction *p_pass) const
{
	bool active = false;
	const KeshInputAction *asset = mirror_gate(p_action, "get_action_value", KeshInputAction::Type::BOOL, KeshInputAction::Type::AXIS_1D,
			p_pass, active);
	if (asset == nullptr) {
		return NAN;
	}
	if (asset->get_type() == KeshInputAction::Type::BOOL) {
		return active ? 1.0 : 0.0; // the Bool mirror answers its edge: presence carries no value
	}
	const KeshActionState *state = find_action_state(p_action);
	return state != nullptr ? state->value.x : 0.0; // a registered question no live Binding reaches is at rest, and rest is truth
}

Vector2 KeshPlayer::polled_action_vector(const StringName &p_action, const KeshActionStateTransaction *p_pass) const
{
	bool active = false;
	const KeshInputAction *asset = mirror_gate(p_action, "get_action_vector", KeshInputAction::Type::AXIS_2D, KeshInputAction::Type::AXIS_2D,
			p_pass, active);
	if (asset == nullptr) {
		return Vector2(NAN, NAN);
	}
	const KeshActionState *state = find_action_state(p_action);
	return state != nullptr ? state->value : Vector2(); // RAW: the state holds the composed answer inside the declared range, unnormalized
}

double KeshPlayer::polled_action_axis_value(const StringName &p_action, int p_axis, const KeshActionStateTransaction *p_pass) const
{
	bool active = false;
	const KeshInputAction *asset = mirror_gate(p_action, "get_action_axis_value", KeshInputAction::Type::AXIS_1D, KeshInputAction::Type::AXIS_2D,
			p_pass, active);
	if (asset == nullptr) {
		return NAN;
	}
	const int last_axis = asset->get_type() == KeshInputAction::Type::AXIS_2D ? 1 : 0; // the component question: Axis1D speaks only x
	if (p_axis < 0 || p_axis > last_axis) {
		ERR_PRINT(vformat("get_action_axis_value('%s', %d): the component does not exist on a %s Action; the read returns NAN.",
			String(p_action), p_axis, String(KeshPlayerPrivate::action_type_name(asset->get_type()))));
		return NAN;
	}
	const KeshActionState *state = find_action_state(p_action);
	if (state == nullptr) {
		return 0.0;
	}
	return p_axis == 0 ? state->value.x : state->value.y;
}

double KeshPlayer::get_action_value(const StringName &p_action) const { return polled_action_value(p_action, nullptr); }

Vector2 KeshPlayer::get_action_vector(const StringName &p_action) const { return polled_action_vector(p_action, nullptr); }

double KeshPlayer::get_action_axis_value(const StringName &p_action, int p_axis) const { return polled_action_axis_value(p_action, p_axis, nullptr); }

bool KeshPlayer::is_action_pressed(const StringName &p_action) const
{
	const Input *input = Input::get_singleton();
	const KeshActionStateTransaction *pass = (input != nullptr && input->get_query_player() == this)
			? input->get_query_transaction() : nullptr;

	if (pass != nullptr && pass->queries_activation(this, p_action)) {
		return true; // provisional union: an activation committing later this pass reads pressed now
	}

	return is_state_pressed(p_action);
}

bool KeshPlayer::is_action_just_pressed(const StringName &p_action) const
{
	const Input *input = Input::get_singleton();
	const KeshActionStateTransaction *pass = (input != nullptr && input->get_query_player() == this)
			? input->get_query_transaction() : nullptr;

	if (pass != nullptr && pass->queries_activation(this, p_action)) {
		return true; // an activation provisioned this pass is by definition this frame's press
	}

	const KeshActionState *state = find_action_state(p_action);
	return state != nullptr && state->is_just_pressed(Engine::get_singleton()->get_frames_drawn());
}

bool KeshPlayer::is_action_just_released(const StringName &p_action) const
{
	const KeshActionState *state = find_action_state(p_action);
	return state != nullptr && state->is_just_released(Engine::get_singleton()->get_frames_drawn());
}

double KeshPlayer::get_pass_action_value(const StringName &p_action, const KeshActionStateTransaction &p_pass) const {
	return polled_action_value(p_action, &p_pass);
}

Vector2 KeshPlayer::get_pass_action_vector(const StringName &p_action, const KeshActionStateTransaction &p_pass) const {
	return polled_action_vector(p_action, &p_pass);
}

double KeshPlayer::get_pass_action_axis_value(const StringName &p_action, int p_axis, const KeshActionStateTransaction &p_pass) const {
	return polled_action_axis_value(p_action, p_axis, &p_pass);
}

bool KeshPlayer::is_awaiting_fresh_press(const StringName &p_action) const
{
	return fresh_press_actions.has(p_action);
}

void KeshPlayer::mark_input_dirty()
{
	input_dirty = true;
}

void KeshPlayer::apply_pending_and_reconcile()
{
	stack.apply_pending();

	if (index_pending) {
		index_pending = false;
		if (!index_law_conflict(pending_player_index, user.is_valid())) {
			player_index = pending_player_index;
		} else {
			// A same-pass race the call-time check could not see (two Players
			// queued at each other's Index): this change is dropped, the other
			// Player's queue lands, and exactly one seated Player holds it.
			KeshPlayerPrivate::report_exclusivity_violation(vformat("Two seated Players cannot share Player Index %d: "
					"the queued re-target was dropped at the drain.", pending_player_index));
		}
	}
	if (viewport_pending) {
		viewport_pending = false;
		viewport = pending_viewport; // the pairing slot lands unexamined: no law consults it
		pending_viewport = nullptr;
	}
	if (game_input_disable_pending) {
		game_input_disable_pending = false;
		game_input_disabled = pending_game_input_disabled; // policy lands like the rest; nothing reconciles for it
	}

	if (input_dirty) {
		reconcile();
	}

	notify_consumers.apply_pending(); // mid-pass consumer registrations land with the rest of the drain
}

Ref<KeshInputRegistration> KeshPlayer::add_game_notify_consumer(KeshInputConsumer *p_consumer, int p_priority)
{
	return notify_consumers.register_consumer(p_consumer, KeshInputSeat::GAME_BROADCAST, p_priority);
}

Ref<KeshInputRegistration> KeshPlayer::script_add_game_notify_consumer(Object *p_object, int p_priority)
{
	if (p_object == nullptr) {
		WARN_PRINT("KeshPlayer: add_game_notify_consumer() refused: no Consumer given.");
		return Ref<KeshInputRegistration>();
	}
	KeshInputConsumer *consumer = KeshInputConsumer::resolve(p_object);
	if (consumer == nullptr) {
		WARN_PRINT(vformat("KeshPlayer: add_game_notify_consumer() refused: '%s' does not implement the Consumer interface.", p_object->get_class()));
		return Ref<KeshInputRegistration>();
	}
	return add_game_notify_consumer(consumer, p_priority);
}

bool KeshPlayer::broadcast_notify(const Ref<KeshActionEvent> &p_action_event)
{
	const StringName action = p_action_event->get_action_name();
	if (p_action_event->is_pressed()) {
		// Record opening lives on this branch, and the branch is reachable only from the
		// post-commit broadcast legs: a discarded activation dies upstream and structurally
		// opens nothing (F5). Repeats find the live record, never reopen.
		const Ref<KeshActionContext> record = find_or_open_activation(action);
		return notify_consumers.dispatch_action(KeshInputSeat::GAME_BROADCAST, p_action_event, record);
	}
	if (held_activations.has(action)) {
		return close_activation(p_action_event, true); // the lane's Use retirements and cancel_action arrive here: their seats always hear
	}
	return notify_consumers.dispatch_action(KeshInputSeat::GAME_BROADCAST, p_action_event, open_activation_context(action, false)); // no record: a frozen notice rides instead, so no delivery is contextless
}

bool KeshPlayer::close_activation(const Ref<KeshActionEvent> &p_retirement, bool p_notify_seats)
{
	ERR_FAIL_NULL_V_MSG(p_retirement, false, "KeshPlayer: the span close refused: no Retirement Event was given, so no Action was deactivated.");
	const StringName action = p_retirement->get_action_name();

	const Ref<KeshActionContext> *slot = held_activations.getptr(action);
	if (slot == nullptr) {
		if (!p_notify_seats) {
			return false; // no span and no notice owed: the keys that released never activated one on this Player
		}

		// A Retirement with no held span still carries a frozen notice, so no delivery is contextless; the plain seat walk answers as before.
		return notify_consumers.dispatch_action(KeshInputSeat::GAME_BROADCAST, p_retirement, open_activation_context(action, false));
	}

	const Ref<KeshActionContext> record = *slot;
	// Erase before dispatch: the drain may re-enter through a cancelling Consumer, and the map entry's consumption is the
	// exactly-once guarantee. The arriving event IS the retirement; nothing new is built.
	held_activations.erase(action);
	record->freeze(); // registrations end with the span; the drain still reads the list
	return notify_consumers.dispatch_retirement(KeshInputSeat::GAME_BROADCAST, p_retirement, record, p_notify_seats);
}

void KeshPlayer::commit_pointer_use_press(const Ref<InputEvent> &p_source_event, KeshInputConsumer *p_target_widget)
{
	ERR_FAIL_NULL_MSG(p_target_widget, "KeshPlayer: Use press refused: no target Consumer given.");
	Object *target_object = p_target_widget->get_object();
	ERR_FAIL_NULL_MSG(target_object, "KeshPlayer: Use press refused: the target Consumer answered get_object() with null.");

	// The target widget is the record's first entry: seat first, so the press
	// notice below travels with its addressee already riding.
	find_or_open_activation(KeshStandardAction::use())->register_consumer(p_target_widget);

	// The empty binding says no row answered: the source event names the origin and the target
	// field the addressee, which is what the combo law keys on when it arrives.
	const Ref<KeshActionEvent> activation = KeshActionEvent::create(KeshStandardAction::use(), Ref<KeshPlayer>(this),
			p_source_event, KeshBinding(), true, false, Vector2(), target_object->get_instance_id());
	broadcast_notify(activation); // the choke finds the record just opened and delivers its live context
}

void KeshPlayer::commit_pointer_use_retire(const Ref<InputEvent> &p_source_event, KeshInputConsumer *p_target_widget, bool p_cancelled)
{
	ERR_FAIL_NULL_MSG(p_target_widget, "KeshPlayer: Use retirement refused: no target Consumer given.");
	Object *target_object = p_target_widget->get_object();
	ERR_FAIL_NULL_MSG(target_object, "KeshPlayer: Use retirement refused: the target Consumer answered get_object() with null.");

	const Ref<KeshActionEvent> retirement = KeshActionEvent::create(KeshStandardAction::use(), Ref<KeshPlayer>(this),
			p_source_event, KeshBinding(), false, false, Vector2(), target_object->get_instance_id());
	// The terminus rides the retirement itself: an aborted pair arrives stamped
	// CANCELLED for rollback, a plain release arrives unflagged as the completion the key's up edge writes.
	retirement->set_cancelled(p_cancelled);
	broadcast_notify(retirement); // a live ui_use record drains through the choke; without one, the plain seat walk answers as before
}

int KeshPlayer::get_notify_consumer_count() const
{
	return notify_consumers.get_registration_count(KeshInputSeat::GAME_BROADCAST);
}

bool KeshPlayer::is_activation_held(const StringName &p_action) const
{
	return held_activations.has(p_action);
}

Ref<KeshActionContext> KeshPlayer::find_or_open_activation(const StringName &p_action)
{
	if (Ref<KeshActionContext> *slot = held_activations.getptr(p_action)) {
		return *slot; // the held span's own record: repeats never reopen
	}
	const Ref<KeshActionContext> record = KeshActionContext::create(p_action, Ref<KeshPlayer>(this));
	held_activations.insert(p_action, record);
	return record;
}

Ref<KeshActionContext> KeshPlayer::open_activation_context(const StringName &p_action, bool p_pressed)
{
	if (p_pressed) {
		return find_or_open_activation(p_action); // the span's own record: live, shared by every leg, and repeats never reopen
	}

	if (const Ref<KeshActionContext> *slot = held_activations.getptr(p_action)) {
		const Ref<KeshActionContext> record = *slot;
		record->freeze(); // the retirement's envelope from the first door that asks: registration is an activation-only power
		return record;
	}

	// A retirement with no held span still carries a context: it names the Action and the Player, and refuses registration.
	const Ref<KeshActionContext> notice = KeshActionContext::create(p_action, Ref<KeshPlayer>(this));
	notice->freeze();
	return notice;
}

void KeshPlayer::abandon_activation_context(const StringName &p_action)
{
	held_activations.erase(p_action); // no drain: nothing was ever notified on this record, so there is nothing to retire
}

bool KeshPlayer::retire_activation(const StringName &p_action, const Ref<InputEvent> &p_source_event, bool p_cancelled)
{
	if (!held_activations.has(p_action)) {
		return false;
	}
	const Ref<KeshActionEvent> retirement = KeshActionEvent::create(p_action, Ref<KeshPlayer>(this), p_source_event, KeshBinding(), false);
	retirement->set_cancelled(p_cancelled); // one event per terminus: the stamp is the abort
	broadcast_notify(retirement);          // the choke erases, freezes and drains the union
	return true;
}

bool KeshPlayer::cancel_action(const StringName &p_action)
{
	if (!retire_activation(p_action, Ref<InputEvent>(), true)) {
		WARN_PRINT(vformat("KeshPlayer: cancel_action('%s'): no activation held on this seat: nothing retired.", p_action));
		return false;
	}
	return true;
}

void KeshPlayer::retire_all_activations()
{
	// A copy of the keys first: the drain erases map entries while this sweeps.
	Vector<StringName> held;
	for (const KeyValue<StringName, Ref<KeshActionContext>> &entry : held_activations) {
		held.push_back(entry.key);
	}
	for (const StringName &action : held) {
		retire_activation(action, Ref<InputEvent>(), true);
	}
}

Vector<Ref<KeshActionEvent>> KeshPlayer::resolve_event(const Ref<InputEvent> &p_event, KeshActionStateTransaction &p_transaction)
{
	Vector<Ref<KeshActionEvent>> resolved;
	if (game == nullptr || p_event.is_null()) {
		return resolved; // detached ghosts resolve nothing
	}

	KeshInputChord chord;
	bool pressed = false;
	if (!KeshPlayerPrivate::chord_from_event(p_event, chord, pressed)) {
		return resolved; // this event kind carries no chord
	}

	// The lane below runs once per identity the event speaks; an Axis motion speaks
	// several (the axis identity law at the foot of this function). Slot arbitration in
	// the resolution table keeps at most one row per axis per grain, so two identities
	// of one event can never both hold a row on the same axis.

	// The deactivation lane: release is information, never a contended
	// resource, so it applies to the committed state right now and the
	// retirement notifies exactly like the activation did. After establishment
	// only member-release matters: every contribution whose chord holds the
	// released Source as its base OR as a required modifier retires, whatever
	// other modifiers the release event itself carries - so a release that lost
	// its own exact Binding still speaks to the ledger, a late modifier can
	// never strand a contribution, and no conversion ever happens.
	const auto retire_held = [&](const KeshInputSource &released) -> bool {
		Vector<KeshInputChord> retiring;
		for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
			bool member = entry.value.chord.source == released;
			for (const KeshInputSource &modifier : entry.value.chord.required_modifiers) {
				member = member || (modifier == released);
			}
			if (member) {
				retiring.push_back(entry.key);
			}
		}
		if (retiring.is_empty()) {
			return false;
		}

		// The binding tells the Action's state; the state decides what to
		// broadcast. The notice rides the active-to-inactive transition, and the
		// LAST contribution decides it: another live contribution of the
		// same Action - a second chord still held - keeps the state active and
		// silent, and a contribution that never activated retires in silence.
		HashMap<StringName, KeshBinding> retiring_answered; // Action -> first retiring row: the notice carrier
		HashMap<StringName, Vector2> retiring_value; // Action -> the retiring contribution's own folded value (e6)
		for (const KeshInputChord &established : retiring) {
			const EstablishedContribution contribution = contributions[established]; // copy: the entry goes away with the retirement
			contributions.erase(established);
			if (contribution.binding.action.is_valid() && !retiring_answered.has(contribution.binding.action->get_action_name())) {
				retiring_answered.insert(contribution.binding.action->get_action_name(), contribution.binding);
				Vector<KeshAxisContribution> single;
				single.push_back(contribution.axis);
				retiring_value.insert(contribution.binding.action->get_action_name(),
						KeshPlayerPrivate::clamp_to_range(kesh_fold_axis_values(single),
							contribution.binding.action)); // what this contribution itself was saying, inside the declared range
			}
		}
		for (const KeyValue<StringName, KeshBinding> &entry : retiring_answered) {
			const bool value_domain = KeshPlayerPrivate::is_value_asset(entry.value.action);
			if (!value_domain && contributions_hold_action(entry.key)) {
				continue; // presence: another chord still holds this Action active
			}

			Vector2 composed;
			bool new_active = contributions_hold_action(entry.key);
			if (value_domain) {
				composed = compose_action_value(entry.key);
				if (KeshPlayerPrivate::derives_edges_from_value(entry.value.action)) {
					new_active = composed != Vector2() || (new_active && entry.value.action->is_active_if_any_contribution());
				} // else UNSIGNED: presence law - holding answers, release of a held row says nothing
				update_state_value(entry.key, composed);
			}

			if (new_active && !p_transaction.queries_activation(this, entry.key)) {
				// The release un-cancelled the composition: still an activation, so it is provisioned like any other.
				p_transaction.provision_activation(this, entry.key);
				resolved.push_back(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), p_event, entry.value, true, false, composed));
			} else if (!new_active && edge_committed(entry.key, false, Engine::get_singleton()->get_frames_drawn())) {
				// e6: the deactivation carries the RETIRING contribution's value, not the emptied fold.
				const Vector2 *departing = value_domain ? retiring_value.getptr(entry.key) : nullptr;
				resolved.push_back(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), p_event, entry.value, false, false,
						departing != nullptr ? *departing : Vector2()));
			}
		}
		return true;
	};

	const auto resolve_identity = [&](const KeshInputChord &chord, bool pressed) {
		const KeshBinding *binding = binding_table.find(chord);
		const bool exact_winner = (binding != nullptr && binding->action.is_valid());
		const StringName action = exact_winner ? binding->action->get_action_name() : StringName();

		if (pressed && KeshPlayerPrivate::event_reads_as_repeat(p_event)) {
			// Fresh Press is repeat-immune: unchanged state never establishes and
			// never provisions. A responder already answering the Action re-fires - the
			// notice touches no state; a non-responder never sees the repeat at all.
			if (exact_winner && binding->action->is_responder() && is_state_pressed(action)) {
				const Vector2 fired_value = KeshPlayerPrivate::is_value_asset(binding->action) ? compose_action_value(action) : Vector2();
				resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, true, true,
						fired_value)); // a re-fire is not value-blind
			}
			return;
		}

		if (!pressed) {
			if (!kesh_retires_on(chord.source, pressed)) {
				return; // a Source with no rest: a value reading never speaks to the ledger, the state, or the wait (spec:351-353)
			}
			if (retire_held(chord.source)) {
				return;
			}

			// Nothing was established on this Source's chord: the release still spends the row's round trip when the exact
			// chord wins a Binding (the warm-up releases and the fresh-press wait), retiring nothing that was never pressed
			// - and it spends that wait in silence: with no active state there is no deactivation edge, so the state machine
			// broadcasts nothing. A repeat-marked release is excluded: a still tick redelivers rest and rest says nothing
			// new - only a crossing speaks.
			if (exact_winner && !KeshPlayerPrivate::event_reads_as_repeat(p_event)) {
				fresh_press_actions.erase(action); // the chord made a full round trip: Fresh Press is satisfied
				if (!contributions_hold_action(action) && release_committed(action, Engine::get_singleton()->get_frames_drawn())) {
					Vector2 retired_value;
					if (kesh_activity_type_of(chord.source) == KeshInputActivityType::INSTANTANEOUS && KeshPlayerPrivate::is_value_asset(binding->action)) {
						// e6 over a contribution that was never kept: the tail carries the tick's own value.
						Vector<KeshAxisContribution> single;
						single.push_back(KeshPlayerPrivate::contribution_axis_from_event(p_event, chord, *binding));
						retired_value = KeshPlayerPrivate::clamp_to_range(kesh_fold_axis_values(single), binding->action);
					}
					resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, false, false, retired_value));
				}
			}
			return;
		}

		if (!exact_winner) {
			return; // nothing answers the press, or the winning row's asset died mid-pass
		}

		if (kesh_activity_type_of(chord.source) == KeshInputActivityType::INSTANTANEOUS) {
			// Each tick is an activation pulse: the ledger never holds it, so a discarded pass leaves literally nothing
			// behind, and the tail retires the edge through the round-trip lane above. The pulse precedes the Fresh Press
			// guard because an instantaneous Source is never held across registration: every tick is fresh intent (the
			// Fresh Press wait speaks to held chords).
			if (!p_transaction.queries_activation(this, action)) {
				p_transaction.provision_activation(this, action); // the pulse is provisioned like any other activation
				Vector2 pulse_value;
				if (KeshPlayerPrivate::is_value_asset(binding->action)) {
					Vector<KeshAxisContribution> single;
					single.push_back(KeshPlayerPrivate::contribution_axis_from_event(p_event, chord, *binding));
					pulse_value = KeshPlayerPrivate::clamp_to_range(kesh_fold_axis_values(single), binding->action);
				}
				resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, true, false, pulse_value));
			}
			return; // a second tick on an active Action is redelivered state: silent
		}

		if (fresh_press_actions.has(action)) {
			return; // a chord that came back while held stays silent until released and pressed again
		}

		const EstablishedContribution established { chord, *binding, KeshPlayerPrivate::contribution_axis_from_event(p_event, chord, *binding) };
		contributions.insert(chord, established); // establishment: the ledger decides membership release from here

		const bool value_domain = KeshPlayerPrivate::is_value_asset(binding->action);
		Vector2 composed;
		bool new_active = true; // the presence law: an establishing press answers - Bool, UNSIGNED and the flag home
		if (value_domain) {
			composed = compose_action_value(action);
			if (KeshPlayerPrivate::derives_edges_from_value(binding->action)) {
				new_active = composed != Vector2() || (binding->action->is_active_if_any_contribution() && contributions_hold_action(action));
			} // else UNSIGNED: the press always answers (spec: never the reverse) and the value still rides along
			update_state_value(action, composed); // value is information: it lands whether or not an edge follows
		}

		if (new_active && !p_transaction.queries_activation(this, action)) {
			p_transaction.provision_activation(this, action); // provisional until the commit boundary - value-derived edges included
			resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, true, false,
					composed)); // "down" rides the inactive-to-active edge
		} else if (!new_active && p_transaction.queries_activation(this, action)) {
			// The press cancelled the composition: a cross-edge licensed because at
			// least two live contributions compose the zero - a lone contribution
			// never does, exact zero is never live. Deactivation is immediate.
			if (edge_committed(action, false, Engine::get_singleton()->get_frames_drawn())) {
				resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, false, false, composed));
			}
		}
		// A fresh press with the answer unchanged (still active, composing the same
		// as before) is a new contribution the ledger adopts in silence.
	};

	Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_null()) {
		resolve_identity(chord, pressed);
		return resolved;
	}

	// The axis identity law. Outside the participation gate the event presses its axis
	// end - the sign of the value is the end it speaks - and presses the whole axis
	// too: whichever grain's row survived the slot arbitration answers, never both.
	// Inside the gate it presses nothing and releases every identity of the axis, so a
	// crossing into rest retires an end row exactly like a whole-axis row. Displacement
	// is the same release lane aimed at the opposite end before the press establishes:
	// a poll can deliver -0.9 then +0.8 with no rest event between, and two ends of one
	// axis are never live at once (the displaced row retires by the ordinary rules).
	const int64_t axis_index = kesh_decode_source_index(chord.source.code);
	if (pressed) {
		const KeshInputAxisExtent spoken = motion->get_axis_value() < 0.0 ? KeshInputAxisExtent::NEGATIVE : KeshInputAxisExtent::POSITIVE;
		KeshInputChord end = chord;
		end.source.code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, axis_index, spoken);
		KeshInputChord opposite = end;
		opposite.source.code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, axis_index,
				spoken == KeshInputAxisExtent::NEGATIVE ? KeshInputAxisExtent::POSITIVE : KeshInputAxisExtent::NEGATIVE);
		retire_held(opposite.source);
		resolve_identity(end, true);
		resolve_identity(chord, true); // the whole-axis identity: this axis's row when no End claimed the slot
	} else {
		for (const KeshInputAxisExtent extent : { KeshInputAxisExtent::POSITIVE, KeshInputAxisExtent::NEGATIVE, KeshInputAxisExtent::FULL }) {
			KeshInputChord identity = chord;
			identity.source.code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, axis_index, extent);
			resolve_identity(identity, false);
		}
	}
	return resolved;
}

bool KeshPlayer::carries_release(const Ref<InputEvent> &p_event)
{
	KeshInputChord chord;
	bool pressed = false;
	if (p_event.is_null() || !KeshPlayerPrivate::chord_from_event(p_event, chord, pressed)) {
		return false; // this event kind carries no chord to retire with
	}
	return kesh_retires_on(chord.source, pressed); // one retirement law: kesh_input_rest
}

void KeshPlayer::collect_pump_ticks(Vector<Ref<InputEvent>> &r_ticks)
{
	if (game == nullptr || viewport == nullptr) {
		return; // detached ghosts pump nothing; an unseated Player has nowhere to route a tick
	}
	const Ref<KeshDeviceInstance> device_instance = user.is_valid() ? user->get_input_device() : Ref<KeshDeviceInstance>();
	const int pad = (device_instance.is_valid() && device_instance->get_device_type() == KeshDeviceType::GAMEPAD) ? device_instance->get_id() : -1;
	if (pad != pump_device_id) {
		last_pump_values.clear(); // a new instance observes every Axis afresh (the reassignment's Fresh Press law rides this)
		pump_device_id = pad;
	}
	if (pad < 0) {
		return; // no pad held: no Axis to sample
	}

	// The Axes this Player's winning Bindings cover - physical pad legs only,
	// keyboard legs live on their own press events - deduplicated to one tick
	// per Axis however many rows cover it. The covered grains: Logical Axis
	// legs, and source-form rows whose Source is itself a gamepad Axis (Whole
	// or End - stillness must reach an End row's repeats too). The dedupe keys
	// on the extent-stripped code, so one physical Axis is one tick however
	// many grains bind it.
	Vector<KeshInputSource> covered;
	binding_table.for_each_winning_binding([&covered](const KeshInputChord &p_chord, const KeshBinding &p_binding) {
		Vector<KeshInputSource> legs;
		if (p_binding.config.is_axis()) {
			const KeshLogicalAxis &axis = p_binding.config.get_axis();
			for (int i = 0; i < axis.get_input_count(); i++) {
				legs.push_back(axis.get_input(i).input);
			}
		} else {
			legs.push_back(p_binding.config.get_source());
		}
		for (const KeshInputSource &source : legs) {
			if (source.type != KeshDeviceType::GAMEPAD || kesh_decode_source_set(source.code) != KeshInputDeviceSet::AXIS) {
				continue; // only pollable pad Axes tick; pad Buttons and keyboard legs answer on their own events
			}
			KeshInputSource whole = source;
			whole.code = kesh_strip_source_axis_extent(source.code);
			bool seen = false;
			for (const KeshInputSource &existing : covered) {
				seen = seen || (existing == whole);
			}
			if (!seen) {
				covered.push_back(whole);
			}
		}
	});

	Input *input = Input::get_singleton();
	for (const KeshInputSource &source : covered) {
		// The dict door (config_from_dict) keeps these AXIS-set; decode, never re-read bits.
		const JoyAxis axis = static_cast<JoyAxis>(static_cast<int>(kesh_decode_source_index(source.code)));
		const float value = input->get_joy_axis(pad, axis);
		// The stillness verdict is exact bit identity: "still" means this very value
		// was the last pumped one, and an approximate-equal test would call a
		// crawling stick still.
		const float *observed = last_pump_values.getptr(source);
		const bool still = (observed != nullptr && *observed == value);
		last_pump_values.insert(source, value);

		Ref<InputEventJoypadMotion> tick = InputEventJoypadMotion::create_reference(axis, value, pad);
		tick->set_pump_repeat(still); // the pump lane's own stamp: first sighting and any moved value stay fresh
		tick->set_from_device(false); // the engine pump is an Injection too - its ticks answer no device
		r_ticks.push_back(tick);
	}
}

void KeshPlayer::inject_input_event(const Ref<InputEvent> &p_event) {
	ERR_FAIL_COND_MSG(p_event.is_null(), "Cannot inject: the event is null; nothing was routed.");
	if (game == nullptr) {
		return; // a detached ghost injects nothing (the swap's retirement rule)
	}

	game->drain_pending_player_mutations(); // an inject pass is a consume pass: the drain-at-head law rides unchanged

	Ref<InputEvent> injected = p_event->duplicate();
	injected->set_from_device(false); // the door stamps its own pass, never the caller's object

	Input *input = Input::get_singleton(); // the query facade rides only when Input exists (the core test context runs without it)
	struct QueryContextScope { // the query lane's discipline mirrors the route's: every exit clears it
		Input *input = nullptr;
		~QueryContextScope() {
			if (input != nullptr) {
				input->set_query_context(nullptr, nullptr);
			}
		}
	} query_context_scope{ input };

	KeshActionStateTransaction transaction;
	if (input != nullptr) {
		input->set_query_context(this, &transaction); // provisional reads answer at this door too
	}
	injected->set_routing_player(this); // the copy dies with the pass: the stamped context never outlives it

	const Vector<Ref<KeshActionEvent>> action_events = resolve_event(injected, transaction);
	transaction.commit(Engine::get_singleton()->get_frames_drawn()); // Commit is the single boundary, unconditional here as well

	// The game broadcast exactly as the route tails it - Filter gates
	// eligibility, never a halt, and a DISABLED seat's leg is skipped here too
	// (game-input disabling is the Player's own property, so the mirror
	// law holds at this door; state committed regardless, as the route commits it).
	if (is_game_input_disabled()) {
		return;
	}
	for (const Ref<KeshActionEvent> &action_event : action_events) {
		if (action_event->is_processed()) {
			continue; // mirrors the route; no seat answers at this door yet
		}
		const Ref<KeshInputAction> action = action_event->get_binding().action;
		if (action.is_null()) {
			continue;
		}
		const KeshInputAction::Filter filter = action->get_filter();
		if (filter != KeshInputAction::Filter::GAME && filter != KeshInputAction::Filter::BOTH) {
			continue; // Filter is notification eligibility, never a halt
		}
		broadcast_notify(action_event);
	}
}

bool KeshPlayer::release_committed(const StringName &p_action, uint64_t p_frame)
{
	return edge_committed(p_action, false, p_frame);
}

bool KeshPlayer::edge_committed(const StringName &p_action, bool p_new_active, uint64_t p_frame)
{
	KeshActionState *state = action_states.getptr(p_action);
	if (state != nullptr && state->pressed != p_new_active) {
		state->set_pressed(p_new_active, p_frame);
		return true; // a real transition either way: the state machine speaks
	}
	return false; // unchanged: this recomposition says nothing to broadcast
}

void KeshPlayer::update_state_value(const StringName &p_action, const Vector2 &p_value)
{
	if (KeshActionState *state = action_states.getptr(p_action)) {
		state->set_value(p_value); // value is information: immediate, silent, and never a fabricated state
	}
}

bool KeshPlayer::answers_value_domain(const StringName &p_action) const
{
	for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
		if (entry.value.binding.action.is_valid() && entry.value.binding.action->get_action_name() == p_action) {
			return KeshPlayerPrivate::is_value_asset(entry.value.binding.action); // same name is the same asset - any live row answers
		}
	}
	return false; // no live row: the presence domain answers
}

bool KeshPlayer::contributions_hold_action(const StringName &p_action) const
{
	for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
		if (entry.value.binding.action.is_valid() && entry.value.binding.action->get_action_name() == p_action) {
			return true; // a live contribution still answers this Action: it stays active
		}
	}
	return false;
}

bool KeshPlayer::knows_action(const StringName &p_action) const
{
	return binding_table.has_action(p_action); // the same authority resolves_event_to answers from: a name the table holds is spoken by the Player lane, not the InputMap
}

bool KeshPlayer::resolves_event_to(const Ref<InputEvent> &p_event, const StringName &p_action) const
{
	KeshInputChord chord;
	bool pressed = false;
	if (!KeshPlayerPrivate::chord_from_event(p_event, chord, pressed)) {
		return false;
	}
	const KeshBinding *binding = binding_table.find(chord);
	return binding != nullptr && binding->action.is_valid() && binding->action->get_action_name() == p_action;
}

void KeshPlayer::apply_committed_activation(const StringName &p_action, uint64_t p_frame)
{
	// The fold re-read at the boundary: a move between provision and commit lands
	const Vector2 composed = answers_value_domain(p_action) ? compose_action_value(p_action) : Vector2();
	KeshActionState *state = action_states.getptr(p_action);
	if (state != nullptr) {
		state->set_pressed(true, p_frame);
		state->set_value(composed);
		return;
	}
	KeshActionState fresh;
	fresh.set_pressed(true, p_frame);
	fresh.set_value(composed);
	action_states.insert(p_action, fresh);
}

void KeshPlayer::attach_to_game(KeshGame *p_game)
{
	ERR_FAIL_NULL(p_game);
	game = p_game;
	stack.owner = this;

	KeshInputBindings *bindings = p_game->get_input_bindings();
	if (bindings != nullptr) {
		const Ref<KeshActionList> ui_list = bindings->get_ui_list();
		if (ui_list.is_valid()) {
			stack.attach_ui_entry(ui_list);
		}
	}
	input_dirty = true; // a fresh Player builds its whole tower on the first drain
}

void KeshPlayer::detach_from_game()
{
	// Retirement: states die, the Resolution Table and registrations go, the
	// Retirement announces (the state-machine law): an object that dies with an
	// active state broadcasts that deactivation before its own seats empty -
	// every Action still held active on this seat speaks its own "up", carrying
	// the ledger's row and no source event, while the broadcast seats are live.
	HashMap<StringName, KeshBinding> retirement_held;
	for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
		if (entry.value.binding.action.is_valid() && !retirement_held.has(entry.value.binding.action->get_action_name())) {
			retirement_held.insert(entry.value.binding.action->get_action_name(), entry.value.binding);
		}
	}
	const uint64_t retirement_frame = Engine::get_singleton()->get_frames_drawn();
	for (const KeyValue<StringName, KeshBinding> &entry : retirement_held) {
		if (release_committed(entry.key, retirement_frame)) {
			broadcast_notify(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), Ref<InputEvent>(), entry.value, false)); // the choke drains the record of any Action whose state was held
		}
	}
	retire_all_activations(); // records the chord sweep did not reach - the lane-committed spans (ui_use has no state row) - all go out CANCELLED

	// Viewport slot frees. The person behind the seat is untouched - the User
	// object lives on the Engine list long after this seat is gone.
	stack.detach_owner();
	action_states.clear();
	fresh_press_actions.clear();
	contributions.clear(); // held answers die with the seat: the next Game sees fresh presses only
	last_pump_values.clear();
	pump_device_id = -1;
	binding_table = KeshBindingResolutionTable();
	notify_consumers.clear_all(); // a retired Player stops routing; held handles simply go inert
	viewport = nullptr;
	viewport_pending = false;
	pending_viewport = nullptr;
	index_pending = false;
	user = Ref<KeshUser>();
	game = nullptr;
	input_dirty = false;
}

bool KeshPlayer::is_ui_list(const Ref<KeshActionList> &p_list) const
{
	if (p_list.is_null() || game == nullptr) {
		return false;
	}
	KeshInputBindings *bindings = game->get_input_bindings();
	return bindings != nullptr && bindings->get_ui_list() == p_list;
}

void KeshPlayer::reconcile()
{
	input_dirty = false;

	KeshInputBindings *bindings = (game != nullptr) ? game->get_input_bindings() : nullptr;
	KeshActionRegistry *registry = (game != nullptr) ? game->get_action_registry() : nullptr;

	KeshBindingResolutionTable fresh;
	if (bindings != nullptr) {
		fresh.rebuild(stack, *bindings, registry, player_index);
	}

	// Clean sweep first (the reconcile law): every removal deactivates and
	// announces below BEFORE the fresh table takes effect at the bottom - nothing
	// the rebuild adds can activate over a still-speaking sweep, and every
	// re-won chord waits behind a Fresh Press anyway.
	// The ledger speaks first: a contribution whose chord lost arbitration or
	// vanished in the rebuild retires at once - those Actions release now, releases
	// being the one thing no halt overrides - and awaits a fresh Press on return.
	Vector<KeshInputChord> dissolved;
	for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
		const KeshBinding *winner = fresh.find(entry.key);
		if (winner == nullptr || winner->action != entry.value.binding.action) {
			dissolved.push_back(entry.key);
		}
	}
	HashMap<StringName, KeshBinding> dropped; // Action -> a retiring row: the notice carrier
	for (const KeshInputChord &established : dissolved) {
		const EstablishedContribution contribution = contributions[established];
		contributions.erase(established);
		if (contribution.binding.action.is_valid() && !dropped.has(contribution.binding.action->get_action_name())) {
			dropped.insert(contribution.binding.action->get_action_name(), contribution.binding);
		}
	}
	const uint64_t reconcile_frame = Engine::get_singleton()->get_frames_drawn();
	for (const KeyValue<StringName, KeshBinding> &entry : dropped) {
		const bool value_domain = KeshPlayerPrivate::is_value_asset(entry.value.action);
		bool still_holds = contributions_hold_action(entry.key);
		if (value_domain) {
			const Vector2 composed = compose_action_value(entry.key);
			update_state_value(entry.key, composed); // value is information: refreshed even while the Action stays held
			if (KeshPlayerPrivate::derives_edges_from_value(entry.value.action)) {
				still_holds = still_holds && (composed != Vector2() || entry.value.action->is_active_if_any_contribution());
			} // UNSIGNED: presence law - a held row survives the rebuild whatever the fold says
		}
		if (!still_holds && release_committed(entry.key, reconcile_frame)) {
			// Made inactive by the rebuild (or by the fold): the state machine announces its
			// own deactivation. There is no source event - the structural change is
			// the cause - so the notice carries the ledger's row and a null event.
			broadcast_notify(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), Ref<InputEvent>(), entry.value, false));
		}
		fresh_press_actions.insert(entry.key);
	}

	// Chord-level table diff: every Action that won or lost a chord between the old table and the new one awaits a
	// fresh Press - held input never auto-activates onto a re-targeted chord. The marks persist until the routing pass
	// consumes them.
	binding_table.for_each_winning_binding([this, &fresh](const KeshInputChord &p_chord, const KeshBinding &p_binding) {
		const KeshBinding *successor = fresh.find(p_chord);
		if (p_binding.action.is_valid() && (successor == nullptr || successor->action != p_binding.action)) {
			fresh_press_actions.insert(p_binding.action->get_action_name());
		}
	});
	fresh.for_each_winning_binding([this](const KeshInputChord &p_chord, const KeshBinding &p_binding) {
		const KeshBinding *previous = binding_table.find(p_chord);
		const bool chord_claimed_now = (previous == nullptr);
		const bool action_changed = (!chord_claimed_now && previous->action != p_binding.action);
		if ((chord_claimed_now || action_changed) && p_binding.action.is_valid()) {
			fresh_press_actions.insert(p_binding.action->get_action_name());
		}
	});

	// States whose Action lost every chord die here; everything else carries
	// across untouched. A pressed state always holds a live contribution (the
	// last-contribution law), so a doomed state was already released above or
	// never activated - the erasure has nothing left to announce.
	Vector<StringName> doomed;
	for (const KeyValue<StringName, KeshActionState> &E : action_states) {
		if (!fresh.has_action(E.key)) {
			doomed.push_back(E.key);
		}
	}
	for (const StringName &name : doomed) {
		action_states.erase(name);
	}

	binding_table = fresh;
}

void KeshPlayer::release_all_actions()
{
	// Focus-out law: the OS never delivers the release of input held across
	// focus loss, so the ledger retires EVERY held contribution now. The notices
	// follow the Reconciliation dissolve law row for row: a ledger row, a null
	// source event, the focus loss the structural cause. Deactivations are
	// immediate, and every dropped Action joins the Fresh Press wait - a key or
	// stick still held on return stays silent until it round-trips.
	if (contributions.is_empty()) {
		return; // nothing held: quiet no-op, the wait stays as it was
	}

	Vector<KeshInputChord> held; // a copy of the ledger's chords: erasing while sweeping never disturbs the walk
	for (const KeyValue<KeshInputChord, EstablishedContribution> &entry : contributions) {
		held.push_back(entry.key);
	}

	HashMap<StringName, KeshBinding> dropped; // Action -> one retiring row: the notice carrier
	for (const KeshInputChord &established : held) {
		const EstablishedContribution contribution = contributions[established];
		contributions.erase(established);
		if (contribution.binding.action.is_valid() && !dropped.has(contribution.binding.action->get_action_name())) {
			dropped.insert(contribution.binding.action->get_action_name(), contribution.binding);
		}
	}

	// Nothing survives the sweep, so every retired Action's state deactivates if
	// it was ever active; a row that never activated says nothing (release law).
	const uint64_t release_frame = Engine::get_singleton()->get_frames_drawn();
	for (const KeyValue<StringName, KeshBinding> &entry : dropped) {
		if (release_committed(entry.key, release_frame)) {
			broadcast_notify(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), Ref<InputEvent>(), entry.value, false));
		}
		fresh_press_actions.insert(entry.key);
	}
}

bool KeshPlayer::index_law_conflict(int p_player_index, bool p_self_seated) const
{
	// The Player Index law is GENERAL: among the Game's SEATED Players
	// (User-linked) no two share an Index - no Window qualifier, no device
	// qualifier. An unseated Player holds no Index privilege to clash with,
	// so the question is always "after this change, would two seated Players
	// stand on one Index?" - p_self_seated is this seat's standing afterwards.
	if (game == nullptr || !p_self_seated) {
		return false;
	}
	for (const Ref<KeshPlayer> &other : game->players) {
		if (other.ptr() == this || other.is_null()) {
			continue;
		}
		const int their_index = other->index_pending ? other->pending_player_index : other->player_index;
		if (their_index == p_player_index && other->user.is_valid()) {
			return true;
		}
	}
	return false;
}

KeshPlayer::~KeshPlayer()
{
	// The seated User outlives this seat: drop the subscription before the
	// member address it binds is gone.
	if (user.is_valid() && user_device_changed_callable.is_valid()) {
		user->disconnect(KeshUserSignal::input_device_changed(), user_device_changed_callable);
	}
	stack.detach_owner(); // handles outliving the Player flip nothing but their own fields
}

void KeshPlayer::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_player_index"), &KeshPlayer::get_player_index);
	ClassDB::bind_method(D_METHOD("set_player_index", "player_index"), &KeshPlayer::set_player_index);
	ClassDB::bind_method(D_METHOD("get_user"), &KeshPlayer::get_user);
	ClassDB::bind_method(D_METHOD("set_user", "user"), &KeshPlayer::set_user);
	// Game input disabled: a queued Player property whose only law is
	// that the broadcast leg skips the seat - state, hooks and focus are untouched.
	ClassDB::bind_method(D_METHOD("is_game_input_disabled"), &KeshPlayer::is_game_input_disabled);
	ClassDB::bind_method(D_METHOD("set_game_input_disabled", "disabled"), &KeshPlayer::set_game_input_disabled);
	// Forwarded from the seated User (a Player's own listening is the seat's):
	// null on deactivation. An unseated Player forwards nothing - no person,
	// no device news.
	ADD_SIGNAL(MethodInfo(KeshUserSignal::input_device_changed(), PropertyInfo(Variant::OBJECT, "device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance")));
	ClassDB::bind_method(D_METHOD("add_action_list", "action_list", "priority"), &KeshPlayer::add_action_list);
	ClassDB::bind_method(D_METHOD("remove_action_list", "action_list"), &KeshPlayer::remove_action_list);
	ClassDB::bind_method(D_METHOD("has_action_list", "action_list"), &KeshPlayer::has_action_list);
	ClassDB::bind_method(D_METHOD("get_stack_entries"), &KeshPlayer::get_stack_entries);
	ClassDB::bind_method(D_METHOD("inject_input_event", "event"), &KeshPlayer::inject_input_event);
	ClassDB::bind_method(D_METHOD("get_action_value", "action_name"), &KeshPlayer::get_action_value);
	ClassDB::bind_method(D_METHOD("get_action_vector", "action_name"), &KeshPlayer::get_action_vector);
	ClassDB::bind_method(D_METHOD("get_action_axis_value", "action_name", "axis"), &KeshPlayer::get_action_axis_value);
	ClassDB::bind_method(D_METHOD("add_game_notify_consumer", "consumer", "priority"), &KeshPlayer::script_add_game_notify_consumer);
	ClassDB::bind_method(D_METHOD("cancel_action", "action"), &KeshPlayer::cancel_action);
	ClassDB::bind_method(D_METHOD("is_state_pressed", "action"), &KeshPlayer::is_state_pressed);
	ClassDB::bind_method(D_METHOD("is_action_pressed", "action"), &KeshPlayer::is_action_pressed);
	ClassDB::bind_method(D_METHOD("is_action_just_pressed", "action"), &KeshPlayer::is_action_just_pressed);
	ClassDB::bind_method(D_METHOD("is_action_just_released", "action"), &KeshPlayer::is_action_just_released);
}
