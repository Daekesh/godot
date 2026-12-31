// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// The Action chain: the climb from the focused Control, the halts that stop it, and the
// Retirement that climbs it. The central-dispatch suite owns the pass around these laws;
// this file owns the chain's own shape - who is asked, in what order, with what Context,
// and how often a span's single notice reaches a Consumer the pass reaches twice.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_action_chain)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_context.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_action.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_registry.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/message_queue.h"
#include "core/user/kesh_user.h"
#include "scene/gui/control.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace {

Ref<InputEventKey> make_key(int p_code, bool p_pressed) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(static_cast<Key>(p_code));
	key->set_pressed(p_pressed);
	key->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return key;
}

// One seat, one Action row, one tower: the chain is offered only what the sweep resolves,
// so every case here needs the full lane, not a hand-built Action Event.
class ChainSeat {
public:
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	Ref<KeshActionList> list;
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	Ref<KeshUser> user;
	Window *root = nullptr;

	// p_stamp_game picks the tower's declaration: the plain-tower cases are the editor's
	// shape, where Game mechanics sleep while the UI legs answer.
	void seat(const String &p_action, int p_code, bool p_stamp_game) {
		root = SceneTree::get_singleton()->get_root().ptr();
		root->set_game_viewport(p_stamp_game);

		Ref<KeshInputAction> asset;
		asset.instantiate();
		asset->set_action_name(p_action);
		asset->set_filter(KeshInputAction::Filter::BOTH); // both notification halves answer: the chain and the seats
		registry.register_action(asset, "test");

		bindings.set_registry(&registry);
		Array chords;
		chords.push_back(make_binding(p_code)); // a fresh Array per row: the list keeps the handle it is handed
		list.instantiate();
		list->add_entry(p_action, chords);
		String error;
		REQUIRE(bindings.register_list(list, error));

		game.instantiate();
		game->set_input_bindings(&bindings);
		game->set_action_registry(&registry);
		SceneTree::get_singleton()->set_current_game(game);

		player = game->create_player(0);
		user = Engine::get_singleton()->create_user();
		user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
		player->set_user(user);
		player->add_action_list(list, 0);
		player->set_viewport(root);
		game->drain_pending_player_mutations();
	}

	// A freshly built row waits for one seen release before it answers; every case spends the
	// guard here so its first press is a real activation edge.
	void spend_fresh_press(int p_code) {
		root->push_input(make_key(p_code, false), true);
	}

	void unstress() {
		player->set_viewport(nullptr);
		player->set_user(Ref<KeshUser>());
		user->deactivate();
		SceneTree::get_singleton()->set_current_game(Ref<KeshGame>());
		root->set_game_viewport(false);
	}

	static Dictionary make_binding(int p_code) {
		KeshBindingConfig config;
		config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
		config.set_player_index(0);
		return KeshInputBindings::config_to_dict(config);
	}
};

// A Control link that answers the verb from C++ and remembers what its door was handed.
class ChainProbe : public Control {
public:
	bool answer_press = false;
	bool answer_release = false;
	int press_hits = 0;
	int retire_hits = 0;
	bool context_on_press = false;
	bool context_on_release = false;
	bool offer_named_self = false; // the chain stamps the acceptor: a bare halt must not credit a neighbour
	bool enlisted = false;
	bool enlist_self = false; // the widget itself joins the record: the chain and the drain then reach one identity
	Ref<KeshRefCountedConsumer> enlist; // when set, a press registers this Consumer onto the span's record

	virtual bool consume_action_internal(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (p_action_event->is_pressed()) {
			press_hits++;
			context_on_press = p_context.is_valid();
		} else {
			retire_hits++;
			context_on_release = p_context.is_valid();
		}

		const Ref<InputEvent> source = p_action_event->get_source_event();
		if (source.is_valid() && source->get_current_offer() == get_instance_id()) {
			offer_named_self = true;
		}

		if (p_context.is_valid() && p_action_event->is_pressed()) {
			if (enlist.is_valid()) {
				enlisted = p_context->register_consumer(enlist.ptr());
			}
			if (enlist_self) {
				enlisted = enlisted || p_context->register_consumer(this);
			}
		}

		return p_action_event->is_pressed() ? answer_press : answer_release;
	}
};

// A Consumer that is not a Control: the record's own entry, reached only by the drain.
class EntryProbe : public KeshRefCountedConsumer {
public:
	int press_hits = 0;
	int retire_hits = 0;
	bool context_on_release = false;

	bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (p_action_event->is_pressed()) {
			press_hits++;
		} else {
			retire_hits++;
			context_on_release = p_context.is_valid();
		}
		return false;
	}
};

// The tower's game seat: what the GAME_BROADCAST notice reaches, and the gate's witness.
class SeatProbe : public KeshRefCountedConsumer {
public:
	int press_hits = 0;
	int retire_hits = 0;

	bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		if (p_action_event->is_pressed()) {
			press_hits++;
		} else {
			retire_hits++;
		}
		return false;
	}
};

// Focus needs a visible, focusable Control; the chain starts where the tower's focus sits.
void seat_focus(Control *p_link) {
	p_link->set_focus_mode(Control::FOCUS_ALL);
	p_link->grab_focus();
}

} // namespace

TEST_CASE("[SceneTree][KeshActionChain] the chain climbs: a parent answers what its focused child declines") {
	// The chain's reason for existing: a refusal is not an answer, and the road for an
	// unanswered Action goes UP. The game seat is the witness that the parent's answer is a
	// real halt - an answered Action Event is marked processed, so Game mechanics never see it.
	ChainSeat seat_board;
	seat_board.seat("chain_climb", 4101, true);
	seat_board.spend_fresh_press(4101);
	Window *root = seat_board.root;

	Ref<SeatProbe> game_seat;
	game_seat.instantiate();
	Ref<KeshInputRegistration> handle = seat_board.player->add_game_notify_consumer(game_seat.ptr(), 0);

	ChainProbe *parent = memnew(ChainProbe);
	parent->answer_press = true; // only the press: the release stays unanswered so the seat notice still rides
	ChainProbe *child = memnew(ChainProbe);
	root->add_child(parent);
	parent->add_child(child);
	seat_focus(child);

	const Ref<InputEventKey> press = make_key(4101, true);
	root->push_input(press, true);
	CHECK(child->press_hits == 1);  // the focus owner is asked first
	CHECK(parent->press_hits == 1); // and the refusal climbed
	CHECK(child->offer_named_self); // each ask named the link it was asking
	CHECK(parent->offer_named_self);
	CHECK(child->context_on_press); // no door is handed a null Context
	CHECK(parent->context_on_press);
	CHECK(press->get_current_offer() == parent->get_instance_id()); // the answer is credited to the link that gave it, not to the focus owner
	CHECK(game_seat->press_hits == 0); // the parent's answer is the halt: Game mechanics never hear the press

	root->push_input(make_key(4101, false), true);
	CHECK(child->retire_hits == 1);
	CHECK(parent->retire_hits == 1);
	CHECK(game_seat->retire_hits == 1); // the span's notice still reaches the seat the press never did
	CHECK_FALSE(seat_board.player->is_activation_held("chain_climb"));

	root->remove_child(parent);
	memdelete(parent); // takes the child with it
	handle = Ref<KeshInputRegistration>();
	seat_board.unstress();
}

TEST_CASE("[SceneTree][KeshActionChain] a child's answer stops the climb above it") {
	// Blocking is part of the offer: an answered Action does not continue upward for a
	// second opinion, and the answer is credited to the link that gave it.
	ChainSeat seat_board;
	seat_board.seat("chain_halt", 4102, true);
	seat_board.spend_fresh_press(4102);
	Window *root = seat_board.root;

	Ref<SeatProbe> game_seat;
	game_seat.instantiate();
	Ref<KeshInputRegistration> handle = seat_board.player->add_game_notify_consumer(game_seat.ptr(), 0);

	ChainProbe *parent = memnew(ChainProbe);
	ChainProbe *child = memnew(ChainProbe);
	child->answer_press = true;
	child->answer_release = true;
	root->add_child(parent);
	parent->add_child(child);
	seat_focus(child);

	root->push_input(make_key(4102, true), true);
	CHECK(child->press_hits == 1);
	CHECK(parent->press_hits == 0); // the climb stopped at the answer
	CHECK(game_seat->press_hits == 0);

	root->push_input(make_key(4102, false), true);
	CHECK(child->retire_hits == 1);
	CHECK(parent->retire_hits == 0); // an answered Retirement is answered once, on the way up as on the way down
	CHECK(game_seat->retire_hits == 0);
	CHECK_FALSE(seat_board.player->is_activation_held("chain_halt")); // answered, and closed all the same

	root->remove_child(parent);
	memdelete(parent);
	handle = Ref<KeshInputRegistration>();
	seat_board.unstress();
}

TEST_CASE("[SceneTree][KeshActionChain] an unanswered Action climbs every link and reaches the Game seat") {
	// Decline is not a halt: with nothing answering, the Action walks the whole chain and the
	// pass hands it to Game mechanics - the accept test for the halt in the case above. The
	// chain also declines as a unit: the offer it stamped while climbing is restored after it.
	ChainSeat seat_board;
	seat_board.seat("chain_open", 4103, true);
	seat_board.spend_fresh_press(4103);
	Window *root = seat_board.root;

	Ref<SeatProbe> game_seat;
	game_seat.instantiate();
	Ref<KeshInputRegistration> handle = seat_board.player->add_game_notify_consumer(game_seat.ptr(), 0);

	ChainProbe *outer = memnew(ChainProbe);
	ChainProbe *middle = memnew(ChainProbe);
	ChainProbe *inner = memnew(ChainProbe);
	root->add_child(outer);
	outer->add_child(middle);
	middle->add_child(inner);
	seat_focus(inner);

	const Ref<InputEventKey> press = make_key(4103, true);
	root->push_input(press, true);
	CHECK(inner->press_hits == 1);  // asked first: the focus owner
	CHECK(middle->press_hits == 1); // declined upward
	CHECK(outer->press_hits == 1);
	CHECK(game_seat->press_hits == 1); // nothing answered, so Game mechanics heard the press
	// The chain declines as a unit: the claims it stamped while climbing are gone, so the next
	// asker is not left crediting a link that only refused. (The focus owner's own id is what
	// the raw door stamped before the pass asked the chain: the chain restores that, not nil.)
	CHECK(press->get_current_offer() != middle->get_instance_id());
	CHECK(press->get_current_offer() != outer->get_instance_id());

	root->push_input(make_key(4103, false), true);
	CHECK(inner->retire_hits == 1);
	CHECK(middle->retire_hits == 1);
	CHECK(outer->retire_hits == 1);
	CHECK(game_seat->retire_hits == 1);

	handle = Ref<KeshInputRegistration>();
	root->remove_child(outer);
	memdelete(outer); // takes its two descendants with it
	seat_board.unstress();
}

TEST_CASE("[SceneTree][KeshActionChain] the refusal at an exclusive tower halts the chain; an open tower hands over") {
	// The modal law in the Action lane: a refusal inside a modal tower leaks by the pass
	// contract rather than escaping to the Control hosting it. The open tower is the accept
	// test - the same fixture, no exclusivity, and the climb does hop the tower.
	// The tower is the pass's carrier here, as it is for a real modal: the chain is asked of
	// the carrier, so a link inside this tower is only on it while this tower speaks the event.
	ChainSeat seat_board;
	seat_board.seat("chain_modal", 4104, true);
	seat_board.spend_fresh_press(4104);
	Window *root = seat_board.root;

	ChainProbe *host = memnew(ChainProbe);
	host->answer_press = true;
	host->answer_release = true;
	root->add_child(host);

	Window *tower = memnew(Window); // a plain window: exclusivity stamped by hand, as the pointer suite does
	host->add_child(tower);
	tower->set_size(Vector2i(120, 90));
	tower->show();
	MessageQueue::get_singleton()->flush();

	ChainProbe *inside = memnew(ChainProbe);
	tower->add_child(inside);
	seat_focus(inside);
	MessageQueue::get_singleton()->flush();

	tower->set_exclusive(true);

	Input::get_singleton()->dispatch_routing_pass(make_key(4104, true), tower);
	CHECK(inside->press_hits == 1); // the modal tower's own link was asked
	CHECK(host->press_hits == 0); // and its refusal stopped there: nothing behind a modal hears

	Input::get_singleton()->dispatch_routing_pass(make_key(4104, false), tower);
	CHECK(inside->retire_hits == 1);
	CHECK(host->retire_hits == 0);

	tower->set_exclusive(false); // the same refusal, with the boundary gone, hands the Action over

	inside->press_hits = 0;
	host->press_hits = 0;
	Input::get_singleton()->dispatch_routing_pass(make_key(4104, true), tower);
	CHECK(inside->press_hits == 1);
	CHECK(host->press_hits == 1); // the tower hop: a decline at a tower's root is asked of the Control hosting it

	tower->remove_child(inside);
	memdelete(inside);
	root->remove_child(tower);
	memdelete(tower);
	root->remove_child(host);
	memdelete(host);
	seat_board.unstress();
}

TEST_CASE("[SceneTree][KeshActionChain] a Consumer the chain and the drain both reach is told once") {
	// The exactly-once law across paths. A widget that enlisted on its own span sits on both
	// roads to it - the focus chain and the record's entry list - so one Retirement must find
	// it once; the entry that only the drain reaches is told as normal. The claim book is what
	// keeps these two roads from doubling.
	ChainSeat seat_board;
	seat_board.seat("chain_twice", 4105, true);
	seat_board.spend_fresh_press(4105);
	Window *root = seat_board.root;

	Ref<EntryProbe> drain_only; // never asked by the chain: the drain is its only road
	drain_only.instantiate();

	ChainProbe *link = memnew(ChainProbe);
	link->enlist_self = true; // the widget enlists itself: the chain informs it, then the drain would too
	link->enlist = drain_only;
	root->add_child(link);
	seat_focus(link);

	root->push_input(make_key(4105, true), true);
	REQUIRE(link->press_hits == 1);
	REQUIRE(link->enlisted); // the live record took the registrations
	CHECK(link->retire_hits == 0);
	CHECK(drain_only->press_hits == 0); // a registration is not a notice: entries hear only the Retirement

	root->push_input(make_key(4105, false), true);
	CHECK(link->retire_hits == 1); // the chain informed it, so the drain said nothing a second time
	CHECK(drain_only->retire_hits == 1);
	CHECK(drain_only->context_on_release); // and even the drain's notice arrives with its record
	CHECK_FALSE(seat_board.player->is_activation_held("chain_twice"));

	root->remove_child(link);
	memdelete(link);
	seat_board.unstress();
}

TEST_CASE("[SceneTree][KeshActionChain] a plain tower closes the span and drains its entries while Game seats sleep") {
	// A release always deactivates: the tower's declaration gates Game notice, never the
	// deactivation or the span's own registrations. This is the editor's shape - a tower
	// that declares no game still ends its Players' spans and still tells what enlisted.
	ChainSeat seat_board;
	seat_board.seat("chain_plain", 4106, false); // the tower answers nothing of Game mechanics
	seat_board.spend_fresh_press(4106);
	Window *root = seat_board.root;

	Ref<SeatProbe> game_seat;
	game_seat.instantiate();
	Ref<KeshInputRegistration> handle = seat_board.player->add_game_notify_consumer(game_seat.ptr(), 0);

	Ref<EntryProbe> entry;
	entry.instantiate();

	ChainProbe *link = memnew(ChainProbe);
	link->enlist = entry;
	root->add_child(link);
	seat_focus(link);

	root->push_input(make_key(4106, true), true);
	CHECK(link->press_hits == 1); // the UI legs answer on a plain tower like anywhere else
	CHECK(game_seat->press_hits == 0); // the game-ness declaration withholds the press notice
	REQUIRE(link->enlisted);
	REQUIRE(seat_board.player->is_activation_held("chain_plain"));

	root->push_input(make_key(4106, false), true);
	CHECK(link->retire_hits == 1);
	CHECK(game_seat->retire_hits == 0); // and it withholds the release notice too
	CHECK(entry->retire_hits == 1); // the drain is not a Game leg: the entry is told whatever the tower declares
	CHECK_FALSE(seat_board.player->is_activation_held("chain_plain")); // the span closed on its plain tower

	handle = Ref<KeshInputRegistration>();
	root->remove_child(link);
	memdelete(link);
	seat_board.unstress();
}
