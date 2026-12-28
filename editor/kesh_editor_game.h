// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/gameplay/kesh_game.h"
#include "core/gameplay/kesh_game_director.h"

// The Game the Project Manager and the editor host (kesh_editor/game_class).
// Exactly one Player exists in the editor: boot seats the one implicit local,
// and hot-switch law moves that seat instead of adding a second Player.
class KeshEditorGame : public KeshGame
{
	GDCLASS(KeshEditorGame, KeshGame)

public:
	// Creation's door is the Game's own: a Player-creation request is refused while a Player exists, so the editor's one seat never gains a sibling.
	virtual Ref<KeshPlayer> create_player(int p_player_index) override;

private:
	static void _bind_methods();
};

// The editor Game's claim-door governance (kesh_editor/director_class): the base defaults are the law here -
// auto-switch carries the sole seat (any press may reseat it) and join codes stand empty, because the editor never accepts one.
class KeshEditorGameDirector : public KeshGameDirector
{
	GDCLASS(KeshEditorGameDirector, KeshGameDirector)

private:
	static void _bind_methods();
};
