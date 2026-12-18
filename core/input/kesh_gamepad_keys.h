// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_keys.h"

// Registers the gamepad's whole code space: Set-encoded Buttons (256 up) and
// Axes (upstream numbering, unchanged). The descriptions are upstream's
// vendor-mirror strings, kept verbatim; they stay TTRC-marked so translation
// extraction still finds them.
class KeshGamepadKeys
{
public:
	static void register_keys(KeshKeys &p_keys);
};
