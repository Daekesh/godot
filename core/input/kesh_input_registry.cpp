// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_input_registry.h"

Ref<KeshInputRegistration> KeshInputBindingHolder::register_consumer(const Ref<KeshInputConsumer> &p_consumer, KeshInputSeat p_seat, int p_priority)
{
	ERR_FAIL_COND_V(p_consumer.is_null(), Ref<KeshInputRegistration>());
	ERR_FAIL_COND_V((int)p_seat < 0 || (int)p_seat >= kKeshInputSeatCount, Ref<KeshInputRegistration>());

	Ref<KeshInputRegistration> registration(memnew(KeshInputRegistration)); // the holder is the sole creator; the handle belongs to the Consumer
	registration->consumer_id = p_consumer->get_instance_id();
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
		const Ref<KeshInputConsumer> consumer = registration->get_consumer();
		if (consumer.is_null()) {
			continue; // dead Consumer with a live handle: same routing outcome, same compaction
		}
		Resolved item;
		item.priority = registration->priority;
		item.sequence = entry.sequence;
		item.consumer = consumer;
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
		// UE-delegate semantics: a dead Consumer takes the registration with it
	const bool dead = (registration == nullptr) || registration->get_consumer().is_null();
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
		if (responder.consumer->consume_raw(p_event, p_window)) {
			handled = true;
			break;
		}
	}
	compact(p_seat);
	pass_in_progress = false;
	return handled;
}

bool KeshInputBindingHolder::dispatch_action(KeshInputSeat p_seat, const Ref<KeshActionEvent> &p_action_event)
{
	pass_in_progress = true;
	const Vector<Resolved> responders = collect(p_seat);
	bool handled = false;
	for (const Resolved &responder : responders) {
		if (responder.consumer->consume_action(p_action_event)) {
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
		if (responder.consumer->consume_input(p_event)) {
			handled = true;
			break;
		}
	}
	compact(p_seat);
	pass_in_progress = false;
	return handled;
}

bool KeshInputBindingHolder::dispatch_propagation(KeshInputSeat p_seat, const Ref<InputEvent> &p_event)
{
	pass_in_progress = true;
	const Vector<Resolved> responders = collect(p_seat);
	bool handled = false;
	for (const Resolved &responder : responders) {
		if (responder.consumer->propagate_input(p_event)) {
			handled = true;
			break;
		}
	}
	compact(p_seat);
	pass_in_progress = false;
	return handled;
}
