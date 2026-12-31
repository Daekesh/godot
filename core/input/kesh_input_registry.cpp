// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_registry.h"

#include "core/input/kesh_action_context.h"
#include "core/input/kesh_action_event.h" // mark_processed on the answered event: complete type required
#include "core/templates/hash_set.h"

Ref<KeshInputRegistration> KeshInputBindingHolder::register_consumer(KeshInputConsumer *p_consumer, KeshInputSeat p_seat, int p_priority)
{
	ERR_FAIL_NULL_V_MSG(p_consumer, Ref<KeshInputRegistration>(), "KeshInputBindingHolder: registration refused: no Consumer given.");
	ERR_FAIL_COND_V_MSG((int)p_seat < 0 || (int)p_seat >= kKeshInputSeatCount, Ref<KeshInputRegistration>(), "KeshInputBindingHolder: registration refused: unknown seat.");

	// The gate is the Object law: a Consumer that cannot name its Object has
	// no seat here - plain C++ classes included - because a seat that cannot
	// observe liveness cannot be swept.
	Object *object = p_consumer->get_object();
	ERR_FAIL_NULL_V_MSG(object, Ref<KeshInputRegistration>(), "KeshInputBindingHolder: registration refused: the Consumer answered get_object() with null - every Consumer must be an Object.");

	Ref<KeshInputRegistration> registration(memnew(KeshInputRegistration)); // the holder is the sole creator; the handle belongs to the Consumer
	registration->consumer = KeshWeakConsumer(p_consumer);
	registration->seat = p_seat;
	registration->priority = p_priority;
	registration->sequence = next_sequence++;

	Seat &seat = seats_[(int)p_seat];
	if (pass_in_progress) {
		seat.pending.push_back(registration); // mid-pass registration waits for the next pass
	} else {
		seat.live.push_back({ registration->get_instance_id(), registration->sequence });
	}
	return registration;
}

void KeshInputBindingHolder::apply_pending()
{
	if (pass_in_progress) {
		return; // tables freeze while a pass walks them
	}
	for (Seat &seat : seats_) {
		for (const Ref<KeshInputRegistration> &registration : seat.pending) {
			if (registration.is_valid()) {
				seat.live.push_back({ registration->get_instance_id(), registration->sequence });
			}
		}
		seat.pending.clear();
	}
}

void KeshInputBindingHolder::clear_all()
{
	for (Seat &seat : seats_) {
		seat.live.clear();
		seat.pending.clear();
	}
}

bool KeshInputBindingHolder::has_registrations() const {
	for (const Seat &seat : seats_) {
		if (!seat.live.is_empty() || !seat.pending.is_empty()) {
			return true;
		}
	}
	return false;
}

int KeshInputBindingHolder::get_registration_count(KeshInputSeat p_seat) const {
	ERR_FAIL_COND_V((int)p_seat < 0 || (int)p_seat >= kKeshInputSeatCount, 0);
	return seats_[(int)p_seat].live.size();
}

Vector<KeshInputBindingHolder::Resolved> KeshInputBindingHolder::collect(KeshInputSeat p_seat)
{
	Vector<Resolved> resolved;
	for (const Entry &entry : seats_[(int)p_seat].live) {
		const KeshInputRegistration *registration = Object::cast_to<KeshInputRegistration>(ObjectDB::get_instance(entry.registration_id));
		if (registration == nullptr) {
			continue; // dropped handle: skipped here, compacted after the pass
		}
		if (!registration->consumer.is_valid()) {
			continue; // dead Consumer with a live handle: same routing outcome, same compaction
		}
		Resolved item;
		item.priority = registration->priority;
		item.sequence = entry.sequence;
		item.consumer = registration->consumer;
		resolved.push_back(item);
	}
	resolved.sort_custom<Resolved::Less>();
	return resolved;
}

void KeshInputBindingHolder::compact(KeshInputSeat p_seat)
{
	Vector<Entry> &live = seats_[(int)p_seat].live;
	for (int i = live.size() - 1; i >= 0; i--) {
		const KeshInputRegistration *registration = Object::cast_to<KeshInputRegistration>(ObjectDB::get_instance(live[i].registration_id));
		// a dead Consumer takes its registration with it
		const bool dead = (registration == nullptr) || !registration->consumer.is_valid();
		if (dead) {
			live.remove_at(i); // after-pass only: iteration order was already fixed at pass start
		}
	}
}

bool KeshInputBindingHolder::dispatch_raw(KeshInputSeat p_seat, const Ref<InputEvent> &p_event, Window *p_window)
{
	pass_in_progress = true;
	const Vector<Resolved> responders = collect(p_seat);
	bool handled = false;
	for (const Resolved &responder : responders) {
		KeshInputConsumer *consumer = responder.consumer; // conversion is the liveness check: a mid-walk death is skipped
		if (consumer == nullptr) {
			continue;
		}
		if (consumer->consume_raw(p_event, p_window)) {
			if (Object *owner = responder.consumer.get_object()) {
				p_event->consume(owner); // the answer belongs to the Consumer that halted, not to the seat that asked
			}
			handled = true;
			break;
		}
	}
	compact(p_seat);
	pass_in_progress = false;
	return handled;
}

bool KeshInputBindingHolder::dispatch_action(KeshInputSeat p_seat, const Ref<KeshActionEvent> &p_action_event, const Ref<KeshActionContext> &p_context)
{
	pass_in_progress = true;
	const Vector<Resolved> responders = collect(p_seat);
	bool handled = false;

	// A leg that hands a Retirement to a Consumer claims it on the record: the record's drain is a second path to the same
	// object, and one Retirement is delivered once. A press claims nothing - registration is the press's own work.
	const bool retires = !p_action_event->is_pressed();
	for (const Resolved &responder : responders) {
		KeshInputConsumer *consumer = responder.consumer; // conversion is the liveness check
		if (consumer == nullptr) {
			continue;
		}

		if (retires && p_context.is_valid() && !p_context->claim_retirement_listener(responder.consumer.get_id())) {
			continue; // another path already informed this Consumer: asking again would be a second notice
		}

		if (consumer->consume_action(p_action_event, p_context)) {
			p_action_event->mark_processed(); // some Consumer answered: the game loop will skip it
			handled = true;
			break;
		}
	}

	compact(p_seat);
	pass_in_progress = false;
	return handled;
}

bool KeshInputBindingHolder::dispatch_state(KeshInputSeat p_seat, const Ref<InputEvent> &p_event)
{
	pass_in_progress = true;
	const Vector<Resolved> responders = collect(p_seat);
	bool handled = false;
	for (const Resolved &responder : responders) {
		KeshInputConsumer *consumer = responder.consumer; // conversion is the liveness check
		if (consumer == nullptr) {
			continue;
		}
		if (consumer->consume_input(p_event)) {
			if (Object *owner = responder.consumer.get_object()) {
				p_event->consume(owner); // the answer belongs to the Consumer that halted, not to the seat that asked
			}
			handled = true;
			break;
		}
	}
	compact(p_seat);
	pass_in_progress = false;
	return handled;
}

bool KeshInputBindingHolder::dispatch_retirement(KeshInputSeat p_seat, const Ref<KeshActionEvent> &p_action_event,
		const Ref<KeshActionContext> &p_context, bool p_notify_seats)
{
	pass_in_progress = true;
	bool handled = false;
	HashSet<ObjectID> spoken; // the union walk's dedupe law: identity, once per walk

	// One Retirement, one delivery: the pass reaches a Consumer through up to four paths - the two hook legs, the widget
	// chain, this seat walk, and the record's entries - and the first path that hands it the notice claims it on the record.
	// A claim that fails means the Consumer was informed already, which is the whole of what the notice asks of it.
	const auto claim = [&](const ObjectID &p_id) {
		if (spoken.has(p_id)) {
			return false;
		}

		if (p_context.is_valid() && !p_context->claim_retirement_listener(p_id)) {
			return false;
		}

		spoken.insert(p_id);
		return true;
	};

	if (p_notify_seats) {
		const Vector<Resolved> responders = collect(p_seat);
		for (const Resolved &responder : responders) {
			KeshInputConsumer *consumer = responder.consumer; // conversion is the liveness check
			if (consumer == nullptr) {
				continue; // died mid-walk: the retirement says nothing to a ghost
			}

			if (!claim(responder.consumer.get_id())) {
				continue; // a leg spoke first: the drain says it once
			}

			if (consumer->consume_action(p_action_event, p_context)) {
				handled = true; // never break: the drain delivers the retirement to every live responder
			}
		}
	}

	if (p_context.is_valid()) {
		for (const KeshWeakConsumer &entry : p_context->get_entries()) {
			if (!claim(entry.get_id())) {
				continue; // every path speaks to an identity once
			}

			KeshInputConsumer *consumer = entry; // conversion is the liveness check
			if (consumer == nullptr) {
				continue;
			}

			if (consumer->consume_action(p_action_event, p_context)) {
				handled = true;
			}
		}
	}

	if (handled && p_notify_seats) {
		p_action_event->mark_processed(); // the answered-answer law, same as the halting walk; an entry retired by the drain answers nothing
	}
	compact(p_seat);
	pass_in_progress = false;
	return handled;
}
