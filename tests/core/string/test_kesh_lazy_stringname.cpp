// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

// The StringName initialization-order law: a StringName constructed while the
// string table is unconfigured ends up EMPTY (the ctors ERR_FAIL_COND
// !Table::configured), so what matters is WHEN a construction first runs, not
// the scope hosting it - a function-local static is just as dead when its
// first call lands pre-setup. Verified live 2026-12-19 with statics placed
// before and after StringName::setup() and at namespace scope.
// The fork's SNAME macro is immune: it commits its cached name only once the
// table is ready (StringName::is_table_ready()) and answers StringName::EMPTY
// with a retry until then, so an early call site revives instead of staying
// poisoned. These cases guard that law and the name accessors built on it.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_lazy_stringname)

#include "core/gameplay/kesh_game.h"
#include "core/input/input.h"
#include "core/string/string_name.h"
#include "core/user/kesh_user.h"

namespace TestKeshLazyStringName {

TEST_CASE("[Kesh][String] lazy name accessors outlive the table's construction order") {
	// The first call to each accessor happens now (post-boot), so each holds
	// the program's one live instance naming its string.
	CHECK(KeshInputSignal::device_disconnected() == StringName("device_disconnected", true));
	CHECK(KeshInputSignal::device_connected() == StringName("device_connected", true));
	CHECK(KeshInputSignal::input_bindings_changed() == StringName("input_bindings_changed", true));
	CHECK(KeshUserSignal::input_device_changed() == StringName("input_device_changed", true));
	CHECK(KeshGameSignal::join_requested() == StringName("join_requested", true));

	// Same call returns the same instance: call-site count does not scale the
	// static count (the owner law: ONE static StringName per name).
	const StringName &first = KeshInputSignal::device_disconnected();
	const StringName &second = KeshInputSignal::device_disconnected();
	CHECK(&first == &second);
}

TEST_CASE("[Kesh][String] SNAME retries until the table is ready") {
	// Proven live 2026-12-19 with a temporary probe site whose first call sat
	// on the line before StringName::setup(): it answered EMPTY and the same
	// site came back whole after setup (the eager-init upstream macro kept
	// such a site empty forever). The pre-table leg needs a boot-time call
	// site the suite cannot host, so it stayed with the probe; what remains
	// guards the steady-state law below.

	// SNAME caches one instance per CALL SITE (each expansion owns a static,
	// like upstream), and that site hands out the same instance every call.
	const auto probe_site = []() -> const StringName & { return SNAME("kesh.probe.sname.identity"); };
	CHECK(probe_site() == StringName("kesh.probe.sname.identity", true));
	const StringName &first = probe_site();
	const StringName &second = probe_site();
	CHECK(&first == &second);
}

} // namespace TestKeshLazyStringName
