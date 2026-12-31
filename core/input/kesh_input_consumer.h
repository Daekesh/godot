// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/object/kesh_weak_ptr.h"
#include "core/object/ref_counted.h"
#include "core/variant/type_info.h" // VARIANT_ENUM_CAST at the tail

class InputEvent;
class KeshActionEvent;
class KeshActionContext;
class Window;

/**
 * Every seat of the Routing Sequence invokes this one interface; which seat a Consumer occupies, and the priority it
 * holds there, is decided by where it registers (the dispatcher's GLOBAL hook seats and the Player game-broadcast seat -
 * the Focus Path is the widget chain, not a Consumer seat). Answering true halts the event for everything downstream in
 * that step. The raw step carries the Window the event arrived on, null for non-window-borne Synthetic input. C++
 * implementers override the virtuals; script implementers extend KeshRefCountedConsumer, which bridges the _-prefixed
 * GDVIRTUALs. Defaults are false on every verb an implementer leaves silent.
 * The interface carries NO inheritance: each implementer brings whichever lifetime base its family requires (Controls
 * arrive through CanvasItem, script-side Consumers through the convenience base). A RefCounted second base would give
 * every Control a second Object subobject and flip the engine's ref-count ancestry bit, so it is forbidden here. The
 * system never owns a Consumer: entries hold KeshWeakConsumer and every delivery re-checks liveness.
 */
class KeshInputConsumer
{
public:
	virtual ~KeshInputConsumer() = default;

	virtual bool consume_raw(const Ref<InputEvent> &p_event, Window *p_window) { return false; }
	virtual bool consume_input(const Ref<InputEvent> &p_event) { return false; }
	// The context is never null: the press delivers the span's live record, the Retirement
	// delivers that record frozen or a notice born frozen. Registration is the press's
	// own power, so a Consumer that needs the Retirement enlists while it answers the press.
	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context) { return false; }
	// The Focus Path's hand-off question: asked of the internally focused
	// Control before this Viewport's own lanes hear; false lets the walk continue.
	virtual bool propagate_input(const Ref<InputEvent> &p_event) { return false; }

	// Every Consumer IS an Object, its own: the registration gate mints its weak
	// entry from this answer and refuses, with a warning, a Consumer that cannot
	// name one. A plain C++ class with no Object has no seat and no record.
	virtual Object *get_object() = 0;

	// The ONE Object -> interface rule: implementer families announce a resolver once at class init (the convenience
	// base announces itself, Control announces in register_scene_types); resolve consults them in announce order.
	// Unknown object, or no resolver announced at all (core-only link), answers null and the caller refuses with a
	// warning - never a guess.
	typedef KeshInputConsumer *(*ResolverFunc)(Object *p_object);
	static void announce_resolver(ResolverFunc p_resolver);
	static KeshInputConsumer *resolve(Object *p_object);
};

// A Consumer seen through liveness. The interface rides Objects but inherits no Object, so a seat cannot name it to
// KeshWeakPtr: the seat names the Object it rides - the view answers get_object() - and the weak law lives once, in
// KeshWeakPtr<Object>. The KeshInputConsumer half is a VIEW: cached at mint, never re-derived (every ride is a
// multiple-inheritance second base, so no cast re-derives it), honored only while the Object seat resolves - a live
// Object keeps its subobject addresses, so a resolved seat hands the view back intact.
class KeshWeakConsumer
{
public:
	// The one mint: the view names its own Object (null view yields the intentionally-null handle).
	KeshWeakConsumer(KeshInputConsumer *p_view = nullptr) :
			seat(p_view ? KeshWeakPtr<Object>::for_object(p_view->get_object()) : KeshWeakPtr<Object>()),
			view(p_view) {}

	bool is_null() const { return seat.is_null(); } // the handle itself: never minted (or explicitly cleared)
	bool is_valid() const { return seat.is_valid(); } // the Object's fetch-compare: the conversion IS the check
	ObjectID get_id() const { return seat.get_id(); }
	Object *get_object() const { return seat.get_object(); } // the Object it names, null once dead

	operator KeshInputConsumer *() const { return is_valid() ? view : nullptr; } // null once dead
	KeshInputConsumer *operator->() const { return is_valid() ? view : nullptr; } // null once dead: check first

	bool operator==(const KeshWeakConsumer &p_other) const { return seat == p_other.seat; } // same Object: the view follows

private:
	KeshWeakPtr<Object> seat;
	KeshInputConsumer *view = nullptr;
};

enum class KeshInputSeat : uint8_t
{
	PRE_UI_HOOK,          // global (the Game's KeshInputBindings): hooks_pre
	POST_UI_HOOK,         // global (the Game's KeshInputBindings): hooks_post
	GAME_BROADCAST,       // Player: the game notification loop
	POST_GAME_HOOK,       // global (the Game's KeshInputBindings): the raw barrier after resolution (the sole discard)
	COUNT,                // keep last: there is no per-Viewport UI focus-chain seat - the widget chain IS the Focus Path, asked between POST_UI_HOOK and GAME_BROADCAST
};

inline constexpr int kKeshInputSeatCount = static_cast<int>(KeshInputSeat::COUNT);

// The shared handle a registration mints, owned by the Consumer that registered. Dropping the handle retires the
// registration at the next compaction; a Consumer whose owner retired stops routing the same way. Nothing about the
// handle changing ever touches Action state.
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
	friend class KeshInputBindingHolder; // only the owning holder mints and retires handles

	KeshWeakConsumer consumer;
	KeshInputSeat seat = KeshInputSeat::GAME_BROADCAST;
	int priority = 0;
	uint64_t sequence = 0; // registration order breaks priority ties: earlier registers first

	KeshInputRegistration() = default;
};

VARIANT_ENUM_CAST(KeshInputSeat);
