// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_action_list.h"
#include "core/input/kesh_input_consumer.h"
#include "core/input/kesh_ref_counted_consumer.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"
#include "core/variant/array.h"
#include "core/variant/callable.h"

class KeshActionRegistry;
class KeshInputBindings;
class KeshPlayer;

// The editor chrome verbs (R5): the host Action List carrying the chrome verbs
// with their default chords, the migration door for the retired Shortcut
// settings, and the POST_UI chrome seat riding the editor's one Player.
// Boot calls register_verbs BEFORE the bindings store loads (its sections are
// matched by list name), then one migration pass over the old "shortcuts"
// entries, and seat()/retire() bracket the editor Player's life.
// Area doors are the widget-side sibling: a widget seats its own answer at the
// same POST_UI hook while its own context holds (R5: the collapsed family
// verbs are answered by whichever area is reacting).
namespace KeshEditorVerbs {

// The host list's identity: its resource path is the bindings-store section
// name. A scheme no loader serves, so the path is pure identity.
inline const char *const LIST_PATH = "kesh://editor";

// Seeds every chrome verb asset and registers the host list (idempotent per
// bindings object: a second call returns the list already on file).
void register_verbs(KeshActionRegistry &p_registry, KeshInputBindings &p_bindings);
Ref<KeshActionList> get_host_list(); // null until a seed ran; the last list registered

// Opens the host list onto the Player's Stack (the host-case scope: the editor
// boots its verbs explicitly, no focus transition involved) and seats the
// chrome Consumer on the POST_UI hook. The handles live here; retire() ends
// both. Re-seating is refused: the editor has one Player and one chrome seat.
void seat(const Ref<KeshPlayer> &p_player);
void retire(); // ~EditorNode calls it while the Input singletons still exist

// The widget's own answer seat at the POST_UI hook, for verbs whose body
// belongs to a widget rather than the chrome host: the door's Callable is
// called with the Action name the Resolution Table answered and returns
// whether it ran a body. Doors coexist; an event nobody answers falls on.
class KeshEditorAreaSeat : public RefCounted
{
public:
	Ref<KeshRefCountedConsumer> consumer;    // dies second: the door falls silent only after the seat retires
	Ref<KeshInputRegistration> registration; // dies first: the handle IS the seat's life
};

// Seats a door on the given bindings' POST_UI hook and returns its life:
// dropping the returned seat retires the hook registration and drops the
// Consumer with it (order-enforced).
Ref<KeshEditorAreaSeat> seat_area_door(KeshInputBindings &p_bindings, const Callable &p_door);

// One legacy entry is { name: String, shortcuts: Array[InputEvent] }, the
// retired "shortcuts" section's row shape. Verbs the seed does not carry yet
// are skipped and their old rows stay put for a later wave; returns the count
// of migrated verbs.
int migrate_legacy_shortcuts(KeshInputBindings &p_bindings, const Array &p_legacy_entries);

// Reads the EditorSettings "shortcuts" property and migrates it (no-op in a
// Project Manager boot, where no seed ran).
void migrate_from_settings();

// R7 display: the current chord text for one verb, derived from the live rows
// (post-rebind honest). "" when the verb carries no row.
String chord_label(KeshInputBindings &p_bindings, const StringName &p_action, int p_player_index = 0);

} // namespace KeshEditorVerbs
