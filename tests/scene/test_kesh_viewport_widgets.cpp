// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_viewport_widgets)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_device_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/input/kesh_input_value.h"
#include "core/object/class_db.h"
#include "core/user/kesh_user.h"
#include "scene/gui/control.h"
#include "scene/main/kesh_viewport_widget.h"
#include "scene/main/kesh_window_widget.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h" // SubViewport lives here in 4.8
#include "scene/main/window.h"

namespace TestKeshViewportWidgets {

static Ref<InputEventKey> key_event(int p_code, bool p_pressed) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(static_cast<Key>(p_code));
	key->set_pressed(p_pressed);
	key->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return key;
}

TEST_CASE("[KeshGame] the Viewport-Widget classes: shape, script surface, and the untouched legacy sibling") {
	// R53: the widget family is fresh over Control. The upstream container that
	// used to own world views stays registered and untouched as the legacy sibling.
	CHECK(ClassDB::class_exists("KeshViewportWidget"));
	CHECK(ClassDB::class_exists("KeshViewWidget"));
	CHECK(ClassDB::class_exists("KeshWindowWidget"));

	CHECK(ClassDB::is_parent_class("KeshViewportWidget", "Control"));
	CHECK_FALSE(ClassDB::is_parent_class("KeshViewportWidget", "SubViewportContainer")); // NOT built on the legacy sibling (R53)
	CHECK(ClassDB::is_parent_class("KeshViewWidget", "KeshViewportWidget"));
	CHECK(ClassDB::is_parent_class("KeshWindowWidget", "KeshViewportWidget"));
	CHECK_FALSE(ClassDB::is_parent_class("KeshViewWidget", "SubViewportContainer"));
	CHECK(ClassDB::class_exists("SubViewportContainer")); // the legacy sibling survives untouched

	CHECK(ClassDB::has_method("KeshViewportWidget", "set_held_viewport"));
	CHECK(ClassDB::has_method("KeshViewportWidget", "get_held_viewport"));
	CHECK(ClassDB::has_method("KeshViewportWidget", "set_input_pass_through"));
	CHECK(ClassDB::has_method("KeshViewportWidget", "is_input_pass_through"));
	CHECK(ClassDB::has_property("KeshViewportWidget", "input_pass_through"));
	CHECK(ClassDB::has_method("KeshViewWidget", "get_held_viewport")); // the base owns the shared surface
	CHECK(ClassDB::has_method("KeshWindowWidget", "set_input_pass_through"));
}

TEST_CASE("[KeshGame] the base holds its Viewport weakly and its gate defaults open") {
	KeshViewWidget *view = memnew(KeshViewWidget); // off-tree: pure property law, no dispatch here

	CHECK(view->get_held_viewport() == nullptr); // no Viewport, no world view
	CHECK(view->is_input_pass_through()); // boundary law default: a refusal inside leaks onward
	view->set_input_pass_through(false);
	CHECK_FALSE(view->is_input_pass_through());
	view->set_input_pass_through(true);

	SubViewport *world = memnew(SubViewport);
	view->set_held_viewport(world);
	CHECK(view->get_held_viewport() == world);
	view->set_held_viewport(nullptr);
	CHECK(view->get_held_viewport() == nullptr);

	view->set_held_viewport(world);
	memdelete(world); // the held Viewport is the tree's, never the widget's: the weak ObjectID must answer gone
	CHECK(view->get_held_viewport() == nullptr);
	memdelete(view);

	// And the other half of the ownership law: freeing the widget leaves the held Viewport alive.
	SubViewport *kept = memnew(SubViewport);
	KeshWindowWidget *root_widget = memnew(KeshWindowWidget);
	root_widget->set_held_viewport(kept);
	memdelete(root_widget);
	CHECK(ObjectDB::get_instance(kept->get_instance_id()) == kept); // the held Viewport outlives its widget
	memdelete(kept);
}

TEST_CASE("[SceneTree][KeshGame] the Window Widget answers its own canvas and the finder scans direct children") {
	// R53: the Window Widget is the rendering side's root - its held Viewport is
	// its Window's canvas, and find_for is the dispatcher's linear scan of the
	// Window's DIRECT children.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();

	Window *tower = memnew(Window);
	tower->set_visible(true);
	root->add_child(tower);

	KeshWindowWidget *on_root = memnew(KeshWindowWidget);
	root->add_child(on_root);
	on_root->set_held_viewport(root);
	CHECK(on_root->get_held_viewport() == root); // the Window's canvas IS its Viewport-ness (R53)
	CHECK(KeshWindowWidget::find_for(root) == on_root);
	CHECK(KeshWindowWidget::find_for(tower) == nullptr); // a Window with no widget seated: its canvas answers as the chain's root

	Control *nest = memnew(Control);
	root->add_child(nest);
	KeshWindowWidget *buried = memnew(KeshWindowWidget);
	nest->add_child(buried); // a grandchild: the direct-children scan passes it by
	CHECK(KeshWindowWidget::find_for(root) == on_root);

	nest->remove_child(buried);
	tower->add_child(buried); // seated as tower's own direct child: the finder answers it FOR tower
	buried->set_held_viewport(tower);
	CHECK(KeshWindowWidget::find_for(tower) == buried);
	CHECK(KeshWindowWidget::find_for(root) == on_root); // and root's scan is none the wiser

	on_root->set_held_viewport(nullptr);
	root->remove_child(on_root);
	memdelete(on_root);
	CHECK(KeshWindowWidget::find_for(root) == nullptr); // no widget seated: the canvas itself is the chain's root

	buried->set_held_viewport(nullptr);
	tower->remove_child(buried);
	memdelete(buried);
	root->remove_child(nest);
	memdelete(nest);
	root->remove_child(tower);
	memdelete(tower);
}

TEST_CASE("[SceneTree][KeshGame] the hand-off forwards the very event object down the chain") {
	// R53 hand-off identity: the widget chain FORWARDS, it never copies - the
	// deepest focus owner sees the pushed object itself (event-object identity).
	// (The nested-focus reachability law is pinned beside this: one push, both proven.)
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	KeshActionRegistry registry;
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	tree->set_current_game(game);

	class GuiProbe : public Control { // records the raw event its lane was handed
	public:
		ObjectID last_event_id;
		int calls = 0;

		virtual void gui_input(const Ref<InputEvent> &p_event) override { // the native leg of _call_gui_input (the _gui_input virtual is script-side in 4.8)
			last_event_id = p_event->get_instance_id();
			calls++;
		}
	};

	SubViewport *world = memnew(SubViewport);
	root->add_child(world);
	GuiProbe *probe = memnew(GuiProbe);
	probe->set_focus_mode(Control::FOCUS_ALL);
	world->add_child(probe);

	KeshViewWidget *view = memnew(KeshViewWidget);
	root->add_child(view);
	view->set_held_viewport(world);
	view->grab_focus(); // the road into the child chain (R52)
	probe->grab_focus(); // the world view holds its OWN focus owner
	CHECK(world->gui_get_focus_owner() == probe);

	const Ref<InputEventKey> press = key_event(41, true); // no bindings: the key walks the focus path and leaks back out
	root->push_input(press, true);
	CHECK(probe->calls == 1); // the descent reached the deepest owner
	CHECK(probe->last_event_id == press->get_instance_id()); // the same object all the way down: identity, never a copy

	root->push_input(key_event(41, false), true);

	root->remove_child(view);
	memdelete(view);
	root->remove_child(world);
	memdelete(world); // the probe goes with its Viewport
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

TEST_CASE("[SceneTree][KeshGame] the Index law keeps no Window and no device qualifier: disjoint devices still strike") {
	// R55: no two seated Players ever share a Player Index - whatever Windows
	// they view and whatever devices their Users hold. Disjoint hardware and
	// separate towers change nothing: the law has no qualifier to hide behind.
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root().ptr();
	tree->set_is_game_tree(true);

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);

	Ref<KeshPlayer> a = game->create_player(0);
	Ref<KeshPlayer> b = game->create_player(0); // legal data until BOTH seat (R55)

	Window *tower = memnew(Window);
	tower->set_visible(true);
	root->add_child(tower);
	a->set_viewport(root);
	b->set_viewport(tower); // separate Viewport-Widgets' towers: the pairing says nothing either way (R54)
	game->drain_pending_player_mutations();
	CHECK(a->get_viewport() == root);
	CHECK(b->get_viewport() == tower);

	const Ref<KeshDeviceInstance> composite = Input::get_singleton()->get_keyboard_mouse_instance();
	const Ref<KeshDeviceInstance> pad = Input::get_singleton()->get_device_registry().connect_device(57, KeshDeviceType::GAMEPAD, "R55 Pad");

	Ref<KeshUser> user_a = Engine::get_singleton()->create_user();
	user_a->activate(composite);
	a->set_user(user_a); // the first seat at Index 0 links freely
	CHECK(a->get_user() == user_a);

	Ref<KeshUser> user_b = Engine::get_singleton()->create_user();
	user_b->activate(pad); // a wholly different device: no qualifier on the Index law (R55)
	b->set_user(user_b); // refused: two seated Players cannot share Player Index 0
	CHECK(b->get_user().is_null());

	b->set_player_index(1); // standing at another Index, the link opens
	game->drain_pending_player_mutations();
	b->set_user(user_b);
	CHECK(b->get_user() == user_b);

	a->set_user(Ref<KeshUser>());
	b->set_user(Ref<KeshUser>());
	a->set_viewport(nullptr);
	b->set_viewport(nullptr);
	root->remove_child(tower);
	memdelete(tower);
	tree->set_current_game(Ref<KeshGame>());
	tree->set_is_game_tree(false);
}

} // namespace TestKeshViewportWidgets
