// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/string/string_name.h"

// The committed answer for one (name, Player). Activations land only at
// Activation Commit; releases apply immediately and unconditionally. The
// frame stamp drives the just-pressed / just-released mirrors: a state that
// changed on the current frame reads "just". Value payloads join at the
// value-semantics layer.
struct KeshActionState
{
	bool pressed = false;
	uint64_t last_change_frame = 0; // engine frame of the last transition

	bool is_just_pressed(uint64_t p_current_frame) const { return pressed && last_change_frame == p_current_frame; }
	bool is_just_released(uint64_t p_current_frame) const { return !pressed && last_change_frame == p_current_frame; }

	// Only a real transition stamps the frame, so a re-commit of the same
	// value never re-reads as "just".
	void set_pressed(bool p_pressed, uint64_t p_frame)
	{
		if (pressed == p_pressed) {
			return;
		}
		pressed = p_pressed;
		last_change_frame = p_frame;
	}
};
