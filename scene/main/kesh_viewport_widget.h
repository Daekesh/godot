/**************************************************************************/
/*  kesh_viewport_widget.h                                                */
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

#pragma once

#include "scene/gui/control.h"

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: Viewport-Widget law (round #7, R53) - below a Window the tree is widgets, a world-view Viewport exists only widget-owned; the base owns the shared ui-focus hand-off, the transform and the pass-through gate
class KeshViewportWidget : public Control {
	GDCLASS(KeshViewportWidget, Control);

	ObjectID held_viewport_id; // weak per the registration law: the held Viewport is owned by the tree, never by this widget
	bool input_pass_through = true;

protected:
	static void _bind_methods();
	void _notification(int p_notification);

public:
	KeshViewportWidget();

	void set_held_viewport(Viewport *p_viewport);
	Viewport *get_held_viewport() const; // null while no Viewport is held or the held one is gone

	void set_input_pass_through(bool p_input_pass_through);
	bool is_input_pass_through() const;

	// The ui-focus hand-off: the parent Focus Path hands the raw event to the held
	// Viewport's own focus path (its UIInputMode gates inside). True = the held
	// chain consumed, or this widget is a boundary and what it held refused
	// (input_pass_through false); refusal with the gate open leaks onward by law.
	virtual bool kesh_hand_ui_focus_input(const Ref<InputEvent> &p_event);

	// The transform's seat: where this widget's canvas places the held Viewport.
	// The base keeps the held world view's size in step with the widget; the
	// mouse-coordinate transform rides the deferred mouse lane (ruling).
	virtual void kesh_sync_held_size();
};

// The world-view widget (round #7, R53): fresh over Control, NOT over
// SubViewportContainer - the upstream container stays untouched as the legacy
// sibling. It answers its held SubViewport: size in step, texture drawn.
class KeshViewWidget : public KeshViewportWidget {
	GDCLASS(KeshViewWidget, KeshViewportWidget);

protected:
	static void _bind_methods();
	void _notification(int p_notification);
};
// @KESH_CHANGE - END
