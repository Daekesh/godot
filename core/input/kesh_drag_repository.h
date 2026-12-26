// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/object/object_id.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// The one drag+drop session, engine-wide: payload, description, preview identity, outcome.
// Tower observation (the press pairing, drag hover, threshold) and every scene effect
// (preview parenting, DRAG notifications, cursor refresh) live Viewport-side; the
// Viewport gui_* accessors answer from here so all towers speak one session truth.
// Main-thread law: mutators assert, readers are plain const, and the delegating
// accessors carry the thread guards callers already see.
class KeshDragRepository
{
public:
	// A live session retired by a new begin goes out CANCELLED: one session, ever.
	void begin(const Variant &p_payload, ObjectID p_source_tower);

	// The payload goes NIL, the description and preview identity go, the outcome is
	// recorded for the last-drag-successful read.
	void retire(bool p_successful);

	bool is_active() const { return active; }
	Variant get_payload() const { return payload; } // by value: a retire can never dangle a reader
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
	Variant payload;
	String description;
	bool last_successful = false;
	ObjectID preview_id;
	ObjectID source_tower_id;
};
