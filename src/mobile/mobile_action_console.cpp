/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_action_console.cpp Console command of the mobile-ui fork, to list and
 * run actions without their buttons, for tests and debugging.
 */

#include "../stdafx.h"
#include "mobile_action.h"
#include "mobile_action_console.h"
#include "mobile_selection_gui.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../console_func.h"
#include "../cheat_type.h"
#include "../console_internal.h"
#include "../core/string_consumer.hpp"
#include "../network/network.h"
#include "../order_base.h"
#include "../strings_func.h"
#include "../vehicle_base.h"
#include "../viewport_func.h"
#include "../window_func.h"
#include "../table/strings.h"

#include "../safeguards.h"

/**
 * Get the target given on the command line.
 * @param argv Arguments after the subcommand: none for the local company, or a vehicle ID.
 * @return The target, or std::nullopt after printing an error.
 */
static std::optional<MobileActionTarget> ParseTarget(std::span<std::string_view> argv)
{
	if (argv.empty()) return MobileActionTarget::Company();
	if (argv.size() > 1) {
		IConsolePrint(CC_ERROR, "Too many arguments: give at most one vehicle ID.");
		return std::nullopt;
	}

	auto id = ParseInteger<uint32_t>(argv[0]);
	if (!id.has_value() || !Vehicle::IsValidID(*id)) {
		IConsolePrint(CC_ERROR, "'{}' is not a vehicle ID.", argv[0]);
		return std::nullopt;
	}
	return MobileActionTarget::Vehicle(static_cast<VehicleID>(*id));
}

/** Print the state that actions change, so tests can compare it before and after. */
static void PrintState(const MobileActionTarget &target)
{
	if (target.type == MobileActionTargetType::Company) {
		const Company *c = Company::GetIfValid(_local_company);
		if (c == nullptr) {
			IConsolePrint(CC_DEFAULT, "company: none");
			return;
		}
		IConsolePrint(CC_DEFAULT, "company {}: loan={} max_loan={}", c->index, c->current_loan, c->GetMaxLoan());
		return;
	}

	const Vehicle *v = Vehicle::Get(target.vehicle);
	const Order *order = v->GetNumOrders() == 0 ? nullptr : v->GetOrder(v->cur_real_order_index);
	IConsolePrint(CC_DEFAULT, "vehicle {}: owner={} stopped={} orders={} current_order={} load_type={} going_to_depot={} service_only={} shared_with={}",
			v->index, v->owner, v->vehstatus.Test(VehState::Stopped), v->GetNumOrders(), v->cur_real_order_index,
			order == nullptr ? -1 : to_underlying(order->GetLoadType()),
			v->current_order.IsType(OT_GOTO_DEPOT), v->current_order.IsType(OT_GOTO_DEPOT) && !v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Halt),
			v->orders == nullptr ? 0 : v->orders->GetNumVehicles() - 1);
}

/**
 * Console command 'mobile_action'.
 * @param argv Arguments.
 * @return Whether the arguments were understood.
 */
static bool ConMobileAction(std::span<std::string_view> argv)
{
	if (argv.size() < 2) {
		IConsolePrint(CC_HELP, "List or run mobile-ui actions. Usage:");
		IConsolePrint(CC_HELP, "  'mobile_action list [<vehicle>]' lists the actions for the company, or a vehicle, and which are available.");
		IConsolePrint(CC_HELP, "  'mobile_action run <action> [<vehicle>]' runs an action, as its button would.");
		IConsolePrint(CC_HELP, "  'mobile_action state [<vehicle>]' prints what the actions change: loan, or a vehicle's state.");
		IConsolePrint(CC_HELP, "  'mobile_action vehicles' lists the IDs of the company's vehicles.");
		IConsolePrint(CC_HELP, "  'mobile_action select [<vehicle>]' selects a vehicle as a click on the map does and centres the view on it, or clears the selection.");
		IConsolePrint(CC_HELP, "  'mobile_action company <id>' plays as another company, like the cheat (single player only, for tests).");
		return true;
	}

	std::string_view sub = argv[1];
	if (sub == "company" && argv.size() >= 3) {
		auto id = ParseInteger<uint32_t>(argv[2]);
		if (_networking || !id.has_value() || !Company::IsValidID(*id)) {
			IConsolePrint(CC_ERROR, "Can only switch to an existing company, in single player.");
			return true;
		}
		/* As the "change company" cheat does, cheat_gui.cpp ClickChangeCompanyCheat, which also marks the cheat as used. */
		_cheats.switch_company.been_used = true;
		SetLocalCompany(static_cast<CompanyID>(*id));
		return true;
	}

	if (sub == "select") {
		auto target = ParseTarget(argv.subspan(2));
		if (!target.has_value()) return true;
		if (target->type == MobileActionTargetType::Company) {
			MobileClearSelection();
		} else {
			/* Also centre the view on it, as it was clicked on screen. */
			const Vehicle *v = Vehicle::Get(target->vehicle);
			MobileSelectVehicle(v);
			ScrollMainWindowTo(v->x_pos, v->y_pos, v->z_pos, true);
			/* Move the view now rather than at the next frame, so a screenshot taken right after shows the vehicle. */
			UpdateViewportPosition(GetMainWindow(), 0);
		}
		return true;
	}

	if (sub == "vehicles") {
		for (const Vehicle *v : Vehicle::Iterate()) {
			if (v->IsPrimaryVehicle() && v->owner == _local_company) {
				IConsolePrint(CC_DEFAULT, "{}: {}", v->index, GetString(STR_VEHICLE_NAME, v->index));
			}
		}
		return true;
	}

	if (sub == "list" || sub == "state") {
		auto target = ParseTarget(argv.subspan(2));
		if (!target.has_value()) return true;
		if (sub == "state") {
			PrintState(*target);
			return true;
		}
		for (const MobileAction &action : GetMobileActions()) {
			if (action.target_type != target->type) continue;
			bool available = action.IsAvailable(*target);
			IConsolePrint(available ? CC_DEFAULT : CC_INFO, "{} {} ({}){}", available ? '+' : '-', action.name, GetString(action.label), action.IsActive(*target) ? " [on]" : "");
		}
		return true;
	}

	if (sub == "run" && argv.size() >= 3) {
		const MobileAction *action = FindMobileAction(argv[2]);
		if (action == nullptr) {
			IConsolePrint(CC_ERROR, "Unknown action '{}'. 'mobile_action list' shows them.", argv[2]);
			return true;
		}
		auto target = ParseTarget(argv.subspan(3));
		if (!target.has_value()) return true;
		if (!action->IsAvailable(*target)) {
			IConsolePrint(CC_ERROR, "Action '{}' is not available for this target.", action->name);
			return true;
		}
		IConsolePrint(CC_DEFAULT, "{}: {}", action->name, ExecuteMobileAction(action->id, *target) ? "done" : "failed");
		return true;
	}

	return false;
}

/** Register the fork's console commands. Called from IConsoleStdLibRegister. */
void RegisterMobileActionConsoleCommands()
{
	IConsole::CmdRegister("mobile_action", ConMobileAction);
}
