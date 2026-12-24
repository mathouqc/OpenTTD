/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_action_test.cpp Tests of the action list of the mobile-ui fork.
 * Whether each action does what its original button does is tested in a
 * running game, by regression/mobile_actions.
 */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "mobile_action.h"

#include <set>
#include "../table/strings.h"

#include "../safeguards.h"

TEST_CASE("MobileAction - list is complete and in ID order")
{
	auto actions = GetMobileActions();
	CHECK(actions.size() == to_underlying(MobileActionID::End));
	for (size_t i = 0; i < actions.size(); i++) {
		CHECK(to_underlying(actions[i].id) == i);
		CHECK(&GetMobileAction(actions[i].id) == &actions[i]);
	}
}

TEST_CASE("MobileAction - every action is complete")
{
	for (const MobileAction &action : GetMobileActions()) {
		INFO(action.name);
		CHECK(!action.name.empty());
		CHECK(action.label != INVALID_STRING_ID);
		CHECK(action.icon != nullptr);
		CHECK(action.is_available != nullptr);
		CHECK(action.execute != nullptr);
	}
}

TEST_CASE("MobileAction - names are unique and found")
{
	std::set<std::string_view> names;
	for (const MobileAction &action : GetMobileActions()) {
		INFO(action.name);
		CHECK(names.insert(action.name).second);
		CHECK(FindMobileAction(action.name) == &action);
	}
	CHECK(FindMobileAction("no.such_action") == nullptr);
	CHECK(FindMobileAction("") == nullptr);
}

TEST_CASE("MobileAction - nothing is available outside a game")
{
	/* No company and no vehicles exist, so no action may be offered or run. */
	CHECK(GetAvailableMobileActions(MobileActionTarget::Company()).empty());
	CHECK(GetAvailableMobileActions(MobileActionTarget::Vehicle(VehicleID::Begin())).empty());
	CHECK(GetAvailableMobileActions(MobileActionTarget::Vehicle(VehicleID::Invalid())).empty());
	for (const MobileAction &action : GetMobileActions()) {
		INFO(action.name);
		CHECK_FALSE(ExecuteMobileAction(action.id, MobileActionTarget::Company()));
		CHECK_FALSE(ExecuteMobileAction(action.id, MobileActionTarget::Vehicle(VehicleID::Begin())));
	}
}

TEST_CASE("MobileAction - targets of the wrong type are refused")
{
	for (const MobileAction &action : GetMobileActions()) {
		INFO(action.name);
		MobileActionTarget wrong = action.target_type == MobileActionTargetType::Company ? MobileActionTarget::Vehicle(VehicleID::Begin()) : MobileActionTarget::Company();
		CHECK_FALSE(action.IsAvailable(wrong));
	}
}
