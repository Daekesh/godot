// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_consumer.h"
#include "core/templates/vector.h"

class KeshActionContext;

// The per-owner registration table of the Routing Sequence: each seat holds
// weak entries whose strong handle belongs to the registering Consumer, so a
// dropped handle or a dead Consumer retires a registration without any state
// ever changing. Registrations made mid-pass join at the next apply_pending();
// dead entries are skipped during a pass and compacted only after it.
// The holder never owns a Consumer: seats speak KeshWeakConsumer, so liveness is re-checked at every delivery. Players
// own one holder (the game broadcast seat); the central dispatcher owns the hook seats.
class KeshInputBindingHolder
{
public:
	// The door takes the bare interface; the gate mints the weak entry from
	// get_object() and refuses, with a warning, a Consumer that cannot name an
	// Object.
	Ref<KeshInputRegistration> register_consumer(KeshInputConsumer *p_consumer, KeshInputSeat p_seat, int p_priority);

	void apply_pending(); // the owner's drain calls this; inert mid-pass
	void clear_all(); // retirement: seats empty, surviving handles simply stop routing

	bool has_registrations() const;
	int get_registration_count(KeshInputSeat p_seat) const; // live entries only

	// Priority order (ties: earlier registration first) until one consumer halts
	// the event; the live set is fixed when the pass starts. The context rides the
	// activation record (null on the UI loop and pre-commit paths).
	bool dispatch_raw(KeshInputSeat p_seat, const Ref<InputEvent> &p_event, Window *p_window);
	bool dispatch_action(KeshInputSeat p_seat, const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context);
	bool dispatch_state(KeshInputSeat p_seat, const Ref<InputEvent> &p_event);

	// The retirement drain: seat responders in Priority order first, then the
	// record's entries not already spoken to (dedupe by identity). NEVER halts on a
	// true answer: every live responder hears the retirement. Answers true when
	// any of them did.
	// p_notify_seats false withholds the seat walk alone: the record's entries always drain, because ending the span is
	// the system's own work and not a notice. The answered mark is the seats' answer, never the drain's.
	bool dispatch_retirement(KeshInputSeat p_seat, const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context,
		bool p_notify_seats = true);

private:
	struct Entry
	{
		ObjectID registration_id; // the handle is Consumer-owned; a dead id is compacted after the pass
		uint64_t sequence = 0;    // registration order breaks priority ties
	};

	struct Resolved
	{
		int priority = 0;
		uint64_t sequence = 0;
		KeshWeakConsumer consumer;

		struct Less
		{
			bool operator()(const Resolved &p_a, const Resolved &p_b) const
			{
				if (p_a.priority != p_b.priority)
				{
					return p_a.priority > p_b.priority; // higher priority dispatches first
				}
				return p_a.sequence < p_b.sequence; // ties: earlier registration first
			}
		};
	};

	struct Seat
	{
		Vector<Entry> live;
		Vector<Ref<KeshInputRegistration>> pending; // registered mid-pass; joins live at the next apply
	};

	Vector<Resolved> collect(KeshInputSeat p_seat); // resolve live entries, skip dead, sort for dispatch
	void compact(KeshInputSeat p_seat);             // drop entries whose handle died; never mid-iteration

	Seat seats_[kKeshInputSeatCount];
	uint64_t next_sequence = 1;
	bool pass_in_progress = false;
};
