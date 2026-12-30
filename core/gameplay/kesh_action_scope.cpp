// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/gameplay/kesh_action_scope.h"

#include "core/object/class_db.h"

KeshActionScope::~KeshActionScope()
{
	close();
}

Ref<KeshActionScope> KeshActionScope::open(const Ref<KeshPlayer> &p_player, const Ref<KeshActionList> &p_list, int p_priority)
{
	ERR_FAIL_COND_V_MSG(p_player.is_null(), Ref<KeshActionScope>(), "KeshActionScope::open refused: no Player means no Stack to push onto; nothing was opened.");
	ERR_FAIL_COND_V_MSG(p_list.is_null(), Ref<KeshActionScope>(), "KeshActionScope::open refused: no Action List means there is nothing to push; nothing was opened.");

	Ref<KeshActionScope> scope;
	scope.instantiate();
	scope->player = KeshWeakPtr<KeshPlayer>::for_object(p_player.ptr());
	scope->list = KeshWeakPtr<KeshActionList>::for_object(p_list.ptr());
	p_player->add_action_list(p_list, p_priority);
	scope->scope_open = true;
	return scope;
}

void KeshActionScope::close()
{
	if (!scope_open) {
		return;
	}
	scope_open = false;
	KeshPlayer *seat = player;
	if (seat == nullptr) {
		return; // the Player died first and its Stack died with it: there is nothing to pop, and no fallback resolves one
	}
	const Ref<KeshActionList> held = get_action_list();
	if (held.is_valid()) {
		seat->remove_action_list(held); // queued like every Player mutation: the pop lands at the next drain
	}
}

bool KeshActionScope::is_open() const
{
	return scope_open;
}

Ref<KeshPlayer> KeshActionScope::get_player() const
{
	KeshPlayer *seat = player;
	return Ref<KeshPlayer>(seat);
}

Ref<KeshActionList> KeshActionScope::get_action_list() const
{
	KeshActionList *seat = list;
	return Ref<KeshActionList>(seat);
}

void KeshActionScope::_bind_methods()
{
	ClassDB::bind_static_method("KeshActionScope", D_METHOD("open", "player", "action_list", "priority"), &KeshActionScope::open);
	ClassDB::bind_method(D_METHOD("close"), &KeshActionScope::close);
	ClassDB::bind_method(D_METHOD("is_open"), &KeshActionScope::is_open);
	ClassDB::bind_method(D_METHOD("get_player"), &KeshActionScope::get_player);
	ClassDB::bind_method(D_METHOD("get_action_list"), &KeshActionScope::get_action_list);
}
