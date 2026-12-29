/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_text_input.cpp Keyboard of the mobile-ui fork.
 *
 * Many windows give their text box focus as soon as they open, and the video driver then starts
 * text input, which on a phone opens the on-screen keyboard over the window. With the mobile
 * interface on, text input only starts when the player taps a text box; tapping it again opens
 * the keyboard again after it was dismissed. The console keeps the original behaviour, since it
 * has no text box to tap.
 */

#include "../stdafx.h"
#include "mobile_text_input.h"
#include "../settings_type.h"
#include "../video/video_driver.hpp"
#include "../window_func.h"

#include "../safeguards.h"

static bool _edit_box_clicked = false; ///< Whether a text box is being tapped, so its focus should open the keyboard.

/**
 * Whether the video driver should start text input (open the keyboard) now that a text box has focus.
 * @return False in the mobile interface unless the player tapped a text box or the console is open.
 */
bool MobileShouldStartTextInput()
{
	return !_settings_client.gui.mobile_ui || _edit_box_clicked || FocusedWindowIsConsole();
}

/**
 * Whether the current focus call comes from a tap on a text box. Then the keyboard must be shown
 * even if text input is still active, because the player may have dismissed the keyboard without
 * the text box losing focus.
 * @return True while a tapped text box asks for the keyboard.
 */
bool MobileEditBoxTapped()
{
	return _edit_box_clicked;
}

/** A text box was tapped: start text input, even if the box already had focus. */
void MobileEditBoxClicked()
{
	if (!_settings_client.gui.mobile_ui) return;
	_edit_box_clicked = true;
	VideoDriver::GetInstance()->EditBoxGainedFocus();
	_edit_box_clicked = false;
}
