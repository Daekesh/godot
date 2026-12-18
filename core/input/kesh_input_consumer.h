// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/input_event.h"
#include "core/input/kesh_action_event.h"
#include "core/object/ref_counted.h"

// Every seat of the Routing Sequence invokes this one interface; the seat a
// Consumer occupies and the priority it holds there are decided by where it
// registers (Player game-broadcast seats, Viewport hook/state/focus seats).
// Answering true halts the event for everything downstream in that step.
// C++ consumers override the virtuals; scripts override the _-prefixed
// GDVIRTUALs and default to false on every seat they do not implement.
class KeshInputConsumer : public RefCounted
{
	GDCLASS(KeshInputConsumer, RefCounted)

public:
	virtual bool consume_raw(const Ref<InputEvent> &p_event);
	virtual bool propagate_input(const Ref<InputEvent> &p_event);
	virtual bool consume_input(const Ref<InputEvent> &p_event);
	virtual bool consume_action(const Ref<KeshActionEvent> &p_action_event);

protected:
	static void _bind_methods();

	GDVIRTUAL1RC(bool, _consume_raw, Ref<InputEvent>)
	GDVIRTUAL1RC(bool, _propagate_input, Ref<InputEvent>)
	GDVIRTUAL1RC(bool, _consume_input, Ref<InputEvent>)
	GDVIRTUAL1RC(bool, _consume_action, Ref<KeshActionEvent>)
};

enum class KeshInputSeat : uint8_t
{
	GAME_BROADCAST,       // Player: the game notification loop
	PRE_UI_HOOK,          // Viewport: hooks_pre
	POST_UI_HOOK,         // Viewport: hooks_post
	POST_GAME_HOOK,       // Viewport: the raw barrier after resolution (the sole discard)
	UI_FOCUS_CHAIN,       // Viewport: the focus path list for propagate_input
	COUNT,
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
	Ref<KeshInputConsumer> get_consumer() const; // null once the owning Consumer has died
	KeshInputSeat get_seat() const { return seat; }
	int get_priority() const { return priority; }
	void set_priority(int p_priority); // live at the start of the next pass, never mid-pass
	bool is_active() const; // a live handle routes; dropping the Ref retires it

protected:
	static void _bind_methods();

private:
	friend class KeshInputBindingHolder; // the owning Player or Viewport seats the handle

	ObjectID consumer_id;
	KeshInputSeat seat = KeshInputSeat::GAME_BROADCAST;
	int priority = 0;
	uint64_t sequence = 0; // registration order breaks priority ties: earlier registers first

	KeshInputRegistration() = default;
};

VARIANT_ENUM_CAST(KeshInputSeat);
