// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_keys.h"

// Registers the keyboard's code space: upstream's whole keycode name table,
// kept verbatim (the platform-dependent modifier spellings included) and now
// consumed by keycode_get_string()/find_keycode() through KeshKeys.
class KeshKeyboardKeys
{
public:
	static void register_keys(KeshKeys &p_keys);
};
