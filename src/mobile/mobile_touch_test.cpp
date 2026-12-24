/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_touch_test.cpp Tests of the pinch gesture of the mobile-ui fork. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "mobile_touch.h"

#include "../safeguards.h"

TEST_CASE("MobilePinchTracker - one finger never zooms")
{
	MobilePinchTracker pinch;
	CHECK_FALSE(pinch.FingerDown(1, 100, 100));
	CHECK_FALSE(pinch.IsPinching());
	CHECK(pinch.FingerMotion(1, 500, 500) == 0);
}

TEST_CASE("MobilePinchTracker - spreading zooms in, pinching zooms out")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 100, 100);
	CHECK(pinch.FingerDown(2, 200, 100)); // 100 px apart
	CHECK(pinch.IsPinching());

	CHECK(pinch.FingerMotion(2, 240, 100) == 0); // 140 px: below one step
	CHECK(pinch.FingerMotion(2, 250, 100) == 1); // 150 px: one step in
	CHECK(pinch.FingerMotion(2, 260, 100) == 0); // no repeat for the same step
	CHECK(pinch.FingerMotion(2, 210, 100) == 0); // 110 px: still above 150 / 1.5 = 100
	CHECK(pinch.FingerMotion(2, 200, 100) == -1); // back to 100 px: one step out
}

TEST_CASE("MobilePinchTracker - a large spread gives several steps at once")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 0, 0);
	pinch.FingerDown(2, 100, 0);
	CHECK(pinch.FingerMotion(2, 230, 0) == 2); // 230 px >= 100 * 1.5 * 1.5 = 225
}

TEST_CASE("MobilePinchTracker - midpoint, lifting a finger, and a third finger")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 100, 100);
	pinch.FingerDown(2, 300, 200);
	CHECK(pinch.Midpoint() == std::pair<float, float>(200, 150));

	CHECK_FALSE(pinch.FingerDown(3, 0, 0)); // third finger is ignored
	CHECK(pinch.FingerMotion(3, 1000, 1000) == 0);

	pinch.FingerUp(2);
	CHECK_FALSE(pinch.IsPinching());
	CHECK(pinch.FingerMotion(1, 900, 900) == 0);

	/* A new second finger starts a new pinch from the current distance. */
	CHECK(pinch.FingerDown(4, 1000, 900)); // 100 px from finger 1
	CHECK(pinch.FingerMotion(4, 1050, 900) == 1); // 150 px

	pinch.Reset();
	CHECK_FALSE(pinch.IsPinching());
}

TEST_CASE("MobilePinchTracker - fingers landing on the same spot")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 100, 100);
	CHECK(pinch.FingerDown(2, 100, 100)); // 0 px apart
	CHECK(pinch.FingerMotion(2, 110, 100) == 0); // first separation sets the base: 10 px
	CHECK(pinch.FingerMotion(2, 115, 100) == 1); // 15 px: one step in
}

TEST_CASE("MobilePinchTracker - lifting the first finger keeps the second")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 0, 0);
	pinch.FingerDown(2, 100, 0);
	pinch.FingerUp(1);
	CHECK_FALSE(pinch.IsPinching());
	CHECK(pinch.FingerMotion(2, 300, 0) == 0);

	/* The second finger pairs with a new one. */
	CHECK(pinch.FingerDown(3, 200, 0)); // 100 px from finger 2
	CHECK(pinch.Midpoint() == std::pair<float, float>(250, 0));
	CHECK(pinch.FingerMotion(3, 150, 0) == 1); // 150 px
}
