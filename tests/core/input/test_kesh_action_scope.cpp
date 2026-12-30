// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_action_scope)

#include "core/config/engine.h"
#include "core/gameplay/kesh_action_scope.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/os/time.h"

namespace TestKeshActionScope {

static Ref<KeshInputAction> make_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	return asset;
}

static KeshBindingConfig make_config(int p_code) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(0);
	return config;
}

// A list carrying one Action on one or more codes.
static Ref<KeshActionList> make_list(const String &p_action, const Vector<int> &p_codes) {
	Array bindings;
	for (int code : p_codes) {
		bindings.push_back(KeshInputBindings::config_to_dict(make_config(code)));
	}
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, bindings);
	return list;
}

static KeshInputChord chord_for(int p_code) {
	KeshInputChord chord;
	chord.source = KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code };
	return chord;
}

static Ref<InputEventKey> key_event(int p_code, bool p_pressed) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(static_cast<Key>(p_code));
	key->set_pressed(p_pressed);
	key->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return key;
}

// The seen-release that spends a Fresh Press wait (the fresh-tower idiom).
static void warm_up(const Ref<KeshPlayer> &p_player, int p_code) {
	KeshActionStateTransaction txn;
	p_player->resolve_event(key_event(p_code, false), txn);
}

// Press + commit: the state lands. Returns the press notice count.
static int press(const Ref<KeshPlayer> &p_player, int p_code, const String &p_expected_action = String()) {
	Ref<InputEventKey> event = key_event(p_code, true);
	KeshActionStateTransaction txn;
	Vector<Ref<KeshActionEvent>> resolved = p_player->resolve_event(event, txn);
	txn.commit(Engine::get_singleton()->get_frames_drawn());
	if (p_expected_action != String()) {
		CHECK(resolved.size() == 1);
		if (resolved.size() == 1) {
			CHECK(resolved[0]->get_action_name() == p_expected_action);
		}
	}
	return resolved.size();
}

static void release(const Ref<KeshPlayer> &p_player, int p_code) {
	KeshActionStateTransaction txn;
	p_player->resolve_event(key_event(p_code, false), txn);
}

// The notice witness: holds its handle like a real owner would.
class NoticeProbe : public KeshRefCountedConsumer {
public:
	Vector<Ref<KeshActionEvent>> events;

	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) override {
		events.push_back(p_action_event);
		return false;
	}
};

struct Stage {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	String error;

	void build() {
		bindings.set_registry(&registry);
		game.instantiate();
		game->set_input_bindings(&bindings);
		game->set_action_registry(&registry);
		player = game->create_player(0);
	}
};

TEST_CASE("[Kesh][ActionScope] a scope held above outranks the standing rows on its chord") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_fire"), "test");
	stage.registry.register_action(make_action("kesh_as_nudge"), "test");
	stage.build();
	Ref<KeshActionList> main = make_list("kesh_as_fire", { 60 });
	Ref<KeshActionList> scope_list = make_list("kesh_as_nudge", { 60 });
	REQUIRE(stage.bindings.register_list(main, stage.error));
	REQUIRE(stage.bindings.register_list(scope_list, stage.error));
	stage.player->add_action_list(main, 0);
	stage.game->drain_pending_player_mutations();

	warm_up(stage.player, 60);
	press(stage.player, 60, "kesh_as_fire");
	release(stage.player, 60);

	Ref<KeshActionScope> scope = KeshActionScope::open(stage.player, scope_list, 10);
	REQUIRE(scope.is_valid());
	CHECK(scope->is_open());
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->has_action_list(scope_list));

	warm_up(stage.player, 60); // the arriving winner waits: the open marked its chord
	press(stage.player, 60, "kesh_as_nudge");
	CHECK(stage.player->is_state_pressed("kesh_as_nudge"));
	CHECK_FALSE(stage.player->is_state_pressed("kesh_as_fire")); // the outranked row answers nothing
	const KeshBinding *winner = stage.player->get_binding_table().find(chord_for(60));
	REQUIRE(winner != nullptr);
	CHECK(winner->action->get_action_name() == "kesh_as_nudge"); // the Stack is the Table's only input: the scope speaks in it
	release(stage.player, 60);

	scope->close();
	stage.game->drain_pending_player_mutations();
	CHECK_FALSE(scope->is_open());
	warm_up(stage.player, 60); // the revived standing row spends its wait in silence
	press(stage.player, 60, "kesh_as_fire");
	release(stage.player, 60);
}

TEST_CASE("[Kesh][ActionScope] the topmost carrier owns the whole Action: lower rows answer nothing") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_a"), "test");
	stage.registry.register_action(make_action("kesh_as_other"), "test");
	stage.build();
	Ref<KeshActionList> main = make_list("kesh_as_a", { 21, 22 });          // ONE Action bound twice
	Ref<KeshActionList> scope_list = make_list("kesh_as_a", { 23 });         // the same Action carried higher, elsewhere
	Ref<KeshActionList> other = make_list("kesh_as_other", { 24 });
	REQUIRE(stage.bindings.register_list(main, stage.error));
	REQUIRE(stage.bindings.register_list(scope_list, stage.error));
	REQUIRE(stage.bindings.register_list(other, stage.error));
	stage.player->add_action_list(main, 0);
	stage.player->add_action_list(other, 0);
	stage.game->drain_pending_player_mutations();

	warm_up(stage.player, 21);
	press(stage.player, 21, "kesh_as_a");
	release(stage.player, 21);

	Ref<KeshActionScope> scope = KeshActionScope::open(stage.player, scope_list, 10);
	stage.game->drain_pending_player_mutations();

	warm_up(stage.player, 23);
	press(stage.player, 23, "kesh_as_a"); // the carrier's own binding answers
	release(stage.player, 23);
	CHECK(press(stage.player, 21) == 0); // the lower Action's chords are muted: nothing answers, no fall-through
	release(stage.player, 21);
	CHECK(press(stage.player, 22) == 0);
	release(stage.player, 22);
	CHECK_FALSE(stage.player->is_state_pressed("kesh_as_a"));

	warm_up(stage.player, 24); // a different Action keeps answering: authority is per Action, never blanket
	press(stage.player, 24, "kesh_as_other");
	release(stage.player, 24);

	// The owner law: exit retires the scope and the lower carrier revives only for a fresh Press.
	scope->close();
	stage.game->drain_pending_player_mutations();
	CHECK(press(stage.player, 21) == 0); // the revived side awaits the round trip
	release(stage.player, 21);
	press(stage.player, 21, "kesh_as_a");
	release(stage.player, 21);
}

TEST_CASE("[Kesh][ActionScope] the chord falls to the next live list when the scope pops") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_a"), "test");
	stage.registry.register_action(make_action("kesh_as_b"), "test");
	stage.registry.register_action(make_action("kesh_as_base"), "test");
	stage.build();
	Ref<KeshActionList> hi = make_list("kesh_as_a", { 31 });
	Ref<KeshActionList> lo = make_list("kesh_as_b", { 31 });
	Ref<KeshActionList> main = make_list("kesh_as_base", { 50 });
	REQUIRE(stage.bindings.register_list(hi, stage.error));
	REQUIRE(stage.bindings.register_list(lo, stage.error));
	REQUIRE(stage.bindings.register_list(main, stage.error));
	stage.player->add_action_list(main, 0);
	stage.game->drain_pending_player_mutations();

	Ref<KeshActionScope> hi_scope = KeshActionScope::open(stage.player, hi, 10);
	Ref<KeshActionScope> lo_scope = KeshActionScope::open(stage.player, lo, 5); // two scopes of one Player coexist by Priority
	stage.game->drain_pending_player_mutations();

	warm_up(stage.player, 31);
	warm_up(stage.player, 50);
	press(stage.player, 31, "kesh_as_a"); // the higher scope's claim answers
	release(stage.player, 31);
	CHECK_FALSE(stage.player->is_state_pressed("kesh_as_b"));

	hi_scope->close();
	stage.game->drain_pending_player_mutations();
	warm_up(stage.player, 31);
	press(stage.player, 31, "kesh_as_b"); // the chord falls to the lower live list
	release(stage.player, 31);

	press(stage.player, 50, "kesh_as_base"); // the standing row was never disturbed
	release(stage.player, 50);
	lo_scope->close();
	stage.game->drain_pending_player_mutations();
}

TEST_CASE("[Kesh][ActionScope] a scope push is a Rebuild: it marks only arriving winners") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_fire"), "test");
	stage.registry.register_action(make_action("kesh_as_x"), "test");
	stage.build();
	Ref<KeshActionList> main = make_list("kesh_as_fire", { 60 });
	Ref<KeshActionList> scope_list = make_list("kesh_as_x", { 70 }); // touches no standing chord
	REQUIRE(stage.bindings.register_list(main, stage.error));
	REQUIRE(stage.bindings.register_list(scope_list, stage.error));
	stage.player->add_action_list(main, 0);
	stage.game->drain_pending_player_mutations();
	const int winners_before = stage.player->get_binding_table().get_winner_count();

	warm_up(stage.player, 60);
	press(stage.player, 60, "kesh_as_fire"); // held across the open

	Ref<KeshActionScope> scope = KeshActionScope::open(stage.player, scope_list, 10);
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->get_binding_table().get_winner_count() == winners_before + 1); // the open rebuilt, as every Stack change does
	CHECK(stage.player->is_state_pressed("kesh_as_fire"));                             // the held answer speaks on
	CHECK_FALSE(stage.player->is_awaiting_fresh_press("kesh_as_fire"));                // the conflict diff touched no fire chord
	CHECK(stage.player->is_awaiting_fresh_press("kesh_as_x"));                         // the arriving winner waits, as ever

	warm_up(stage.player, 70);
	press(stage.player, 70, "kesh_as_x");
	release(stage.player, 70);
	release(stage.player, 60);
}

TEST_CASE("[Kesh][ActionScope] held across scope exit: the revived lower row needs a fresh Press") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_fire"), "test");
	stage.registry.register_action(make_action("kesh_as_nudge"), "test");
	stage.build();
	Ref<KeshActionList> main = make_list("kesh_as_fire", { 60 });
	Ref<KeshActionList> scope_list = make_list("kesh_as_nudge", { 60 });
	REQUIRE(stage.bindings.register_list(main, stage.error));
	REQUIRE(stage.bindings.register_list(scope_list, stage.error));
	stage.player->add_action_list(main, 0);
	Ref<NoticeProbe> probe;
	probe.instantiate(); // the handle IS the registration's life, and the Ref keeps the consumer alive
	Ref<KeshInputRegistration> handle = stage.player->add_game_notify_consumer(probe.ptr(), 5);

	// The scope lives from the first drain: the open marks the arriving winner.
	Ref<KeshActionScope> scope = KeshActionScope::open(stage.player, scope_list, 10);
	stage.game->drain_pending_player_mutations();
	warm_up(stage.player, 60);
	press(stage.player, 60, "kesh_as_nudge");
	CHECK(stage.player->is_state_pressed("kesh_as_nudge"));
	const int notices_before = probe->events.size();

	scope->close(); // the scope exits while the key is still physically down
	stage.game->drain_pending_player_mutations();
	CHECK_FALSE(stage.player->is_state_pressed("kesh_as_nudge")); // the leaving list's held answer retired as a release
	CHECK(probe->events.size() == notices_before + 1);
	if (probe->events.size() == notices_before + 1) {
		CHECK(probe->events[notices_before]->get_action_name() == "kesh_as_nudge");
		CHECK_FALSE(probe->events[notices_before]->is_pressed());
	}
	CHECK(stage.player->is_awaiting_fresh_press("kesh_as_nudge")); // the retiring side
	CHECK(stage.player->is_awaiting_fresh_press("kesh_as_fire"));  // the revived side: no free-fire from the held key

	CHECK(press(stage.player, 60) == 0); // still held: the lower row says nothing however often it is re-delivered
	CHECK_FALSE(stage.player->is_state_pressed("kesh_as_fire"));
	release(stage.player, 60); // the round trip spends the wait
	press(stage.player, 60, "kesh_as_fire"); // only a fresh Press re-activates
	release(stage.player, 60);
}

TEST_CASE("[Kesh][ActionScope] the holder pops once: close twice, destructor pops, a dead Player is silent") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_x"), "test");
	stage.registry.register_action(make_action("kesh_as_y"), "test");
	stage.build();
	Ref<KeshActionList> x = make_list("kesh_as_x", { 70 });
	Ref<KeshActionList> y = make_list("kesh_as_y", { 71 });
	REQUIRE(stage.bindings.register_list(x, stage.error));
	REQUIRE(stage.bindings.register_list(y, stage.error));
	const int entries_before = stage.player->get_stack_entries().size();

	Ref<KeshActionScope> scope = KeshActionScope::open(stage.player, x, 5);
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->get_stack_entries().size() == entries_before + 1);

	scope->close();
	scope->close(); // the second close says nothing: no second pop queues
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->get_stack_entries().size() == entries_before);

	Ref<KeshActionScope> dropped = KeshActionScope::open(stage.player, y, 5);
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->get_stack_entries().size() == entries_before + 1);
	dropped = Ref<KeshActionScope>(); // the last reference drops: the destructor closes
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->get_stack_entries().size() == entries_before);

	// The dead Player: its retirement frees the seat, and the holder's close finds nothing to pop.
	Ref<KeshActionScope> orphan;
	{
		Ref<KeshPlayer> leaving = stage.game->create_player(1); // a second seat: the Game's vector holds it beside `leaving`
		orphan = KeshActionScope::open(leaving, x, 5);
		stage.game->drain_pending_player_mutations();
		CHECK(orphan->get_player().is_valid());
		stage.game->retire_player(leaving); // states die, registrations go: the Game drops its reference
		leaving = Ref<KeshPlayer>();        // the last reference drops with the block: the seat is freed
	}
	CHECK(orphan->get_player().is_null()); // the weak seat answers for itself: the Player is gone
	orphan = Ref<KeshActionScope>();       // the destructor closes a dead seat: silent no-op, no fallback resolves another Player
}

TEST_CASE("[Kesh][ActionScope] the name lanes speak for the live Stack") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_fire"), "test");
	stage.registry.register_action(make_action("kesh_as_nudge"), "test");
	stage.build();
	Ref<KeshActionList> main = make_list("kesh_as_fire", { 60 });
	Ref<KeshActionList> scope_list = make_list("kesh_as_nudge", { 60 });
	REQUIRE(stage.bindings.register_list(main, stage.error));
	REQUIRE(stage.bindings.register_list(scope_list, stage.error));
	stage.player->add_action_list(main, 0);
	stage.game->drain_pending_player_mutations();

	CHECK_FALSE(stage.player->knows_action("kesh_as_nudge"));
	Ref<KeshActionScope> scope = KeshActionScope::open(stage.player, scope_list, 10);
	stage.game->drain_pending_player_mutations();
	CHECK(stage.player->knows_action("kesh_as_nudge"));        // the winning row's name is spoken by the Player lane
	CHECK_FALSE(stage.player->knows_action("kesh_as_fire"));   // the outranked row left the Table: a name that answers nothing speaks no lane
	CHECK(stage.player->resolves_event_to(key_event(60, true), "kesh_as_nudge"));
	CHECK_FALSE(stage.player->resolves_event_to(key_event(60, true), "kesh_as_fire")); // the outranked name does not answer

	scope->close();
	stage.game->drain_pending_player_mutations();
	CHECK_FALSE(stage.player->knows_action("kesh_as_nudge"));
	CHECK(stage.player->resolves_event_to(key_event(60, true), "kesh_as_fire"));
}

TEST_CASE("[Kesh][ActionScope] nested scopes stack by Priority and every pop uncovers the next answer") {
	Stage stage;
	stage.registry.register_action(make_action("kesh_as_base"), "test");
	stage.registry.register_action(make_action("kesh_as_b"), "test");
	stage.registry.register_action(make_action("kesh_as_a"), "test");
	stage.build();
	Ref<KeshActionList> base = make_list("kesh_as_base", { 50 });
	Ref<KeshActionList> dropdown = make_list("kesh_as_b", { 31 });
	Ref<KeshActionList> popup = make_list("kesh_as_a", { 31 });
	REQUIRE(stage.bindings.register_list(base, stage.error));
	REQUIRE(stage.bindings.register_list(dropdown, stage.error));
	REQUIRE(stage.bindings.register_list(popup, stage.error));
	stage.player->add_action_list(base, 0);
	stage.game->drain_pending_player_mutations();

	Ref<KeshActionScope> dropdown_scope = KeshActionScope::open(stage.player, dropdown, 10); // popup opened over a focused widget: both live
	Ref<KeshActionScope> popup_scope = KeshActionScope::open(stage.player, popup, 20);
	stage.game->drain_pending_player_mutations();

	warm_up(stage.player, 31);
	press(stage.player, 31, "kesh_as_a"); // the frontmost scope answers
	release(stage.player, 31);

	popup_scope->close(); // the popup closes; the dropdown survives: nesting emerged, nothing tracked it
	stage.game->drain_pending_player_mutations();
	warm_up(stage.player, 31);
	press(stage.player, 31, "kesh_as_b"); // the chord uncovers the next live answer
	release(stage.player, 31);

	dropdown_scope->close();
	stage.game->drain_pending_player_mutations();
	warm_up(stage.player, 31);
	CHECK(press(stage.player, 31) == 0); // no carrier left: the chord answers nothing
	release(stage.player, 31);
	warm_up(stage.player, 50);
	press(stage.player, 50, "kesh_as_base"); // the standing list outlived the whole stack dance
	release(stage.player, 50);
}

} // namespace TestKeshActionScope
