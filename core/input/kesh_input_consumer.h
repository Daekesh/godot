// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/type_info.h" // VARIANT_ENUM_CAST at the tail

class InputEvent;
class KeshActionEvent;
class KeshActionContext;
class Window;

// Every seat of the Routing Sequence invokes this one interface; the seat a
// Consumer occupies and the priority it holds there are decided by where it
// registers (the dispatcher's GLOBAL hook seats and the Player game-broadcast
// seat - the Focus Path is the widget chain, not a Consumer seat, round #7).
// Answering true halts the event for everything downstream in that step. The
// raw step carries the Window the event arrived on (null for non-window-borne
// Synthetic input, round #7). C++ implementers override the virtuals; script
// implementers extend KeshRefCountedConsumer, which bridges the _-prefixed
// GDVIRTUALs. Defaults are false on every verb an implementer leaves silent.
//
// The interface carries NO inheritance (owner ruling 2026-12-25): each
// implementer brings whichever lifetime base its family requires (Controls
// arrive through CanvasItem, script-side Consumers through the convenience
// base). That law exists because a RefCounted second base would give every
// Control a second Object subobject and flip the engine's ref-count ancestry
// bit. The system never owns a Consumer: entries hold KeshWeakConsumer and
// every delivery re-checks liveness, so the system never holds a Consumer as
// a Ref.
class KeshInputConsumer
{
public:
	virtual ~KeshInputConsumer() = default;

	virtual bool consume_raw(const Ref<InputEvent> &p_event, Window *p_window) { return false; }
	virtual bool consume_input(const Ref<InputEvent> &p_event) { return false; }
	// The context is the live activation record (R2): non-null on the post-commit
	// press and retirement legs, null on the UI loop and every pre-commit path.
	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) { return false; }
	// The Focus Path's hand-off question (R8): asked of the internally focused
	// Control before this Viewport's own lanes hear; false lets the walk continue.
	virtual bool propagate_input(const Ref<InputEvent> &p_event) { return false; }

	// Every Consumer IS an Object, its own: the registration gate mints its weak
	// entry from this answer and refuses, with a warning, a Consumer that cannot
	// name one. A plain C++ class with no Object has no seat and no record.
	virtual Object *get_object() = 0;

	// The ONE Object -> interface rule (C16): implementer families announce a
	// resolver once at class init (the convenience base announces itself, Control
	// announces in register_scene_types); resolve consults them in announce
	// order. Unknown object, or no resolver announced at all (core-only link),
	// answers null and the caller refuses with a warning - never a guess.
	typedef KeshInputConsumer *(*ResolverFunc)(Object *p_object);
	static void announce_resolver(ResolverFunc p_resolver);
	static KeshInputConsumer *resolve(Object *p_object);
};

// A Consumer seen through liveness: the pair is minted at the registration gate
// and the conversion IS the check (owner ruling 2026-12-25) - ObjectDB::get_instance
// is pure observation, so converting never references nor retains; once the
// Object is gone every accessor answers null/false. Checking before calling is
// mandatory anyway: a mid-walk death converts to null, and a call through a
// null operator-> is a crash, exactly as with a null Ref.
struct KeshWeakConsumer
{
	ObjectID id;
	KeshInputConsumer *consumer = nullptr;

	bool is_valid() const { return ObjectDB::get_instance(id) != nullptr; } // the ObjectDB answers the id
	bool is_null() const { return !is_valid(); }
	operator KeshInputConsumer *() const { return is_valid() ? consumer : nullptr; } // null once dead
	KeshInputConsumer *operator->() const { return is_valid() ? consumer : nullptr; } // null once dead: check first

	bool operator==(const KeshWeakConsumer &p_other) const { return id == p_other.id; }
};

enum class KeshInputSeat : uint8_t
{
	GAME_BROADCAST,       // Player: the game notification loop
	PRE_UI_HOOK,          // global (the Game's KeshInputBindings): hooks_pre
	POST_UI_HOOK,         // global (the Game's KeshInputBindings): hooks_post
	POST_GAME_HOOK,       // global (the Game's KeshInputBindings): the raw barrier after resolution (the sole discard)
	COUNT,                // keep last: the per-Viewport UI focus-chain seat retired at round #7 (R51) - the widget chain IS the Focus Path
};

inline constexpr int kKeshInputSeatCount = static_cast<int>(KeshInputSeat::COUNT);

// The shared handle a registration mints, owned by the Consumer that
// registered. Dropping the handle retires the registration at the next
// compaction; a Consumer whose owner retired stops routing the same way.
// Nothing about the handle changing ever touches Action state.
class KeshInputRegistration : public RefCounted
{
	GDCLASS(KeshInputRegistration, RefCounted)

public:
	Object *get_consumer() const; // null once the owning Consumer has died
	KeshInputSeat get_seat() const { return seat; }
	int get_priority() const { return priority; }
	void set_priority(int p_priority); // live at the start of the next pass, never mid-pass
	bool is_active() const; // a live handle routes; dropping the Ref retires it

protected:
	static void _bind_methods();

private:
	friend class KeshInputBindingHolder; // the owning Player or Viewport seats the handle

	KeshWeakConsumer consumer;
	KeshInputSeat seat = KeshInputSeat::GAME_BROADCAST;
	int priority = 0;
	uint64_t sequence = 0; // registration order breaks priority ties: earlier registers first

	KeshInputRegistration() = default;
};

VARIANT_ENUM_CAST(KeshInputSeat);
