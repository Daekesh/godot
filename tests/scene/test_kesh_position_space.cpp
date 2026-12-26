// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_position_space)

#include "core/object/message_queue.h"
#include "scene/gui/button.h"
#include "scene/gui/control.h"
#include "scene/gui/popup.h"
#include "scene/gui/subviewport_container.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

namespace TestKeshPositionSpace {

// The position contract: three axes (screen / viewport / local), mirrored legs, viewport space per
// tower. The witnesses make the chains non-identity - embed offset, container shrink - so a
// retired or reordered leg shows up as a failed round-trip, not a tautology.

static bool same_point(const Vector2 &p_a, const Vector2 &p_b) {
	return (p_a - p_b).length() < 0.01;
}

TEST_CASE("[Kesh][SceneTree][PositionSpace] the root tower round-trips screen and viewport") {
	Window *root = SceneTree::get_singleton()->get_root();

	const Point2 screen(37, 91);
	CHECK(same_point(root->xform_position_viewport_to_screen(root->xform_position_screen_to_viewport(screen)), screen));

	const Point2 viewport(140, 220);
	CHECK(same_point(root->xform_position_screen_to_viewport(root->xform_position_viewport_to_screen(viewport)), viewport));
}

TEST_CASE("[Kesh][SceneTree][PositionSpace] an embedded Window converts through the chain") {
	Window *root = SceneTree::get_singleton()->get_root();

	Popup *front = memnew(Popup);
	root->add_child(front);
	front->set_size(Vector2i(50, 50));
	front->popup();
	front->set_position(Vector2i(30, 40)); // placed after popup(): the tower's screen legs must carry it
	MessageQueue::get_singleton()->flush();

	const Point2 offset(5, 5);
	const Point2 through_screen = root->xform_position_screen_to_viewport(front->xform_position_viewport_to_screen(offset));
	CHECK(same_point(through_screen, Point2(35, 45))); // the embed offset survives the screen hop

	Button *nested = memnew(Button);
	front->add_child(nested);
	nested->set_position(Vector2(10, 12));
	nested->set_size(Vector2(50, 20));

	const Point2 local(15, 6);
	CHECK(same_point(nested->xform_position_viewport_to_local(nested->xform_position_local_to_viewport(local)), local));
	CHECK(same_point(nested->xform_position_screen_to_local(nested->xform_position_local_to_screen(local)), local));

	memdelete(front);
}

TEST_CASE("[Kesh][SceneTree][PositionSpace] the SubViewport chain round-trips through the shrink") {
	Window *root = SceneTree::get_singleton()->get_root();

	SubViewportContainer *holder = memnew(SubViewportContainer);
	root->add_child(holder);
	holder->set_position(Vector2(20, 30));
	holder->set_size(Vector2(200, 200));
	holder->set_stretch(true);
	holder->set_stretch_shrink(2);

	SubViewport *tower = memnew(SubViewport);
	tower->set_size(Vector2i(100, 100));
	holder->add_child(tower);
	MessageQueue::get_singleton()->flush(); // the container's sort lands; the chain reads live, the flush is for tidiness

	const Point2 through_screen = root->xform_position_screen_to_viewport(tower->xform_position_viewport_to_screen(Point2(10, 10)));
	CHECK(same_point(through_screen, Point2(40, 50))); // shrink 2 scales the sub-tower, the offset places it

	Button *deep = memnew(Button);
	tower->add_child(deep);
	deep->set_position(Vector2(8, 6));
	deep->set_size(Vector2(30, 10));

	const Point2 local(4, 3);
	CHECK(same_point(deep->xform_position_screen_to_local(deep->xform_position_local_to_screen(local)), local));

	memdelete(holder);
}

TEST_CASE("[Kesh][SceneTree][PositionLegs] the direct legs answer as the contract composes") {
	Window *root = SceneTree::get_singleton()->get_root();

	Control *shell = memnew(Control);
	root->add_child(shell);
	shell->set_position(Vector2(12, 24));

	Button *knob = memnew(Button);
	shell->add_child(knob);
	knob->set_position(Vector2(7, 9));
	knob->set_size(Vector2(40, 16));

	const Point2 local(3, 21);
	CHECK(same_point(knob->xform_position_viewport_to_local(knob->xform_position_local_to_viewport(local)), local));
	CHECK(same_point(knob->xform_position_screen_to_local(knob->xform_position_local_to_screen(local)), local));

	const Point2 screen = knob->xform_position_local_to_screen(local);
	const Point2 composed = root->xform_position_viewport_to_screen(knob->xform_position_local_to_viewport(local));
	CHECK(same_point(screen, composed)); // the screen leg is the composition, by law

	memdelete(shell);
}

} // namespace TestKeshPositionSpace
