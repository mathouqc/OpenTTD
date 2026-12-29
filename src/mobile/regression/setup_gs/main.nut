/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/*
 * mobile-ui fork: on a new map, builds for company 0 a road depot, two
 * drive-through bus stops in the biggest town and two buses with an order to
 * each stop. One runs; the other stays stopped in the depot. Then an
 * airport out of town, for the airport actions. Only used to make the test save.
 */

class MobileActionsSetup extends GSController {
	function Start();
}

/** Straight road tiles of company-neutral town road: connected on two opposite sides and nowhere else. */
function IsStraightRoad(tile)
{
	if (!GSRoad.IsRoadTile(tile) || GSRoad.IsRoadStationTile(tile) || GSRoad.IsRoadDepotTile(tile)) return null;
	if (GSTile.GetSlope(tile) != GSTile.SLOPE_FLAT) return null;
	local x = GSMap.GetTileIndex(1, 0);
	local y = GSMap.GetTileIndex(0, 1);
	local cx = GSRoad.AreRoadTilesConnected(tile, tile + x) && GSRoad.AreRoadTilesConnected(tile, tile - x);
	local cy = GSRoad.AreRoadTilesConnected(tile, tile + y) && GSRoad.AreRoadTilesConnected(tile, tile - y);
	local sx = GSRoad.AreRoadTilesConnected(tile, tile + x) || GSRoad.AreRoadTilesConnected(tile, tile - x);
	local sy = GSRoad.AreRoadTilesConnected(tile, tile + y) || GSRoad.AreRoadTilesConnected(tile, tile - y);
	if (cx && !sy) return tile + x;
	if (cy && !sx) return tile + y;
	return null;
}

function MobileActionsSetup::Start()
{
	/* The player's company is made shortly after the game starts. */
	for (local i = 0; i < 100 && GSCompany.ResolveCompanyID(0) == GSCompany.COMPANY_INVALID; i++) this.Sleep(1);
	local mode = GSCompanyMode(0);
	GSRoad.SetCurrentRoadType(GSRoad.ROADTYPE_ROAD);

	local towns = GSTownList();
	towns.Valuate(GSTown.GetPopulation);
	towns.Sort(GSList.SORT_BY_VALUE, GSList.SORT_DESCENDING);
	local centre = GSTown.GetLocation(towns.Begin());

	/* Road tiles near the centre, nearest first. */
	local tiles = GSTileList();
	tiles.AddRectangle(centre - GSMap.GetTileIndex(10, 10), centre + GSMap.GetTileIndex(10, 10));
	tiles.Valuate(GSMap.DistanceManhattan, centre);
	tiles.Sort(GSList.SORT_BY_VALUE, GSList.SORT_ASCENDING);

	local stops = [];
	local depot = null;
	foreach (tile, _ in tiles) {
		if (stops.len() < 2) {
			local front = IsStraightRoad(tile);
			if (front != null && (stops.len() == 0 || GSMap.DistanceManhattan(tile, stops[0]) >= 6)) {
				if (GSRoad.BuildDriveThroughRoadStation(tile, front, GSRoad.ROADVEHTYPE_BUS, GSStation.STATION_NEW)) stops.append(tile);
			}
		}
		if (depot == null && GSRoad.IsRoadTile(tile) && !GSRoad.IsRoadStationTile(tile)) {
			foreach (d in [GSMap.GetTileIndex(1, 0), GSMap.GetTileIndex(-1, 0), GSMap.GetTileIndex(0, 1), GSMap.GetTileIndex(0, -1)]) {
				local spot = tile + d;
				if (GSTile.IsBuildable(spot) && GSTile.GetSlope(spot) == GSTile.SLOPE_FLAT && GSRoad.BuildRoadDepot(spot, tile)) {
					GSRoad.BuildRoad(spot, tile);
					depot = spot;
					break;
				}
			}
		}
		if (stops.len() == 2 && depot != null) break;
	}
	if (stops.len() < 2 || depot == null) {
		GSLog.Error("MobileActionsSetup: could not find room for the bus line (stops " + stops.len() + ", depot " + depot + ", last error " + GSError.GetLastErrorString() + ").");
		return;
	}

	local engines = GSEngineList(GSVehicle.VT_ROAD);
	engines.Valuate(GSEngine.IsBuildable);
	engines.KeepValue(1);
	local bus = null;
	foreach (engine, _ in engines) {
		if (GSCargo.HasCargoClass(GSEngine.GetCargoType(engine), GSCargo.CC_PASSENGERS)) {
			bus = engine;
			break;
		}
	}
	local v = GSVehicle.BuildVehicle(depot, bus);
	GSOrder.AppendOrder(v, stops[0], GSOrder.OF_NONE);
	GSOrder.AppendOrder(v, stops[1], GSOrder.OF_NONE);
	GSVehicle.StartStopVehicle(v);
	/* A second bus with the same orders stays stopped in the depot, as vehicles can only be cloned there. */
	local parked = GSVehicle.BuildVehicle(depot, bus);
	GSOrder.AppendOrder(parked, stops[0], GSOrder.OF_NONE);
	GSOrder.AppendOrder(parked, stops[1], GSOrder.OF_NONE);
	GSLog.Info("MobileActionsSetup: bus " + v + " runs between " + stops[0] + " and " + stops[1] + ", bus " + parked + " waits in depot " + depot);

	/* An airport out of town (the small one expires in 1959, before the game starts), built last so the bus line keeps its station and vehicle IDs. */
	local land = GSTileList();
	local cx = GSMap.GetTileX(centre);
	local cy = GSMap.GetTileY(centre);
	local last = GSMap.GetMapSizeX() - 2;
	land.AddRectangle(GSMap.GetTileIndex(cx > 21 ? cx - 20 : 1, cy > 21 ? cy - 20 : 1),
			GSMap.GetTileIndex(cx + 20 < last ? cx + 20 : last, cy + 20 < last ? cy + 20 : last));
	land.Valuate(GSMap.DistanceManhattan, centre);
	land.KeepAboveValue(8);
	land.Sort(GSList.SORT_BY_VALUE, GSList.SORT_ASCENDING);
	local airport = null;
	foreach (type in [GSAirport.AT_SMALL, GSAirport.AT_LARGE]) {
		if (airport != null || !GSAirport.IsValidAirportType(type)) continue;
		foreach (tile, _ in land) {
			if (GSAirport.BuildAirport(tile, type, GSStation.STATION_NEW)) {
				airport = tile;
				break;
			}
		}
	}
	if (airport == null) {
		GSLog.Error("MobileActionsSetup: could not find room for the airport (last error " + GSError.GetLastErrorString() + ").");
		return;
	}
	GSLog.Info("MobileActionsSetup: airport at " + airport);

	while (true) this.Sleep(1000);
}
