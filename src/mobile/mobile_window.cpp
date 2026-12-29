/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_window.cpp Windows made for fingers in the mobile-ui fork.
 *
 * With the mobile interface on, in windows that have a title bar:
 * - Buttons are at least as wide and tall as the smallest button size setting, so a finger hits them;
 *   dropdown list items are at least that tall.
 * - A press on a button acts when the finger lifts, not when it lands. Moving the finger
 *   first drags the window instead, from anywhere on it, as from its title bar. Moving
 *   it up or down over a list that scrolls scrolls the list. Holding the finger still
 *   for a moment acts on the press as without the mobile interface, so what follows a
 *   press still works: drag a wagon in a depot or an order to move it, drag a slider.
 *   Scrollbars, edit boxes, the resize box and the small map act on the press at once.
 *   A map view inside a window (vehicle, station, town...) is no exception: lifting the finger
 *   acts on it, moving drags the window rather than the map view.
 * - A window let go with the finger at the left or right edge of the screen closes. It is
 *   drawn darker while it would.
 *
 * On the map, when one finger drags it (the Android app's scroll mode), a press is also held
 * back. Without a build tool, lifting the finger acts as the press would (select a vehicle,
 * station or town) and moving it drags the map, wherever it started. With a build tool, lifting
 * the finger places one piece and moving it draws from where it landed, as a mouse drag does;
 * two fingers drag the map instead (see mobile_touch.cpp).
 *
 * Inspired by pelya's Android port of OpenTTD, which does the same without title bars.
 */

#include "../stdafx.h"
#include "mobile_window.h"
#include "../window_gui.h"
#include "../gfx_func.h"
#include "../settings_type.h"
#include "../tilehighlight_func.h"
#include "../viewport_func.h"
#include "../window_func.h"
#include "../zoom_func.h"
#include "../widgets/smallmap_widget.h"
#include "../table/sprites.h"

#include <chrono>
#include <optional>

#include "../safeguards.h"

/** How far the finger must move, before interface scaling, before a press drags rather than taps. */
static constexpr int DRAG_THRESHOLD = 8;
/** How long the finger must stay still for a press to act at once, as without the mobile interface. */
static constexpr std::chrono::milliseconds HOLD_DURATION{400};
/** How close to the left or right edge of the screen, before interface scaling, the finger must let go of a window to close it. */
static constexpr int CLOSE_EDGE = 24;

/**
 * Whether a window has a widget of a type.
 * @param w The window.
 * @param type The widget type.
 * @return Whether one is shown.
 */
static bool HasWidgetOfType(const Window *w, WidgetType type)
{
	return w->nested_root != nullptr && w->nested_root->GetWidgetOfType(type) != nullptr;
}

/**
 * Whether a window gets the finger handling: one that can be moved by its title bar.
 * The on-screen keyboard is left out: its keys must act on the press, as they are typed fast.
 * @param w The window.
 * @return Whether its buttons are enlarged and act on release.
 */
static bool IsFingerWindow(const Window *w)
{
	if (!_settings_client.gui.mobile_ui) return false;
	if (w->window_class == WindowClass::OnScreenKeyboard) return false;
	return HasWidgetOfType(w, WWT_CAPTION);
}

/**
 * Smallest height of a dropdown list item, so a finger can pick it: the smallest button size.
 * Each item type takes the larger of its own height and this one; dividers are not made taller.
 * @return The height, or 0 to keep the original heights.
 */
uint MobileDropDownItemHeight()
{
	if (!_settings_client.gui.mobile_ui || _settings_client.gui.min_button_size == 0) return 0;
	return ScaleGUITrad(_settings_client.gui.min_button_size);
}

/**
 * Enlarge a button so a finger can hit it. Called when a window is laid out.
 * @param w Window of the button.
 * @param type Type of the widget.
 * @param[in,out] size Smallest size of the widget; a hidden widget (size 0) stays hidden.
 */
void MobileEnlargeButton(const Window *w, WidgetType type, Dimension &size)
{
	if (size.width == 0 || size.height == 0 || _settings_client.gui.min_button_size == 0 || !IsFingerWindow(w)) return;

	uint min_size = ScaleGUITrad(_settings_client.gui.min_button_size);
	switch (type) {
		case WWT_IMGBTN:
		case WWT_IMGBTN_2:
		case WWT_ARROWBTN:
		case WWT_TEXTBTN:
		case WWT_TEXTBTN_2:
		case WWT_BOOLBTN:
		case WWT_IMGTEXTBTN:
		case WWT_PUSHTXTBTN:
		case WWT_PUSHIMGBTN:
		case WWT_PUSHARROWBTN:
		case WWT_DROPDOWN:
		case NWID_BUTTON_DROPDOWN:
		case NWID_PUSHBUTTON_DROPDOWN:
		case WWT_CLOSEBOX:
		case WWT_STICKYBOX:
		case WWT_SHADEBOX:
		case WWT_DEFSIZEBOX:
		case WWT_DEBUGBOX:
		case WWT_RESIZEBOX:
			size.width = std::max(size.width, min_size);
			size.height = std::max(size.height, min_size);
			break;

		case WWT_EDITBOX:
		case WWT_CAPTION:
			size.height = std::max(size.height, min_size);
			break;

		default:
			break;
	}
}

/** A press on a window, waiting to see whether it is a tap or a drag. */
struct PendingClick {
	Window *w; ///< The window pressed.
	WindowClass cls; ///< Class of the window, to notice when it closed.
	WindowNumber number; ///< Number of the window, to notice when it closed.
	Point pos; ///< Where it was pressed, relative to the window.
	int click_count; ///< 2 for a double click.
	Point start; ///< Where it was pressed, on the screen.
	std::chrono::steady_clock::time_point time; ///< When it was pressed.
	bool scrolling = false; ///< Whether the finger scrolls a list.
	WidgetID scrollbar = INVALID_WIDGET; ///< Scrollbar of the list the finger scrolls.
	int start_position = 0; ///< Position of that scrollbar when the finger started scrolling.
	int row_height = 1; ///< Height of a row of that list, in pixels.
};

static std::optional<PendingClick> _pending_click; ///< The press waiting for the finger to lift or move.

/**
 * Whether a press on a widget must act at once, as without the mobile interface.
 * @param w The window.
 * @param nw The widget pressed.
 * @return Whether it must not wait for the finger to lift.
 */
static bool MustActOnPress(const Window *w, const NWidgetCore *nw)
{
	switch (nw->type) {
		case NWID_VSCROLLBAR:
		case NWID_HSCROLLBAR:
		case WWT_EDITBOX:
		case WWT_CAPTION:
		case WWT_RESIZEBOX:
		case NWID_VIEWPORT:
			return true;
		default:
			break;
	}
	return w->window_class == WindowClass::SmallMap && nw->GetIndex() == WID_SM_MAP;
}

/**
 * A left press on a window. In the mobile interface, hold it back until the finger lifts or moves.
 * @param w The window.
 * @param x Horizontal position of the press, relative to the window.
 * @param y Vertical position of the press, relative to the window.
 * @param click_count 2 for a double click.
 * @return Whether the press is held back; otherwise the caller dispatches it now.
 */
bool MobileDeferWindowClick(Window *w, int x, int y, int click_count)
{
	if (!IsFingerWindow(w)) return false;
	const NWidgetCore *nw = w->nested_root->GetWidgetFromPos(x, y);
	if (nw != nullptr && MustActOnPress(w, nw)) return false;

	_pending_click = PendingClick{w, w->window_class, w->window_number, {x, y}, click_count, _cursor.pos, std::chrono::steady_clock::now()};
	return true;
}

/** A left press on a map view, held back until the finger lifts or moves. */
struct PendingMapPress {
	WindowClass cls; ///< Class of the window with the map view.
	WindowNumber number; ///< Number of the window with the map view.
	Point pos; ///< Screen position of the press.
};

static std::optional<PendingMapPress> _pending_map_press; ///< The map press held back, if any.

/**
 * A left press on a map view. In the mobile interface, hold it back until the finger lifts or
 * moves: on the main map when one finger drags the map, and always on a map view inside a window
 * (vehicle, station, town...), where moving drags the window as from anywhere else in it.
 * @param w The window with the map view.
 * @param x Horizontal position of the press on the screen.
 * @param y Vertical position of the press on the screen.
 * @return Whether the press is held back; otherwise the caller handles it now.
 */
bool MobileDeferViewportClick(const Window *w, int x, int y)
{
	if (!_settings_client.gui.mobile_ui) return false;
	if (!IsFingerWindow(w) && (_settings_client.gui.scroll_mode != ViewportScrollMode::MapLMB || w->flags.Test(WindowFlag::DisableVpScroll))) return false;
	_pending_map_press = PendingMapPress{w->window_class, w->window_number, {x, y}};
	return true;
}

/** Forget the presses held back, e.g. when a second finger turns them into a pinch. */
void MobileCancelPendingClick()
{
	_pending_click.reset();
	_pending_map_press.reset();
}

/** @return Whether a build tool, or a tool that picks a vehicle, waits for a click on the map. */
static bool IsPlacingObject()
{
	return (_thd.place_mode & HT_DRAG_MASK) != HT_NONE || (_thd.place_mode & HT_VEHICLE);
}

/**
 * Drag a window, as from its title bar, from where the finger landed so the window moves the whole
 * way the finger did. That focuses the window, which closes an open dropdown.
 * @param w The window.
 * @param start Screen position where the finger landed.
 */
static void DragWindowFrom(Window *w, Point start)
{
	if (!w->window_desc.flags.Test(WindowDefaultFlag::NoFocus)) SetFocusedWindow(w);
	Point cursor = _cursor.pos;
	_cursor.pos = start;
	StartWindowDrag(w);
	_cursor.pos = cursor;
}

/**
 * Act on a map press where the finger landed, as the original does at once.
 * @param vp The map view.
 * @param pos Screen position of the press.
 */
static void ActOnMapPress(const Viewport &vp, Point pos)
{
	/* Build tools place at the tile under the cursor; point it where the finger landed. */
	Point cursor = _cursor.pos;
	_cursor.pos = pos;
	HandleViewportClicked(vp, pos.x, pos.y);
	_cursor.pos = cursor;
}

/**
 * Follow the map press held back: act when the finger lifts; when it moves, drag the map, or
 * with a build tool draw from where it landed.
 * @return Whether the mouse event was used.
 */
static EventState HandlePendingMapPress()
{
	if (!_pending_map_press.has_value()) return EventState::NotHandled;
	PendingMapPress press = *_pending_map_press;
	Window *w = FindWindowById(press.cls, press.number);
	const Viewport *vp = w == nullptr ? nullptr : IsPtInWindowViewport(w, press.pos.x, press.pos.y);
	if (!_settings_client.gui.mobile_ui || vp == nullptr) {
		_pending_map_press.reset();
		return EventState::NotHandled;
	}

	if (!_left_button_down) {
		/* The finger lifted: a tap. */
		_pending_map_press.reset();
		ActOnMapPress(*vp, press.pos);
		return EventState::Handled;
	}

	int dx = _cursor.pos.x - press.pos.x;
	int dy = _cursor.pos.y - press.pos.y;
	int threshold = ScaleGUITrad(DRAG_THRESHOLD);
	if (std::abs(dx) < threshold && std::abs(dy) < threshold) return EventState::Handled;

	_pending_map_press.reset();
	if (IsPlacingObject()) {
		/* Start the tool's drag where the finger landed; it follows the finger from now on. */
		ActOnMapPress(*vp, press.pos);
		return EventState::Handled;
	}

	if (IsFingerWindow(w)) {
		/* A map view inside a window: drag the window. */
		DragWindowFrom(w, press.pos);
		return EventState::Handled;
	}

	/* Drag the map, by the whole distance the finger moved so the map stays under it. */
	_scrolling_viewport = true;
	_cursor.fix_at = false;
	_cursor.delta = {dx, dy};
	return EventState::NotHandled;
}

/**
 * Start scrolling a list with the finger, if the press was on a list that scrolls up and down.
 * @param click The press.
 * @return Whether the finger now scrolls a list.
 */
static bool StartFingerScroll(PendingClick &click)
{
	NWidgetCore *nw = click.w->nested_root->GetWidgetFromPos(click.pos.x, click.pos.y);
	if (nw == nullptr || nw->GetScrollbarIndex() < 0) return false;
	const Scrollbar *sb = click.w->GetScrollbar(nw->GetScrollbarIndex());
	if (sb == nullptr || !sb->IsVertical() || sb->GetCount() <= sb->GetCapacity()) return false;

	click.scrolling = true;
	click.scrollbar = nw->GetScrollbarIndex();
	click.start_position = sb->GetPosition();
	click.row_height = nw->resize_y > 0 ? static_cast<int>(nw->resize_y) : std::max(1, static_cast<int>(nw->current_y) / std::max(1, sb->GetCapacity()));
	return true;
}

/**
 * Follow the press held back: tap when the finger lifts, drag the window or scroll a list when it moves.
 * Also follows a map press held back.
 * Called from the mouse loop, before the window under the cursor gets a click.
 * @return Whether the mouse event was used.
 */
EventState MobileHandlePendingClick()
{
	if (HandlePendingMapPress() == EventState::Handled) return EventState::Handled;
	if (!_pending_click.has_value()) return EventState::NotHandled;
	PendingClick &click = *_pending_click;
	if (!_settings_client.gui.mobile_ui || FindWindowById(click.cls, click.number) != click.w) {
		_pending_click.reset();
		return EventState::NotHandled;
	}
	Window *w = click.w;

	if (!_left_button_down) {
		/* The finger lifted. */
		PendingClick released = click;
		_pending_click.reset();
		if (!released.scrolling) DispatchLeftClickEvent(w, released.pos.x, released.pos.y, released.click_count);
		return EventState::Handled;
	}

	int dx = _cursor.pos.x - click.start.x;
	int dy = _cursor.pos.y - click.start.y;

	if (click.scrolling) {
		Scrollbar *sb = w->GetScrollbar(click.scrollbar);
		if (sb->SetPosition(MobileFingerScrollPosition(click.start_position, dy, click.row_height))) {
			w->OnScrollbarScroll(click.scrollbar);
			w->SetDirty();
		}
		return EventState::Handled;
	}

	int threshold = ScaleGUITrad(DRAG_THRESHOLD);
	if (std::abs(dx) < threshold && std::abs(dy) < threshold) {
		if (std::chrono::steady_clock::now() < click.time + HOLD_DURATION) return EventState::Handled;
		/* Held still: act on the press now, with the finger still down, so a drag that follows works as with a mouse. */
		PendingClick held = click;
		_pending_click.reset();
		DispatchLeftClickEvent(w, held.pos.x, held.pos.y, held.click_count);
		return EventState::Handled;
	}

	if (std::abs(dy) > std::abs(dx) && StartFingerScroll(click)) return EventState::Handled;

	/* Drag the window, as from its title bar. */
	Point start = click.start;
	_pending_click.reset();
	DragWindowFrom(w, start);
	return EventState::Handled;
}

/**
 * Whether a finger letting go of a window here closes it, being at the left or right edge of the screen.
 * @param x Horizontal position of the finger.
 * @param screen_width Width of the screen.
 * @param edge How close to the edge the finger must be.
 * @return Whether the window closes.
 */
bool MobileFingerAtSide(int x, int screen_width, int edge)
{
	return x < edge || x >= screen_width - edge;
}

/**
 * Position of a list scrolled by a finger.
 * @param start_position Position of the list when the finger started scrolling, in rows.
 * @param finger_moved How far the finger moved down since then, in pixels; negative for up.
 * @param row_height Height of a row, in pixels.
 * @return New position, before clamping to the list; the list follows the finger, so moving down shows earlier rows.
 */
int MobileFingerScrollPosition(int start_position, int finger_moved, int row_height)
{
	return start_position - finger_moved / std::max(1, row_height);
}

/**
 * Whether a window, being let go, closes because the finger drags it to the side of the screen.
 * Sticky windows and windows without a close button stay.
 * @param w The window.
 * @return Whether to close it.
 */
bool MobileWindowDraggedOffSide(const Window *w)
{
	if (!_settings_client.gui.mobile_ui || w->flags.Test(WindowFlag::Sticky) || !HasWidgetOfType(w, WWT_CLOSEBOX)) return false;
	return MobileFingerAtSide(_cursor.pos.x, _screen.width, ScaleGUITrad(CLOSE_EDGE));
}

/**
 * Draw a window darker while it is dragged to the side, where it closes when let go.
 * @param w The window, just painted.
 */
void MobileDrawCloseHint(const Window *w)
{
	if (!w->flags.Test(WindowFlag::Dragging) || !MobileWindowDraggedOffSide(w)) return;
	GfxFillRect(0, 0, w->width - 1, w->height - 1, PALETTE_TO_TRANSPARENT, FillRectMode::Recolour);
}
