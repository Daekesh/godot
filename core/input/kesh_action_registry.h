// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_input_action.h"
#include "core/string/string_name.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

// The action assets that exist, keyed by interned name: one registration, one
// truth. Boot fills it - engine ui_* builtins first, then the configured scan
// directories - and nothing ever unregisters. A repeated registration of
// identical data is a silent no-op; differing data is refused as a developer
// error, which the boot path turns into a fatal boot failure.
class KeshActionRegistry
{
public:
	enum class RegisterResult : uint8_t { REGISTERED, IDENTICAL_NOOP, CONFLICT };

	// Retains the asset on success. p_origin names the asset's source (a file
	// path or "engine builtins") inside conflict messages.
	RegisterResult register_action(const Ref<KeshInputAction> &p_asset, const String &p_origin, String *r_error = nullptr);

	void load_builtin(); // the engine ui_* assets; safe to repeat

	// Loads every KeshInputAction asset in the given directories (flat, no
	// recursion). Stops at the first broken or conflicting asset; r_error says
	// what and where.
	bool scan(const PackedStringArray &p_dirs, String &r_error);

	Ref<KeshInputAction> find_action(const StringName &p_name) const; // null = unregistered

	Vector<StringName> get_action_names() const; // alphabetical: stable enumeration for probes and settings pages

private:
	struct Entry
	{
		Ref<KeshInputAction> asset;
		String origin;
	};

	HashMap<StringName, Entry> actions;
};
