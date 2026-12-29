/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_action.h Actions of the mobile-ui fork.
 *
 * An action is one thing the player can do to something on the map, such as
 * cloning a vehicle or borrowing the maximum loan. Each action has a name, an
 * icon, a check whether it can be used now, and the existing command it runs.
 * The mobile interface shows actions as visible buttons, so that nothing needs
 * Ctrl-click or a buried menu. Actions only post the same commands as the
 * original interface, so saves and multiplayer are unaffected.
 */

#ifndef MOBILE_ACTION_H
#define MOBILE_ACTION_H

#include "../economy_type.h"
#include "../gfx_type.h"
#include "../station_type.h"
#include "../strings_type.h"
#include "../town_type.h"
#include "../vehicle_type.h"

/** What an action works on. */
enum class MobileActionTargetType : uint8_t {
	Company, ///< The local company; the target needs no ID.
	Vehicle, ///< A vehicle, given by the ID of its front.
	Station, ///< A station (not a waypoint).
	Town, ///< A town.
};

/** The thing an action works on. */
struct MobileActionTarget {
	MobileActionTargetType type = MobileActionTargetType::Company; ///< Kind of target.
	VehicleID vehicle = VehicleID::Invalid(); ///< Vehicle, for MobileActionTargetType::Vehicle.
	StationID station = StationID::Invalid(); ///< Station, for MobileActionTargetType::Station.
	TownID town = TownID::Invalid(); ///< Town, for MobileActionTargetType::Town.

	/** @return Target for the local company. */
	static MobileActionTarget Company() { return {}; }
	/**
	 * @param vehicle Front of the vehicle.
	 * @return Target for a vehicle.
	 */
	static MobileActionTarget Vehicle(VehicleID vehicle) { return {.type = MobileActionTargetType::Vehicle, .vehicle = vehicle}; }
	/**
	 * @param station Station.
	 * @return Target for a station.
	 */
	static MobileActionTarget Station(StationID station) { return {.type = MobileActionTargetType::Station, .station = station}; }
	/**
	 * @param town Town.
	 * @return Target for a town.
	 */
	static MobileActionTarget Town(TownID town) { return {.type = MobileActionTargetType::Town, .town = town}; }

	/**
	 * Whether two targets are the same.
	 * @param other The other target.
	 * @return Whether they are.
	 */
	bool operator==(const MobileActionTarget &other) const = default;
};

/** All actions. The order is the order they are shown in. */
enum class MobileActionID : uint8_t {
	VehicleStartStop, ///< Start or stop a vehicle.
	VehicleGoToDepot, ///< Send a vehicle to a depot and stop there.
	VehicleServiceAtDepot, ///< Send a vehicle to a depot for servicing only (was Ctrl-click "send to depot").
	VehicleClone, ///< Buy a copy of a vehicle, with its own copy of the orders.
	VehicleCloneShared, ///< Buy a copy of a vehicle that shares its orders (was Ctrl-click "clone").
	VehicleTurnAround, ///< Turn a train or road vehicle around.
	VehicleSkipOrder, ///< Skip to the vehicle's next order.
	VehicleFullLoad, ///< Toggle "full load any cargo" on the vehicle's next station order (the order window's "Full load" button).
	StationCatchment, ///< Show or hide the station's catchment area on the map.
	StationTrains, ///< Open the list of trains that stop at the station.
	StationRoadVehicles, ///< Open the list of road vehicles that stop at the station.
	StationShips, ///< Open the list of ships that stop at the station.
	StationAircraft, ///< Open the list of aircraft that stop at the station.
	StationCloseAirport, ///< Close or reopen the station's airport.
	TownCatchment, ///< Show or hide which houses of the town are near a station.
	TownAdvertiseSmall, ///< Small advertising campaign (local authority).
	TownAdvertiseMedium, ///< Medium advertising campaign (local authority).
	TownAdvertiseLarge, ///< Large advertising campaign (local authority).
	TownRoadRebuild, ///< Fund local road reconstruction (local authority).
	TownBuildStatue, ///< Build a statue of the company owner (local authority).
	TownFundBuildings, ///< Fund new buildings (local authority).
	TownBuyRights, ///< Buy exclusive transport rights (local authority).
	TownBribe, ///< Bribe the local authority.
	CompanyBorrowMax, ///< Borrow as much as possible (was Ctrl-click "borrow").
	CompanyRepayMax, ///< Repay as much of the loan as the money allows (was Ctrl-click "repay").
	End, ///< End marker.
};

/** One action. */
struct MobileAction {
	MobileActionID id; ///< Identity, also its place in the list.
	std::string_view name; ///< Stable name, used by the console command.
	MobileActionTargetType target_type; ///< What the action works on.
	StringID label; ///< Short text for a button.
	SpriteID (*icon)(const MobileActionTarget &target); ///< Optional (nullptr): icon for a button; can depend on the target, e.g. the vehicle type. Without one, the button shows only its label.
	bool (*is_available)(const MobileActionTarget &target); ///< Whether the action can be used on the target now, as the original button would be enabled.
	bool (*is_active)(const MobileActionTarget &target); ///< Optional (nullptr): whether a toggle is on, so a button shows pressed and a click turns it off, as the original button is lowered.
	bool (*execute)(const MobileActionTarget &target); ///< Posts the command, or opens a window; returns whether it succeeded (in multiplayer: whether the local test run did). Call it through ExecuteMobileAction, which checks availability first.
	bool (*is_shown)(const MobileActionTarget &target) = nullptr; ///< Optional (nullptr: always): whether a button is shown at all for the target, e.g. "Close airport" only for stations with an airport. Hidden actions are also unavailable.
	Money (*cost)(const MobileActionTarget &target) = nullptr; ///< Optional (nullptr): what the action costs, written on its button.

	/**
	 * Whether this action can be used on the target now.
	 * @param target Target to check.
	 * @return true if the target has the right type and the action is enabled for it.
	 */
	bool IsAvailable(const MobileActionTarget &target) const
	{
		return this->IsShown(target) && this->is_available(target);
	}

	/**
	 * Whether this action has a button for the target.
	 * @param target Target to check.
	 * @return true if the target has the right type and the action applies to it.
	 */
	bool IsShown(const MobileActionTarget &target) const
	{
		return target.type == this->target_type && (this->is_shown == nullptr || this->is_shown(target));
	}

	/**
	 * Whether this action is a toggle that is on for the target now.
	 * @param target Target to check.
	 * @return true if the action is available and on; clicking it then turns it off.
	 */
	bool IsActive(const MobileActionTarget &target) const
	{
		return this->is_active != nullptr && this->IsAvailable(target) && this->is_active(target);
	}
};

std::span<const MobileAction> GetMobileActions();
const MobileAction &GetMobileAction(MobileActionID id);
const MobileAction *FindMobileAction(std::string_view name);
std::vector<const MobileAction *> GetAvailableMobileActions(const MobileActionTarget &target);
bool ExecuteMobileAction(MobileActionID id, const MobileActionTarget &target);

#endif /* MOBILE_ACTION_H */
