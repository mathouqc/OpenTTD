/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_action.cpp Actions of the mobile-ui fork.
 *
 * Each action posts exactly the command the original interface posts for the
 * same click, with the same arguments, error message and callback. The source
 * of each is noted next to it, so they can be compared after upstream merges.
 */

#include "../stdafx.h"
#include "mobile_action.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../depot_cmd.h"
#include "../misc_cmd.h"
#include "../order_cmd.h"
#include "../roadveh_cmd.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../town.h"
#include "../town_cmd.h"
#include "../train_cmd.h"
#include "../vehicle_base.h"
#include "../vehicle_cmd.h"
#include "../vehicle_func.h"
#include "../vehicle_gui.h"
#include "../viewport_func.h"
#include "../table/sprites.h"
#include "../table/strings.h"

#include "../safeguards.h"

/**
 * Get the vehicle of a target, if the local company may control it.
 * @param target Target of an action.
 * @return Front of the vehicle, or nullptr if there is none or it is not the local company's.
 */
static const Vehicle *GetOwnVehicle(const MobileActionTarget &target)
{
	if (target.type != MobileActionTargetType::Vehicle) return nullptr;
	const Vehicle *v = Vehicle::GetIfValid(target.vehicle);
	if (v == nullptr || !v->IsPrimaryVehicle() || v->owner != _local_company) return nullptr;
	return v;
}

/**
 * Get the local company, for company actions.
 * @return The local company, or nullptr when spectating or outside a game.
 */
static const Company *GetOwnCompany()
{
	return Company::GetIfValid(_local_company);
}

/**
 * Get an icon by vehicle type.
 * @param target Vehicle target.
 * @param sprites Icon for a train, road vehicle, ship and aircraft, in that order.
 * @return The icon for the target's vehicle type, or the train's when there is no vehicle.
 */
static SpriteID IconByVehicleType(const MobileActionTarget &target, const std::array<SpriteID, 4> &sprites)
{
	const Vehicle *v = Vehicle::GetIfValid(target.vehicle);
	/* Only primary vehicles are trains, road vehicles, ships or aircraft; effects and disasters are not. */
	return sprites[v == nullptr || !v->IsPrimaryVehicle() ? 0 : to_underlying(v->type)];
}

/**
 * Availability of vehicle actions the original vehicle window shows only while
 * the vehicle is not stopped in a depot (VehicleViewWindow::UpdatePlanes).
 * @param target Target to check.
 * @return Whether the target is a vehicle of the local company, not stopped in a depot.
 */
static bool OwnVehicleOutsideDepotAvailable(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && !v->IsStoppedInDepot();
}

/**
 * Availability of vehicle actions the original vehicle window shows only while
 * the vehicle is stopped in a depot (VehicleViewWindow::UpdatePlanes).
 * @param target Target to check.
 * @return Whether the target is a vehicle of the local company, stopped in a depot.
 */
static bool OwnVehicleInDepotAvailable(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->IsStoppedInDepot();
}

/**
 * Get the order a vehicle is heading for, if it is a station order whose
 * loading can be changed.
 * @param v Vehicle.
 * @return The order, or nullptr.
 */
static const Order *GetCurrentStationOrder(const Vehicle *v)
{
	if (v->GetNumOrders() == 0) return nullptr;
	const Order *order = v->GetOrder(v->cur_real_order_index);
	if (order == nullptr || !order->IsType(OT_GOTO_STATION)) return nullptr;
	/* CmdModifyOrder refuses to change loading at a station the vehicle only passes through. */
	if (order->GetNonStopType().Test(OrderNonStopFlag::GoVia)) return nullptr;
	return order;
}

/* Vehicle start/stop: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_START_STOP. */

/**
 * Icon of the "Start/stop" action.
 * @param target Target.
 * @return The icon.
 */
static SpriteID StartStopIcon(const MobileActionTarget &target)
{
	const Vehicle *v = Vehicle::GetIfValid(target.vehicle);
	return (v != nullptr && v->vehstatus.Test(VehState::Stopped)) ? SPR_FLAG_VEH_STOPPED : SPR_FLAG_VEH_RUNNING;
}

/**
 * Do the "Start/stop" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool StartStopExecute(const MobileActionTarget &target)
{
	/* Same command as StartStopVehicle(v, false), posted here to get its result. */
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::StartStopVehicle>::Post(STR_ERROR_CAN_T_STOP_START_TRAIN + to_underlying(v->type), v->tile, v->index, false);
}

/* Send to depot: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_GOTO_DEPOT; Ctrl for service only. */

/**
 * Icon of the "Go to depot" and "Service at depot" actions.
 * @param target Target.
 * @return The icon.
 */
static SpriteID DepotIcon(const MobileActionTarget &target)
{
	return IconByVehicleType(target, {SPR_SEND_TRAIN_TODEPOT, SPR_SEND_ROADVEH_TODEPOT, SPR_SEND_SHIP_TODEPOT, SPR_SEND_AIRCRAFT_TODEPOT});
}

/**
 * The original lowers the button while the vehicle is heading for a depot to stop there; a click then cancels.
 * @param target Target.
 * @return Whether it is on.
 */
static bool GoToDepotActive(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->current_order.IsType(OT_GOTO_DEPOT) && v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Halt);
}

/**
 * Heading for a depot for service only; a click then cancels (Vehicle::SendToDepot).
 * @param target Target.
 * @return Whether it is on.
 */
static bool ServiceAtDepotActive(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->current_order.IsType(OT_GOTO_DEPOT) && !v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Halt);
}

/**
 * Do the "Go to depot" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool GoToDepotExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::SendVehicleToDepot>::Post(GetCmdSendToDepotMsg(v), v->index, DepotCommandFlags{}, {});
}

/**
 * Do the "Service at depot" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool ServiceAtDepotExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::SendVehicleToDepot>::Post(GetCmdSendToDepotMsg(v), v->index, DepotCommandFlag::Service, {});
}

/* Clone: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_CLONE; Ctrl to share orders, without opening the new vehicle's window. */

/**
 * Icon of the "Clone" action.
 * @param target Target.
 * @return The icon.
 */
static SpriteID CloneIcon(const MobileActionTarget &target)
{
	return IconByVehicleType(target, {SPR_CLONE_TRAIN, SPR_CLONE_ROADVEH, SPR_CLONE_SHIP, SPR_CLONE_AIRCRAFT});
}

/**
 * Do the "Clone" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool CloneExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::CloneVehicle>::Post(STR_ERROR_CAN_T_BUY_TRAIN + to_underlying(v->type), CcCloneVehicle, v->tile, v->index, false);
}

/**
 * Do the "Clone with shared orders" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool CloneSharedExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::CloneVehicle>::Post(STR_ERROR_CAN_T_BUY_TRAIN + to_underlying(v->type), v->tile, v->index, true);
}

/* Turn around: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_TURN_AROUND. */

/**
 * Icon of the "Turn around" action.
 * @return The icon.
 */
static SpriteID TurnAroundIcon(const MobileActionTarget &)
{
	return SPR_FORCE_VEHICLE_TURN;
}

/**
 * Whether the "Turn around" action can be used now.
 * @param target Target.
 * @return Whether it is available.
 */
static bool TurnAroundAvailable(const MobileActionTarget &target)
{
	if (!OwnVehicleOutsideDepotAvailable(target)) return false;
	const Vehicle *v = GetOwnVehicle(target);
	return v->type == VehicleType::Train || v->type == VehicleType::Road;
}

/**
 * Do the "Turn around" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool TurnAroundExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	if (v->type == VehicleType::Road) {
		return Command<Commands::TurnRoadVehicle>::Post(STR_ERROR_CAN_T_MAKE_ROAD_VEHICLE_TURN, v->tile, v->index);
	}
	return Command<Commands::ReverseTrainDirection>::Post(STR_ERROR_CAN_T_REVERSE_DIRECTION_TRAIN, v->tile, v->index, false);
}

/* Skip order: order_gui.cpp, OrdersWindow::OrderClick_Skip, without Ctrl. */

/**
 * Icon of the "Skip order" action.
 * @return The icon.
 */
static SpriteID SkipOrderIcon(const MobileActionTarget &)
{
	return SPR_IMG_SKIP_TO_NEXT;
}

/**
 * Whether the "Skip order" action can be used now.
 * @param target Target.
 * @return Whether it is available.
 */
static bool SkipOrderAvailable(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->GetNumOrders() > 1;
}

/**
 * Do the "Skip order" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool SkipOrderExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr || v->GetNumOrders() == 0) return false;
	return Command<Commands::SkipToOrder>::Post(STR_ERROR_CAN_T_SKIP_ORDER, v->tile, v->index, (v->cur_implicit_order_index + 1) % v->GetNumOrders());
}

/*
 * Full load: order_gui.cpp, OrdersWindow::OrderClick_FullLoad(OrderLoadType::FullLoadAny, true),
 * the order window's "Full load" button, applied to the vehicle's current real
 * order (cur_real_order_index). That is the next station in its order list: when
 * the vehicle was sent to a depot by hand, or is loading at a station outside its
 * orders, the action changes that next station order, not the place it is at.
 */

/**
 * Icon of the "Full load" action.
 * @return The icon.
 */
static SpriteID FullLoadIcon(const MobileActionTarget &)
{
	return SPR_CARGO_GOODS; // No exact base-set icon exists; a custom one would not follow high-resolution graphics packs.
}

/**
 * Whether the "Full load" action can be used now.
 * @param target Target.
 * @return Whether it is available.
 */
static bool FullLoadAvailable(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && GetCurrentStationOrder(v) != nullptr;
}

/**
 * The order window lowers "Full load" while the order is set to full load any cargo.
 * @param target Target.
 * @return Whether it is on.
 */
static bool FullLoadActive(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	const Order *order = v == nullptr ? nullptr : GetCurrentStationOrder(v);
	return order != nullptr && order->GetLoadType() == OrderLoadType::FullLoadAny;
}

/**
 * Do the "Full load" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool FullLoadExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	const Order *order = GetCurrentStationOrder(v);
	if (order == nullptr) return false;
	OrderLoadType load_type = order->GetLoadType() == OrderLoadType::FullLoadAny ? OrderLoadType::LoadIfPossible : OrderLoadType::FullLoadAny;
	return Command<Commands::ModifyOrder>::Post(STR_ERROR_CAN_T_MODIFY_THIS_ORDER, v->tile, v->index, v->cur_real_order_index, MOF_LOAD, to_underlying(load_type));
}

/**
 * Get the station of a target.
 * @param target Target.
 * @return The station, or nullptr if the target is not a station or the station is gone.
 */
static const Station *GetStation(const MobileActionTarget &target)
{
	if (target.type != MobileActionTargetType::Station) return nullptr;
	return Station::GetIfValid(target.station);
}

/* Catchment: station_gui.cpp, StationViewWindow::OnClick, WID_SV_CATCHMENT; enabled when the station has any facility. */

/**
 * Whether the station "Coverage" action can be used now.
 * @param target Target.
 * @return Whether it is available.
 */
static bool CatchmentAvailable(const MobileActionTarget &target)
{
	const Station *st = GetStation(target);
	return st != nullptr && st->facilities.Any();
}

/**
 * The original lowers the button while this station's catchment is shown.
 * @param target Target.
 * @return Whether it is on.
 */
static bool CatchmentActive(const MobileActionTarget &target)
{
	extern const Station *_viewport_highlight_station;
	const Station *st = GetStation(target);
	return st != nullptr && _viewport_highlight_station == st;
}

/**
 * Do the station "Coverage" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool CatchmentExecute(const MobileActionTarget &target)
{
	const Station *st = GetStation(target);
	if (st == nullptr) return false;
	SetViewportCatchmentStation(st, !CatchmentActive(target));
	return true;
}

/*
 * Vehicle lists: station_gui.cpp, StationViewWindow::OnClick, WID_SV_TRAINS to WID_SV_PLANES; the original
 * disables the button of a vehicle type the station has no facility for, the mobile interface hides it.
 */

/**
 * Whether a station has a facility for a vehicle type.
 * @param target Target.
 * @param type Vehicle type.
 * @return Whether the target is a station that vehicles of the type can stop at.
 */
static bool StationServesType(const MobileActionTarget &target, VehicleType type)
{
	const Station *st = GetStation(target);
	if (st == nullptr) return false;
	switch (type) {
		case VehicleType::Train: return st->facilities.Test(StationFacility::Train);
		case VehicleType::Road: return st->facilities.Any({StationFacility::TruckStop, StationFacility::BusStop});
		case VehicleType::Ship: return st->facilities.Test(StationFacility::Dock);
		case VehicleType::Aircraft: return st->facilities.Test(StationFacility::Airport);
		default: return false;
	}
}

/**
 * Open the list of vehicles of a type that stop at a station.
 * @param target Target.
 * @param type Vehicle type.
 * @return Whether the target is a station.
 */
static bool ShowStationVehicles(const MobileActionTarget &target, VehicleType type)
{
	const Station *st = GetStation(target);
	if (st == nullptr) return false;
	ShowVehicleListWindow(st->owner, type, st->index);
	return true;
}

/**
 * Icon of the station "Trains" list action.
 * @return The icon.
 */
static SpriteID StationTrainsIcon(const MobileActionTarget &) { return SPR_IMG_TRAINLIST; }
/**
 * Icon of the station "Road vehicles" list action.
 * @return The icon.
 */
static SpriteID StationRoadVehiclesIcon(const MobileActionTarget &) { return SPR_IMG_TRUCKLIST; }
/**
 * Icon of the station "Ships" list action.
 * @return The icon.
 */
static SpriteID StationShipsIcon(const MobileActionTarget &) { return SPR_IMG_SHIPLIST; }
/**
 * Icon of the station "Aircraft" list action.
 * @return The icon.
 */
static SpriteID StationAircraftIcon(const MobileActionTarget &) { return SPR_IMG_AIRPLANESLIST; }
/**
 * Whether the station "Trains" list button is shown: the station has a stop for that vehicle type.
 * @param target Target.
 * @return Whether it is shown.
 */
static bool StationTrainsShown(const MobileActionTarget &target) { return StationServesType(target, VehicleType::Train); }
/**
 * Whether the station "Road vehicles" list button is shown: the station has a stop for that vehicle type.
 * @param target Target.
 * @return Whether it is shown.
 */
static bool StationRoadVehiclesShown(const MobileActionTarget &target) { return StationServesType(target, VehicleType::Road); }
/**
 * Whether the station "Ships" list button is shown: the station has a stop for that vehicle type.
 * @param target Target.
 * @return Whether it is shown.
 */
static bool StationShipsShown(const MobileActionTarget &target) { return StationServesType(target, VehicleType::Ship); }
/**
 * Whether the station "Aircraft" list button is shown: the station has a stop for that vehicle type.
 * @param target Target.
 * @return Whether it is shown.
 */
static bool StationAircraftShown(const MobileActionTarget &target) { return StationServesType(target, VehicleType::Aircraft); }
/**
 * Do the station "Trains" list action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool StationTrainsExecute(const MobileActionTarget &target) { return ShowStationVehicles(target, VehicleType::Train); }
/**
 * Do the station "Road vehicles" list action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool StationRoadVehiclesExecute(const MobileActionTarget &target) { return ShowStationVehicles(target, VehicleType::Road); }
/**
 * Do the station "Ships" list action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool StationShipsExecute(const MobileActionTarget &target) { return ShowStationVehicles(target, VehicleType::Ship); }
/**
 * Do the station "Aircraft" list action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool StationAircraftExecute(const MobileActionTarget &target) { return ShowStationVehicles(target, VehicleType::Aircraft); }

/* Close airport: station_gui.cpp, StationViewWindow::OnClick, WID_SV_CLOSE_AIRPORT; only the owner may use it. */

/**
 * Icon of the "Close airport" action.
 * @return The icon.
 */
static SpriteID CloseAirportIcon(const MobileActionTarget &)
{
	return SPR_IMG_AIRPORT;
}

/**
 * Whether the "Close airport" action can be used now.
 * @param target Target.
 * @return Whether it is available.
 */
static bool CloseAirportAvailable(const MobileActionTarget &target)
{
	const Station *st = GetStation(target);
	return st != nullptr && st->owner == _local_company;
}

/**
 * The original lowers the button while the airport is closed.
 * @param target Target.
 * @return Whether it is on.
 */
static bool CloseAirportActive(const MobileActionTarget &target)
{
	const Station *st = GetStation(target);
	return st != nullptr && st->facilities.Test(StationFacility::Airport) && st->airport.blocks.Test(AirportBlock::AirportClosed);
}

/**
 * Do the "Close airport" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool CloseAirportExecute(const MobileActionTarget &target)
{
	const Station *st = GetStation(target);
	if (st == nullptr) return false;
	return Command<Commands::OpenCloseAirport>::Post(st->index);
}

/*
 * Town actions: town_gui.cpp, TownAuthorityWindow::OnClick, WID_TA_EXECUTE for the selected action. The
 * original lists all actions and greys the ones GetMaskOfTownActions leaves out; so does the mobile interface.
 */

/**
 * Get the town of a target.
 * @param target Target.
 * @return The town, or nullptr if the target is not a town or the town is gone.
 */
static const Town *GetTown(const MobileActionTarget &target)
{
	if (target.type != MobileActionTargetType::Town) return nullptr;
	return Town::GetIfValid(target.town);
}

/* Catchment: town_gui.cpp, TownViewWindow::OnClick, WID_TV_CATCHMENT; always enabled. */

/**
 * Whether the town "Coverage" action can be used now.
 * @param target Target.
 * @return Whether it is available.
 */
static bool TownCatchmentAvailable(const MobileActionTarget &target)
{
	return GetTown(target) != nullptr;
}

/**
 * The original lowers the button while this town's catchment is shown.
 * @param target Target.
 * @return Whether it is on.
 */
static bool TownCatchmentActive(const MobileActionTarget &target)
{
	extern const Town *_viewport_highlight_town;
	const Town *t = GetTown(target);
	return t != nullptr && _viewport_highlight_town == t;
}

/**
 * Do the town "Coverage" action.
 * @param target Target.
 * @return Whether it succeeded.
 */
static bool TownCatchmentExecute(const MobileActionTarget &target)
{
	const Town *t = GetTown(target);
	if (t == nullptr) return false;
	SetViewportCatchmentTown(t, !TownCatchmentActive(target));
	return true;
}

/**
 * Whether the local company can do a town action now: allowed by the settings and the town, and affordable.
 * @param target Target.
 * @param action Town action.
 * @return Whether the original's "Do it" button would be enabled for the action.
 */
static bool TownActionAvailable(const MobileActionTarget &target, TownAction action)
{
	const Town *t = GetTown(target);
	return t != nullptr && GetMaskOfTownActions(_local_company, t).Test(action);
}

/**
 * Do a town action.
 * @param target Target.
 * @param action Town action.
 * @return Whether the command succeeded.
 */
static bool TownActionExecute(const MobileActionTarget &target, TownAction action)
{
	const Town *t = GetTown(target);
	if (t == nullptr) return false;
	return Command<Commands::TownAction>::Post(STR_ERROR_CAN_T_DO_THIS, t->xy, t->index, action);
}

/**
 * Cost of a town action, as the local authority window shows it.
 * @param action Town action.
 * @return The cost.
 */
static Money TownActionCost(TownAction action)
{
	return _price[Price::TownAction] * GetTownActionCost(action) >> 8;
}

/** Functions for one town action, so the action table can point at them. */
template <TownAction Action>
struct TownActionFuncs {
	/**
	 * Whether the action can be used now.
	 * @param target Target.
	 * @return Whether it is available.
	 */
	static bool Available(const MobileActionTarget &target) { return TownActionAvailable(target, Action); }

	/**
	 * Do the action.
	 * @param target Target.
	 * @return Whether it succeeded.
	 */
	static bool Execute(const MobileActionTarget &target) { return TownActionExecute(target, Action); }

	/**
	 * Cost of the action.
	 * @return The cost.
	 */
	static Money Cost(const MobileActionTarget &) { return TownActionCost(Action); }
};

/* Loan: company_gui.cpp, CompanyFinancesWindow::OnClick, WID_CF_INCREASE_LOAN and WID_CF_REPAY_LOAN with Ctrl. */

/**
 * Icon of the loan actions.
 * @return The icon.
 */
static SpriteID FinanceIcon(const MobileActionTarget &)
{
	return SPR_IMG_COMPANY_FINANCE;
}

/**
 * Whether the "Borrow maximum" action can be used now.
 * @return Whether it is available.
 */
static bool BorrowMaxAvailable(const MobileActionTarget &)
{
	const Company *c = GetOwnCompany();
	return c != nullptr && c->current_loan < c->GetMaxLoan();
}

/**
 * Do the "Borrow maximum" action.
 * @return Whether it succeeded.
 */
static bool BorrowMaxExecute(const MobileActionTarget &)
{
	return Command<Commands::IncreaseLoan>::Post(STR_ERROR_CAN_T_BORROW_ANY_MORE_MONEY, LoanCommand::Max, 0);
}

/**
 * Whether the "Repay maximum" action can be used now.
 * @return Whether it is available.
 */
static bool RepayMaxAvailable(const MobileActionTarget &)
{
	const Company *c = GetOwnCompany();
	return c != nullptr && c->current_loan != 0;
}

/**
 * Do the "Repay maximum" action.
 * @return Whether it succeeded.
 */
static bool RepayMaxExecute(const MobileActionTarget &)
{
	return Command<Commands::DecreaseLoan>::Post(STR_ERROR_CAN_T_REPAY_LOAN, LoanCommand::Max, 0);
}

/**
 * Availability shared by vehicle actions the original enables for any vehicle of the local company.
 * @param target Target to check.
 * @return Whether the target is a vehicle of the local company.
 */
static bool OwnVehicleAvailable(const MobileActionTarget &target)
{
	return GetOwnVehicle(target) != nullptr;
}

/** All actions, in MobileActionID order. */
static const MobileAction _mobile_actions[] = {
	{MobileActionID::VehicleStartStop, "vehicle.start_stop", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_START_STOP, StartStopIcon, OwnVehicleAvailable, nullptr, StartStopExecute},
	{MobileActionID::VehicleGoToDepot, "vehicle.go_to_depot", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_GO_TO_DEPOT, DepotIcon, OwnVehicleOutsideDepotAvailable, GoToDepotActive, GoToDepotExecute},
	{MobileActionID::VehicleServiceAtDepot, "vehicle.service_at_depot", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_SERVICE_AT_DEPOT, DepotIcon, OwnVehicleOutsideDepotAvailable, ServiceAtDepotActive, ServiceAtDepotExecute},
	{MobileActionID::VehicleClone, "vehicle.clone", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_CLONE, CloneIcon, OwnVehicleInDepotAvailable, nullptr, CloneExecute},
	{MobileActionID::VehicleCloneShared, "vehicle.clone_shared", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_CLONE_SHARED, CloneIcon, OwnVehicleInDepotAvailable, nullptr, CloneSharedExecute},
	{MobileActionID::VehicleTurnAround, "vehicle.turn_around", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_TURN_AROUND, TurnAroundIcon, TurnAroundAvailable, nullptr, TurnAroundExecute},
	{MobileActionID::VehicleSkipOrder, "vehicle.skip_order", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_SKIP_ORDER, SkipOrderIcon, SkipOrderAvailable, nullptr, SkipOrderExecute},
	{MobileActionID::VehicleFullLoad, "vehicle.full_load", MobileActionTargetType::Vehicle, STR_MOBILE_ACTION_FULL_LOAD, FullLoadIcon, FullLoadAvailable, FullLoadActive, FullLoadExecute},
	{MobileActionID::StationCatchment, "station.catchment", MobileActionTargetType::Station, STR_MOBILE_ACTION_CATCHMENT, nullptr, CatchmentAvailable, CatchmentActive, CatchmentExecute},
	{MobileActionID::StationTrains, "station.trains", MobileActionTargetType::Station, STR_MOBILE_ACTION_STATION_TRAINS, StationTrainsIcon, StationTrainsShown, nullptr, StationTrainsExecute, StationTrainsShown},
	{MobileActionID::StationRoadVehicles, "station.road_vehicles", MobileActionTargetType::Station, STR_MOBILE_ACTION_STATION_ROAD_VEHICLES, StationRoadVehiclesIcon, StationRoadVehiclesShown, nullptr, StationRoadVehiclesExecute, StationRoadVehiclesShown},
	{MobileActionID::StationShips, "station.ships", MobileActionTargetType::Station, STR_MOBILE_ACTION_STATION_SHIPS, StationShipsIcon, StationShipsShown, nullptr, StationShipsExecute, StationShipsShown},
	{MobileActionID::StationAircraft, "station.aircraft", MobileActionTargetType::Station, STR_MOBILE_ACTION_STATION_AIRCRAFT, StationAircraftIcon, StationAircraftShown, nullptr, StationAircraftExecute, StationAircraftShown},
	{MobileActionID::StationCloseAirport, "station.close_airport", MobileActionTargetType::Station, STR_MOBILE_ACTION_CLOSE_AIRPORT, CloseAirportIcon, CloseAirportAvailable, CloseAirportActive, CloseAirportExecute, StationAircraftShown},
	{MobileActionID::TownCatchment, "town.catchment", MobileActionTargetType::Town, STR_MOBILE_ACTION_CATCHMENT, nullptr, TownCatchmentAvailable, TownCatchmentActive, TownCatchmentExecute},
	{MobileActionID::TownAdvertiseSmall, "town.advertise_small", MobileActionTargetType::Town, STR_MOBILE_ACTION_ADVERTISE_SMALL, nullptr, TownActionFuncs<TownAction::AdvertiseSmall>::Available, nullptr, TownActionFuncs<TownAction::AdvertiseSmall>::Execute, nullptr, TownActionFuncs<TownAction::AdvertiseSmall>::Cost},
	{MobileActionID::TownAdvertiseMedium, "town.advertise_medium", MobileActionTargetType::Town, STR_MOBILE_ACTION_ADVERTISE_MEDIUM, nullptr, TownActionFuncs<TownAction::AdvertiseMedium>::Available, nullptr, TownActionFuncs<TownAction::AdvertiseMedium>::Execute, nullptr, TownActionFuncs<TownAction::AdvertiseMedium>::Cost},
	{MobileActionID::TownAdvertiseLarge, "town.advertise_large", MobileActionTargetType::Town, STR_MOBILE_ACTION_ADVERTISE_LARGE, nullptr, TownActionFuncs<TownAction::AdvertiseLarge>::Available, nullptr, TownActionFuncs<TownAction::AdvertiseLarge>::Execute, nullptr, TownActionFuncs<TownAction::AdvertiseLarge>::Cost},
	{MobileActionID::TownRoadRebuild, "town.road_rebuild", MobileActionTargetType::Town, STR_MOBILE_ACTION_ROAD_REBUILD, nullptr, TownActionFuncs<TownAction::RoadRebuild>::Available, nullptr, TownActionFuncs<TownAction::RoadRebuild>::Execute, nullptr, TownActionFuncs<TownAction::RoadRebuild>::Cost},
	{MobileActionID::TownBuildStatue, "town.build_statue", MobileActionTargetType::Town, STR_MOBILE_ACTION_BUILD_STATUE, nullptr, TownActionFuncs<TownAction::BuildStatue>::Available, nullptr, TownActionFuncs<TownAction::BuildStatue>::Execute, nullptr, TownActionFuncs<TownAction::BuildStatue>::Cost},
	{MobileActionID::TownFundBuildings, "town.fund_buildings", MobileActionTargetType::Town, STR_MOBILE_ACTION_FUND_BUILDINGS, nullptr, TownActionFuncs<TownAction::FundBuildings>::Available, nullptr, TownActionFuncs<TownAction::FundBuildings>::Execute, nullptr, TownActionFuncs<TownAction::FundBuildings>::Cost},
	{MobileActionID::TownBuyRights, "town.buy_rights", MobileActionTargetType::Town, STR_MOBILE_ACTION_BUY_RIGHTS, nullptr, TownActionFuncs<TownAction::BuyRights>::Available, nullptr, TownActionFuncs<TownAction::BuyRights>::Execute, nullptr, TownActionFuncs<TownAction::BuyRights>::Cost},
	{MobileActionID::TownBribe, "town.bribe", MobileActionTargetType::Town, STR_MOBILE_ACTION_BRIBE, nullptr, TownActionFuncs<TownAction::Bribe>::Available, nullptr, TownActionFuncs<TownAction::Bribe>::Execute, nullptr, TownActionFuncs<TownAction::Bribe>::Cost},
	{MobileActionID::CompanyBorrowMax, "company.borrow_max", MobileActionTargetType::Company, STR_MOBILE_ACTION_BORROW_MAX, FinanceIcon, BorrowMaxAvailable, nullptr, BorrowMaxExecute},
	{MobileActionID::CompanyRepayMax, "company.repay_max", MobileActionTargetType::Company, STR_MOBILE_ACTION_REPAY_MAX, FinanceIcon, RepayMaxAvailable, nullptr, RepayMaxExecute},
};
static_assert(std::size(_mobile_actions) == to_underlying(MobileActionID::End));

/** @return All actions, in display order. */
std::span<const MobileAction> GetMobileActions()
{
	return _mobile_actions;
}

/**
 * Get an action by its ID.
 * @param id Action to get.
 * @return The action.
 */
const MobileAction &GetMobileAction(MobileActionID id)
{
	assert(id < MobileActionID::End);
	return _mobile_actions[to_underlying(id)];
}

/**
 * Find an action by its stable name.
 * @param name Name, such as "vehicle.clone".
 * @return The action, or nullptr if there is none with that name.
 */
const MobileAction *FindMobileAction(std::string_view name)
{
	for (const MobileAction &action : _mobile_actions) {
		if (action.name == name) return &action;
	}
	return nullptr;
}

/**
 * Get the actions that can be used on a target now.
 * @param target Target to check.
 * @return Available actions, in display order.
 */
std::vector<const MobileAction *> GetAvailableMobileActions(const MobileActionTarget &target)
{
	std::vector<const MobileAction *> result;
	for (const MobileAction &action : _mobile_actions) {
		if (action.IsAvailable(target)) result.push_back(&action);
	}
	return result;
}

/**
 * Run an action on a target, if it is available.
 * @param id Action to run.
 * @param target Target to run it on.
 * @return Whether the action was available and its command was posted successfully.
 */
bool ExecuteMobileAction(MobileActionID id, const MobileActionTarget &target)
{
	const MobileAction &action = GetMobileAction(id);
	if (!action.IsAvailable(target)) return false;
	return action.execute(target);
}
