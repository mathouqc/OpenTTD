/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_action_console.cpp Console command of the mobile-ui fork, to list and run actions.
 * Runs actions without their buttons, for tests and debugging.
 */

#include "../stdafx.h"
#include "mobile_action.h"
#include "mobile_action_console.h"
#include "mobile_touch_console.h"
#include "mobile_selection_gui.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../console_func.h"
#include "../cheat_type.h"
#include "../console_internal.h"
#include "../core/string_consumer.hpp"
#include "../network/network.h"
#include "../order_base.h"
#include "../station_base.h"
#include "../town.h"
#include "../strings_func.h"
#include "../vehicle_base.h"
#include "../viewport_func.h"
#include "../window_func.h"
#include "../window_gui.h"
#include "../table/strings.h"

#include "../safeguards.h"

/**
 * Parse the target of a subcommand.
 * @param argv Arguments after the subcommand: nothing for the company, a vehicle ID, or 'station ID' or 'town ID'.
 * @return The target, or std::nullopt after printing an error.
 */
static std::optional<MobileActionTarget> ParseTarget(std::span<std::string_view> argv)
{
	if (argv.empty()) return MobileActionTarget::Company();

	if (argv[0] == "station" || argv[0] == "town") {
		if (argv.size() != 2) {
			IConsolePrint(CC_ERROR, "Give one {} ID.", argv[0]);
			return std::nullopt;
		}
		auto id = ParseInteger<uint32_t>(argv[1]);
		if (argv[0] == "station") {
			if (!id.has_value() || !Station::IsValidID(*id)) {
				IConsolePrint(CC_ERROR, "'{}' is not a station ID.", argv[1]);
				return std::nullopt;
			}
			return MobileActionTarget::Station(StationID{static_cast<StationID::BaseType>(*id)});
		}
		if (!id.has_value() || !Town::IsValidID(*id)) {
			IConsolePrint(CC_ERROR, "'{}' is not a town ID.", argv[1]);
			return std::nullopt;
		}
		return MobileActionTarget::Town(TownID{static_cast<TownID::BaseType>(*id)});
	}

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

/** @return How many vehicle list windows are open, to see whether a station's vehicle list action opened one. */
static int CountVehicleListWindows()
{
	int count = 0;
	for (const Window *w : Window::Iterate()) {
		if (w->window_class == WindowClass::TrainList || w->window_class == WindowClass::RoadVehicleList ||
				w->window_class == WindowClass::ShipList || w->window_class == WindowClass::AircraftList) count++;
	}
	return count;
}

/**
 * Print the state that actions change, so tests can compare it before and after.
 * @param target The target whose state to print.
 */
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

	if (target.type == MobileActionTargetType::Station) {
		extern const Station *_viewport_highlight_station;
		const Station *st = Station::Get(target.station);
		IConsolePrint(CC_DEFAULT, "station {}: owner={} catchment_shown={} airport={} airport_closed={} vehicle_list_windows={}",
				st->index, st->owner, _viewport_highlight_station == st, st->facilities.Test(StationFacility::Airport),
				st->facilities.Test(StationFacility::Airport) && st->airport.blocks.Test(AirportBlock::AirportClosed), CountVehicleListWindows());
		return;
	}

	if (target.type == MobileActionTargetType::Town) {
		const Town *t = Town::Get(target.town);
		const Company *c = Company::GetIfValid(_local_company);
		bool rated = c != nullptr && t->have_ratings.Test(c->index);
		extern const Town *_viewport_highlight_town;
		IConsolePrint(CC_DEFAULT, "town {}: catchment_shown={} money={} rating={} statue={} exclusivity={} exclusive_months={} road_rebuild_months={} fund_buildings_months={}",
				t->index, _viewport_highlight_town == t, c == nullptr ? Money(0) : c->money, rated ? t->ratings[c->index] : -1, c != nullptr && t->statues.Test(c->index),
				t->exclusivity, t->exclusive_counter, t->road_build_months, t->fund_buildings_months);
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
		IConsolePrint(CC_HELP, "  A <target> is nothing for the company, a vehicle ID, 'station <id>' or 'town <id>'.");
		IConsolePrint(CC_HELP, "  'mobile_action list [<target>]' lists the actions for the target, which are shown, and which are available.");
		IConsolePrint(CC_HELP, "  'mobile_action run <action> [<target>]' runs an action, as its button would.");
		IConsolePrint(CC_HELP, "  'mobile_action state [<target>]' prints what the actions change: loan, a vehicle's, a station's or a town's state.");
		IConsolePrint(CC_HELP, "  'mobile_action vehicles', 'stations', 'towns' list the IDs of the company's vehicles, the company's stations, or all towns.");
		IConsolePrint(CC_HELP, "  'mobile_action select [<target>]' selects the target as a click on the map does and centres the view on it, or clears the selection.");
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
		SetLocalCompany(CompanyID{static_cast<CompanyID::BaseType>(*id)});
		return true;
	}

	if (sub == "select") {
		auto target = ParseTarget(argv.subspan(2));
		if (!target.has_value()) return true;
		if (target->type == MobileActionTargetType::Company) {
			MobileClearSelection();
			return true;
		}
		/* Also centre the view on it, as it was clicked on screen. */
		MobileSelect(*target);
		switch (target->type) {
			case MobileActionTargetType::Vehicle: {
				const Vehicle *v = Vehicle::Get(target->vehicle);
				ScrollMainWindowTo(v->x_pos, v->y_pos, v->z_pos, true);
				break;
			}
			case MobileActionTargetType::Station: ScrollMainWindowToTile(Station::Get(target->station)->xy, true); break;
			case MobileActionTargetType::Town: ScrollMainWindowToTile(Town::Get(target->town)->xy, true); break;
			default: break;
		}
		/* Move the view now rather than at the next frame, so a screenshot taken right after shows the target. */
		UpdateViewportPosition(GetMainWindow(), 0);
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

	if (sub == "stations") {
		for (const Station *st : Station::Iterate()) {
			if (st->owner == _local_company) IConsolePrint(CC_DEFAULT, "{}: {}", st->index, GetString(STR_STATION_NAME, st->index));
		}
		return true;
	}

	if (sub == "towns") {
		for (const Town *t : Town::Iterate()) {
			IConsolePrint(CC_DEFAULT, "{}: {}", t->index, GetString(STR_TOWN_NAME, t->index));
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
			IConsolePrint(available ? CC_DEFAULT : CC_INFO, "{} {} ({}){}{}{}", available ? '+' : '-', action.name, GetString(action.label),
					action.IsActive(*target) ? " [on]" : "", action.IsShown(*target) ? "" : " [hidden]",
					action.cost != nullptr ? fmt::format(" cost={}", action.cost(*target)) : std::string{});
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
	RegisterMobileTouchConsoleCommands();
}
