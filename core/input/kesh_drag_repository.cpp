// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_drag_repository.h"

#include "core/error/error_macros.h"
#include "core/os/thread.h"

#define KESH_DRAG_NOT_MAIN_THREAD "The drag session is main-thread state; the Viewport accessors that guard it are the thread-safe doors."

void KeshDragRepository::begin(ObjectID p_owner, const Vector2 &p_origin, bool p_pointerless, ObjectID p_source_tower, ObjectID p_routing_player) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	ERR_FAIL_COND_MSG(p_owner == ObjectID(), "A drag session opens on the Can-Drag door's consenting widget; a begin without an owner is refused.");

	if (active) {
		retire(false); // the interaction that never got to retire goes out CANCELLED, single-session law
	}

	active = true;
	armed = false;
	owner_id = p_owner;
	origin = p_origin;
	synthetic_pos = p_origin;
	pointerless = p_pointerless;
	source_tower_id = p_source_tower;
	routing_player_id = p_routing_player;
	last_successful = false;
}

void KeshDragRepository::ride(const Variant &p_payload) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	ERR_FAIL_COND_MSG(!active, "A payload rides a live session: the door's answer opens it before anything can ride.");
	ERR_FAIL_COND_MSG(p_payload.get_type() == Variant::NIL, "A found payload rides; the no-payload answer is riding nothing, so a NIL ride is refused.");

	payload = p_payload;
}

void KeshDragRepository::arm() {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	ERR_FAIL_COND_MSG(!active, "Arming belongs to a live session: a commanded drag begins first, then arms.");
	ERR_FAIL_COND_MSG(payload.get_type() == Variant::NIL, "A payload rides into arming; a session carrying nothing arms nothing. The door answers whether a drag opens at all.");

	armed = true;
}

void KeshDragRepository::retire(bool p_successful) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);

	active = false;
	armed = false;
	owner_id = ObjectID();
	origin = Vector2();
	synthetic_pos = Vector2();
	pointerless = false;
	routing_player_id = ObjectID();
	payload = Variant();
	description = String();
	preview_id = ObjectID();
	source_tower_id = ObjectID();
	last_successful = p_successful;
}

// @KESH_CHANGE [DIVERGENCE] [Feature: drag verb] #DragVerb - BEGIN: the pointerless session's synthetic pointer walks with every answered step
void KeshDragRepository::advance_synthetic(const Vector2 &p_delta) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	synthetic_pos += p_delta;
}
// @KESH_CHANGE - END

void KeshDragRepository::set_description(const String &p_description) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	description = p_description;
}

void KeshDragRepository::set_preview_id(ObjectID p_preview_id) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	preview_id = p_preview_id;
}
