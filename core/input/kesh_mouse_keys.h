// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_keys.h"

// Registers the mouse's code space: plain MouseButton values (the wheel
// directions are buttons upstream too). Keyboard and mouse keep separate
// registry tables although routing shares one DeviceType.
class KeshMouseKeys
{
public:
	static void register_keys(KeshKeys &p_keys);
};
