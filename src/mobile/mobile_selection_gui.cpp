/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_selection_gui.cpp Selection bar of the mobile-ui fork.
 *
 * With the mobile interface on, clicking a vehicle on the map selects it
 * instead of opening its window. A bar at the bottom of the screen then shows
 * its name, its status and its actions as large labelled buttons, plus a
 * button for the original window. Clicking empty map clears the selection.
 */

#include "../stdafx.h"
#include "mobile_action.h"
#include "mobile_selection_gui.h"
#include "../aircraft.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../core/geometry_func.hpp"
#include "../gfx_func.h"
#include "../palette_func.h"
#include "../settings_type.h"
#include "../strings_func.h"
#include "../train.h"
#include "../vehicle_base.h"
#include "../vehicle_gui.h"
#include "../viewport_func.h"
#include "../window_func.h"
#include "../window_gui.h"
#include "../zoom_func.h"
#include "../timer/timer.h"
#include "../timer/timer_game_economy.h"
#include "../timer/timer_window.h"
#include "../table/sprites.h"
#include "../table/strings.h"

#include "../safeguards.h"

/** Widgets of the selection bar. */
enum MobileSelectionWidgets : WidgetID {
	WID_MS_INFO, ///< Name, status and profit of the selected vehicle; click to centre the view on it.
	WID_MS_DETAILS, ///< Open the original details window (profit, reliability, cargo).
	WID_MS_WINDOW, ///< Open the original vehicle window (orders, refit, ...).
	WID_MS_CLOSE, ///< Clear the selection.
	WID_MS_ACTIONS, ///< Action buttons, drawn by the window.
};

/**
 * Status line of a vehicle, as the vehicle window shows it on its start/stop bar.
 * Copy of VehicleViewWindow::GetVehicleStatusString (vehicle_gui.cpp) without the
 * mouse-over case, so the fork doesn't need to change that window.
 * @param v Vehicle.
 * @return The status, or an empty string.
 */
static std::string GetMobileVehicleStatus(const Vehicle *v)
{
	if (v->vehstatus.Test(VehState::Crashed)) return GetString(STR_VEHICLE_STATUS_CRASHED);
	if (v->type != VehicleType::Aircraft && v->breakdown_ctr == 1) return GetString(STR_VEHICLE_STATUS_BROKEN_DOWN);

	if (v->vehstatus.Test(VehState::Stopped)) {
		if (v->type != VehicleType::Train) return GetString(STR_VEHICLE_STATUS_STOPPED);
		if (v->cur_speed != 0) return GetString(STR_VEHICLE_STATUS_TRAIN_STOPPING_VEL, PackVelocity(v->GetDisplaySpeed(), v->type));
		if (Train::From(v)->gcache.cached_power == 0) return GetString(STR_VEHICLE_STATUS_TRAIN_NO_POWER);
		return GetString(STR_VEHICLE_STATUS_STOPPED);
	}

	if (v->IsInDepot() && v->IsWaitingForUnbunching()) return GetString(STR_VEHICLE_STATUS_WAITING_UNBUNCHING);
	if (v->type == VehicleType::Train && Train::From(v)->flags.Test(VehicleRailFlag::Stuck) && !v->current_order.IsType(OT_LOADING)) return GetString(STR_VEHICLE_STATUS_TRAIN_STUCK);
	if (v->type == VehicleType::Aircraft && Aircraft::From(v)->flags.Test(VehicleAirFlag::DestinationTooFar) && !v->current_order.IsType(OT_LOADING)) return GetString(STR_VEHICLE_STATUS_AIRCRAFT_TOO_FAR);

	bool lost = v->vehicle_flags.Test(VehicleFlag::PathfinderLost);
	switch (v->current_order.GetType()) {
		case OT_GOTO_STATION:
			return GetString(lost ? STR_VEHICLE_STATUS_CANNOT_REACH_STATION_VEL : STR_VEHICLE_STATUS_HEADING_FOR_STATION_VEL,
				v->current_order.GetDestination(), PackVelocity(v->GetDisplaySpeed(), v->type));

		case OT_GOTO_DEPOT: {
			if (v->current_order.GetDestination() == DepotID::Invalid()) return {};
			auto params = MakeParameters(v->type, v->current_order.GetDestination(), PackVelocity(v->GetDisplaySpeed(), v->type));
			if (v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Halt)) {
				return GetStringWithArgs(lost ? STR_VEHICLE_STATUS_CANNOT_REACH_DEPOT_VEL : STR_VEHICLE_STATUS_HEADING_FOR_DEPOT_VEL, params);
			}
			if (v->current_order.GetDepotActionType().Test(OrderDepotActionFlag::Unbunch)) {
				return GetStringWithArgs(lost ? STR_VEHICLE_STATUS_CANNOT_REACH_DEPOT_SERVICE_VEL : STR_VEHICLE_STATUS_HEADING_FOR_DEPOT_UNBUNCH_VEL, params);
			}
			return GetStringWithArgs(lost ? STR_VEHICLE_STATUS_CANNOT_REACH_DEPOT_SERVICE_VEL : STR_VEHICLE_STATUS_HEADING_FOR_DEPOT_SERVICE_VEL, params);
		}

		case OT_LOADING:
			return GetString(STR_VEHICLE_STATUS_LOADING_UNLOADING);

		case OT_GOTO_WAYPOINT:
			return GetString(lost ? STR_VEHICLE_STATUS_CANNOT_REACH_WAYPOINT_VEL : STR_VEHICLE_STATUS_HEADING_FOR_WAYPOINT_VEL,
				v->current_order.GetDestination(), PackVelocity(v->GetDisplaySpeed(), v->type));

		case OT_LEAVESTATION:
			if (v->type != VehicleType::Aircraft) return GetString(STR_VEHICLE_STATUS_LEAVING);
			[[fallthrough]];

		default:
			if (v->GetNumManualOrders() == 0) return GetString(STR_VEHICLE_STATUS_NO_ORDERS_VEL, PackVelocity(v->GetDisplaySpeed(), v->type));
			return {};
	}
}

/**
 * Split a text into words at spaces.
 * @param text Text to split.
 * @return The words, without empty ones.
 */
static std::vector<std::string_view> SplitWords(std::string_view text)
{
	std::vector<std::string_view> words;
	while (!text.empty()) {
		size_t space = text.find(' ');
		if (space != 0) words.push_back(text.substr(0, space));
		if (space == std::string_view::npos) break;
		text.remove_prefix(space + 1);
	}
	return words;
}

/**
 * Call a function for each part of a vehicle that the map highlight marks: every part of a train or
 * road vehicle, so the whole length is marked; only the vehicle itself for ships and aircraft, whose
 * other parts are a shadow and a rotor.
 * @param v Front of the vehicle.
 * @param func Function to call with each part.
 */
template <typename F>
static void ForEachHighlightedPart(const Vehicle *v, F func)
{
	for (const Vehicle *u = v; u != nullptr; u = (v->type == VehicleType::Train || v->type == VehicleType::Road) ? u->Next() : nullptr) {
		if (u->vehstatus.Test(VehState::Hidden) || u->coord.left == INVALID_COORD) continue;
		func(u);
	}
}

/** Bar at the bottom of the screen for the selected vehicle. */
struct MobileSelectionWindow : Window {
	VehicleID vehicle = VehicleID::Invalid(); ///< Selected vehicle.
	std::vector<const MobileAction *> actions; ///< Vehicle actions, one button each, in display order.
	int button_width = 0; ///< Width of one action button.

	/** Where a press on empty map started, to close the bar only if it ends as a tap rather than a drag. */
	struct PendingTap {
		Point cursor; ///< Cursor position at the press.
		int32_t scroll_x; ///< Main viewport scroll at the press.
		int32_t scroll_y; ///< Main viewport scroll at the press.
		ZoomLevel zoom; ///< Main viewport zoom at the press.
	};
	std::optional<PendingTap> pending_tap; ///< Press on empty map that may close the bar, if any.

	MobileSelectionWindow(WindowDesc &desc, VehicleID vehicle) : Window(desc), vehicle(vehicle)
	{
		for (const MobileAction &action : GetMobileActions()) {
			if (action.target_type == MobileActionTargetType::Vehicle) this->actions.push_back(&action);
		}
		this->InitNested(0);
		this->MarkHighlightDirty();
	}

	void Close(int data = 0) override
	{
		this->MarkHighlightDirty();
		this->Window::Close(data);
	}

	/** Redraw the map where the selected vehicle is, to draw or remove its highlight. */
	void MarkHighlightDirty() const
	{
		const Vehicle *v = this->GetVehicle();
		if (v != nullptr) ForEachHighlightedPart(v, [](const Vehicle *u) { u->MarkAllViewportsDirty(); });
	}

	/** @return The selected vehicle, or nullptr if it is gone. */
	const Vehicle *GetVehicle() const
	{
		const Vehicle *v = Vehicle::GetIfValid(this->vehicle);
		return (v != nullptr && v->IsPrimaryVehicle()) ? v : nullptr;
	}

	/** @return Target of the action buttons. */
	MobileActionTarget GetTarget() const
	{
		return MobileActionTarget::Vehicle(this->vehicle);
	}

	/**
	 * Select another vehicle.
	 * @param vehicle Front of the vehicle.
	 */
	void SetVehicle(VehicleID vehicle)
	{
		this->MarkHighlightDirty();
		this->vehicle = vehicle;
		this->MarkHighlightDirty();
		this->pending_tap.reset();
		this->SetDirty();
	}

	/** The empty map was pressed: close the bar when the press ends, unless it became a drag. */
	void OnEmptyMapPressed()
	{
		const ViewportData &vp = *GetMainWindow()->viewport;
		this->pending_tap = PendingTap{_cursor.pos, vp.scrollpos_x, vp.scrollpos_y, vp.zoom};
	}

	/** @return Whether the pending press moved the cursor or the map, so it is a drag and not a tap. */
	bool PendingTapMoved() const
	{
		const int max_offset = ScaleGUITrad(10);
		const ViewportData &vp = *GetMainWindow()->viewport;
		return abs(_cursor.pos.x - this->pending_tap->cursor.x) > max_offset || abs(_cursor.pos.y - this->pending_tap->cursor.y) > max_offset ||
				vp.scrollpos_x != this->pending_tap->scroll_x || vp.scrollpos_y != this->pending_tap->scroll_y || vp.zoom != this->pending_tap->zoom;
	}

	void OnMouseLoop() override
	{
		if (!this->pending_tap.has_value()) return;
		if (this->PendingTapMoved()) {
			this->pending_tap.reset();
		} else if (!_left_button_down) {
			this->Close();
		}
	}

	Point OnInitialPosition(int16_t sm_width, int16_t sm_height, [[maybe_unused]] int window_number) override
	{
		/* Centred at the bottom of the screen, just above the status bar. */
		const Window *statusbar = FindWindowById(WindowClass::Statusbar, 0);
		int bottom = _screen.height - (statusbar != nullptr ? statusbar->height : 0);
		return {(_screen.width - sm_width) / 2, bottom - sm_height};
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		switch (widget) {
			case WID_MS_INFO:
				size.width = std::max<uint>(size.width, ScaleGUITrad(160));
				{
					/* Wide enough for the profit line with large amounts. */
					uint64_t max_value = GetParamMaxValue(1'000'000);
					StringID profit = TimerGameEconomy::UsingWallclockUnits() ? STR_VEHICLE_INFO_PROFIT_THIS_PERIOD_LAST_PERIOD : STR_VEHICLE_INFO_PROFIT_THIS_YEAR_LAST_YEAR;
					size.width = std::max(size.width, GetStringBoundingBox(GetString(profit, max_value, max_value)).width + WidgetDimensions::scaled.framerect.Horizontal());
				}
				size.height = std::max<uint>(size.height, 3 * GetCharacterHeight(FontSize::Normal) + WidgetDimensions::scaled.framerect.Vertical());
				break;

			case WID_MS_ACTIONS: {
				/* Icons depend on the vehicle type; measure them for the invalid target, which gives the train's. */
				Dimension icon = {0, 0};
				for (const MobileAction *action : this->actions) {
					icon = maxdim(icon, GetSpriteSize(action->icon(MobileActionTarget::Vehicle(VehicleID::Invalid()))));
				}
				/* Wide enough for the icon and the longest word of any label, so labels wrap between words. */
				int content_width = icon.width;
				for (const MobileAction *action : this->actions) {
					std::string label = GetString(action->label);
					for (std::string_view word : SplitWords(label)) {
						content_width = std::max<int>(content_width, GetStringBoundingBox(word).width);
					}
				}
				const RectPadding &pad = WidgetDimensions::scaled.framerect;
				this->button_width = std::max<int>(ScaleGUITrad(64), content_width + pad.Horizontal() + 2 * WidgetDimensions::scaled.hsep_normal);
				/* The icon, then a label of up to two lines. */
				size.width = this->button_width * static_cast<int>(this->actions.size());
				size.height = pad.Vertical() + icon.height + WidgetDimensions::scaled.vsep_normal + 2 * GetCharacterHeight(FontSize::Normal);
				break;
			}
		}
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		const Vehicle *v = this->GetVehicle();
		if (v == nullptr) return;

		switch (widget) {
			case WID_MS_INFO: {
				Rect tr = r.Shrink(WidgetDimensions::scaled.framerect);
				int line = GetCharacterHeight(FontSize::Normal);
				int top = CentreBounds(tr.top, tr.bottom, 3 * line);
				DrawString(tr.left, tr.right, top, GetString(STR_VEHICLE_NAME, v->index), TextColour::Black);

				bool rtl = _current_text_dir == TD_RTL;
				SpriteID flag = v->vehstatus.Test(VehState::Stopped) ? SPR_FLAG_VEH_STOPPED : v->vehicle_flags.Test(VehicleFlag::PathfinderLost) ? SPR_WARNING_SIGN : SPR_FLAG_VEH_RUNNING;
				Dimension flag_size = GetSpriteSize(flag);
				Rect status = tr.WithY(top + line, top + 2 * line - 1);
				DrawSpriteIgnorePadding(flag, PAL_NONE, status.WithWidth(flag_size.width, rtl), {AlignmentH::Centre, AlignmentV::Middle});
				status = status.Indent(flag_size.width + WidgetDimensions::scaled.hsep_normal, rtl);
				DrawString(status.left, status.right, status.top, GetMobileVehicleStatus(v), TextColour::Black);

				/* Same line as the original details window, without its "min. performance" part, to save space. */
				StringID profit = TimerGameEconomy::UsingWallclockUnits() ? STR_VEHICLE_INFO_PROFIT_THIS_PERIOD_LAST_PERIOD : STR_VEHICLE_INFO_PROFIT_THIS_YEAR_LAST_YEAR;
				DrawString(tr.left, tr.right, top + 2 * line, GetString(profit, v->GetDisplayProfitThisYear(), v->GetDisplayProfitLastYear()), TextColour::Black);
				break;
			}

			case WID_MS_ACTIONS: {
				MobileActionTarget target = this->GetTarget();
				const RectPadding &pad = WidgetDimensions::scaled.framerect;
				for (size_t i = 0; i < this->actions.size(); i++) {
					const MobileAction *action = this->actions[i];
					Rect br = this->GetButtonRect(r, i);
					bool available = action->IsAvailable(target);
					DrawFrameRect(br, Colours::Grey, action->IsActive(target) ? FrameFlag::Lowered : FrameFlags{});

					Rect inner = br.Shrink(pad);
					SpriteID icon = action->icon(target);
					Dimension icon_size = GetSpriteSize(icon);
					DrawSpriteIgnorePadding(icon, PAL_NONE, inner.WithHeight(icon_size.height), {AlignmentH::Centre, AlignmentV::Middle});
					int label_top = inner.top + icon_size.height + WidgetDimensions::scaled.vsep_normal;
					DrawStringMultiLine(inner.left, inner.right, label_top, inner.bottom, action->label, TextColour::Black, AlignmentH::Centre, false, FontSize::Normal);

					if (!available) {
						GfxFillRect(br.Shrink(WidgetDimensions::scaled.bevel), GetColourGradient(Colours::Grey, Shade::Darker), FillRectMode::Checker);
					}
				}
				break;
			}
		}
	}

	/**
	 * Get the rectangle of an action button.
	 * @param r Rectangle of the actions widget.
	 * @param index Index of the button in #actions.
	 * @return The button's rectangle.
	 */
	Rect GetButtonRect(const Rect &r, size_t index) const
	{
		int offset = static_cast<int>(index) * this->button_width;
		if (_current_text_dir == TD_RTL) return r.WithX(r.right - offset - this->button_width + 1, r.right - offset);
		return r.WithX(r.left + offset, r.left + offset + this->button_width - 1);
	}

	void OnClick(Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		const Vehicle *v = this->GetVehicle();
		if (v == nullptr) return;

		switch (widget) {
			case WID_MS_INFO: {
				const Vehicle *moving_front = v->GetMovingFront();
				ScrollMainWindowTo(moving_front->x_pos, moving_front->y_pos, moving_front->z_pos);
				break;
			}

			case WID_MS_DETAILS:
				ShowVehicleDetailsWindow(v);
				break;

			case WID_MS_WINDOW:
				ShowVehicleViewWindow(v);
				break;

			case WID_MS_ACTIONS: {
				Rect r = this->GetWidget<NWidgetBase>(WID_MS_ACTIONS)->GetCurrentRect();
				for (size_t i = 0; i < this->actions.size(); i++) {
					if (!this->GetButtonRect(r, i).Contains(pt)) continue;
					ExecuteMobileAction(this->actions[i]->id, this->GetTarget());
					this->SetDirty();
					break;
				}
				break;
			}
		}
	}

	bool OnTooltip(Point pt, WidgetID widget, TooltipCloseCondition close_cond) override
	{
		if (widget != WID_MS_ACTIONS) return false;
		Rect r = this->GetWidget<NWidgetBase>(WID_MS_ACTIONS)->GetCurrentRect();
		for (size_t i = 0; i < this->actions.size(); i++) {
			if (!this->GetButtonRect(r, i).Contains(pt)) continue;
			GuiShowTooltips(this, GetEncodedString(this->actions[i]->label), close_cond);
			return true;
		}
		return false;
	}

	/** Follow the vehicle's state, and close when it is gone or the mobile interface is turned off. Also runs while paused. */
	const IntervalTimer<TimerWindow> refresh_interval = {std::chrono::milliseconds(250), [this](auto) {
		if (this->GetVehicle() == nullptr || !_settings_client.gui.mobile_ui) {
			this->Close();
			return;
		}
		this->SetWidgetDirty(WID_MS_INFO);
		this->SetWidgetDirty(WID_MS_ACTIONS);
	}};
};

static constexpr std::initializer_list<NWidgetPart> _nested_mobile_selection_widgets = {
	NWidget(NWID_VERTICAL),
		NWidget(NWID_HORIZONTAL),
			NWidget(WWT_PANEL, Colours::Grey, WID_MS_INFO), SetFill(1, 1), SetResize(1, 0), SetToolTip(STR_MOBILE_SELECTION_INFO_TOOLTIP), EndContainer(),
			NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MS_DETAILS), SetFill(0, 1), SetStringTip(STR_MOBILE_SELECTION_DETAILS, STR_MOBILE_SELECTION_DETAILS_TOOLTIP),
			NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MS_WINDOW), SetFill(0, 1), SetStringTip(STR_MOBILE_SELECTION_WINDOW, STR_MOBILE_SELECTION_WINDOW_TOOLTIP),
			NWidget(WWT_CLOSEBOX, Colours::Grey, WID_MS_CLOSE), SetFill(0, 1),
		EndContainer(),
		NWidget(WWT_PANEL, Colours::Grey, WID_MS_ACTIONS), SetFill(1, 0), EndContainer(),
	EndContainer(),
};

/** Window definition of the selection bar. */
static WindowDesc _mobile_selection_desc(
	WindowPosition::Manual, {}, 0, 0,
	WindowClass::MobileSelection, WindowClass::None,
	{},
	_nested_mobile_selection_widgets
);

/**
 * Select a vehicle: show the selection bar for it.
 * @param v Vehicle; its front is selected.
 */
void MobileSelectVehicle(const Vehicle *v)
{
	VehicleID id = v->First()->index;
	MobileSelectionWindow *w = dynamic_cast<MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	if (w != nullptr) {
		w->SetVehicle(id);
		return;
	}
	new MobileSelectionWindow(_mobile_selection_desc, id);
}

/** The empty map was pressed: clear the selection when the press ends as a tap, but keep it when the map is dragged. */
void MobileEmptyMapPressed()
{
	MobileSelectionWindow *w = dynamic_cast<MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	if (w != nullptr) w->OnEmptyMapPressed();
}

/** A gesture took over the press on empty map: keep the selection when it ends. */
void MobileCancelEmptyMapTap()
{
	MobileSelectionWindow *w = dynamic_cast<MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	if (w != nullptr) w->pending_tap.reset();
}

/** Clear the selection: close the selection bar. */
void MobileClearSelection()
{
	CloseWindowById(WindowClass::MobileSelection, 0);
}

/**
 * Draw corner marks around each part of the selected vehicle in a viewport, on top of everything
 * including signs. They stay inside the vehicle's own bounding box, which the vehicle redraws when
 * it moves, so they leave no trail.
 * @param vp Viewport being drawn.
 * @param dp Drawing area of the viewport, not zoomed.
 * @param x Screen position of the left of the drawing area.
 * @param y Screen position of the top of the drawing area.
 */
void MobileDrawSelectionHighlight(const Viewport &vp, DrawPixelInfo dp, int x, int y)
{
	if (!_settings_client.gui.mobile_ui) return;
	/* Same check as the bar: a sold vehicle's pool slot may already hold something else. */
	const Vehicle *v = Vehicle::GetIfValid(GetMobileSelectedVehicle());
	if (v == nullptr || !v->IsPrimaryVehicle()) return;

	/* Draw in screen coordinates. */
	dp.left = x;
	dp.top = y;
	AutoRestoreBackup dpi_backup(_cur_dpi, &dp);

	const int thickness = std::max(1, ScaleGUITrad(1));
	ForEachHighlightedPart(v, [&](const Vehicle *u) {
		/* Bounding box on the screen, one pixel inside so rounding cannot leave a trail. */
		int left = UnScaleByZoom(u->coord.left - vp.virtual_left, vp.zoom) + vp.left + 1;
		int top = UnScaleByZoom(u->coord.top - vp.virtual_top, vp.zoom) + vp.top + 1;
		int right = UnScaleByZoomLower(u->coord.right - vp.virtual_left, vp.zoom) + vp.left - 1;
		int bottom = UnScaleByZoomLower(u->coord.bottom - vp.virtual_top, vp.zoom) + vp.top - 1;
		if (right - left < 2 * thickness || bottom - top < 2 * thickness) return;

		int length = std::max(2 * thickness, std::min(right - left, bottom - top) / 3);
		for (bool at_left : {true, false}) {
			for (bool at_top : {true, false}) {
				int cx = at_left ? left : right - thickness + 1;
				int cy = at_top ? top : bottom - thickness + 1;
				int hx = at_left ? left : right - length + 1;
				int vy = at_top ? top : bottom - length + 1;
				GfxFillRect(hx, cy, hx + length - 1, cy + thickness - 1, PC_WHITE); // horizontal arm
				GfxFillRect(cx, vy, cx + thickness - 1, vy + length - 1, PC_WHITE); // vertical arm
			}
		}
	});
}

/** @return The selected vehicle, or VehicleID::Invalid() if none is. */
VehicleID GetMobileSelectedVehicle()
{
	const MobileSelectionWindow *w = dynamic_cast<const MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	return w != nullptr ? w->vehicle : VehicleID::Invalid();
}
