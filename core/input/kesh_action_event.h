// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/input_event.h"
#include "core/input/kesh_input_action.h" // KeshBinding holds the asset by Ref: the primitive header only forward-declares it
#include "core/input/kesh_input_value.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"

class KeshPlayer;
class Dictionary; // get_binding_dict's return: declared here, built in the source

// The built-in verb names the lanes commit. ui_use is the InputMap resident the widget doors already
// answer (intents other than Use are neither InputMap residents nor Player-List
// bindings). ui_drag is the drag verb: the built-in gesture law answers its edges engine-side, and a
// Player whose binding table holds the name takes over the trigger. ui_drop is its release verb: a press
// commands a drop at the live session's current target. The names live once, beside the
// carrier that rides them, so no call site ever spells a literal. Cancellation is not a name: it
// travels as the retirement's CANCELLED flag.
namespace KeshStandardAction {
inline const StringName &use() { return SNAME("ui_use"); }
inline const StringName &drag() { return SNAME("ui_drag"); }
inline const StringName &drop() { return SNAME("ui_drop"); }
} // namespace KeshStandardAction

// How a retirement ends the interaction it retires: no flags means the source let go and the
// interaction completed; CANCELLED means it was aborted - drag-off, exclusive boundary - so consumers
// roll back instead of committing. A bit per ending kind, so future termini (device loss, detach)
// join the family without new event surfaces.
enum class KeshActionFlags : uint32_t {
	NONE      = 0,
	CANCELLED = 1 << 0,
};

VARIANT_BITFIELD_CAST(KeshActionFlags); // scripts speak the terminus as the named bitfield constants

// One Action's answer to one arriving InputChord: born in Resolution and
// nothing else - Action Events are never injected, stored, or written from
// script. The processed flag records that some Consumer answered it; the
// game notification loop skips answered events, and the UI answer locks out
// the post-game hook for the source event. The repeat flag is the
// delivery classification: unchanged state redelivered, never fresh.
// An Action Event carries the composed value its edge produced: Axis answers
// ride the fold's raw composition, Bool answers carry the zero vector.
class KeshActionEvent : public RefCounted
{
	GDCLASS(KeshActionEvent, RefCounted)

public:
	// Engine-internal sole creator: Resolution and tests; no script
	// surface references it, so script ghosts stay empty and unrouted.
	// The lane's Use commits carry the addressed widget (the combo law keys
	// by target); resolution-born events leave it empty, so a non-empty target marks a lane commit.
	static Ref<KeshActionEvent> create(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event,
			const KeshBinding &p_binding, bool p_pressed = true, bool p_repeat = false, const Vector2 &p_value = Vector2(),
			ObjectID p_target_widget = ObjectID());

	StringName get_action_name() const { return action_name; }
	Ref<KeshPlayer> get_player() const; // the owning seat; resolved from the seat's id
	Ref<InputEvent> get_source_event() const { return source_event; }
	const KeshBinding &get_binding() const { return binding; } // the winning row: activation carries it, retirement answers to it
	bool is_pressed() const { return pressed; } // false = the chord's retirement
	bool is_repeat() const { return repeat; }   // re-delivery of unchanged state (key echo, still-value tick)
	Vector2 get_value() const { return value; } // composed at edge time: raw, normalization is the consumer's
	Object *get_target_widget() const; // the addressed Control, or null: weak, so a retired widget answers null rather than ghost
	BitField<KeshActionFlags> get_flags() const { return flags; }
	void set_flags(BitField<KeshActionFlags> p_flags) { flags = p_flags; } // stamped before delivery, read by every consumer
	bool is_cancelled() const { return flags.has_flag(KeshActionFlags::CANCELLED); }
	void set_cancelled(bool p_cancelled = true) { // one event per terminus: the stamp is the abort, never a second event
		if (p_cancelled) {
			flags.set_flag(KeshActionFlags::CANCELLED);
		} else {
			flags.clear_flag(KeshActionFlags::CANCELLED);
		}
	}
	// The driving Binding projected for script eyes (for probes and rebind UIs):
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
	ObjectID target_widget_id; // weak widget: only the lane's Use commits fill it
	Ref<InputEvent> source_event;
	KeshBinding binding;
	Vector2 value; // zero for Bool/Stateless answers: presence carries no value
	BitField<KeshActionFlags> flags; // terminus kind: only retirements speak it (NONE = the source let go)
	bool pressed = true;
	bool repeat = false;
	bool processed = false;

	friend class KeshPlayer; // Resolution is the sole creator

	void setup(const StringName &p_action_name, const Ref<KeshPlayer> &p_player, const Ref<InputEvent> &p_source_event,
			const KeshBinding &p_binding, bool p_pressed, bool p_repeat, const Vector2 &p_value, ObjectID p_target_widget);

	KeshActionEvent() = default;
};
