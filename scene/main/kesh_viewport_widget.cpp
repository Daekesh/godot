/**************************************************************************/
/*  kesh_viewport_widget.cpp                                              */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "scene/main/kesh_viewport_widget.h"

#include "core/input/input_event.h"
#include "core/object/class_db.h"
#include "scene/main/viewport.h"

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: Viewport-Widget base and world-view widget implementation (round #7, R53)
KeshViewportWidget::KeshViewportWidget() {
	set_focus_mode(FOCUS_ALL); // the Focus Path descends through the focused widget: a world-view container is focusable by law (R52)
}

void KeshViewportWidget::set_held_viewport(Viewport *p_viewport) {
	held_viewport_id = (p_viewport != nullptr) ? p_viewport->get_instance_id() : ObjectID();
	kesh_sync_held_size();
}

Viewport *KeshViewportWidget::get_held_viewport() const {
	return ObjectDB::get_instance<Viewport>(held_viewport_id);
}

void KeshViewportWidget::set_input_pass_through(bool p_input_pass_through) {
	input_pass_through = p_input_pass_through;
}

bool KeshViewportWidget::is_input_pass_through() const {
	return input_pass_through;
}

bool KeshViewportWidget::kesh_hand_ui_focus_input(const Ref<InputEvent> &p_event) {
	if (!is_visible_in_tree() || !is_enabled()) {
		return false; // a sleeping widget's world view is no chain: the parent's remaining lanes hear as if the widget stood nowhere
	}
	Viewport *held = get_held_viewport();
	if (held == nullptr) {
		return false; // no world view, no hand-off
	}
	const bool claimed = held->kesh_focus_path(p_event); // the held chain's own gates (UIInputMode, descent law) decide within
	if (!claimed && !input_pass_through) {
		return true; // the widget is a boundary: what its world view refused does not leak back to the parent's lanes
	}
	return claimed;
}

void KeshViewportWidget::kesh_sync_held_size() {
	// The transform's base duty: the held world view's size follows the widget's
	// layout. A held Window sizes itself (its canvas IS its Viewport-ness), and a
	// Control's own canvas needs no sync - only the widget-owned world view does.
	SubViewport *sub = Object::cast_to<SubViewport>(get_held_viewport());
	if (sub != nullptr) {
		const Vector2i current = sub->get_size();
		const Vector2i size(MAX((int) get_size().x, 1), MAX((int) get_size().y, 1));
		if (current != size) {
			sub->set_size(size);
		}
	}
}

void KeshViewportWidget::_notification(int p_notification) {
	switch (p_notification) {
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_RESIZED:
			kesh_sync_held_size();
			break;
	}
}

void KeshViewportWidget::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_held_viewport", "viewport"), &KeshViewportWidget::set_held_viewport);
	ClassDB::bind_method(D_METHOD("get_held_viewport"), &KeshViewportWidget::get_held_viewport);
	ClassDB::bind_method(D_METHOD("set_input_pass_through", "enabled"), &KeshViewportWidget::set_input_pass_through);
	ClassDB::bind_method(D_METHOD("is_input_pass_through"), &KeshViewportWidget::is_input_pass_through);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "held_viewport", PROPERTY_HINT_NODE_TYPE, "Viewport"), "set_held_viewport", "get_held_viewport");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "input_pass_through"), "set_input_pass_through", "is_input_pass_through");
}

void KeshViewWidget::_notification(int p_notification) {
	if (p_notification == NOTIFICATION_DRAW) {
		SubViewport *sub = Object::cast_to<SubViewport>(get_held_viewport());
		if (sub != nullptr) {
			const Ref<Texture2D> texture = sub->get_texture();
			if (texture.is_valid()) {
				draw_texture_rect(texture, Rect2(Point2(), get_size()), false);
			}
		}
	}
}

void KeshViewWidget::_bind_methods() {
}
// @KESH_CHANGE - END
