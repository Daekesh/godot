// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/input_event.h"
#include "core/input/kesh_input_action.h" // KeshBinding holds the asset by Ref: the primitive header only forward-declares it
#include "core/input/kesh_input_value.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"

class KeshPlayer;

// One Action's answer to one arriving InputChord: born in Resolution and
// nothing else - Action Events are never injected, stored, or written from
// script. The processed flag records that some Consumer answered it; the
// game notification loop skips answered events, and the UI answer locks out
// the Input State Response seat for the source event. The repeat flag is the
// delivery classification (R19): unchanged state redelivered, never fresh.
// Typed value payloads join at the value-semantics layer.
class KeshActionEvent : public RefCounted
{
	GDCLASS(KeshActionEvent, RefCounted)

public:
	// Engine-internal sole creator: Resolution (S7c) and tests; no script
	// surface references it, so script ghosts stay empty and unrouted.
	static Ref<KeshActionEvent> create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed = true, bool p_repeat = false);

	StringName get_action_name() const { return action_name; }
	Ref<KeshPlayer> get_player() const; // the owning seat; resolved from the seat's id
	Ref<InputEvent> get_source_event() const { return source_event; }
	const KeshBinding &get_binding() const { return binding; } // the winning row: activation carries it, retirement answers to it
	bool is_pressed() const { return pressed; } // false = the chord's retirement
	bool is_repeat() const { return repeat; }   // R19: re-delivery of unchanged state (key echo, still-value tick)
	bool is_processed() const { return processed; }
	void mark_processed() { processed = true; } // one-way: an answered Action Event stays answered

protected:
	static void _bind_methods();

private:
	StringName action_name;
	ObjectID player_id; // weak seat: the Game owns the Player, this never keeps it alive
	Ref<InputEvent> source_event;
	KeshBinding binding;
	bool pressed = true;
	bool repeat = false;
	bool processed = false;

	friend class KeshPlayer; // Resolution is the sole creator

	void setup(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed, bool p_repeat);

	KeshActionEvent() = default;
};
