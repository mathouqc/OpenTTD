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
#include "../train_cmd.h"
#include "../vehicle_base.h"
#include "../vehicle_cmd.h"
#include "../vehicle_func.h"
#include "../vehicle_gui.h"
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

static SpriteID StartStopIcon(const MobileActionTarget &target)
{
	const Vehicle *v = Vehicle::GetIfValid(target.vehicle);
	return (v != nullptr && v->vehstatus.Test(VehState::Stopped)) ? SPR_FLAG_VEH_STOPPED : SPR_FLAG_VEH_RUNNING;
}

static bool StartStopExecute(const MobileActionTarget &target)
{
	/* Same command as StartStopVehicle(v, false), posted here to get its result. */
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::StartStopVehicle>::Post(STR_ERROR_CAN_T_STOP_START_TRAIN + to_underlying(v->type), v->tile, v->index, false);
}

/* Send to depot: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_GOTO_DEPOT; Ctrl for service only. */

static SpriteID DepotIcon(const MobileActionTarget &target)
{
	return IconByVehicleType(target, {SPR_SEND_TRAIN_TODEPOT, SPR_SEND_ROADVEH_TODEPOT, SPR_SEND_SHIP_TODEPOT, SPR_SEND_AIRCRAFT_TODEPOT});
}

/* The original lowers the button while the vehicle is heading for a depot to stop there; a click then cancels. */
static bool GoToDepotActive(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->current_order.IsType(OT_GOTO_DEPOT) && v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Halt);
}

/* Heading for a depot for service only; a click then cancels (Vehicle::SendToDepot). */
static bool ServiceAtDepotActive(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->current_order.IsType(OT_GOTO_DEPOT) && !v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Halt);
}

static bool GoToDepotExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::SendVehicleToDepot>::Post(GetCmdSendToDepotMsg(v), v->index, DepotCommandFlags{}, {});
}

static bool ServiceAtDepotExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::SendVehicleToDepot>::Post(GetCmdSendToDepotMsg(v), v->index, DepotCommandFlag::Service, {});
}

/* Clone: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_CLONE; Ctrl to share orders, without opening the new vehicle's window. */

static SpriteID CloneIcon(const MobileActionTarget &target)
{
	return IconByVehicleType(target, {SPR_CLONE_TRAIN, SPR_CLONE_ROADVEH, SPR_CLONE_SHIP, SPR_CLONE_AIRCRAFT});
}

static bool CloneExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::CloneVehicle>::Post(STR_ERROR_CAN_T_BUY_TRAIN + to_underlying(v->type), CcCloneVehicle, v->tile, v->index, false);
}

static bool CloneSharedExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	return Command<Commands::CloneVehicle>::Post(STR_ERROR_CAN_T_BUY_TRAIN + to_underlying(v->type), v->tile, v->index, true);
}

/* Turn around: vehicle_gui.cpp, VehicleViewWindow::OnClick, WID_VV_TURN_AROUND. */

static SpriteID TurnAroundIcon(const MobileActionTarget &)
{
	return SPR_FORCE_VEHICLE_TURN;
}

static bool TurnAroundAvailable(const MobileActionTarget &target)
{
	if (!OwnVehicleOutsideDepotAvailable(target)) return false;
	const Vehicle *v = GetOwnVehicle(target);
	return v->type == VehicleType::Train || v->type == VehicleType::Road;
}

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

static SpriteID SkipOrderIcon(const MobileActionTarget &)
{
	return SPR_IMG_SKIP_TO_NEXT;
}

static bool SkipOrderAvailable(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && v->GetNumOrders() > 1;
}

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

static SpriteID FullLoadIcon(const MobileActionTarget &)
{
	return SPR_CARGO_GOODS; // No exact base-set icon exists; a custom one would not follow high-resolution graphics packs.
}

static bool FullLoadAvailable(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	return v != nullptr && GetCurrentStationOrder(v) != nullptr;
}

/* The order window lowers "Full load" while the order is set to full load any cargo. */
static bool FullLoadActive(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	const Order *order = v == nullptr ? nullptr : GetCurrentStationOrder(v);
	return order != nullptr && order->GetLoadType() == OrderLoadType::FullLoadAny;
}

static bool FullLoadExecute(const MobileActionTarget &target)
{
	const Vehicle *v = GetOwnVehicle(target);
	if (v == nullptr) return false;
	const Order *order = GetCurrentStationOrder(v);
	if (order == nullptr) return false;
	OrderLoadType load_type = order->GetLoadType() == OrderLoadType::FullLoadAny ? OrderLoadType::LoadIfPossible : OrderLoadType::FullLoadAny;
	return Command<Commands::ModifyOrder>::Post(STR_ERROR_CAN_T_MODIFY_THIS_ORDER, v->tile, v->index, v->cur_real_order_index, MOF_LOAD, to_underlying(load_type));
}

/* Loan: company_gui.cpp, CompanyFinancesWindow::OnClick, WID_CF_INCREASE_LOAN and WID_CF_REPAY_LOAN with Ctrl. */

static SpriteID FinanceIcon(const MobileActionTarget &)
{
	return SPR_IMG_COMPANY_FINANCE;
}

static bool BorrowMaxAvailable(const MobileActionTarget &)
{
	const Company *c = GetOwnCompany();
	return c != nullptr && c->current_loan < c->GetMaxLoan();
}

static bool BorrowMaxExecute(const MobileActionTarget &)
{
	return Command<Commands::IncreaseLoan>::Post(STR_ERROR_CAN_T_BORROW_ANY_MORE_MONEY, LoanCommand::Max, 0);
}

static bool RepayMaxAvailable(const MobileActionTarget &)
{
	const Company *c = GetOwnCompany();
	return c != nullptr && c->current_loan != 0;
}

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
