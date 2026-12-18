// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_action_event.h"

#include "core/gameplay/kesh_player.h"
#include "core/object/class_db.h"
#include "core/variant/dictionary.h"

Dictionary KeshActionEvent::get_binding_dict() const
{
	Dictionary dict;
	dict["action"] = binding.action.is_valid() ? binding.action->get_action_name() : StringName();
	dict["source_type"] = static_cast<int>(binding.config.get_source().type);
	dict["source_code"] = static_cast<int64_t>(binding.config.get_source().code);
	dict["player_index"] = binding.config.get_player_index();
	return dict;
}

Ref<KeshPlayer> KeshActionEvent::get_player() const {
	return Ref<KeshPlayer>(Object::cast_to<KeshPlayer>(ObjectDB::get_instance(player_id)));
}

Ref<KeshActionEvent> KeshActionEvent::create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player,
		const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed, bool p_repeat, const Vector2 &p_value) {
	Ref<KeshActionEvent> event(memnew(KeshActionEvent));
	event->setup(p_action_name, p_player, p_source_event, p_binding, p_pressed, p_repeat, p_value);
	return event;
}

void KeshActionEvent::setup(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event,
		const KeshBinding &p_binding, bool p_pressed, bool p_repeat, const Vector2 &p_value)
{
	action_name = p_action_name;
	player_id = p_player.is_valid() ? p_player->get_instance_id() : ObjectID();
	source_event = p_source_event;
	binding = p_binding;
	value = p_value;
	pressed = p_pressed;
	repeat = p_repeat;
	processed = false;
}

void KeshActionEvent::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_action_name"), &KeshActionEvent::get_action_name);
	ClassDB::bind_method(D_METHOD("get_player"), &KeshActionEvent::get_player);
	ClassDB::bind_method(D_METHOD("get_source_event"), &KeshActionEvent::get_source_event);
	ClassDB::bind_method(D_METHOD("is_pressed"), &KeshActionEvent::is_pressed);
	ClassDB::bind_method(D_METHOD("is_repeat"), &KeshActionEvent::is_repeat);
	ClassDB::bind_method(D_METHOD("is_processed"), &KeshActionEvent::is_processed);
	ClassDB::bind_method(D_METHOD("get_value"), &KeshActionEvent::get_value);
	ClassDB::bind_method(D_METHOD("get_binding_dict"), &KeshActionEvent::get_binding_dict);
}
