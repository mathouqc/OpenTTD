/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */


/**
 * @file mobile_long_press.cpp Long press on a button of the mobile-ui fork: shows its tooltip.
 *
 * Buttons act as soon as they are pressed, so a long press could not show a tooltip without
 * first using the button. In the mobile interface, a finger landing on a button is therefore
 * held back: lifted quickly, it is a normal tap; held still for LONG_PRESS_TIME, it becomes a
 * right click instead, which shows the tooltip; moved away first, it does nothing. The finger
 * covers the tooltip, so it stays open after the finger lifts, until the next touch. Everything else (the map, scrollbars, lists, text boxes) still reacts at once, since
 * dragging there must start on the press.
 */

#include "../stdafx.h"
#include "mobile_long_press.h"
#include "../gfx_func.h"
#include "../settings_type.h"
#include "../window_func.h"
#include "../window_gui.h"
#include "../zoom_func.h"
#include "../timer/timer.h"
#include "../timer/timer_window.h"

#include <chrono>

#include "../safeguards.h"

static constexpr auto LONG_PRESS_TIME = std::chrono::milliseconds(500); ///< How long a finger must stay on a button to show its tooltip.

/** What the finger on a button is doing. */
enum class LongPressState : uint8_t {
	None, ///< No finger held back.
	Pending, ///< A finger is on a button; its press is held back until it lifts or stays long enough.
	Tooltip, ///< The finger stayed: a right click is held down, showing the tooltip.
};

static LongPressState _state = LongPressState::None; ///< What the finger on a button is doing.
static Point _start_pos; ///< Where the finger landed.
static std::chrono::steady_clock::time_point _start_time; ///< When the finger landed.
static bool _keep_tooltip = false; ///< Whether the tooltip of a finished long press stays open until the next touch.

/**
 * Whether presses on this widget can wait for the finger to lift. Only buttons: other widgets
 * may start a drag on the press, or have no tooltip worth the wait.
 * @param type Type of the widget.
 * @return True for buttons.
 */
static bool IsButton(WidgetType type)
{
	if (type == WWT_PUSHBTN) return true; // A panel only when it is a push button.
	switch (type & WWT_MASK) {
		case WWT_IMGBTN:
		case WWT_IMGBTN_2:
		case WWT_ARROWBTN:
		case WWT_TEXTBTN:
		case WWT_TEXTBTN_2:
		case WWT_BOOLBTN:
		case WWT_IMGTEXTBTN:
		case WWT_DEBUGBOX:
		case WWT_SHADEBOX:
		case WWT_DEFSIZEBOX:
		case WWT_STICKYBOX:
		case WWT_CLOSEBOX:
		case WWT_DROPDOWN:
		case NWID_BUTTON_DROPDOWN:
			return true;
		default:
			return false;
	}
}

/** @return Whether the finger moved too far from where it landed to still count as a press. */
static bool MovedAway()
{
	int slop = ScaleGUITrad(10);
	return std::abs(_cursor.pos.x - _start_pos.x) > slop || std::abs(_cursor.pos.y - _start_pos.y) > slop;
}

/**
 * A finger touched the screen, at the cursor position. Hold its press back if it is on a button.
 * @return True if the press is held back, so the video driver must not pass it on.
 */
bool MobileLongPressDown()
{
	MobileLongPressCancel(); // A release that never came, e.g. when the app went to the background.
	if (_keep_tooltip) {
		_keep_tooltip = false;
		CloseWindowById(WindowClass::ToolTips, 0);
	}
	if (!_settings_client.gui.mobile_ui) return false;

	Window *w = FindWindowFromPt(_cursor.pos.x, _cursor.pos.y);
	if (w == nullptr) return false;
	const NWidgetCore *wid = w->nested_root->GetWidgetFromPos(_cursor.pos.x - w->left, _cursor.pos.y - w->top);
	if (wid == nullptr || !IsButton(wid->type)) return false;

	_state = LongPressState::Pending;
	_start_pos = _cursor.pos;
	_start_time = std::chrono::steady_clock::now();
	return true;
}

/**
 * The finger left the screen. A quick tap replays the held-back press, so the video driver's
 * release that follows completes a normal click.
 * @return True if the release is handled here, so the video driver must not pass it on.
 */
bool MobileLongPressUp()
{
	LongPressState state = _state;
	_state = LongPressState::None;

	switch (state) {
		case LongPressState::None:
			return false;

		case LongPressState::Pending:
			if (MovedAway()) return true; // Slid off the button: no click, like other touch interfaces.
			_left_button_down = true;
			HandleMouseEvents();
			return false;

		case LongPressState::Tooltip:
			_keep_tooltip = true; // The finger hid the tooltip; leave it open to be read.
			_right_button_down = false;
			HandleMouseEvents();
			return true;
	}
	return false;
}

/**
 * Whether the tooltip must stay open although the right button is up.
 * @return True after a long press, until the next touch.
 */
bool MobileKeepTooltip()
{
	return _keep_tooltip;
}

/** Forget a held-back press, e.g. when a second finger starts a pinch. */
void MobileLongPressCancel()
{
	if (_state == LongPressState::Tooltip) {
		_right_button_down = false;
		HandleMouseEvents();
	}
	_state = LongPressState::None;
}

/** Every frame: turn a held-back press into a right click once the finger stayed long enough. */
static const IntervalTimer<TimerWindow> _long_press_check(std::chrono::milliseconds(1), [](auto) {
	if (_state != LongPressState::Pending) return;
	if (MovedAway()) {
		_state = LongPressState::None;
		return;
	}
	if (std::chrono::steady_clock::now() - _start_time < LONG_PRESS_TIME) return;

	/* In the app, tooltips show on right click (hover delay 0); the tooltip closes when the right button is released. */
	_state = LongPressState::Tooltip;
	_right_button_down = true;
	_right_button_clicked = true;
	HandleMouseEvents();
});
