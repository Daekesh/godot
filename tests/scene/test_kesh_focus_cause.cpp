// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_focus_cause)

#include "core/config/engine.h"
#include "core/gameplay/kesh_action_scope.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_event.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_action_state_transaction.h"
#include "core/input/kesh_input_bindings.h"
#include "core/object/callable_mp.h"
#include "core/object/ref_counted.h"
#include "core/user/kesh_user.h"
#include "scene/gui/button.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/scene_string_names.h"

namespace TestKeshFocusCause {

// The cause law: a routed focus transition delivers its causing event to the
// arriving control - the companion signal beside focus_entered, with the
// transient Viewport seat still live during the delivery. A code-driven grab
// carries nothing, and nothing opens.

class Witness : public RefCounted {
public:
	Window *root = nullptr;
	Ref<InputEvent> signal_cause; // the companion signal's argument
	Ref<InputEvent> seat_read;    // the transient seat, read from inside the delivery
	KeshPlayer *pin = nullptr;

	Ref<KeshActionList> scope_list;    // the chain witness: set = the handler opens a scope on the pinned Player
	Ref<KeshActionScope> scope;

	void note(const Ref<InputEvent> &p_ev) {
		signal_cause = p_ev;
		seat_read = root->get_gui_focus_cause();
		pin = p_ev.is_valid() ? p_ev->get_routing_player() : nullptr;
		if (pin != nullptr && scope_list.is_valid() && scope.is_null()) {
			scope = KeshActionScope::open(Ref<KeshPlayer>(pin), scope_list, 20); // the widget opens on the Player the cause pinned
		}
	}

	void reset() {
		signal_cause = Ref<InputEvent>();
		seat_read = Ref<InputEvent>();
		pin = nullptr;
	}
};

struct Seat {
	KeshActionRegistry registry;
	KeshInputBindings bindings;
	Ref<KeshGame> game;
	Ref<KeshPlayer> player;
	Ref<KeshUser> user;
	String error;

	void build(bool p_with_user) {
		bindings.set_registry(&registry);
		game.instantiate();
		SceneTree::get_singleton()->set_current_game(game);
		game->set_input_bindings(&bindings);
		game->set_action_registry(&registry);
		player = game->create_player(0);
		if (p_with_user) {
			user = Engine::get_singleton()->create_user();
			user->activate(Input::get_singleton()->get_keyboard_mouse_instance());
			player->set_user(user);
		}
	}

	~Seat() {
		if (user.is_valid()) {
			player->set_user(Ref<KeshUser>());
			user->deactivate();
		}
		SceneTree::get_singleton()->set_current_game(Ref<KeshGame>());
	}
};

static Ref<InputEventKey> key(Key p_key) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_keycode(p_key);
	ev->set_pressed(true);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Button *make_button(const char *p_name) {
	Button *button = memnew(Button);
	button->set_name(p_name);
	button->set_size(Vector2(50, 20));
	SceneTree::get_singleton()->get_root()->add_child(button);
	return button;
}

static void watch(Button *p_button, const Ref<Witness> &p_witness) {
	p_button->connect(SceneStringName(focus_cause), callable_mp(p_witness.ptr(), &Witness::note));
}

TEST_CASE("[Kesh][SceneTree][FocusCause] a code-driven grab delivers a null cause to both lanes") {
	Window *root = SceneTree::get_singleton()->get_root();
	Ref<Witness> witness;
	witness.instantiate();
	witness->root = root;
	Button *button = make_button("fc_code");
	watch(button, witness);

	button->grab_focus();
	CHECK(button->has_focus());
	CHECK(witness->signal_cause.is_null()); // the companion signal fired with its empty hand: code moved the focus
	CHECK(witness->seat_read.is_null());    // the transient seat names no event during a code-driven dispatch
	CHECK(root->get_gui_focus_cause().is_null());

	memdelete(button);
}

TEST_CASE("[Kesh][SceneTree][FocusCause] the routed Tab hand-over carries the event and the sweeping Player") {
	Seat seat;
	seat.build(true);
	Window *root = SceneTree::get_singleton()->get_root();

	Button *b0 = make_button("fc_tab_b0");
	Button *b1 = make_button("fc_tab_b1");
	Ref<Witness> w0;
	Ref<Witness> w1;
	w0.instantiate();
	w1.instantiate();
	w0->root = root;
	w1->root = root;
	watch(b0, w0);
	watch(b1, w1);
	b0->grab_focus();
	w0->reset();

	Ref<InputEventKey> tab = key(Key::TAB);
	CHECK(Input::get_singleton()->dispatch_routing_pass(tab, root));
	CHECK(b1->has_focus());

	CHECK(w1->signal_cause == tab);    // the same event object rode the transition
	CHECK(w1->seat_read == tab);       // and the transient seat answered it during the delivery
	REQUIRE(w1->pin != nullptr);
	CHECK(w1->pin == seat.player.ptr()); // the sweep's pin, read from the cause: never the device table
	CHECK(w0->signal_cause.is_null());   // the control the hand-over left speaks no focus-enter law
	CHECK(root->get_gui_focus_cause().is_null()); // the seat died with the dispatch: nothing sticky behind it

	memdelete(b0);
	memdelete(b1);
}

TEST_CASE("[Kesh][SceneTree][FocusCause] the reverse hand-over carries its own cause and clears the seat after") {
	Seat seat;
	seat.build(true);
	Window *root = SceneTree::get_singleton()->get_root();

	Button *b0 = make_button("fc_rev_b0");
	Button *b1 = make_button("fc_rev_b1");
	Ref<Witness> w0;
	Ref<Witness> w1;
	w0.instantiate();
	w1.instantiate();
	w0->root = root;
	w1->root = root;
	watch(b0, w0);
	watch(b1, w1);
	b0->grab_focus(); // code sits the first focus: no cause behind it
	CHECK(w0->signal_cause.is_null());

	Ref<InputEventKey> tab = key(Key::TAB);
	CHECK(Input::get_singleton()->dispatch_routing_pass(tab, root));
	REQUIRE(b1->has_focus());
	CHECK(w1->signal_cause == tab);

	w0->reset();
	Ref<InputEventKey> shift_tab = key(Key::TAB);
	shift_tab->set_shift_pressed(true);
	CHECK(Input::get_singleton()->dispatch_routing_pass(shift_tab, root)); // Shift+Tab walks back: b0 arrives with the fresh cause
	REQUIRE(b0->has_focus());
	CHECK(w0->signal_cause == shift_tab); // the second transition carries its own event, not the elder
	CHECK(w0->signal_cause != w1->signal_cause);
	CHECK(w0->pin == seat.player.ptr());
	CHECK(root->get_gui_focus_cause().is_null());

	memdelete(b0);
	memdelete(b1);
}

TEST_CASE("[Kesh][SceneTree][FocusCause] the cause's pinned Player opens the scope and the scoped list answers") {
	Seat seat;
	seat.build(true);

	Ref<KeshInputAction> palette;
	palette.instantiate();
	palette->set_action_name("kesh_fc_palette");
	palette->set_filter(KeshInputAction::Filter::BOTH);
	REQUIRE(seat.registry.register_action(palette, "test") == KeshActionRegistry::RegisterResult::REGISTERED);

	Ref<KeshActionList> list;
	list.instantiate();
	Array entry_bindings; // fresh handle per entry: add_entry keeps the Array by handle
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, 60 });
	config.set_player_index(0);
	entry_bindings.push_back(KeshInputBindings::config_to_dict(config));
	list->add_entry("kesh_fc_palette", entry_bindings);
	REQUIRE(seat.bindings.register_list(list, seat.error));

	Window *root = SceneTree::get_singleton()->get_root();
	Button *b0 = make_button("fc_chain_b0");
	Button *b1 = make_button("fc_chain_b1");
	Ref<Witness> w0;
	Ref<Witness> w1;
	w0.instantiate();
	w1.instantiate();
	w0->root = root;
	w1->root = root;
	w1->scope_list = list; // the chain witness opens from the pin inside its own focus-enter delivery
	watch(b0, w0);
	watch(b1, w1);
	b0->grab_focus();

	Ref<InputEventKey> tab = key(Key::TAB);
	CHECK(Input::get_singleton()->dispatch_routing_pass(tab, root));
	REQUIRE(w1->scope.is_valid()); // the widget opened on the Player the cause pinned, unaided
	CHECK(w1->scope->is_open());
	REQUIRE(w1->pin == seat.player.ptr());
	CHECK(seat.player->has_action_list(list)); // the push queued through the holder, like any Player mutation

	seat.game->drain_pending_player_mutations();
	Ref<InputEventKey> code_key = key(static_cast<Key>(60));
	code_key->set_pressed(false); // the seen-release that spends the arriving winner's mark
	{
		KeshActionStateTransaction txn;
		seat.player->resolve_event(code_key, txn);
	}
	code_key->set_pressed(true);
	{
		KeshActionStateTransaction txn;
		Vector<Ref<KeshActionEvent>> resolved = seat.player->resolve_event(code_key, txn);
		txn.commit(Engine::get_singleton()->get_frames_drawn());
		CHECK(resolved.size() == 1);
		if (resolved.size() == 1) {
			CHECK(resolved[0]->get_action_name() == "kesh_fc_palette");
		}
	}
	CHECK(seat.player->is_state_pressed("kesh_fc_palette"));
	code_key->set_pressed(false); // the release retires the state
	{
		KeshActionStateTransaction txn;
		seat.player->resolve_event(code_key, txn);
	}

	w1->scope->close(); // the widget's exit retires the scope: focus-out needs no cause
	seat.game->drain_pending_player_mutations();
	CHECK_FALSE(seat.player->has_action_list(list));

	memdelete(b0);
	memdelete(b1);
}

} // namespace TestKeshFocusCause
