/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_text_input.h Keyboard of the mobile-ui fork: open it on a tap on a text box, not when one gets focus. */

#ifndef MOBILE_TEXT_INPUT_H
#define MOBILE_TEXT_INPUT_H

bool MobileShouldStartTextInput();
bool MobileEditBoxTapped();
void MobileEditBoxClicked();

#endif /* MOBILE_TEXT_INPUT_H */
