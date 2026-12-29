/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_selection_gui.h Selection bar of the mobile-ui fork: the vehicle, station or town selected on the map, and its actions. */

#ifndef MOBILE_SELECTION_GUI_H
#define MOBILE_SELECTION_GUI_H

#include "../gfx_type.h"
#include "../station_type.h"
#include "../tile_type.h"
#include "../town_type.h"
#include "../vehicle_type.h"
#include "../viewport_type.h"

struct MobileActionTarget;

void MobileSelect(const MobileActionTarget &target);
void MobileSelectVehicle(const Vehicle *v);
void MobileSelectStation(StationID station);
void MobileSelectTown(TownID town);
bool MobileClickTile(TileIndex tile);
void MobileClearSelection();
void MobileStationDeleted(const Station *st);
void MobileTownDeleted(const Town *t);
void MobileEmptyMapPressed();
void MobileCancelEmptyMapTap();
const MobileActionTarget *GetMobileSelection();
VehicleID GetMobileSelectedVehicle();
void MobileDrawSelectionHighlight(const Viewport &vp, DrawPixelInfo dp, int x, int y);

#endif /* MOBILE_SELECTION_GUI_H */
