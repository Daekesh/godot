/**************************************************************************/
/*  kesh_window_widget.cpp                                                */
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

#include "scene/main/kesh_window_widget.h"

#include "scene/main/window.h"

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: the Window Widget implementation (round #7, R53)
KeshWindowWidget *KeshWindowWidget::find_for(Window *p_window) {
	if (p_window == nullptr) {
		return nullptr;
	}
	// The root is a direct child by construction; child Windows are skipped -
	// their own widgets answer their own dispatches through this same finder.
	for (int i = 0; i < p_window->get_child_count(); i++) {
		Node *child = p_window->get_child(i);
		if (Object::cast_to<Window>(child) != nullptr) {
			continue;
		}
		KeshWindowWidget *widget = Object::cast_to<KeshWindowWidget>(child);
		if (widget != nullptr && widget->get_held_viewport() == p_window) {
			return widget;
		}
	}
	return nullptr;
}

void KeshWindowWidget::_bind_methods() {
}
// @KESH_CHANGE - END
// The hand-off needs no override: the base answers the held Viewport's focus
// path, and for this widget the held Viewport IS the Window - its canvas is the
// chain's root (spec, Topology). It draws nothing into itself: Control draws
// nothing by default, and the base's size sync answers only world views.
