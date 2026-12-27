// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/math/vector2.h"
#include "core/object/object_id.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// The one drag+drop session, engine-wide: owner, kind state, payload, description, preview identity, outcome.
// The session opens as a GRAB on the Can-Drag door's answer (begin, no payload required); a payload found at
// begin RIDES and only its laws ARM later - distance, time, or a consenting edge - which is when transfer law
// begins. A session never arms without a payload, and no payload ever begins a session.
// Tower observation (the press pairing, drag hover, threshold) and every scene effect
// (preview parenting, DRAG notifications, cursor refresh) live Viewport-side; the
// Viewport gui_* accessors answer from here so all towers speak one session truth.
// Main-thread law: mutators assert, readers are plain const, and the delegating
// accessors carry the thread guards callers already see.
class KeshDragRepository
{
public:
	// A live session retired by a new begin goes out CANCELLED: one session, ever.
	// The owner is the consenting widget (the holder when the door answers on the pairing); origin is the
	// gesture's anchor (press point, or the focused widget's centre when pointerless); routing_player is the
	// begin-time seat whose Drag Context List the session borrows, empty for pointer-only drags.
	void begin(ObjectID p_owner, const Vector2 &p_origin, bool p_pointerless, ObjectID p_source_tower, ObjectID p_routing_player = ObjectID());

	// The payload rides the live session UNARMED (the consent walk's find, the threshold's re-ask, a commanded
	// drag): a NIL ride is refused, because the no-payload answer is riding nothing, not riding NIL.
	void ride(const Variant &p_payload);

	// The riding payload enters transfer law: arming without one is a law error, since the door's answer
	// already opened the session and nothing rode in to make it a transfer.
	void arm();

	// The payload goes NIL and the session goes unarmed, the description and preview identity go, the outcome
	// is recorded for the last-drag-successful read. A grab retires with its own answer: callers pass the
	// release's popped answer, never a widget's guess.
	void retire(bool p_successful);

	bool is_active() const { return active; }         // every live session, grab included: the broad gui_is_dragging read
	bool is_armed() const { return active && armed; } // the transfer-law gate
	Variant get_payload() const { return payload; } // by value: a retire can never dangle a reader
	ObjectID get_owner_id() const { return owner_id; }
	Vector2 get_origin() const { return origin; }
	// The synthetic pointer position of a pointerless session: steps walk from the origin so position-delta
	// arithmetic inside the owner widget reads them as travel, exactly like a real pointer move.
	Vector2 get_synthetic_pos() const { return synthetic_pos; }
	void advance_synthetic(const Vector2 &p_delta);
	bool is_pointerless() const { return pointerless; }
	ObjectID get_routing_player_id() const { return routing_player_id; }
	String get_description() const { return description; }
	bool is_last_successful() const { return last_successful; }
	ObjectID get_source_tower_id() const { return source_tower_id; }
	ObjectID get_preview_id() const { return preview_id; }

	// Legal mid-drag (accessibility descriptions), as upstream.
	void set_description(const String &p_description);

	// Identity only: the preview Control's parenting, placement and death are Viewport-side.
	void set_preview_id(ObjectID p_preview_id);

private:
	bool active = false;
	bool armed = false;
	ObjectID owner_id;
	Vector2 origin;
	Vector2 synthetic_pos;
	bool pointerless = false;
	ObjectID routing_player_id;
	Variant payload;
	String description;
	bool last_successful = false;
	ObjectID preview_id;
	ObjectID source_tower_id;
};
