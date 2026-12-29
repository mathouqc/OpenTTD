/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mobile_touch.h Touch gestures of the mobile-ui fork: pinch to zoom, two fingers to drag the map. */

#ifndef MOBILE_TOUCH_H
#define MOBILE_TOUCH_H

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

/** Kind of touch screen event, as the video driver reports it. */
enum class MobileTouchEvent : uint8_t {
	Down, ///< A finger touched the screen.
	Up, ///< A finger left the screen.
	Motion, ///< A finger moved.
};

/**
 * Follows the first two fingers on the screen and turns a pinch into zoom steps.
 * Pure logic without game state, so it can be unit tested.
 */
class MobilePinchTracker {
public:
	/** How much the distance between the fingers must grow (or shrink by its inverse) for one zoom level: 19/16, exact in a float. */
	static constexpr float ZOOM_STEP_RATIO = 1.1875f;

	bool FingerDown(int64_t id, float x, float y);
	int FingerMotion(int64_t id, float x, float y);
	void FingerUp(int64_t id);
	void Reset();

	/** @return Whether two fingers are on the screen, so a pinch is going on. */
	bool IsPinching() const { return this->fingers[0].has_value() && this->fingers[1].has_value(); }
	std::pair<float, float> Midpoint() const;

private:
	/** A finger on the screen. */
	struct Finger {
		int64_t id; ///< Identifier from the video driver.
		float x; ///< Position in pixels.
		float y; ///< Position in pixels.
	};
	std::array<std::optional<Finger>, 2> fingers; ///< The first two fingers on the screen; others are ignored.
	float base_distance = 0; ///< Distance between the fingers at the last zoom step, or when the pinch started.

	float Distance() const;
};

void MobileHandleTouch(MobileTouchEvent event, int64_t finger, float x, float y, int fingers_down);

#endif /* MOBILE_TOUCH_H */
