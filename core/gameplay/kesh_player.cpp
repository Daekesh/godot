// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_player.h"

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/input/kesh_action_registry.h"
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
	// Viewport slot frees. The person behind the seat is untouched - the User
	// object lives on the Engine list long after this seat is gone.
	stack.detach_owner();
	action_states.clear();
	fresh_press_actions.clear();
	binding_table = KeshBindingResolutionTable();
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
	// across untouched. Deactivation notices ride the routing layer; the
	// committed table already reflects the loss.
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
}
