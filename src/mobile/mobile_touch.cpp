/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_touch.cpp Touch gestures of the mobile-ui fork: pinch to zoom.
 *
 * The video driver turns the first finger into mouse events, so one finger already taps and drags
 * the map. This file follows all fingers: when a second one lands, the first finger's mouse press
 * is released (so the map stops following it) and the change in distance between the two fingers
 * zooms the main view around their midpoint.
 */

#include "../stdafx.h"
#include "mobile_touch.h"
#include "mobile_selection_gui.h"
#include "../gfx_func.h"
#include "../openttd.h"
#include "../settings_type.h"
#include "../viewport_func.h"
#include "../window_func.h"
#include "../window_gui.h"

#include <cmath>

#include "../safeguards.h"

/**
 * A finger touched the screen.
 * @param id Identifier of the finger.
 * @param x Horizontal position in pixels.
 * @param y Vertical position in pixels.
 * @return Whether this finger started a pinch, being the second one on the screen.
 */
bool MobilePinchTracker::FingerDown(int64_t id, float x, float y)
{
	for (auto &finger : this->fingers) {
		if (finger.has_value()) continue;
		finger = Finger{id, x, y};
		if (!this->IsPinching()) return false;
		this->base_distance = this->Distance();
		return true;
	}
	return false;
}

/**
 * A finger moved.
 * @param id Identifier of the finger.
 * @param x Horizontal position in pixels.
 * @param y Vertical position in pixels.
 * @return Zoom levels to change: positive to zoom in, negative to zoom out, 0 for none.
 */
int MobilePinchTracker::FingerMotion(int64_t id, float x, float y)
{
	for (auto &finger : this->fingers) {
		if (!finger.has_value() || finger->id != id) continue;
		finger->x = x;
		finger->y = y;
	}
	if (!this->IsPinching() || this->base_distance < 1) return 0;

	int steps = 0;
	float distance = this->Distance();
	while (distance >= this->base_distance * ZOOM_STEP_RATIO) {
		this->base_distance *= ZOOM_STEP_RATIO;
		steps++;
	}
	while (distance <= this->base_distance / ZOOM_STEP_RATIO) {
		this->base_distance /= ZOOM_STEP_RATIO;
		steps--;
	}
	return steps;
}

/**
 * A finger left the screen. This ends the pinch if it was one of the two.
 * @param id Identifier of the finger.
 */
void MobilePinchTracker::FingerUp(int64_t id)
{
	for (auto &finger : this->fingers) {
		if (finger.has_value() && finger->id == id) finger.reset();
	}
}

/** Forget all fingers. */
void MobilePinchTracker::Reset()
{
	this->fingers = {};
	this->base_distance = 0;
}

/** @return Midpoint between the two fingers; only valid while pinching. */
std::pair<float, float> MobilePinchTracker::Midpoint() const
{
	return {(this->fingers[0]->x + this->fingers[1]->x) / 2, (this->fingers[0]->y + this->fingers[1]->y) / 2};
}

/** @return Distance between the two fingers; only valid while pinching. */
float MobilePinchTracker::Distance() const
{
	return std::hypot(this->fingers[0]->x - this->fingers[1]->x, this->fingers[0]->y - this->fingers[1]->y);
}

/**
 * Zoom the main view one level around a point of the screen.
 * @param in Whether to zoom in.
 * @param pt Point to zoom around.
 */
static void ZoomMainViewAt(bool in, Point pt)
{
	Window *w = GetMainWindow();
	ZoomLevel before = w->viewport->zoom;

	/* The original zooms around the cursor; point it at the fingers for the call. */
	Point cursor = _cursor.pos;
	_cursor.pos = pt;
	ZoomInOrOutToCursorWindow(in, w);
	_cursor.pos = cursor;

	/* Away from the map's tiles the original does not zoom; zoom around the centre instead. */
	if (w->viewport->zoom == before) DoZoomInOutWindow(in ? ZOOM_IN : ZOOM_OUT, w);
}

static MobilePinchTracker _pinch; ///< Fingers on the screen.
static bool _pinch_zooms_map = false; ///< Whether the current pinch started over the map, rather than over a window.

/**
 * Handle a touch screen event from the video driver.
 * @param event What happened.
 * @param finger Identifier of the finger.
 * @param x Horizontal position in pixels.
 * @param y Vertical position in pixels.
 */
void MobileHandleTouch(MobileTouchEvent event, int64_t finger, float x, float y)
{
	if (!_settings_client.gui.mobile_ui || _game_mode == GameMode::Menu) {
		_pinch.Reset();
		return;
	}

	switch (event) {
		case MobileTouchEvent::Down:
			if (!_pinch.FingerDown(finger, x, y)) break;
			/* Second finger: stop the first finger's mouse drag, and keep the selection. */
			_left_button_down = false;
			_left_button_clicked = false;
			MobileCancelEmptyMapTap();
			{
				auto [mx, my] = _pinch.Midpoint();
				_pinch_zooms_map = FindWindowFromPt(static_cast<int>(mx), static_cast<int>(my)) == GetMainWindow();
			}
			break;

		case MobileTouchEvent::Motion: {
			int steps = _pinch.FingerMotion(finger, x, y);
			if (steps == 0 || !_pinch_zooms_map) break;
			auto [mx, my] = _pinch.Midpoint();
			Point pt = {static_cast<int>(mx), static_cast<int>(my)};
			for (; steps > 0; steps--) ZoomMainViewAt(true, pt);
			for (; steps < 0; steps++) ZoomMainViewAt(false, pt);
			break;
		}

		case MobileTouchEvent::Up:
			_pinch.FingerUp(finger);
			break;
	}
}
