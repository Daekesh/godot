// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/input_event.h"
#include "core/input/kesh_input_action.h" // KeshBinding holds the asset by Ref: the primitive header only forward-declares it
#include "core/input/kesh_input_value.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"

class KeshPlayer;
class Dictionary; // get_binding_dict's return: declared here, built in the source

// One Action's answer to one arriving InputChord: born in Resolution and
// nothing else - Action Events are never injected, stored, or written from
// script. The processed flag records that some Consumer answered it; the
// game notification loop skips answered events, and the UI answer locks out
// the Input State Response seat for the source event. The repeat flag is the
// delivery classification (R19): unchanged state redelivered, never fresh.
// An Action Event carries the composed value its edge produced: Axis answers
// ride the fold's raw composition, Bool answers carry the zero vector.
class KeshActionEvent : public RefCounted
{
	GDCLASS(KeshActionEvent, RefCounted)

public:
	// Engine-internal sole creator: Resolution (S7c) and tests; no script
	// surface references it, so script ghosts stay empty and unrouted.
	static Ref<KeshActionEvent> create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed = true, bool p_repeat = false, const Vector2 &p_value = Vector2());

	StringName get_action_name() const { return action_name; }
	Ref<KeshPlayer> get_player() const; // the owning seat; resolved from the seat's id
	Ref<InputEvent> get_source_event() const { return source_event; }
	const KeshBinding &get_binding() const { return binding; } // the winning row: activation carries it, retirement answers to it
	bool is_pressed() const { return pressed; } // false = the chord's retirement
	bool is_repeat() const { return repeat; }   // R19: re-delivery of unchanged state (key echo, still-value tick)
	Vector2 get_value() const { return value; } // composed at edge time: raw, normalization is the consumer's
	// The driving Binding projected for script eyes (R31 probes and rebind UIs):
	// the winning row's action name, its Input Source, and its Player Index -
	// the identity that names which List's row answered.
	Dictionary get_binding_dict() const;
	bool is_processed() const { return processed; }
	void mark_processed() { processed = true; } // one-way: an answered Action Event stays answered

protected:
	static void _bind_methods();

private:
	StringName action_name;
	ObjectID player_id; // weak seat: the Game owns the Player, this never keeps it alive
	Ref<InputEvent> source_event;
	KeshBinding binding;
	Vector2 value; // zero for Bool/Stateless answers: presence carries no value
	bool pressed = true;
	bool repeat = false;
	bool processed = false;

	friend class KeshPlayer; // Resolution is the sole creator

	void setup(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event, const KeshBinding &p_binding, bool p_pressed, bool p_repeat, const Vector2 &p_value);

	KeshActionEvent() = default;
};
