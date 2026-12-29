/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_text_scale.h Text size setting of the mobile-ui fork: scales text separately from the interface size. */

#ifndef MOBILE_TEXT_SCALE_H
#define MOBILE_TEXT_SCALE_H

uint MobileScaleFontSize(uint size);
void MobileTextScaleChanged();

#endif /* MOBILE_TEXT_SCALE_H */
