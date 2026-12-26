/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_window.cpp Windows made for fingers in the mobile-ui fork.
 *
 * With the mobile interface on, in windows that have a title bar:
 * - Buttons are at least #MOBILE_MIN_BUTTON_SIZE wide and tall, so a finger hits them.
 *
 * Inspired by pelya's Android port of OpenTTD.
 */

#include "../stdafx.h"
#include "mobile_window.h"
#include "../window_gui.h"
#include "../settings_type.h"
#include "../zoom_func.h"

#include "../safeguards.h"

/**
 * Whether a window has a widget of a type.
 * @param w The window.
 * @param type The widget type.
 * @return Whether one is shown.
 */
static bool HasWidgetOfType(const Window *w, WidgetType type)
{
	return w->nested_root != nullptr && w->nested_root->GetWidgetOfType(type) != nullptr;
}

/**
 * Whether a window gets the finger handling: one that can be moved by its title bar.
 * The on-screen keyboard is left out: its keys must act on the press, as they are typed fast.
 * @param w The window.
 * @return Whether its buttons are enlarged and act on release.
 */
static bool IsFingerWindow(const Window *w)
{
	if (!_settings_client.gui.mobile_ui) return false;
	if (w->window_class == WindowClass::OnScreenKeyboard) return false;
	return HasWidgetOfType(w, WWT_CAPTION);
}

/**
 * Enlarge a button so a finger can hit it. Called when a window is laid out.
 * @param w Window of the button.
 * @param type Type of the widget.
 * @param[in,out] size Smallest size of the widget; a hidden widget (size 0) stays hidden.
 */
void MobileEnlargeButton(const Window *w, WidgetType type, Dimension &size)
{
	if (size.width == 0 || size.height == 0 || !IsFingerWindow(w)) return;

	uint min_size = ScaleGUITrad(MOBILE_MIN_BUTTON_SIZE);
	switch (type) {
		case WWT_IMGBTN:
		case WWT_IMGBTN_2:
		case WWT_ARROWBTN:
		case WWT_TEXTBTN:
		case WWT_TEXTBTN_2:
		case WWT_BOOLBTN:
		case WWT_IMGTEXTBTN:
		case WWT_PUSHTXTBTN:
		case WWT_PUSHIMGBTN:
		case WWT_PUSHARROWBTN:
		case WWT_DROPDOWN:
		case NWID_BUTTON_DROPDOWN:
		case NWID_PUSHBUTTON_DROPDOWN:
		case WWT_CLOSEBOX:
		case WWT_STICKYBOX:
		case WWT_SHADEBOX:
		case WWT_DEFSIZEBOX:
		case WWT_DEBUGBOX:
		case WWT_RESIZEBOX:
			size.width = std::max(size.width, min_size);
			size.height = std::max(size.height, min_size);
			break;

		case WWT_EDITBOX:
		case WWT_CAPTION:
			size.height = std::max(size.height, min_size);
			break;

		default:
			break;
	}
}
