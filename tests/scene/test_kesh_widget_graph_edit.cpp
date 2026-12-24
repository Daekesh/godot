// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_kesh_widget_graph_edit)

#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/message_queue.h"
#include "scene/gui/graph_edit.h"
#include "scene/gui/graph_node.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"

namespace TestKeshWidgetGraphEdit {

// Phase C widget loop (GraphEdit, owner ruling 2026-12-24): the node click selects and owns both edges, the empty
// press arms the box selection and the graph owns that stream, the right button speaks its own popup_request,
// the node drag claims its motion stream, keys keep answering at the door, and hover claims nothing (MR15).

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

// The shared fixture: a 300x200 graph at (500, 240) with one 120x80 node at offset (60, 40).
// The menu panel and minimap are silenced: both are visible by default and their controls sit on the canvas
// (the zoom buttons claimed the test presses before the graph ever heard them - w20 walk evidence).
static GraphEdit *make_graph(Window *p_root, GraphNode **r_node) {
	GraphEdit *graph = memnew(GraphEdit);
	graph->set_show_menu(false);
	graph->set_minimap_enabled(false);
	graph->set_position(Point2(500, 240));
	graph->set_size(Vector2(300, 200));
	p_root->add_child(graph);

	GraphNode *node = memnew(GraphNode);
	node->set_title("kind");
	graph->add_child(node);
	node->set_position_offset(Vector2(60, 40));
	node->set_size(Vector2(120, 80));
	MessageQueue::get_singleton()->flush();
	SceneTree::get_singleton()->process(0); // the layout pass: GraphEdit's resort lands with process, not with the queue flush
	MessageQueue::get_singleton()->flush();

	*r_node = node;
	return graph;
}

TEST_CASE("[Kesh][SceneTree][WidgetGraphEdit] a click on a node selects it and owns both edges") {
	Window *root = SceneTree::get_singleton()->get_root();
	GraphNode *node = nullptr;
	GraphEdit *graph = make_graph(root, &node);

	const Point2 at = node->get_global_position() + Vector2(60, 10);

	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(at), root)); // hover answers nothing and claims nothing (MR15)

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root)); // seating the selection is the graph's own answer
	CHECK(node->is_selected());
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, false), root)); // the release closes the graph's own press: the gesture tail

	memdelete(graph);
}

TEST_CASE("[Kesh][SceneTree][WidgetGraphEdit] the empty press arms the box selection and the graph owns the stream") {
	Window *root = SceneTree::get_singleton()->get_root();
	GraphNode *node = nullptr;
	GraphEdit *graph = make_graph(root, &node);

	const MouseButtonMask held = MouseButtonMask::LEFT;
	const Point2 from(520, 260); // empty canvas, clear of the node

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, from, true), root)); // arming the box selection is the graph's own answer
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(from + Vector2(80, 70), Vector2(80, 70), held), root)); // the box stream belongs to the graph
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, from + Vector2(80, 70), false), root)); // the release ends the graph's own box: the gesture tail
	CHECK_FALSE(Input::get_singleton()->dispatch_routing_pass(mouse_motion(from + Vector2(90, 80), Vector2(10, 10), held), root)); // the ended box claims no more motion

	memdelete(graph);
}

TEST_CASE("[Kesh][SceneTree][WidgetGraphEdit] the right button speaks the graph's own popup_request") {
	Window *root = SceneTree::get_singleton()->get_root();
	GraphNode *node = nullptr;
	GraphEdit *graph = make_graph(root, &node);

	SIGNAL_WATCH(graph, "popup_request");

	const Point2 at(520, 260);
	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, at, true), root)); // the graph speaks its own popup_request: MR15 answer

	Array popups;
	popups.push_back(Array({ Variant(Vector2(20, 20)) })); // the lane delivers the event control-local: the signal speaks local coordinates
	SIGNAL_CHECK("popup_request", popups);

	Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::RIGHT, at, false), root);

	memdelete(graph);
}

TEST_CASE("[Kesh][SceneTree][WidgetGraphEdit] the node drag moves the selected node and claims its stream") {
	Window *root = SceneTree::get_singleton()->get_root();
	GraphNode *node = nullptr;
	GraphEdit *graph = make_graph(root, &node);

	const MouseButtonMask held = MouseButtonMask::LEFT;
	const Point2 at = node->get_global_position() + Vector2(60, 10);

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at, true), root));

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_motion(at + Vector2(50, 0), Vector2(50, 0), held), root)); // the node-drag stream belongs to the graph
	CHECK(node->get_position_offset() != Vector2(60, 40)); // the drag moved the element synchronously

	CHECK(Input::get_singleton()->dispatch_routing_pass(mouse_button(MouseButton::LEFT, at + Vector2(50, 0), false), root)); // the tail retires the drag

	memdelete(graph);
}

TEST_CASE("[Kesh][SceneTree][WidgetGraphEdit] keys still answer at the door") {
	Window *root = SceneTree::get_singleton()->get_root();
	GraphNode *node = nullptr;
	GraphEdit *graph = make_graph(root, &node);
	graph->grab_focus();
	MessageQueue::get_singleton()->flush();

	const List<Ref<InputEvent>> *copy_events = InputMap::get_singleton()->action_get_events("ui_copy"); // the action's own binding is the key it speaks (SEND_GUI_ACTION idiom): builtins are physical references whose bare-code event cannot be hand-stamped
	REQUIRE(copy_events != nullptr);
	REQUIRE(!copy_events->is_empty());
	Ref<InputEventKey> copy = copy_events->front()->get()->duplicate();
	copy->set_pressed(true);
	CHECK(Input::get_singleton()->dispatch_routing_pass(copy, root)); // the graph verb is the door's, before and after conversion

	memdelete(graph);
}

} // namespace TestKeshWidgetGraphEdit
