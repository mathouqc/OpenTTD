/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_window.h Windows made for fingers in the mobile-ui fork: bigger buttons. */

#ifndef MOBILE_WINDOW_H
#define MOBILE_WINDOW_H

#include "../core/geometry_type.hpp"
enum WidgetType : uint8_t;

struct Window;

/** Smallest width and height of a button in the mobile interface, before interface scaling. */
static constexpr int MOBILE_MIN_BUTTON_SIZE = 20;

void MobileEnlargeButton(const Window *w, WidgetType type, Dimension &size);

#endif /* MOBILE_WINDOW_H */
