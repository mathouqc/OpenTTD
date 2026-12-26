/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_window_test.cpp Tests of the finger handling of windows in the mobile-ui fork. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "mobile_window.h"

#include "../safeguards.h"

TEST_CASE("MobileHiddenWidthCloses - a window on the screen stays")
{
	CHECK_FALSE(MobileHiddenWidthCloses(0, 300, 1000, 60));
	CHECK_FALSE(MobileHiddenWidthCloses(700, 300, 1000, 60));
	CHECK_FALSE(MobileHiddenWidthCloses(-59, 300, 1000, 60));
	CHECK_FALSE(MobileHiddenWidthCloses(759, 300, 1000, 60));
}

TEST_CASE("MobileHiddenWidthCloses - far enough past the left or right edge closes")
{
	CHECK(MobileHiddenWidthCloses(-60, 300, 1000, 60));
	CHECK(MobileHiddenWidthCloses(760, 300, 1000, 60));
	CHECK(MobileHiddenWidthCloses(-250, 300, 1000, 60));
}

TEST_CASE("MobileHiddenWidthCloses - a narrow window needs half its width past the edge")
{
	CHECK_FALSE(MobileHiddenWidthCloses(-39, 80, 1000, 60));
	CHECK(MobileHiddenWidthCloses(-40, 80, 1000, 60));
	CHECK(MobileHiddenWidthCloses(960, 80, 1000, 60));
}

TEST_CASE("MobileFingerScrollPosition - the list follows the finger by whole rows")
{
	CHECK(MobileFingerScrollPosition(10, 0, 20) == 10);
	CHECK(MobileFingerScrollPosition(10, 19, 20) == 10);
	CHECK(MobileFingerScrollPosition(10, 20, 20) == 9); // finger down: earlier rows
	CHECK(MobileFingerScrollPosition(10, -45, 20) == 12); // finger up: later rows
	CHECK(MobileFingerScrollPosition(10, 5, 0) == 5); // a row height of 0 counts as 1 pixel
}
