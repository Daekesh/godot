// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_rich_text_label)

#include "core/input/input.h"
#include "core/object/message_queue.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/scroll_bar.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/display_server_mock.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetRichTextLabel {

// Phase C widget loop (RichTextLabel, owner ruling 2026-12-24): the selection press, the meta click and the
// context menu answer through the silos (the answer is the consumption); the meta hover rides motion but
// claims nothing; the wheel scrolls only when its own content overflows, else it walks behind; keys stay
// at the door. The meta data is pushed programmatically so the signal witness is exact.

static Ref<InputEventMouseButton> mouse_button(MouseButton p_button, const Point2 &p_at, bool p_pressed) {
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_button_index(p_button);
	ev->set_pressed(p_pressed);
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

static Ref<InputEventMouseMotion> mouse_motion(const Point2 &p_at, const Vector2 &p_relative = Vector2(), BitField<MouseButtonMask> p_mask = BitField<MouseButtonMask>()) {
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	ev->set_position(p_at);
	ev->set_global_position(p_at);
	ev->set_relative(p_relative);
	ev->set_velocity(p_relative * 60.0);
	ev->set_button_mask(p_mask);
	ev->set_device(InputEvent::DEVICE_ID_KEYBOARD_AND_MOUSE);
	return ev;
}

// The shared fixture: a 200x120 label at (500, 240) whose first line begins at x=0 - the point (4, 4)
// local lands inside the first character of the first line.
static RichTextLabel *make_rtl(Window *p_root, bool p_selection) {
	RichTextLabel *rtl = memnew(RichTextLabel);
	rtl->set_selection_enabled(p_selection);
	rtl->set_position(Point2(500, 240));
	rtl->set_size(Vector2(200, 120));
	p_root->add_child(rtl);
	MessageQueue::get_singleton()->flush();
	return rtl;
}

static VScrollBar *vscroll_of(RichTextLabel *rtl) {
	for (int i = 0; i < rtl->get_child_count(); i++) {
		VScrollBar *vs = Object::cast_to<VScrollBar>(rtl->get_child(i));
		if (vs != nullptr) {
			return vs;
		}
	}
	return nullptr;
}

TEST_CASE("[Kesh][SceneTree][WidgetRichTextLabel] the selection press owns the text stream: press, held motion, release") {
	Window *root = SceneTree::get_singleton()->get_root();
	RichTextLabel *rtl = make_rtl(root, true);
	rtl->push_meta(Variant(9));
	rtl->add_text("click here");
	rtl->get_content_height(); // pull the line caches through validation: _find_click needs shaped text, and nothing draws in headless

	const Point2 text_pos(504, 244);
	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, text_pos, true), root)); // the selection begins: the label's own answer
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(540, 244), Vector2(36, 0), held), root)); // the selection stream belongs to the label
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(540, 244), false), root)); // the gesture tail retires it

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(560, 244), Vector2(20, 0), held), root)); // the released hold claims no more motion

	memdelete(rtl);
}

TEST_CASE("[Kesh][SceneTree][WidgetRichTextLabel] the meta click fires at the release and owns the click") {
	Window *root = SceneTree::get_singleton()->get_root();
	RichTextLabel *rtl = make_rtl(root, true);
	rtl->push_meta(Variant(9));
	rtl->add_text("click here");
	rtl->get_content_height(); // pull the line caches through validation: _find_click needs shaped text, and nothing draws in headless

	SIGNAL_WATCH(rtl, "meta_clicked");

	const Point2 text_pos(504, 244);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, text_pos, true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, text_pos, false), root));
	Array meta_clicks;
	meta_clicks.push_back(Array({ Variant(9) })); // single-arg witnesses need an explicit outer Array: a lone braced element copy-constructs flat
	SIGNAL_CHECK("meta_clicked", meta_clicks); // the click data is the pushed meta, and the release that answered owns the click

	SIGNAL_UNWATCH(rtl, "meta_clicked");
	memdelete(rtl);
}

TEST_CASE("[Kesh][SceneTree][WidgetRichTextLabel] the meta hover starts and ends on the lane's motion") {
	Window *root = SceneTree::get_singleton()->get_root();
	RichTextLabel *rtl = make_rtl(root, true);
	rtl->push_meta(Variant(9));
	rtl->add_text("click here");
	rtl->get_content_height(); // pull the line caches through validation: _find_click needs shaped text, and nothing draws in headless

	SIGNAL_WATCH(rtl, "meta_hover_started");
	SIGNAL_WATCH(rtl, "meta_hover_ended");

	// The hover body reads get_local_mouse_position(), which live-queries the DisplayServer — warp is ignored
	// by the test mock, so the mock's simulate_event must seat the mouse (it also delivers through the Input
	// chain: hover hop + tower, exactly as product OS events do). The claim dispatch is idempotent.
	_SEND_DISPLAYSERVER_EVENT(mouse_motion(Point2(504, 244))); // the cursor arrives: the mock records the mouse position and delivers through the lane
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(504, 244)), root)); // hover answers but claims nothing (MR15)
	Array hover_begins;
	hover_begins.push_back(Array({ Variant(9) }));
	SIGNAL_CHECK("meta_hover_started", hover_begins);

	_SEND_DISPLAYSERVER_EVENT(mouse_motion(Point2(504, 320), Vector2(0, 76))); // below the text: the hover dies
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(504, 320), Vector2(0, 76)), root));
	Array hover_ends;
	hover_ends.push_back(Array({ Variant(9) }));
	SIGNAL_CHECK("meta_hover_ended", hover_ends);

	SIGNAL_UNWATCH(rtl, "meta_hover_started");
	SIGNAL_UNWATCH(rtl, "meta_hover_ended");
	memdelete(rtl);
}

TEST_CASE("[Kesh][SceneTree][WidgetRichTextLabel] the wheel scrolls only its overflowing content; otherwise it walks behind") {
	Window *root = SceneTree::get_singleton()->get_root();

	// Overflowing: many lines inside a short box, with the scroll leg active.
	RichTextLabel *rtl = make_rtl(root, false);
	String lines;
	for (int i = 0; i < 40; i++) {
		lines += vformat("line %d\n", i);
	}
	rtl->set_text(lines);
	rtl->set_scroll_active(true);
	MessageQueue::get_singleton()->flush();

	VScrollBar *vs = vscroll_of(rtl);
	CHECK(vs != nullptr);
	CHECK(vs->get_max() > 0.0);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(520, 260), true), root));
	CHECK(vs->get_value() > 0.0); // the turn scrolled the label's own content
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_DOWN, Point2(520, 260), false), root);
	memdelete(rtl);

	// Not scrollable: the turn is not the label's (MR15) - the walk continues behind.
	RichTextLabel *shorty = make_rtl(root, false);
	shorty->set_text("one line");
	MessageQueue::get_singleton()->flush();

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(520, 290), true), root));
	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::WHEEL_UP, Point2(520, 290), false), root);
	memdelete(shorty);
}

TEST_CASE("[Kesh][SceneTree][WidgetRichTextLabel] the right button opens the context menu and owns the gesture") {
	Window *root = SceneTree::get_singleton()->get_root();
	RichTextLabel *rtl = make_rtl(root, true);
	rtl->add_text("plain text");
	rtl->set_context_menu_enabled(true);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, Point2(504, 244), true), root)); // the menu is the label's own answer

	bool menu_visible = false;
	for (int i = 0; i < rtl->get_child_count(); i++) {
		PopupMenu *pm = Object::cast_to<PopupMenu>(rtl->get_child(i));
		if (pm != nullptr && pm->is_visible()) {
			menu_visible = true;
		}
	}
	CHECK(menu_visible); // the generated context menu popped at the press point

	for (int i = 0; i < rtl->get_child_count(); i++) {
		PopupMenu *pm = Object::cast_to<PopupMenu>(rtl->get_child(i));
		if (pm != nullptr) {
			pm->hide();
		}
	}
	memdelete(rtl);
}

TEST_CASE("[Kesh][SceneTree][WidgetRichTextLabel] cancel_hold retires the selection hold silently") {
	Window *root = SceneTree::get_singleton()->get_root();
	RichTextLabel *rtl = make_rtl(root, true);
	rtl->push_meta(Variant(9));
	rtl->add_text("click here");
	rtl->get_content_height(); // pull the line caches through validation: _find_click needs shaped text, and nothing draws in headless

	const Point2 text_pos(504, 244);
	const MouseButtonMask held = MouseButtonMask::LEFT;

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, text_pos, true), root));
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(540, 244), Vector2(36, 0), held), root)); // the selection stream is live

	rtl->cancel_hold(); // the exclusive-arrival cancel

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(Point2(560, 244), Vector2(20, 0), held), root)); // the hold is dead: the motion walks on
	CHECK(rtl->get_selected_text().is_empty()); // a canceled hold selects nothing

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, Point2(650, 244), false), root)); // the stray release answers nothing either (off the word: no meta click to answer)

	memdelete(rtl);
}

} // namespace TestKeshWidgetRichTextLabel
