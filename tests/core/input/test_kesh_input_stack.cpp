// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_input_stack)

#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"

namespace TestKeshInputStack {

static Ref<KeshInputAction> make_action(const String &p_name) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(KeshInputAction::Filter::BOTH);
	return asset;
}

static Ref<KeshActionList> make_list(const String &p_action) {
	Ref<KeshActionList> list;
	list.instantiate();
	list->add_entry(p_action, Array());
	return list;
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

TEST_CASE("[SceneTree][Kesh][InputStack] the ui entry seats itself and its levers stay read-only") {
	KeshActionRegistry registry;
	registry.load_builtin();
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	bindings.load_builtin();

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	REQUIRE(game->get_players().size() == 1);

	REQUIRE(player->get_stack().get_entry_count() == 1);
	const Ref<KeshInputStackEntry> ui_entry = player->get_stack().get_entry_at(0);
	REQUIRE(ui_entry.is_valid());
	CHECK(ui_entry->is_implicit_ui());
	CHECK(ui_entry->get_action_list() == bindings.get_ui_list());

	ui_entry->set_enabled(false); // refused: the implicit entry answers to Player levers, not these
	CHECK(ui_entry->is_enabled());
	ui_entry->set_priority(9);
	CHECK(ui_entry->get_priority() == 0);

	CHECK(player->add_action_list(bindings.get_ui_list(), 3) == ui_entry); // idempotent: the ui slot already stands
	player->remove_action_list(bindings.get_ui_list());
	game->drain_pending_player_mutations();
	CHECK(player->get_stack().get_entry_count() == 1);
	CHECK(player->get_stack().get_entry_at(0)->is_implicit_ui());
}

TEST_CASE("[Kesh][InputStack] adds and removals queue; the drain is where the tower moves") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_is_a"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	Ref<KeshPlayer> player = game->create_player(0);

	Ref<KeshActionList> list_a = make_list("kesh_is_a");
	REQUIRE(bindings.register_list(list_a, error));

	Ref<KeshInputStackEntry> handle = player->add_action_list(list_a, 2);
	REQUIRE(handle.is_valid());
	CHECK(player->get_stack().get_entry_count() == 0); // one pass sees one tower: pending until the drain
	CHECK(player->has_action_list(list_a));            // the coming entry already counts as held

	CHECK(player->add_action_list(list_a, 7) == handle); // idempotent per list object, pending included
	player->remove_action_list(list_a);                  // cancels the pending add: it never landed
	game->drain_pending_player_mutations();
	CHECK(player->get_stack().get_entry_count() == 0);

	player->add_action_list(list_a, 2);
	game->drain_pending_player_mutations();
	REQUIRE(player->get_stack().get_entry_count() == 1);
	const Ref<KeshInputStackEntry> entry = player->get_stack().get_entry_at(0);
	CHECK(entry->get_action_list() == list_a); // the cancelled add's handle stays a loose end; the drain seats a fresh entry
	CHECK_FALSE(entry->is_implicit_ui());
	CHECK(entry->is_enabled());
	CHECK(entry->get_priority() == 2);

	player->remove_action_list(list_a);
	CHECK(player->get_stack().get_entry_count() == 1); // still on the tower through this pass
	game->drain_pending_player_mutations();
	CHECK(player->get_stack().get_entry_count() == 0);
}

TEST_CASE("[Kesh][InputStack] entry levers freeze until the next rebuild") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_is_watch"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list = make_list("kesh_is_watch");
	REQUIRE(list->set_default_bindings("kesh_is_watch", { KeshInputBindings::config_to_dict(make_config(31)) }));
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();
	REQUIRE(player->get_binding_table().find(chord_for(31)) != nullptr);

	const Ref<KeshInputStackEntry> entry = player->get_stack().get_entry_at(0);
	entry->set_enabled(false); // the table the last pass saw stays whole until the next drain
	CHECK(player->get_binding_table().find(chord_for(31)) != nullptr);
	game->drain_pending_player_mutations();
	CHECK(player->get_binding_table().find(chord_for(31)) == nullptr);

	entry->set_enabled(true);
	game->drain_pending_player_mutations();
	CHECK(player->get_binding_table().find(chord_for(31)) != nullptr);
}

TEST_CASE("[Kesh][InputStack] a retired Player's stack stops answering") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_is_ghost"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	Ref<KeshPlayer> player = game->create_player(0);
	Ref<KeshActionList> list = make_list("kesh_is_ghost");
	const Ref<KeshInputStackEntry> handle = player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	game->retire_player(player);
	CHECK(player->add_action_list(make_list("kesh_is_ghost"), 0).is_null()); // detached: no tower to grow
	player->remove_action_list(list);
	CHECK(player->get_stack().get_entry_count() == 0);

	handle->set_enabled(false); // handles outlive their Player: this flips nothing but the field
	CHECK_FALSE(handle->is_enabled());
}

} // namespace TestKeshInputStack
