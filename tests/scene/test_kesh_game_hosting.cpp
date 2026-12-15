// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_game_hosting)

#include "core/config/engine.h"
#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"
#include "core/user/kesh_user.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshGameHosting {

static Ref<KeshInputAction> make_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	return asset;
}

static KeshBindingConfig make_config(int p_code, int p_player_index = 0) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(p_player_index);
	return config;
}

static KeshInputChord chord_for(int p_code) {
	KeshInputChord chord;
	chord.source = KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code };
	return chord;
}

TEST_CASE("[SceneTree][KeshGame] the tree hosts exactly one current Game") {
	SceneTree *tree = SceneTree::get_singleton();
	REQUIRE(tree != nullptr);
	CHECK(tree->get_current_game().is_null());

	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);
	CHECK(tree->get_current_game() == game);

	tree->ensure_current_game(); // already hosted: the boot lever never replaces a standing Game
	CHECK(tree->get_current_game() == game);

	tree->set_current_game(Ref<KeshGame>()); // hosting may end (the boot law guarantees a game-mode start, not an inescapable seat)
	CHECK(tree->get_current_game().is_null());
}

TEST_CASE("[SceneTree][KeshGame] the swap retires Players and leaves Users alone") {
	SceneTree *tree = SceneTree::get_singleton();
	Ref<KeshUser> user = Engine::get_singleton()->create_user();
	const int users_seated = Engine::get_singleton()->get_users().size();

	Ref<KeshGame> first;
	first.instantiate();
	Ref<KeshPlayer> player = first->create_player(0);
	player->set_user(user);
	player->set_player_index(4);
	tree->set_current_game(first);
	first->drain_pending_mutations();

	Ref<KeshGame> second;
	second.instantiate();
	tree->set_current_game(second); // the swap law: the old Game's Players retire, its Users do not
	CHECK(first->get_players().size() == 0);
	CHECK(player->get_user().is_null()); // the seat is gone; the person is not
	CHECK(player->get_player_index() == 4);
	CHECK(tree->get_current_game() == second);
	CHECK(Engine::get_singleton()->get_users().size() == users_seated);
	CHECK(user.is_valid());

	second->drain_pending_mutations();
	tree->set_current_game(Ref<KeshGame>());
	CHECK(tree->get_current_game().is_null());
}

TEST_CASE("[SceneTree][KeshGame] the Viewport link queues; Index Exclusivity refuses the clash") {
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *root = tree->get_root().ptr();
	Ref<KeshGame> game;
	game.instantiate();
	tree->set_current_game(game);

	Ref<KeshPlayer> a = game->create_player(0);
	Ref<KeshPlayer> b = game->create_player(0); // same Index: legal data until one Viewport would seat both

	tree->set_player_viewport(a, root);
	CHECK(tree->get_player_viewport(a) == nullptr); // queued like every other mutation

	tree->set_player_viewport(b, root); // refused at the call: a is already seated there at this Index
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(a) == root);
	CHECK(tree->get_player_viewport(b) == nullptr);

	tree->set_player_viewport(a, nullptr); // leaving the seat frees the slot...
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(a) == nullptr);
	tree->set_player_viewport(b, root); // ...and the same Index may now seat the other Player
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(b) == root);

	Ref<KeshPlayer> c = game->create_player(1); // a different Index seats beside them freely
	tree->set_player_viewport(c, root);
	game->drain_pending_mutations();
	CHECK(tree->get_player_viewport(c) == root);
	CHECK(tree->get_player_viewport(b) == root);

	tree->set_current_game(Ref<KeshGame>());
}

TEST_CASE("[SceneTree][KeshGame] a binding edit wakes the hosted Game") {
	SceneTree *tree = SceneTree::get_singleton();
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_gh_watch"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Array defaults;
	defaults.push_back(KeshInputBindings::config_to_dict(make_config(41)));
	Ref<KeshActionList> list;
	list.instantiate();
	REQUIRE(list->add_entry("kesh_gh_watch", defaults));
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	tree->set_current_game(game);
	game->drain_pending_mutations();
	REQUIRE(player->get_binding_table().get_winner_count() == 1);

	bindings.add_binding(list, "kesh_gh_watch", make_config(42)); // materializes the pair: default [41] copied, joined by [42]
	bindings.remove_binding(list, "kesh_gh_watch", make_config(41)); // direct C++ edit: no wrapper signal, so the tables must stay frozen
	game->drain_pending_mutations();
	CHECK(player->get_binding_table().find(chord_for(41)) != nullptr);

	Input::get_singleton()->emit_signal(SNAME("input_bindings_changed")); // what the Input mutator wrappers emit on every stored change
	game->drain_pending_mutations();
	CHECK(player->get_binding_table().find(chord_for(41)) == nullptr); // the wake reached the hosted Game and the rebuild ran
	CHECK(player->get_binding_table().find(chord_for(42)) != nullptr);

	tree->set_current_game(Ref<KeshGame>());
}

} // namespace TestKeshGameHosting
