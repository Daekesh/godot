// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_drag_repository.h"

#include "core/error/error_macros.h"
#include "core/os/thread.h"

#define KESH_DRAG_NOT_MAIN_THREAD "The drag session is main-thread state; the Viewport accessors that guard it are the thread-safe doors."

void KeshDragRepository::begin(const Variant &p_payload, ObjectID p_source_tower) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	ERR_FAIL_COND_MSG(p_payload.get_type() == Variant::NIL, "A drag session begins with a payload; a NIL one is refused like upstream's force_drag does.");

	if (active) {
		retire(false); // the interaction that never got to retire goes out CANCELLED, single-session law
	}

	active = true;
	payload = p_payload;
	source_tower_id = p_source_tower;
	last_successful = false;
}

void KeshDragRepository::retire(bool p_successful) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);

	active = false;
	payload = Variant();
	description = String();
	preview_id = ObjectID();
	source_tower_id = ObjectID();
	last_successful = p_successful;
}

void KeshDragRepository::set_description(const String &p_description) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	description = p_description;
}

void KeshDragRepository::set_preview_id(ObjectID p_preview_id) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), KESH_DRAG_NOT_MAIN_THREAD);
	preview_id = p_preview_id;
}
