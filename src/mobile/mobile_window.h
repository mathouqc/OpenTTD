/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_window.h Windows made for fingers in the mobile-ui fork: bigger buttons, drag from anywhere, drag off the side to close. */

#ifndef MOBILE_WINDOW_H
#define MOBILE_WINDOW_H

#include "../core/geometry_type.hpp"
enum WidgetType : uint8_t;
#include "../window_type.h"

struct Window;

/** Smallest width and height of a button in the mobile interface, before interface scaling. */
static constexpr int MOBILE_MIN_BUTTON_SIZE = 20;

void MobileEnlargeButton(const Window *w, WidgetType type, Dimension &size);

bool MobileDeferWindowClick(Window *w, int x, int y, int click_count);
EventState MobileHandlePendingClick();
void MobileCancelPendingClick();

bool MobileWindowDraggedOffSide(const Window *w);
void MobileDrawCloseHint(const Window *w);

/* Pure logic, unit tested. */
bool MobileHiddenWidthCloses(int left, int width, int screen_width, int max_needed);
int MobileFingerScrollPosition(int start_position, int finger_moved, int row_height);

/* Upstream functions of window.cpp, which the fork makes non-static. */
void DispatchLeftClickEvent(Window *w, int x, int y, int click_count);
void StartWindowDrag(Window *w);

#endif /* MOBILE_WINDOW_H */
