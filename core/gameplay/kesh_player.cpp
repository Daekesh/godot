// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_player.h"

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/input/kesh_input_bindings.h"
#include "core/object/class_db.h"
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
// of held multi-key combos (R8) lives in KeshPlayer::resolve_event's ledger,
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
		const int64_t code = (key->get_keycode() != Key::NONE) ? static_cast<int64_t>(key->get_keycode()) : static_cast<int64_t>(key->get_physical_keycode());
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
		config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, static_cast<int64_t>(pad_button->get_button_index()) });
		r_chord = config.compute_chord();
		r_pressed = pad_button->is_pressed();
		return true;
	}
	Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_valid()) {
		config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, static_cast<int64_t>(motion->get_axis()) });
		r_chord = config.compute_chord();
		r_pressed = Math::abs(motion->get_axis_value()) >= KeshBindingSettings::DEFAULT_DEADZONE; // the authored default; per-binding deadzones speak at the value layer (S8)
		return true;
	}
	return false; // other event kinds carry no chord
}

// The delivery classification (R19): does this arriving event redeliver
// unchanged state? Key echo is the OS repeat; Frame Refresh ticks carry their
// own stillness verdict on the pump's repeat-marker.
bool event_reads_as_repeat(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_echo()) {
		return true;
	}
	return p_event->is_kesh_pump_repeat();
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
	// Validate against the seat the Index would actually drive once queued
	// changes land: the exclusivity check rides the effective values.
	Viewport *seat = viewport_pending ? pending_viewport : viewport;
	if (seat != nullptr && index_exclusivity_conflict(seat, p_player_index)) {
		KeshPlayerPrivate::report_exclusivity_violation(vformat("Two Players on one Window cannot share Player Index %d: the re-target was refused.", p_player_index));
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
	user = p_user;
	// A re-seated person changes who hears which devices: every Player in
	// the Game wakes one reconciliation pass, not just this one.
	if (game != nullptr) {
		game->mark_all_input_dirty();
	}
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
	// Linking to null (leaving the seat) is always allowed; a new link that
	// would put two Players on one Index on one Viewport is fatal and refused.
	// Comparing Viewport pointers is the core-side law: resolving a child
	// Viewport to its owning Window happens scene-side when windows fan out.
	const int effective_index = index_pending ? pending_player_index : player_index;
	if (p_viewport != nullptr && index_exclusivity_conflict(p_viewport, effective_index)) {
		KeshPlayerPrivate::report_exclusivity_violation(vformat("Two Players on one Window cannot share Player Index %d: the link was refused.", effective_index));
		return;
	}
	pending_viewport = p_viewport;
	viewport_pending = true;
	mark_input_dirty();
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
		Viewport *seat = viewport_pending ? pending_viewport : viewport;
		if (!index_exclusivity_conflict(seat, pending_player_index)) {
			player_index = pending_player_index;
		} else {
			// A same-pass race the call-time check could not see (two Players
			// queued at each other's chord): this change is dropped, the other
			// Player's queue lands, and exactly one seat holder exists.
			KeshPlayerPrivate::report_exclusivity_violation(vformat("Two Players on one Window cannot share Player Index %d: the queued re-target was dropped at the drain.", pending_player_index));
		}
	}
	if (viewport_pending) {
		viewport_pending = false;
		if (!index_exclusivity_conflict(pending_viewport, player_index)) {
			viewport = pending_viewport;
		} else {
			KeshPlayerPrivate::report_exclusivity_violation(vformat("Two Players on one Window cannot share Player Index %d: the queued link was dropped at the drain.", player_index));
		}
		pending_viewport = nullptr;
	}

	if (input_dirty) {
		reconcile();
	}

	notify_consumers.apply_pending(); // mid-pass consumer registrations land with the rest of the drain
}

Ref<KeshInputRegistration> KeshPlayer::add_notify_consumer(const Ref<KeshInputConsumer> &p_consumer, int p_priority)
{
	return notify_consumers.register_consumer(p_consumer, KeshInputSeat::GAME_BROADCAST, p_priority);
}

bool KeshPlayer::broadcast_notify(const Ref<KeshActionEvent> &p_action_event)
{
	return notify_consumers.dispatch_action(KeshInputSeat::GAME_BROADCAST, p_action_event);
}

int KeshPlayer::get_notify_consumer_count() const
{
	return notify_consumers.get_registration_count(KeshInputSeat::GAME_BROADCAST);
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

	const KeshBinding *binding = binding_table.find(chord);
	const bool exact_winner = (binding != nullptr && binding->action.is_valid());
	const StringName action = exact_winner ? binding->action->get_action_name() : StringName();

	if (pressed && KeshPlayerPrivate::event_reads_as_repeat(p_event)) {
		// Fresh Press is repeat-immune (R19): unchanged state never establishes and
		// never provisions. A responder already answering the Action re-fires - the
		// notice touches no state; a non-responder never sees the repeat at all.
		if (exact_winner && binding->action->is_responder() && is_state_pressed(action)) {
			resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, true, true));
		}
		return resolved;
	}

	if (!pressed) {
		// The deactivation lane: release is information, never a contended
		// resource, so it applies to the committed state right now and the
		// retirement notifies exactly like the activation did. After establishment
		// only member-release matters (R8): every contribution whose chord holds the
		// released Source as its base OR as a required modifier retires, whatever
		// other modifiers the release event itself carries - so a release that lost
		// its own exact Binding still speaks to the ledger, a late modifier can
		// never strand a contribution, and no conversion ever happens.
		const KeshInputSource released = chord.source;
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

		if (!retiring.is_empty()) {
			// The binding tells the Action's state; the state decides what to
			// broadcast. The notice rides the active-to-inactive transition, and the
			// LAST contribution decides it (R8): another live contribution of the
			// same Action - a second chord still held - keeps the state active and
			// silent, and a contribution that never activated retires in silence.
			HashMap<StringName, KeshBinding> retiring_answered; // Action -> first retiring row: the notice carrier
			for (const KeshInputChord &established : retiring) {
				const EstablishedContribution contribution = contributions[established]; // copy: the entry goes away with the retirement
				contributions.erase(established);
				if (contribution.binding.action.is_valid() && !retiring_answered.has(contribution.binding.action->get_action_name())) {
					retiring_answered.insert(contribution.binding.action->get_action_name(), contribution.binding);
				}
			}
			for (const KeyValue<StringName, KeshBinding> &entry : retiring_answered) {
				if (contributions_hold_action(entry.key)) {
					continue; // another chord still holds this Action active
				}
				if (release_committed(entry.key, Engine::get_singleton()->get_frames_drawn())) {
					resolved.push_back(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), p_event, entry.value, false));
				}
			}
			return resolved;
		}

		// Nothing was established on this Source's chord: the release still spends
		// the row's round trip when the exact chord wins a Binding (the warm-up
		// releases and the R19 wait), retiring nothing that was never pressed - and
		// it spends that wait in silence: with no active state there is no
		// deactivation edge, so the state machine broadcasts nothing. A
		// repeat-marked release is excluded: a still tick redelivers rest and rest
		// says nothing new - only a crossing speaks.
		if (exact_winner && !KeshPlayerPrivate::event_reads_as_repeat(p_event)) {
			fresh_press_actions.erase(action); // the chord made a full round trip: Fresh Press is satisfied
			if (!contributions_hold_action(action) && release_committed(action, Engine::get_singleton()->get_frames_drawn())) {
				resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, false));
			}
		}
		return resolved;
	}

	if (!exact_winner) {
		return resolved; // nothing answers the press, or the winning row's asset died mid-pass
	}

	if (fresh_press_actions.has(action)) {
		return resolved; // R19: a chord that came back while held stays mute until released and pressed again
	}

	const EstablishedContribution established { chord, *binding };
	contributions.insert(chord, established); // establishment: the ledger decides membership release from here
	if (!is_state_pressed(action) && !p_transaction.queries_activation(this, action)) {
		p_transaction.provision_activation(this, action); // D7: provisional until the commit boundary
		resolved.push_back(KeshActionEvent::create(action, Ref<KeshPlayer>(this), p_event, *binding, true)); // "down" rides the inactive-to-active edge
	}
	// A fresh press of an Action already active (or provisioning this pass) is a
	// new contribution the ledger adopts in silence: the state machine has no
	// activation edge to broadcast.
	return resolved;
}

bool KeshPlayer::carries_release(const Ref<InputEvent> &p_event)
{
	KeshInputChord chord;
	bool pressed = false;
	if (p_event.is_null() || !KeshPlayerPrivate::chord_from_event(p_event, chord, pressed)) {
		return false; // this event kind carries no chord to retire with
	}
	return !pressed;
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
	// per Axis however many rows cover it.
	Vector<KeshInputSource> covered;
	binding_table.for_each_winning_binding([&covered](const KeshInputChord &p_chord, const KeshBinding &p_binding) {
		if (!p_binding.config.is_axis()) {
			return;
		}
		const KeshLogicalAxis &axis = p_binding.config.get_axis();
		for (int i = 0; i < axis.get_input_count(); i++) {
			const KeshInputSource &source = axis.get_input(i).input;
			if (source.type != KeshDeviceType::GAMEPAD) {
				continue;
			}
			bool seen = false;
			for (const KeshInputSource &existing : covered) {
				seen = seen || (existing == source);
			}
			if (!seen) {
				covered.push_back(source);
			}
		}
	});

	Input *input = Input::get_singleton();
	for (const KeshInputSource &source : covered) {
		const JoyAxis axis = static_cast<JoyAxis>(static_cast<int>(source.code));
		const float value = input->get_joy_axis(pad, axis);
		// The stillness verdict is exact bit identity: "still" means this very value
		// was the last pumped one, and an approximate-equal test would call a
		// crawling stick still.
		const float *observed = last_pump_values.getptr(source);
		const bool still = (observed != nullptr && *observed == value);
		last_pump_values.insert(source, value);

		Ref<InputEventJoypadMotion> tick = InputEventJoypadMotion::create_reference(axis, value, pad);
		tick->set_kesh_pump_repeat(still); // the pump lane's own stamp: first sighting and any moved value stay fresh
		r_ticks.push_back(tick);
	}
}

bool KeshPlayer::release_committed(const StringName &p_action, uint64_t p_frame)
{
	KeshActionState *state = action_states.getptr(p_action);
	if (state != nullptr && state->pressed) {
		state->set_pressed(false, p_frame);
		return true; // active-to-inactive: the state machine's deactivation edge
	}
	return false; // nothing was active: the binding's release says nothing to broadcast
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
	KeshActionState *state = action_states.getptr(p_action);
	if (state != nullptr) {
		state->set_pressed(true, p_frame);
		return;
	}
	KeshActionState fresh;
	fresh.set_pressed(true, p_frame);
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
			broadcast_notify(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), Ref<InputEvent>(), entry.value, false));
		}
	}

	// Viewport slot frees. The person behind the seat is untouched - the User
	// object lives on the Engine list long after this seat is gone.
	stack.detach_owner();
	action_states.clear();
	fresh_press_actions.clear();
	contributions.clear(); // held answers die with the seat: the next Game sees fresh presses only
	last_pump_values.clear();
	pump_device_id = -1;
	binding_table = KeshBindingResolutionTable();
	notify_consumers.clear_all(); // R30: a retired Player stops routing; held handles simply go inert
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
	// The ledger speaks first (R8): a contribution whose chord lost arbitration or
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
		if (!contributions_hold_action(entry.key) && release_committed(entry.key, reconcile_frame)) {
			// Made inactive by the rebuild itself: the state machine announces its
			// own deactivation. There is no source event - the structural change is
			// the cause - so the notice carries the ledger's row and a null event.
			broadcast_notify(KeshActionEvent::create(entry.key, Ref<KeshPlayer>(this), Ref<InputEvent>(), entry.value, false));
		}
		fresh_press_actions.insert(entry.key);
	}

	// Chord-level table diff: every Action that won or lost a chord between
	// the old table and the new one awaits a fresh Press - held input never
	// auto-activates onto a re-targeted chord. The marks persist until the
	// routing layer (S7) consumes them.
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

bool KeshPlayer::index_exclusivity_conflict(Viewport *p_viewport, int p_player_index) const
{
	if (game == nullptr || p_viewport == nullptr) {
		return false;
	}
	for (const Ref<KeshPlayer> &other : game->players) {
		if (other.ptr() == this || other.is_null()) {
			continue;
		}
		const Viewport *their_seat = other->viewport_pending ? (const Viewport *)other->pending_viewport : (const Viewport *)other->viewport;
		const int their_index = other->index_pending ? other->pending_player_index : other->player_index;
		if (their_seat == p_viewport && their_index == p_player_index) {
			return true;
		}
	}
	return false;
}

KeshPlayer::~KeshPlayer()
{
	stack.detach_owner(); // handles outliving the Player flip nothing but their own fields
}

void KeshPlayer::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_player_index"), &KeshPlayer::get_player_index);
	ClassDB::bind_method(D_METHOD("set_player_index", "player_index"), &KeshPlayer::set_player_index);
	ClassDB::bind_method(D_METHOD("get_user"), &KeshPlayer::get_user);
	ClassDB::bind_method(D_METHOD("set_user", "user"), &KeshPlayer::set_user);
	ClassDB::bind_method(D_METHOD("add_action_list", "action_list", "priority"), &KeshPlayer::add_action_list);
	ClassDB::bind_method(D_METHOD("remove_action_list", "action_list"), &KeshPlayer::remove_action_list);
	ClassDB::bind_method(D_METHOD("has_action_list", "action_list"), &KeshPlayer::has_action_list);
	ClassDB::bind_method(D_METHOD("get_stack_entries"), &KeshPlayer::get_stack_entries);
	ClassDB::bind_method(D_METHOD("add_notify_consumer", "consumer", "priority"), &KeshPlayer::add_notify_consumer);
	ClassDB::bind_method(D_METHOD("is_state_pressed", "action"), &KeshPlayer::is_state_pressed);
}
