// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_action_event.h"

#include "core/gameplay/kesh_player.h"
#include "core/object/class_db.h"

Ref<KeshPlayer> KeshActionEvent::get_player() const {
	return Ref<KeshPlayer>(Object::cast_to<KeshPlayer>(ObjectDB::get_instance(player_id)));
}

Ref<KeshActionEvent> KeshActionEvent::create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed, bool p_repeat) {
	Ref<KeshActionEvent> event(memnew(KeshActionEvent));
	event->setup(p_action_name, p_player, p_source_event, p_binding, p_pressed, p_repeat);
	return event;
}

void KeshActionEvent::setup(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed, bool p_repeat)
{
	action_name = p_action_name;
	player_id = p_player.is_valid() ? p_player->get_instance_id() : ObjectID();
	source_event = p_source_event;
	binding = p_binding;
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
}
