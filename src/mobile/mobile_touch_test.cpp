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

/** Test MobilePinchTracker: one finger never zooms. */
TEST_CASE("MobilePinchTracker - one finger never zooms")
{
	MobilePinchTracker pinch;
	CHECK_FALSE(pinch.FingerDown(1, 100, 100));
	CHECK_FALSE(pinch.IsPinching());
	CHECK(pinch.FingerMotion(1, 500, 500) == 0);
}

/** Test MobilePinchTracker: spreading zooms in and pinching zooms out. */
TEST_CASE("MobilePinchTracker - spreading zooms in and pinching zooms out")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 100, 100);
	CHECK(pinch.FingerDown(2, 200, 100)); // 100 px apart
	CHECK(pinch.IsPinching());

	CHECK(pinch.FingerMotion(2, 215, 100) == 0); // 115 px: below one step
	CHECK(pinch.FingerMotion(2, 225, 100) == 1); // 125 px >= 100 * 1.1875 = 118.75: one step in
	CHECK(pinch.FingerMotion(2, 235, 100) == 0); // 135 px: below 118.75 * 1.1875 = 141.02, no repeat for the same step
	CHECK(pinch.FingerMotion(2, 205, 100) == 0); // 105 px: still above 118.75 / 1.1875 = 100
	CHECK(pinch.FingerMotion(2, 195, 100) == -1); // 95 px: one step out
}

/** Test MobilePinchTracker: a large spread gives several steps at once. */
TEST_CASE("MobilePinchTracker - a large spread gives several steps at once")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 0, 0);
	pinch.FingerDown(2, 100, 0);
	CHECK(pinch.FingerMotion(2, 150, 0) == 2); // 150 px >= 100 * 1.1875 * 1.1875 = 141.02
}

/** Test MobilePinchTracker: the midpoint when a finger lifts or a third one lands. */
TEST_CASE("MobilePinchTracker - the midpoint when a finger lifts or a third one lands")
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
	CHECK(pinch.FingerMotion(4, 1020, 900) == 1); // 120 px

	pinch.Reset();
	CHECK_FALSE(pinch.IsPinching());
}

/** Test MobilePinchTracker: fingers landing on the same spot. */
TEST_CASE("MobilePinchTracker - fingers landing on the same spot")
{
	MobilePinchTracker pinch;
	pinch.FingerDown(1, 100, 100);
	CHECK(pinch.FingerDown(2, 100, 100)); // 0 px apart
	CHECK(pinch.FingerMotion(2, 110, 100) == 0); // first separation sets the base: 10 px
	CHECK(pinch.FingerMotion(2, 112, 100) == 1); // 12 px: one step in
}

/** Test MobilePinchTracker: lifting the first finger keeps the second. */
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
	CHECK(pinch.FingerMotion(3, 180, 0) == 1); // 120 px
}
