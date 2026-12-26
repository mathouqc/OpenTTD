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
 * - Buttons are at least #MOBILE_MIN_BUTTON_SIZE wide and tall, so a finger hits them.
 * - A press on a button acts when the finger lifts, not when it lands. Moving the finger
 *   first drags the window instead, from anywhere on it, as from its title bar. Moving
 *   it up or down over a list that scrolls scrolls the list. Holding the finger still
 *   for a moment acts on the press as without the mobile interface, so what follows a
 *   press still works: drag a wagon in a depot or an order to move it, drag a slider.
 *   Scrollbars, edit boxes, the resize box and the small map act on the press at once.
 * - A window let go far enough past the left or right edge of the screen closes. It is
 *   drawn darker while it would.
 *
 * Inspired by pelya's Android port of OpenTTD, which does the same without title bars.
 */

#include "../stdafx.h"
#include "mobile_window.h"
#include "../window_gui.h"
#include "../gfx_func.h"
#include "../settings_type.h"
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
/** How far past the edge of the screen, before interface scaling, a window must be let go to close; less for a window narrower than twice this. */
static constexpr int CLOSE_DISTANCE = 60;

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
 * Enlarge a button so a finger can hit it. Called when a window is laid out.
 * @param w Window of the button.
 * @param type Type of the widget.
 * @param[in,out] size Smallest size of the widget; a hidden widget (size 0) stays hidden.
 */
void MobileEnlargeButton(const Window *w, WidgetType type, Dimension &size)
{
	if (size.width == 0 || size.height == 0 || !IsFingerWindow(w)) return;

	uint min_size = ScaleGUITrad(MOBILE_MIN_BUTTON_SIZE);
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

/** Forget the press held back, e.g. when a second finger turns it into a pinch. */
void MobileCancelPendingClick()
{
	_pending_click.reset();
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
 * Called from the mouse loop, before the window under the cursor gets a click.
 * @return Whether the mouse event was used.
 */
EventState MobileHandlePendingClick()
{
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

	/* Drag the window, as from its title bar. That focuses the window, which closes an open dropdown. */
	_pending_click.reset();
	if (!w->window_desc.flags.Test(WindowDefaultFlag::NoFocus)) SetFocusedWindow(w);
	StartWindowDrag(w);
	return EventState::Handled;
}

/**
 * Whether a window let go at this place closes, being far enough past the left or right edge of the screen.
 * @param left Left edge of the window.
 * @param width Width of the window.
 * @param screen_width Width of the screen.
 * @param max_needed How far past the edge is always enough; a narrow window needs only half its width.
 * @return Whether it closes.
 */
bool MobileHiddenWidthCloses(int left, int width, int screen_width, int max_needed)
{
	int hidden = std::max(-left, left + width - screen_width);
	return hidden > 0 && hidden >= std::min(width / 2, max_needed);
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
 * Whether a window, being let go, closes because it is dragged off the side of the screen.
 * Sticky windows and windows without a close button stay.
 * @param w The window.
 * @return Whether to close it.
 */
bool MobileWindowDraggedOffSide(const Window *w)
{
	if (!_settings_client.gui.mobile_ui || w->flags.Test(WindowFlag::Sticky) || !HasWidgetOfType(w, WWT_CLOSEBOX)) return false;
	return MobileHiddenWidthCloses(w->left, w->width, _screen.width, ScaleGUITrad(CLOSE_DISTANCE));
}

/**
 * Draw a window darker while it is dragged far enough off the side to close when let go.
 * @param w The window, just painted.
 */
void MobileDrawCloseHint(const Window *w)
{
	if (!w->flags.Test(WindowFlag::Dragging) || !MobileWindowDraggedOffSide(w)) return;
	GfxFillRect(0, 0, w->width - 1, w->height - 1, PALETTE_TO_TRANSPARENT, FillRectMode::Recolour);
}
