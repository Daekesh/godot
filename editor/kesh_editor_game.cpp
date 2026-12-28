// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "editor/kesh_editor_game.h"

#include "core/gameplay/kesh_player.h"

Ref<KeshPlayer> KeshEditorGame::create_player(int p_player_index) {
	ERR_FAIL_COND_V_MSG(!get_players().is_empty(), Ref<KeshPlayer>(), "An editor Game seats exactly one Player: creation refused while that seat exists.");
	return KeshGame::create_player(p_player_index);
}

void KeshEditorGame::_bind_methods() {}

void KeshEditorGameDirector::_bind_methods() {}
