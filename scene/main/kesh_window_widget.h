/**************************************************************************/
/*  kesh_window_widget.h                                                  */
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

#include "scene/main/kesh_viewport_widget.h"

class Window;

// @KESH_CHANGE [IMPROVEMENT] [Feature: input system] #Input - BEGIN: the Window Widget (round #7, R53) - the rendering side's root: it answers its own canvas as its held Viewport (the Window's canvas IS its Viewport-ness) and renders nothing into itself
class KeshWindowWidget : public KeshViewportWidget {
	GDCLASS(KeshWindowWidget, KeshViewportWidget);

protected:
	static void _bind_methods();

public:
	// The focus path's finder (R53): the dispatcher locates the widget holding the
	// provided Window by a linear scan of the Window's direct children - the
	// Window Widget is the rendering side's root, and the widget count is never
	// large; a map would be slower. Null = no widget seated yet: the Window's
	// canvas answers as the chain's root, which is the same chain.
	static KeshWindowWidget *find_for(Window *p_window);
};
// @KESH_CHANGE - END
