// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_binding_resolution)

#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_player.h"
#include "core/input/input_enums.h" // JoyAxis for the Axis-grain slots
#include "core/input/kesh_action_list.h"
#include "core/input/kesh_action_registry.h"
#include "core/input/kesh_input_bindings.h"

namespace TestKeshBindingResolution {

static Ref<KeshInputAction> make_action(const String &p_name, KeshInputAction::Filter p_filter = KeshInputAction::Filter::BOTH) {
	Ref<KeshInputAction> asset;
	asset.instantiate();
	asset->set_action_name(p_name);
	asset->set_filter(p_filter);
	return asset;
}

static KeshBindingConfig make_config(int p_code, int p_player_index = 0) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(p_player_index);
	return config;
}

static KeshBindingConfig make_axis_config(int p_code_a, int p_code_b, int p_player_index = 0) {
	KeshBindingConfig config;
	KeshLogicalAxis axis;
	axis.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code_a }, Vector2(-1, 0));
	axis.add_input(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code_b }, Vector2(1, 0));
	config.set_axis(axis);
	config.set_player_index(p_player_index);
	return config;
}

static Ref<KeshActionList> make_list(const String &p_action, const Vector<KeshBindingConfig> &p_defaults) {
	Array bindings;
	for (const KeshBindingConfig &config : p_defaults) {
		bindings.push_back(KeshInputBindings::config_to_dict(config));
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

static String winner_of(const Ref<KeshPlayer> &p_player, int p_code) {
	const KeshBinding *binding = p_player->get_binding_table().find(chord_for(p_code));
	return binding != nullptr && binding->action.is_valid() ? String(binding->action->get_action_name()) : String();
}

static KeshBindingConfig pad_config(int64_t p_code) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::GAMEPAD, p_code });
	config.set_player_index(0);
	return config;
}

static String pad_winner_of(const Ref<KeshPlayer> &p_player, int64_t p_code) {
	KeshInputChord chord;
	chord.source = KeshInputSource { KeshDeviceType::GAMEPAD, p_code };
	const KeshBinding *binding = p_player->get_binding_table().find(chord);
	return binding != nullptr && binding->action.is_valid() ? String(binding->action->get_action_name()) : String();
}

TEST_CASE("[Kesh][BindingResolution] the higher Priority wins a contested chord; ties keep the elder entry") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_br_lo"), "test");
	registry.register_action(make_action("kesh_br_hi"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> low = make_list("kesh_br_lo", { make_config(5) });
	Ref<KeshActionList> high = make_list("kesh_br_hi", { make_config(5) });
	REQUIRE(bindings.register_list(low, error));
	REQUIRE(bindings.register_list(high, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);

	const Ref<KeshInputStackEntry> low_handle = player->add_action_list(low, 0);
	game->drain_pending_player_mutations();
	CHECK(winner_of(player, 5) == "kesh_br_lo");

	player->add_action_list(high, 1); // higher Priority arrives later and takes the chord
	game->drain_pending_player_mutations();
	CHECK(winner_of(player, 5) == "kesh_br_hi");

	low_handle->set_priority(1); // raised to a tie: the elder entry reclaims the chord it yielded only to a strictly higher Priority
	game->drain_pending_player_mutations();
	CHECK(winner_of(player, 5) == "kesh_br_lo");
}

TEST_CASE("[Kesh][BindingResolution] equal Priority on one chord keeps the first seated") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_br_first"), "test");
	registry.register_action(make_action("kesh_br_second"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> first = make_list("kesh_br_first", { make_config(6) });
	Ref<KeshActionList> second = make_list("kesh_br_second", { make_config(6) });
	REQUIRE(bindings.register_list(first, error));
	REQUIRE(bindings.register_list(second, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(first, 0);
	player->add_action_list(second, 0);
	game->drain_pending_player_mutations();
	CHECK(winner_of(player, 6) == "kesh_br_first"); // tie: whichever joined the Stack first
}

TEST_CASE("[Kesh][BindingResolution] a Filter NONE action is a blocker, not a winner") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_br_block", KeshInputAction::Filter::NONE), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list = make_list("kesh_br_block", { make_config(7) });
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	CHECK(player->get_binding_table().find(chord_for(7)) == nullptr);
	CHECK(player->get_binding_table().get_winner_count() == 0);
	CHECK_FALSE(player->get_binding_table().has_action("kesh_br_block"));
}

TEST_CASE("[Kesh][BindingResolution] each Logical Axis leg counts as its own chord") {
	KeshActionRegistry registry;
	Ref<KeshInputAction> axis_asset = make_action("kesh_br_axis");
	axis_asset->set_type(KeshInputAction::Type::AXIS_1D); // shape law: Logical Axis rows bind only Axis-shaped Actions
	registry.register_action(axis_asset, "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list = make_list("kesh_br_axis", { make_axis_config(11, 12) });
	REQUIRE(bindings.register_list(list, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);
	player->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	CHECK(winner_of(player, 11) == "kesh_br_axis");
	CHECK(winner_of(player, 12) == "kesh_br_axis");
	CHECK(player->get_binding_table().get_winner_count() == 2);
}

TEST_CASE("[Kesh][BindingResolution] the Stack reads the bindings sliced at the Player's Index") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_br_slice"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	Ref<KeshActionList> list = make_list("kesh_br_slice", { make_config(8, 0), make_config(9, 1) });
	REQUIRE(bindings.register_list(list, error));
	bindings.add_binding(list, "kesh_br_slice", make_config(10, 1)); // materializes index 1: [9] joined by [10]

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> one = game->create_player(0);
	Ref<KeshPlayer> two = game->create_player(1);
	one->add_action_list(list, 0);
	two->add_action_list(list, 0);
	game->drain_pending_player_mutations();

	CHECK(winner_of(one, 8) == "kesh_br_slice"); // index 0 sees its slice only
	CHECK(winner_of(one, 9).is_empty());
	CHECK(winner_of(two, 9) == "kesh_br_slice");
	CHECK(winner_of(two, 10) == "kesh_br_slice");
	CHECK(winner_of(two, 8).is_empty());
}

TEST_CASE("[Kesh][BindingResolution] across lists, one Axis is one slot") {
	KeshActionRegistry registry;
	registry.register_action(make_action("kesh_br_whole"), "test");
	registry.register_action(make_action("kesh_br_ends"), "test");
	registry.register_action(make_action("kesh_br_other"), "test");
	KeshInputBindings bindings;
	bindings.set_registry(&registry);
	String error;

	const int64_t left_x = static_cast<int64_t>(JoyAxis::LEFT_X);
	const int64_t whole = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_x);
	const int64_t negative = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_x, KeshInputAxisExtent::NEGATIVE);
	const int64_t positive = kesh_encode_source_code(KeshInputDeviceSet::AXIS, left_x, KeshInputAxisExtent::POSITIVE);
	const int64_t right_x = static_cast<int64_t>(JoyAxis::RIGHT_X);

	Ref<KeshActionList> ends = make_list("kesh_br_ends", { pad_config(negative), pad_config(positive) });
	Ref<KeshActionList> whole_list = make_list("kesh_br_whole", { pad_config(whole) });
	Ref<KeshActionList> other = make_list("kesh_br_other", { pad_config(right_x) });
	REQUIRE(bindings.register_list(ends, error)); // cross-list contention is lawful: it is arbitration's to settle
	REQUIRE(bindings.register_list(whole_list, error));
	REQUIRE(bindings.register_list(other, error));

	Ref<KeshGame> game;
	game.instantiate();
	game->set_input_bindings(&bindings);
	game->set_action_registry(&registry);
	Ref<KeshPlayer> player = game->create_player(0);

	player->add_action_list(ends, 0); // the elder claim
	const Ref<KeshInputStackEntry> whole_handle = player->add_action_list(whole_list, 1);
	player->add_action_list(other, 0);
	game->drain_pending_player_mutations();

	// The better claim owns the slot; the loser is absent from the table.
	CHECK(pad_winner_of(player, whole) == "kesh_br_whole");
	CHECK(pad_winner_of(player, negative).is_empty());
	CHECK(pad_winner_of(player, positive).is_empty());
	CHECK(pad_winner_of(player, right_x) == "kesh_br_other"); // the law is per-Axis: the neighbor keeps answering

	// Flip: with the tie now the Ends' (equal Priority, earlier claim) the Whole Axis
	// row is absent entirely - beaten, not merged - and the two Ends coexist.
	whole_handle->set_priority(0);
	game->drain_pending_player_mutations();
	CHECK(pad_winner_of(player, whole).is_empty());
	CHECK(pad_winner_of(player, negative) == "kesh_br_ends");
	CHECK(pad_winner_of(player, positive) == "kesh_br_ends");

	// Arbitration reads the Stack, never the stored bindings: raising the whole row
	// back over the Ends restores it bit-for-bit, and the Ends go absent again.
	whole_handle->set_priority(2);
	game->drain_pending_player_mutations();
	CHECK(pad_winner_of(player, whole) == "kesh_br_whole");
	CHECK(pad_winner_of(player, negative).is_empty());
	CHECK(pad_winner_of(player, positive).is_empty());
}

} // namespace TestKeshBindingResolution
