// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#pragma once

#include "core/input/kesh_device_type.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/typedefs.h"

class KeshDeviceRegistry;

// One connectable device with identity: the composite kb+mouse entry or a pad
// slot. The registry is the sole writer and lifecycle owner. Scripts may hold
// these refs across frames; a raw script-built instance is inert forever -
// invalid id, disconnected - so it can never masquerade as a live device.
// Virtual registration additionally hides the class from editor creation
// tooling.
class KeshDeviceInstance : public RefCounted
{
	GDCLASS(KeshDeviceInstance, RefCounted)

public:
	int get_id() const { return id; }
	KeshDeviceType get_device_type() const { return device_type; }
	// Suffixed: Object::is_connected(signal, callable) owns the bare name (StreamPeerTCP precedent)
	bool is_connected_to_host() const { return connected; }
	const String &get_description() const { return description; } // e.g. "Xbox Wireless Controller"
	// Hardware-stable token (pad GUID level; the composite has a fixed one): identity survives
	// a replug where the id does not, so Last-Used history keys on THIS, never on the slot
	// number a new device could seize. Empty = identity-less device: never restorable.
	const String &get_identity() const { return identity; }

protected:
	static void _bind_methods();

private:
	friend class KeshDeviceRegistry; // construction and the only writes

	KeshDeviceInstance() = default;

	int id = -1; // registry INVALID_ID; a constructed instance always gets a real one
	KeshDeviceType device_type = KeshDeviceType::NONE;
	bool connected = false;
	String description;
	String identity;
};
