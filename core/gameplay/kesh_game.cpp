// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_game.h"

#include "core/config/engine.h"
#include "core/gameplay/kesh_game_director.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_device_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_value.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/object/callable_mp.h"
#include "core/os/thread.h"
#include "core/string/print_string.h"
#include "core/user/kesh_user.h"
#include "core/variant/dictionary.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace KeshGameDoorPrivate {

// What the door asks of an arriving event: whether it is a press (only presses
// join), whether it triggers a switch (press, pad motion past the default
// deadzone, or ANY mouse motion, since a mouse carries no deadzone), and the (type, code)
// pair join codes are matched against, in the chord's own source space: this
// mapping mirrors chord_from_event in kesh_player.cpp exactly, so an authored
// join code names the press a Player would also see.
struct DoorTrigger {
	bool valid = false;
	bool press = false;
	bool switch_eligible = false;
	KeshDeviceType source_type = KeshDeviceType::NONE;
	int64_t source_code = -1; // motion and mouse movement name no join source: presses own codes
};

DoorTrigger classify(const Ref<InputEvent> &p_event) {
	DoorTrigger trigger;
	Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		trigger.valid = true;
		trigger.press = key->is_pressed();
		trigger.switch_eligible = key->is_pressed();
		trigger.source_type = KeshDeviceType::KEYBOARD_MOUSE;
		trigger.source_code = (key->get_keycode() != Key::NONE) ? static_cast<int64_t>(key->get_keycode()) : static_cast<int64_t>(key->get_physical_keycode());
		return trigger;
	}
	Ref<InputEventMouseButton> mouse_button = p_event;
	if (mouse_button.is_valid()) {
		trigger.valid = true;
		trigger.press = mouse_button->is_pressed();
		trigger.switch_eligible = mouse_button->is_pressed();
		trigger.source_type = KeshDeviceType::KEYBOARD_MOUSE;
		trigger.source_code = static_cast<int64_t>(mouse_button->get_button_index());
		return trigger;
	}
	Ref<InputEventJoypadButton> pad_button = p_event;
	if (pad_button.is_valid()) {
		trigger.valid = true;
		trigger.press = pad_button->is_pressed();
		trigger.switch_eligible = pad_button->is_pressed();
		trigger.source_type = KeshDeviceType::GAMEPAD;
		trigger.source_code = kesh_encode_source_code(KeshInputDeviceSet::BUTTON, static_cast<int64_t>(pad_button->get_button_index()));
		return trigger;
	}
	Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_valid()) {
		trigger.valid = true;
		trigger.switch_eligible = Math::abs(motion->get_axis_value()) >= KeshBindingSettings::DEFAULT_DEADZONE;
		trigger.source_type = KeshDeviceType::GAMEPAD;
		trigger.source_code = kesh_encode_source_code(KeshInputDeviceSet::AXIS, static_cast<int64_t>(motion->get_axis()));
		return trigger;
	}
	Ref<InputEventMouseMotion> mouse_motion = p_event;
	if (mouse_motion.is_valid()) {
		// Motion never joins; mouse motion switches even below any threshold,
		// because a cursor picked up on the machine is the plainest "over here" there is.
		trigger.valid = true;
		trigger.switch_eligible = true;
		return trigger;
	}
	return trigger; // other event kinds ask nothing of the door
}

} // namespace KeshGameDoorPrivate

KeshGame::KeshGame() {
	director.instantiate(); // default governance rides along from birth; set_director(null) is the deliberate silence
}

// The process Current Game slot: Main::cleanup empties it before static destruction.
Ref<KeshGame> KeshGame::current;

Ref<KeshGame> KeshGame::get_current() {
	return current;
}

void KeshGame::set_current(const Ref<KeshGame> &p_game) {
	if (current == p_game) {
		return;
	}
	if (current.is_valid()) {
		current->game_swapped(); // the swap law: the old Game's Players retire, its Users do not
	}
	current = p_game;

	SceneTree *tree = SceneTree::get_singleton();
	Input *input = Input::get_singleton();
	if (tree == nullptr || input == nullptr) {
		return; // no tower or config layer yet, so nothing can wake the game layer this early
	}

	// The one wire from Input's news to the Users runs through the scene tree: the Game is the door Device-Loss, arrival
	// and stored-binding news travel through, and only the hosted Game answers it.
	const Callable handler = callable_mp(tree, &SceneTree::on_input_bindings_changed);
	const Callable loss_handler = callable_mp(tree, &SceneTree::on_input_device_lost);
	const Callable arrival_handler = callable_mp(tree, &SceneTree::on_input_device_connected);
	if (current.is_valid()) {
		if (!input->is_connected(KeshInputSignal::input_bindings_changed(), handler)) {
			input->connect(KeshInputSignal::input_bindings_changed(), handler);
		}
		if (!input->is_connected(KeshInputSignal::device_disconnected(), loss_handler)) {
			input->connect(KeshInputSignal::device_disconnected(), loss_handler); // the Game is the one door from Input's news to the Users
		}
		if (!input->is_connected(KeshInputSignal::device_connected(), arrival_handler)) {
			input->connect(KeshInputSignal::device_connected(), arrival_handler); // the Reconnect lane answers arrival the same one-door way
		}
	} else {
		if (input->is_connected(KeshInputSignal::input_bindings_changed(), handler)) {
			input->disconnect(KeshInputSignal::input_bindings_changed(), handler);
		}
		if (input->is_connected(KeshInputSignal::device_disconnected(), loss_handler)) {
			input->disconnect(KeshInputSignal::device_disconnected(), loss_handler);
		}
		if (input->is_connected(KeshInputSignal::device_connected(), arrival_handler)) {
			input->disconnect(KeshInputSignal::device_connected(), arrival_handler);
		}
	}
}

Ref<KeshGame> KeshGame::host_from_settings(const String &p_game_class, const String &p_director_class, String &r_error) {
	ERR_FAIL_COND_V_MSG(!Thread::is_main_thread(), Ref<KeshGame>(), "Games host on the main thread only: the Current Game slot is unsynchronized.");
	if (p_game_class.is_empty()) {
		return Ref<KeshGame>(); // No Setup, No Input by law: a boot configured with no Game class hosts nothing, and silence has nothing to report
	}

	const bool game_is_hostable = ClassDB::class_exists(p_game_class) && (p_game_class == get_class_static() || ClassDB::is_parent_class(p_game_class, get_class_static()));
	if (!game_is_hostable) {
		r_error = vformat("the Game class \"%s\" names no class, or a class that does not extend KeshGame", p_game_class);
		return Ref<KeshGame>();
	}
	Ref<KeshGame> game(Object::cast_to<KeshGame>(ClassDB::instantiate(p_game_class)));
	if (game.is_null()) {
		// ClassDB refuses editor-API classes while the editor hint is down: the boot that asked for one gets its reason, never silence.
		r_error = vformat("the Game class \"%s\" exists but cannot be instantiated in this boot", p_game_class);
		return Ref<KeshGame>();
	}

	if (!p_director_class.is_empty()) {
		const bool director_is_hostable = ClassDB::class_exists(p_director_class) && (p_director_class == KeshGameDirector::get_class_static() || ClassDB::is_parent_class(p_director_class, KeshGameDirector::get_class_static()));
		if (!director_is_hostable) {
			r_error = vformat("the Director class \"%s\" names no class, or a class that does not extend KeshGameDirector", p_director_class);
			return Ref<KeshGame>();
		}
		Ref<KeshGameDirector> director(Object::cast_to<KeshGameDirector>(ClassDB::instantiate(p_director_class)));
		if (director.is_null()) {
			r_error = vformat("the Director class \"%s\" exists but cannot be instantiated in this boot", p_director_class);
			return Ref<KeshGame>();
		}
		game->set_director(director); // the configured door governance replaces the birth default
	}

	if (current.is_null()) {
		set_current(game);
	} else {
		print_line(vformat("Kesh: the standing Game \"%s\" stays hosted; the configured class \"%s\" was created but not hosted", current->get_class(), p_game_class));
		return current; // the boot lever never replaces a standing Game
	}
	return game;
}

void KeshGame::set_director(const Ref<KeshGameDirector> &p_director) {
	director = p_director;
}

Viewport *KeshGame::get_viewport() const {
	return ObjectDB::get_instance<Viewport>(viewport_id); // a dead tower's id reads as unset: the declaration dies with its carrier
}

void KeshGame::set_viewport(Viewport *p_viewport) {
	viewport_id = p_viewport ? p_viewport->get_instance_id() : ObjectID(); // the declaration is data: setting it never pins or stamps the tower, that law lives there
}

Window *KeshGame::get_input_tower() const {
	Viewport *declared = get_viewport();
	if (declared == nullptr) {
		return nullptr; // the primary Game (or a spent declaration): no tower names it, injection is global - any unpinned primary window resolves here
	}
	return declared->get_window(); // the declared Viewport's top-level Window: the branch of push_input where the pass opens
}

Ref<KeshPlayer> KeshGame::create_player(int p_player_index)
{
	ERR_FAIL_COND_V_MSG(p_player_index < 0, Ref<KeshPlayer>(), "A Player Index is never negative.");
	Ref<KeshPlayer> player = Ref<KeshPlayer>(memnew(KeshPlayer));
	player->player_index = p_player_index;
	player->attach_to_game(this);
	players.push_back(player);
	return player;
}

TypedArray<KeshPlayer> KeshGame::get_players() const
{
	TypedArray<KeshPlayer> result;
	for (const Ref<KeshPlayer> &player : players) {
		result.push_back(player);
	}
	return result;
}

void KeshGame::retire_player(const Ref<KeshPlayer> &p_player)
{
	ERR_FAIL_NULL(p_player);
	ERR_FAIL_COND_MSG(!players.has(p_player), "Cannot retire a Player that is not seated in this Game.");
	// Removal is immediate: the departing Player's tables die with it and
	// nothing derived from the others depends on it. The remaining Players
	// wake through the next drain like every other mutation.
	p_player->detach_from_game();
	players.erase(p_player);
}

void KeshGame::mark_all_input_dirty()
{
	for (const Ref<KeshPlayer> &player : players) {
		player->mark_input_dirty();
	}
}

void KeshGame::release_all_actions()
{
	for (const Ref<KeshPlayer> &player : players) {
		player->release_all_actions();
	}
}

void KeshGame::drain_pending_player_mutations()
{
	// One algorithm for every wake-up: queued structure lands, then each
	// dirty Player rebuilds its derived truth. Draining a drained game is a
	// quiet no-op, so callers need no bookkeeping of their own.
	for (int i = 0; i < players.size(); i++) {
		players[i]->apply_pending_and_reconcile();
	}
}

void KeshGame::set_input_bindings(KeshInputBindings *p_bindings)
{
	if (bindings_override == p_bindings) {
		return;
	}
	bindings_override = p_bindings;
	mark_all_input_dirty();
}

void KeshGame::set_action_registry(KeshActionRegistry *p_registry)
{
	if (registry_override == p_registry) {
		return;
	}
	registry_override = p_registry;
	mark_all_input_dirty();
}

KeshInputBindings *KeshGame::get_input_bindings() const
{
	if (bindings_override != nullptr) {
		return bindings_override;
	}
	Input *input = Input::get_singleton();
	return input != nullptr ? &input->get_input_bindings() : nullptr;
}

KeshActionRegistry *KeshGame::get_action_registry() const
{
	if (registry_override != nullptr) {
		return registry_override;
	}
	Input *input = Input::get_singleton();
	return input != nullptr ? &input->get_action_registry() : nullptr;
}

void KeshGame::device_claim_step(const Ref<InputEvent> &p_event)
{
	ERR_FAIL_NULL(p_event);
	if (director.is_null() || Engine::get_singleton() == nullptr) {
		return; // no governance, or no Engine yet: the door answers silence
	}
	const KeshGameDoorPrivate::DoorTrigger trigger = KeshGameDoorPrivate::classify(p_event);
	if (!trigger.valid || (!trigger.press && !trigger.switch_eligible)) {
		return; // a release or sub-deadzone motion never darkens the door
	}
	const int device_id = p_event->get_device();
	Input *input = Input::get_singleton();
	if (input == nullptr || device_id < 0) {
		return; // internal (-2) and unassigned (-1) events claim nothing
	}
	const Ref<KeshDeviceInstance> instance = input->get_device_registry().find_instance(device_id);
	if (instance.is_null()) {
		return; // an id the registry does not know is no device to claim
	}
	// Claimed is a process-wide fact: ANY Engine-listed User holding THIS live
	// instance answers the door (a departed instance of the same id is a dead
	// object, not a claim). A seat wherever it sits resolves a pending notice.
	for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
		if (user.is_valid() && user->get_input_device() == instance) {
			join_pending.erase(device_id);
			return;
		}
	}
	const String identity = instance->get_identity();
	// Lane policy is the Director's opt-in, never the live headcount:
	// the same Game may ride a single-local Director on the menu and a
	// multi-local one on the gameplay map. Reconnect is not here - it rides
	// device_reconnection_step at device arrival, under every Director.
	if (director->is_multi_local()) {
		// Lane 1 - Restore: the arriving hardware names a departed person.
		// Candidates are the window-bound waiters (inactive, DEVICE_LOST,
		// record inside device_reconnect_window), so a restore never hijacks an
		// in-game seat nor answers stale history; latest record wins collisions.
		if (director->get_restore_last_used_devices() && !identity.is_empty()) {
			Ref<KeshUser> target;
			uint64_t latest_stamp = 0;
			for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
				if (user.is_null() || !user->is_device_reconnection_waiter(director->get_device_reconnect_window())) {
					continue;
				}
				if (user->get_last_used_device_identity() == identity && user->get_last_used_stamp() > latest_stamp) {
					latest_stamp = user->get_last_used_stamp();
					target = user;
				}
			}
			if (target.is_valid()) {
				target->activate(instance); // seating clears this identity's history everywhere, own record included
				join_pending.erase(device_id);
				print_verbose(vformat("Kesh: claim door restored a User to device %d (%s).", device_id, instance->get_description()));
				mark_all_input_dirty();
				drain_pending_player_mutations(); // Switch-and-Act: the very press that restored is answered this pass
				return;
			}
		}
		// Lane 2 - Join: a press of a named code asks the Game for a seat; one
		// notice per device until a seat or a loss resolves it (Join Pending).
		if (trigger.press) {
			Dictionary join_code;
			if (director->matches_join_code(trigger.source_type, trigger.source_code, &join_code)) {
				if (join_pending.has(device_id)) {
					return; // already waiting on an answer; the Game must not be asked per-frame
				}
				join_pending.insert(device_id);
				print_verbose(vformat("Kesh: claim door emitted join_requested for device %d (%s).", device_id, instance->get_description()));
				emit_signal(KeshGameSignal::join_requested(), instance, join_code);
				return;
			}
		}
		return; // the single-local lane does not breathe under a multi-local tenure
	}
	// Lane 3 - Auto-Switch (single-local Directors alone): exactly ONE Player
	// seated to a User means one human on this machine, and their presses
	// retarget their device. Zero seated people, or several, keep the lane
	// silent - the headcount picks the target; multi_local picked the lane.
	if (!director->get_auto_switch_input_device()) {
		return;
	}
	Ref<KeshUser> sole;
	int seated_people = 0;
	for (const Ref<KeshPlayer> &player : players) {
		const Ref<KeshUser> user = player->get_user();
		if (user.is_valid()) {
			++seated_people;
			sole = user;
		}
	}
	if (seated_people != 1) {
		return;
	}
	const bool was_active = sole->is_active();
	if (was_active) {
		sole->set_input_device(instance);
	} else {
		sole->activate(instance);
	}
	join_pending.erase(device_id);
	print_verbose(vformat("Kesh: claim door switched its sole User %s device %d (%s).", was_active ? "to" : "on", device_id, instance->get_description()));
	mark_all_input_dirty();
	drain_pending_player_mutations(); // Switch-and-Act: the very press that switched is answered this pass
}

void KeshGame::device_reconnection_step(const Ref<KeshDeviceInstance> &p_instance)
{
	ERR_FAIL_NULL(p_instance);
	if (director.is_null() || Engine::get_singleton() == nullptr || p_instance->get_identity().is_empty()) {
		return; // no governance claims nothing (Reconnect included); identity-less hardware has no person to return to
	}
	// The Reconnect lane: EVERY Director, single-local included - a
	// waiter whose DEVICE_LOST news stands inside the window rides the arriving
	// instance home AT CONNECT, before any press exists. The latest record wins
	// collisions, as in Restore; with no waiter the connect stays silent and
	// the input lanes decide.
	Ref<KeshUser> waiter;
	uint64_t latest_stamp = 0;
	for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
		if (user.is_null() || !user->is_device_reconnection_waiter(director->get_device_reconnect_window()) || user->get_last_used_device_identity() != p_instance->get_identity()) {
			continue;
		}
		if (user->get_last_used_stamp() > latest_stamp) {
			latest_stamp = user->get_last_used_stamp();
			waiter = user;
		}
	}
	if (waiter.is_null()) {
		return;
	}
	waiter->activate(p_instance); // seating clears the identity's history everywhere: the wait ends with the pairing
	join_pending.erase(p_instance->get_id());
	print_verbose(vformat("Kesh: the Reconnect lane re-paired a User to device %d (%s) at connect.", p_instance->get_id(), p_instance->get_description()));
}

void KeshGame::advance_device_reconnection_waits()
{
	if (Engine::get_singleton() == nullptr || director.is_null()) {
		return; // no governance: no window policy, so no wait ever lapses and nothing is announced
	}
	// The input-process tick: a lapsed Reconnect wait says so exactly
	// once - the prompt reverts from "Reconnect Device" to "Press Start".
	for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
		if (user.is_valid() && user->take_device_reconnection_wait_lapse()) {
			emit_signal(KeshGameSignal::device_reconnection_wait_expired(), user);
		}
	}
}

void KeshGame::handle_device_lost(const Ref<KeshDeviceInstance> &p_instance)
{
	ERR_FAIL_NULL(p_instance);
	if (Engine::get_singleton() == nullptr) {
		return;
	}
	// Device-Loss Deactivation: a disconnected device leaves every holding User
	// with the DEVICE_LOST reason, so each records the identity the Restore
	// lane can carry them home on. A replug resumes NOTHING by itself, and
	// Input's signal cannot reach Users on its own: this is the one funnel.
	for (const Ref<KeshUser> &user : Engine::get_singleton()->get_users()) {
		if (user.is_valid() && user->is_active() && user->get_input_device() == p_instance) {
			print_verbose(vformat("Kesh: device %d (%s) was lost; deactivating its User.", p_instance->get_id(), p_instance->get_description()));
			user->deactivate(KeshUserDeactivationReason::DEVICE_LOST);
		}
	}
	join_pending.erase(p_instance->get_id());
}

Ref<KeshPlayer> KeshGame::seated_pointer_player() const
{
	if (Input::get_singleton() == nullptr) {
		return Ref<KeshPlayer>();
	}

	const Ref<KeshDeviceInstance> pointer = Input::get_singleton()->get_keyboard_mouse_instance();
	if (pointer.is_null()) {
		return Ref<KeshPlayer>();
	}

	int claims = 0;
	Ref<KeshPlayer> seat;
	for (const Ref<KeshPlayer> &player : players) {
		const Ref<KeshUser> user = player.is_valid() ? player->get_user() : Ref<KeshUser>();
		if (user.is_valid() && user->is_active() && user->get_input_device() == pointer) {
			claims++;
			seat = player;
		}
	}

	if (claims > 1) {
		WARN_PRINT_ONCE("Kesh: several seated Players hold the keyboard/mouse device, so the pointer has no reliable seat; "
				"its Use commits stand refused until one seat stands.");
		return Ref<KeshPlayer>();
	}

	return seat;
}

void KeshGame::game_swapped()
{
	// The swap law: replacing the current Game retires its Players here and
	// now - states and registrations die with the seat. Users are process-
	// level people, not seat fixtures, and this path never touches them.
	for (const Ref<KeshPlayer> &player : players) {
		player->detach_from_game();
	}
	players.clear();
}

void KeshGame::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("create_player", "player_index"), &KeshGame::create_player);
	ClassDB::bind_method(D_METHOD("get_players"), &KeshGame::get_players);
	ClassDB::bind_method(D_METHOD("retire_player", "player"), &KeshGame::retire_player);
	ClassDB::bind_method(D_METHOD("get_director"), &KeshGame::get_director);
	ClassDB::bind_method(D_METHOD("set_director", "director"), &KeshGame::set_director);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "director", PROPERTY_HINT_RESOURCE_TYPE, "KeshGameDirector"), "set_director", "get_director");
	// The birth Director must not become the class default: ClassDB warns
	// wherever it reads a cached default holding a live object (doc scan, revert).
	ADD_PROPERTY_DEFAULT("director", Ref<KeshGameDirector>());
	ClassDB::bind_method(D_METHOD("get_viewport"), &KeshGame::get_viewport);
	ClassDB::bind_method(D_METHOD("set_viewport", "viewport"), &KeshGame::set_viewport);
	ClassDB::bind_method(D_METHOD("get_input_tower"), &KeshGame::get_input_tower);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "viewport", PROPERTY_HINT_NODE_TYPE, "Viewport"), "set_viewport", "get_viewport");
	// The door's ask: the asking device and the join code row that matched.
	// A seat is whatever the Game does next (create a Player, adopt a User...);
	// the door only ever asks once per device until something resolves it.
	ADD_SIGNAL(MethodInfo(KeshGameSignal::join_requested(),
			PropertyInfo(Variant::OBJECT, "device", PROPERTY_HINT_RESOURCE_TYPE, "KeshDeviceInstance"),
			PropertyInfo(Variant::DICTIONARY, "join_code")));
	// Every Deactivation, announced with the reason that drove it - the
	// prompt law's news, carried for every Game type and every Director.
	ADD_SIGNAL(MethodInfo(KeshGameSignal::user_deactivated(),
			PropertyInfo(Variant::OBJECT, "user", PROPERTY_HINT_RESOURCE_TYPE, "KeshUser"),
			PropertyInfo(Variant::INT, "reason")));
	// One waiter's Reconnect wait lapsed with the record still standing:
	// fired once from the input-process tick as the window runs out.
	ADD_SIGNAL(MethodInfo(KeshGameSignal::device_reconnection_wait_expired(),
			PropertyInfo(Variant::OBJECT, "user", PROPERTY_HINT_RESOURCE_TYPE, "KeshUser")));
}
