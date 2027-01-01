// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_quit_static_routes)

#include "core/error/error_macros.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"

namespace TestEditorQuitStaticRoutes {

// A Queued Static Callable is dispatched with no dead-target check, so these routes can arrive after the singletons they ask
// have died. The suite cannot destroy EditorNode, so it runs them in the one state that proves the refusal: the singletons
// never having existed. Each routed body used to read a null `this` in that state and take the process down, so these cases
// are red before the guards land and green after. The reports are read through ErrorHandlerList, which is where ERR_PRINT
// and WARN_PRINT hand their text to listeners and the only place the level can be told apart: the logger that writes the
// console line uses one path for both.
struct Reports {
	struct Entry {
		String text;
		ErrorHandlerType level = ERR_HANDLER_ERROR;
	};

	Vector<Entry> entries;
	ErrorHandlerList link;

	static void handler(void *p_this, const char *p_function, const char *p_file, int p_line, const char *p_error,
			const char *p_explanation, bool p_editor_notify, ErrorHandlerType p_type) {
		Reports *self = static_cast<Reports *>(p_this);
		Entry entry;
		entry.text = String::utf8(p_error);
		entry.level = p_type;
		self->entries.push_back(entry);
	}

	Reports() {
		link.errfunc = handler;
		link.userdata = this;
		add_error_handler(&link);
	}

	~Reports() {
		remove_error_handler(&link);
	}

	bool has(const String &p_needle, ErrorHandlerType p_level) const {
		for (const Entry &entry : entries) {
			if (entry.level == p_level && entry.text.contains(p_needle)) {
				return true;
			}
		}

		return false;
	}

	String all() const {
		String text;
		for (const Entry &entry : entries) {
			text += String(_error_handler_type_string(entry.level)) + ": " + entry.text + "\n";
		}

		return text;
	}
};

TEST_CASE("[Kesh][ShutdownLiveness] the singletons these routes ask are really absent here") {
	// This is the bug's precondition, witnessed directly: nothing in the other cases may assume the guards instead.
	REQUIRE(EditorNode::get_singleton() == nullptr);
	REQUIRE(EditorFileSystem::get_singleton() == nullptr);
	// EditorInterface is deliberately not asserted: Main::test_setup() runs register_editor_types(), which creates it and
	// frees it only in test_cleanup(), so it stays alive for the whole suite. The refusals that name it are still reached,
	// because they check the dead EditorNode first - the order the guards are written in for that reason.
}

TEST_CASE("[Kesh][ShutdownLiveness] EditorNode::add_io_error still reports the error once the dialog is gone") {
	Reports reports;

	EditorNode::add_io_error("probe: the resource could not be read");

	INFO(reports.all());
	// The error text itself is what must survive: it has no other witness once the I/O error dialog is unreachable, so
	// losing it silently would hide a real failure from the run that is shutting down.
	CHECK(reports.has("I/O error: probe: the resource could not be read", ERR_HANDLER_ERROR));
	CHECK(reports.has("the editor is gone", ERR_HANDLER_ERROR));
}

TEST_CASE("[Kesh][ShutdownLiveness] EditorNode::add_extension_editor_plugin refuses instead of reading the dead editor") {
	Reports reports;

	EditorNode::add_extension_editor_plugin(SNAME("EditorPlugin"));

	INFO(reports.all());
	// Reached only at shutdown, and the extension still loads, so this is a warning about a skipped step, not a failure.
	CHECK(reports.has("Editor plugin for extension class 'EditorPlugin' not registered", ERR_HANDLER_WARNING));
}

TEST_CASE("[Kesh][ShutdownLiveness] EditorHelp::regenerate_script_doc_cache refuses once the file system is gone") {
	Reports reports;

	EditorHelp::regenerate_script_doc_cache();

	INFO(reports.all());
	// The refusal must come before the loader thread is started: that thread walks the directory tree it is handed.
	CHECK(reports.has("Script doc regeneration skipped: the file system is gone", ERR_HANDLER_WARNING));
}

} // namespace TestEditorQuitStaticRoutes
