// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_action_list)

#include "core/input/kesh_action_list.h"
#include "core/input/kesh_input_bindings.h"

namespace TestKeshActionList {

static Dictionary make_config(int p_code, int p_player_index = 0) {
	KeshBindingConfig config;
	config.set_source(KeshInputSource { KeshDeviceType::KEYBOARD_MOUSE, p_code });
	config.set_player_index(p_player_index);
	return KeshInputBindings::config_to_dict(config);
}

static Ref<KeshActionList> make_list() {
	Ref<KeshActionList> list;
	list.instantiate();
	return list;
}

TEST_CASE("[Kesh][ActionList] entries carry one action and its default binds together") {
	Ref<KeshActionList> list = make_list();

	Array fire_defaults;
	fire_defaults.push_back(make_config(1, 0));
	fire_defaults.push_back(make_config(2, 1));
	CHECK(list->add_entry("kesh_al_fire", fire_defaults));
	CHECK(list->add_entry("kesh_al_jump", Array())); // empty defaults are a legal entry

	CHECK(list->has_action("kesh_al_fire"));
	CHECK(list->has_action("kesh_al_jump"));
	CHECK_FALSE(list->has_action("kesh_al_unknown"));

	PackedStringArray names = list->get_action_names();
	REQUIRE(names.size() == 2);
	CHECK(names[0] == "kesh_al_fire"); // authored order
	CHECK(names[1] == "kesh_al_jump");

	CHECK(list->get_default_binding_count("kesh_al_fire") == 2);
	CHECK(list->get_default_binding_count("kesh_al_jump") == 0);
	CHECK(list->get_default_binding_count("kesh_al_unknown") == 0);

	const Vector<KeshBindingConfig> *bindings = list->find_default_bindings("kesh_al_fire");
	REQUIRE(bindings != nullptr);
	CHECK(bindings->size() == 2);
	CHECK(bindings->get(0).get_source().code == 1);
	CHECK(bindings->get(1).get_player_index() == 1);
	CHECK(list->find_default_bindings("kesh_al_unknown") == nullptr);

	const Vector<KeshActionEntry> &entries = list->get_action_entries();
	REQUIRE(entries.size() == 2);
	CHECK(entries.get(0).action == StringName("kesh_al_fire"));
	CHECK(entries.get(1).default_bindings.is_empty());

	Array replacement;
	replacement.push_back(make_config(9, 0));
	CHECK(list->set_default_bindings("kesh_al_fire", replacement));
	CHECK(list->get_default_binding_count("kesh_al_fire") == 1);
	CHECK(list->find_default_bindings("kesh_al_fire")->get(0).get_source().code == 9);

	CHECK(list->remove_entry("kesh_al_jump"));
	CHECK_FALSE(list->has_action("kesh_al_jump"));
	CHECK(list->get_action_names().size() == 1);

	// The entries round-trip (the resource load path) rebuilds an equivalent list.
	Ref<KeshActionList> revived = make_list();
	revived->set_entries(list->get_entries());
	CHECK(revived->has_action("kesh_al_fire"));
	CHECK(revived->get_default_binding_count("kesh_al_fire") == 1);
	CHECK(revived->find_default_bindings("kesh_al_fire")->get(0).get_source().code == 9);
}

TEST_CASE("[Kesh][ActionList] one entry per action; mutators refuse what they do not hold") {
	Ref<KeshActionList> list = make_list();

	Array original;
	original.push_back(make_config(1));
	CHECK(list->add_entry("kesh_al_once", original));

	// A second add of the same action is refused; the first entry survives whole.
	CHECK_FALSE(list->add_entry("kesh_al_once", Array()));
	CHECK(list->get_default_binding_count("kesh_al_once") == 1);

	CHECK_FALSE(list->set_default_bindings("kesh_al_absent", original));
	CHECK_FALSE(list->remove_entry("kesh_al_absent"));

	CHECK(list->remove_entry("kesh_al_once"));
	CHECK_FALSE(list->remove_entry("kesh_al_once")); // twice is refused, not swallowed silently as success
	CHECK(list->get_action_names().is_empty());
}

TEST_CASE("[Kesh][ActionList] malformed bindings and names are refused, never half-stored") {
	Ref<KeshActionList> list = make_list();

	CHECK_FALSE(list->add_entry(StringName(), Array())); // an entry needs its action name

	Array garbage;
	garbage.push_back(Dictionary()); // a dictionary without the config fields
	CHECK_FALSE(list->add_entry("kesh_al_garbage", garbage));
	CHECK_FALSE(list->has_action("kesh_al_garbage")); // refused adds store nothing at all

	Array good;
	good.push_back(make_config(4));
	REQUIRE(list->add_entry("kesh_al_survives", good));
	CHECK_FALSE(list->set_default_bindings("kesh_al_survives", garbage));
	CHECK(list->get_default_binding_count("kesh_al_survives") == 1); // the replace refusal keeps the old set
	CHECK(list->find_default_bindings("kesh_al_survives")->get(0).get_source().code == 4);
}

TEST_CASE("[Kesh][ActionList] any player index survives authoring; the list never filters") {
	Ref<KeshActionList> list = make_list();

	Array indexed;
	indexed.push_back(make_config(1, -1)); // the list stores; the (action, index) pair law runs in InputBindings
	indexed.push_back(make_config(2, 7));
	REQUIRE(list->add_entry("kesh_al_indexed", indexed));
	CHECK(list->get_default_binding_count("kesh_al_indexed") == 2);
	CHECK(list->find_default_bindings("kesh_al_indexed")->get(0).get_player_index() == -1);
	CHECK(list->find_default_bindings("kesh_al_indexed")->get(1).get_player_index() == 7);
}

} // namespace TestKeshActionList
