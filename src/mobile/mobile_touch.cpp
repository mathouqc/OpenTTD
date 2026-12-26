/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_touch.cpp Touch gestures of the mobile-ui fork: pinch to zoom, two fingers to drag the map.
 *
 * The video driver turns the first finger into mouse events, so one finger already taps and drags
 * the map. This file follows the first two fingers: when a second one lands, the first finger's
 * mouse press is released (so the map stops following it), the change in distance between the
 * two fingers zooms the main view around their midpoint, and moving their midpoint drags the map.
 * Two fingers are how to drag the map while a build tool is open, since one finger draws then.
 *
 * Known limits: a build or demolish drag that one finger already started is cancelled with its tool
 * when a second finger lands; and the finger left on the screen after a pinch does not drag the map
 * until it is lifted.
 */

#include "../stdafx.h"
#include "mobile_touch.h"
#include "mobile_selection_gui.h"
#include "mobile_window.h"
#include "../gfx_func.h"
#include "../openttd.h"
#include "../settings_type.h"
#include "../tilehighlight_func.h"
#include "../vehicle_base.h"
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
	if (!this->IsPinching()) return 0;
	if (this->base_distance < 1) {
		/* The fingers landed on the same spot: measure from where they first separate. */
		this->base_distance = this->Distance();
		return 0;
	}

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

	/* With the point away from the map's tiles the original does not zoom; zoom around the centre of the view instead. */
	if (w->viewport->zoom == before) DoZoomInOutWindow(in ? ZOOM_IN : ZOOM_OUT, w);
}

/**
 * Drag the main view by how far the fingers' midpoint moved.
 * @param dx Horizontal movement of the midpoint in pixels.
 * @param dy Vertical movement of the midpoint in pixels.
 */
static void DragMainView(int dx, int dy)
{
	if (dx == 0 && dy == 0) return;
	Window *w = GetMainWindow();
	if (w->viewport->follow_vehicle != VehicleID::Invalid()) {
		/* Stop following the vehicle where it is, as a one finger drag does. */
		const Vehicle *v = Vehicle::Get(w->viewport->follow_vehicle)->GetMovingFront();
		ScrollMainWindowTo(v->x_pos, v->y_pos, v->z_pos, true);
	}
	w->OnScroll({-dx, -dy});
}

static MobilePinchTracker _pinch; ///< Fingers on the screen.
static bool _pinch_zooms_map = false; ///< Whether the fingers' midpoint was over the map, rather than over a window, when the pinch started.
static Point _pinch_midpoint; ///< Midpoint of the fingers, in whole pixels, when the map was last dragged by them.

/**
 * Handle a touch screen event from the video driver.
 * @param event What happened.
 * @param finger Identifier of the finger.
 * @param x Horizontal position in pixels.
 * @param y Vertical position in pixels.
 * @param fingers_down Number of fingers on the screen after this event, as the video driver counts them.
 */
void MobileHandleTouch(MobileTouchEvent event, int64_t finger, float x, float y, int fingers_down)
{
	if (!_settings_client.gui.mobile_ui || _game_mode == GameMode::Menu) {
		_pinch.Reset();
		return;
	}

	switch (event) {
		case MobileTouchEvent::Down:
			/* Alone on the screen: forget fingers whose release was missed, e.g. when the app went to the background. */
			if (fingers_down <= 1) _pinch.Reset();
			if (!_pinch.FingerDown(finger, x, y)) break;
			/* Second finger. A build or demolish drag started by the first finger would be carried out
			 * when its press is released below; cancel the tool instead. */
			if (_special_mouse_mode == SpecialMouseMode::Sizing || _special_mouse_mode == SpecialMouseMode::Dragging) ResetObjectToPlace();
			/* Stop the first finger's mouse drag, and keep the selection. */
			_left_button_down = false;
			_left_button_clicked = false;
			MobileCancelEmptyMapTap();
			MobileCancelPendingClick();
			{
				auto [mx, my] = _pinch.Midpoint();
				_pinch_midpoint = {static_cast<int>(mx), static_cast<int>(my)};
				_pinch_zooms_map = FindWindowFromPt(_pinch_midpoint.x, _pinch_midpoint.y) == GetMainWindow();
			}
			break;

		case MobileTouchEvent::Motion: {
			int steps = _pinch.FingerMotion(finger, x, y);
			if (!_pinch.IsPinching() || !_pinch_zooms_map) break;
			auto [mx, my] = _pinch.Midpoint();
			Point pt = {static_cast<int>(mx), static_cast<int>(my)};
			DragMainView(pt.x - _pinch_midpoint.x, pt.y - _pinch_midpoint.y);
			_pinch_midpoint = pt;
			for (; steps > 0; steps--) ZoomMainViewAt(true, pt);
			for (; steps < 0; steps++) ZoomMainViewAt(false, pt);
			break;
		}

		case MobileTouchEvent::Up:
			_pinch.FingerUp(finger);
			break;
	}
}
