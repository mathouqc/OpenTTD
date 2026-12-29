/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_selection_gui.cpp Selection bar of the mobile-ui fork.
 *
 * With the mobile interface on, clicking a vehicle, a station or a town's name
 * on the map selects it instead of opening its window. A bar at the bottom of
 * the screen then shows its name, a few lines of information and its actions
 * as large labelled buttons, plus a button for the original window. Clicking
 * empty map clears the selection.
 */

#include "../stdafx.h"
#include "mobile_action.h"
#include "mobile_selection_gui.h"
#include "../aircraft.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../core/geometry_func.hpp"
#include "../gfx_func.h"
#include "../palette_func.h"
#include "../station_base.h"
#include "../station_func.h"
#include "../settings_type.h"
#include "../strings_func.h"
#include "../town.h"
#include "../town_map.h"
#include "../train.h"
#include "../cargotype.h"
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
	WID_MS_DETAILS_SEL, ///< Shows the details button for vehicles only.
	WID_MS_DETAILS, ///< Open the original details window of a vehicle (profit, reliability, cargo).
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

/**
 * Get the text of a station's waiting cargo, largest amounts first.
 * @param st Station.
 * @return Up to three cargo amounts, or an empty string when nothing waits.
 */
static std::string GetMobileStationWaiting(const Station *st)
{
	std::vector<std::pair<uint, CargoType>> waiting;
	for (const CargoSpec *cs : _sorted_cargo_specs) {
		const GoodsEntry &ge = st->goods[cs->Index()];
		uint amount = ge.HasData() ? ge.GetData().cargo.TotalCount() : 0;
		if (amount > 0) waiting.emplace_back(amount, cs->Index());
	}
	std::stable_sort(waiting.begin(), waiting.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	std::string text;
	for (size_t i = 0; i < std::min<size_t>(waiting.size(), 3); i++) {
		if (!text.empty()) text += ", ";
		text += GetString(STR_JUST_CARGO, waiting[i].second, waiting[i].first);
	}
	return text;
}

/**
 * Get the text of a station's cargo ratings, as the station window shows them.
 * @param st Station.
 * @return The rating of each cargo that has one, or an empty string.
 */
static std::string GetMobileStationRatings(const Station *st)
{
	std::string text;
	for (const CargoSpec *cs : _sorted_standard_cargo_specs) {
		const GoodsEntry &ge = st->goods[cs->Index()];
		if (!ge.HasRating()) continue;
		if (!text.empty()) text += ", ";
		text += GetString(STR_MOBILE_SELECTION_STATION_RATING, cs->name, ToPercent8(ge.rating));
	}
	return text;
}

/**
 * Name of a town rating, as the local authority window shows it (TownAuthorityWindow::GetRatingString).
 * @param rating Rating.
 * @return Its name.
 */
static StringID GetMobileTownRatingString(int rating)
{
	if (rating > RATING_EXCELLENT) return STR_CARGO_RATING_OUTSTANDING;
	if (rating > RATING_VERYGOOD) return STR_CARGO_RATING_EXCELLENT;
	if (rating > RATING_GOOD) return STR_CARGO_RATING_VERY_GOOD;
	if (rating > RATING_MEDIOCRE) return STR_CARGO_RATING_GOOD;
	if (rating > RATING_POOR) return STR_CARGO_RATING_MEDIOCRE;
	if (rating > RATING_VERYPOOR) return STR_CARGO_RATING_POOR;
	if (rating > RATING_APPALLING) return STR_CARGO_RATING_VERY_POOR;
	return STR_CARGO_RATING_APPALLING;
}

/**
 * Get the actions that have a button for a target.
 * @param target Target.
 * @return The actions, in display order.
 */
static std::vector<const MobileAction *> GetShownActions(const MobileActionTarget &target)
{
	std::vector<const MobileAction *> actions;
	for (const MobileAction &action : GetMobileActions()) {
		if (action.IsShown(target)) actions.push_back(&action);
	}
	return actions;
}

/** Bar at the bottom of the screen for the selected vehicle, station or town. */
struct MobileSelectionWindow : Window {
	MobileActionTarget target; ///< What is selected.
	std::vector<const MobileAction *> actions; ///< Actions with a button for the target, in display order.
	int button_width = 0; ///< Width of one action button.

	/** Where a press on empty map started, to close the bar only if it ends as a tap rather than a drag. */
	struct PendingTap {
		Point cursor; ///< Cursor position at the press.
		int32_t scroll_x; ///< Main viewport scroll at the press.
		int32_t scroll_y; ///< Main viewport scroll at the press.
		ZoomLevel zoom; ///< Main viewport zoom at the press.
	};
	std::optional<PendingTap> pending_tap; ///< Press on empty map that may close the bar, if any.

	/**
	 * Open the bar for a target.
	 * @param desc Window description.
	 * @param target What is selected.
	 */
	MobileSelectionWindow(WindowDesc &desc, const MobileActionTarget &target) : Window(desc), target(target), actions(GetShownActions(target))
	{
		this->CreateNestedTree();
		/* Only vehicles have a details window. */
		this->GetWidget<NWidgetStacked>(WID_MS_DETAILS_SEL)->SetDisplayedPlane(target.type == MobileActionTargetType::Vehicle ? 0 : SZSP_NONE);
		this->FinishInitNested(0);
		this->MarkHighlightDirty();
	}

	void Close(int data = 0) override
	{
		this->MarkHighlightDirty();
		this->HideCatchment();
		this->Window::Close(data);
	}

	/**
	 * Hide the coverage the bar's "Coverage" button showed, as the original window does when it
	 * closes; the map keeps a pointer to the station or town, so it must not outlive the selection.
	 * Left alone while the original window of the station or town is open, which then owns it.
	 */
	void HideCatchment() const
	{
		extern const Station *_viewport_highlight_station;
		extern const Town *_viewport_highlight_town;
		if (this->target.type == MobileActionTargetType::Station) {
			const Station *st = Station::GetIfValid(this->target.station);
			if (st != nullptr && _viewport_highlight_station == st && FindWindowById(WindowClass::StationView, st->index) == nullptr) SetViewportCatchmentStation(st, false);
		} else if (this->target.type == MobileActionTargetType::Town) {
			const Town *t = Town::GetIfValid(this->target.town);
			if (t != nullptr && _viewport_highlight_town == t && FindWindowById(WindowClass::TownView, t->index) == nullptr) SetViewportCatchmentTown(t, false);
		}
	}

	/** Redraw the map where the selected vehicle is, to draw or remove its highlight. */
	void MarkHighlightDirty() const
	{
		const Vehicle *v = this->GetVehicle();
		if (v != nullptr) ForEachHighlightedPart(v, [](const Vehicle *u) { u->MarkAllViewportsDirty(); });
	}

	/** @return The selected vehicle, or nullptr if none is or it is gone. */
	const Vehicle *GetVehicle() const
	{
		if (this->target.type != MobileActionTargetType::Vehicle) return nullptr;
		const Vehicle *v = Vehicle::GetIfValid(this->target.vehicle);
		return (v != nullptr && v->IsPrimaryVehicle()) ? v : nullptr;
	}

	/** @return The selected station, or nullptr if none is or it is gone. */
	const Station *GetStation() const
	{
		return this->target.type == MobileActionTargetType::Station ? Station::GetIfValid(this->target.station) : nullptr;
	}

	/** @return The selected town, or nullptr if none is or it is gone. */
	const Town *GetTown() const
	{
		return this->target.type == MobileActionTargetType::Town ? Town::GetIfValid(this->target.town) : nullptr;
	}

	/** @return Whether the selected thing still exists. */
	bool IsTargetValid() const
	{
		switch (this->target.type) {
			case MobileActionTargetType::Vehicle: return this->GetVehicle() != nullptr;
			case MobileActionTargetType::Station: return this->GetStation() != nullptr;
			case MobileActionTargetType::Town: return this->GetTown() != nullptr;
			default: return false;
		}
	}

	/**
	 * Select something else that has the same buttons, without rebuilding the bar.
	 * @param target New target.
	 */
	void SetTarget(const MobileActionTarget &target)
	{
		this->MarkHighlightDirty();
		if (!(this->target == target)) this->HideCatchment();
		this->target = target;
		this->MarkHighlightDirty();
		this->pending_tap.reset();
		this->SetDirty();
	}

	/** The empty map was pressed: close the bar when the press ends, unless it became a drag. */
	void OnEmptyMapPressed()
	{
		/* A press the mobile interface held back until the finger lifted is a tap already. */
		if (!_left_button_down) {
			this->Close();
			return;
		}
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

	/** @return Size of the largest action icon, or zero if no action has one. */
	Dimension GetIconSize() const
	{
		Dimension icon = {0, 0};
		for (const MobileAction *action : this->actions) {
			if (action->icon != nullptr) icon = maxdim(icon, GetSpriteSize(action->icon(this->target)));
		}
		return icon;
	}

	/** @return Whether any action button shows a cost. */
	bool HasCosts() const
	{
		return std::ranges::any_of(this->actions, [](const MobileAction *action) { return action->cost != nullptr; });
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		switch (widget) {
			case WID_MS_INFO:
				size.width = std::max<uint>(size.width, ScaleGUITrad(160));
				if (this->target.type == MobileActionTargetType::Vehicle) {
					/* Wide enough for the profit line with large amounts. */
					uint64_t max_value = GetParamMaxValue(1'000'000);
					StringID profit = TimerGameEconomy::UsingWallclockUnits() ? STR_VEHICLE_INFO_PROFIT_THIS_PERIOD_LAST_PERIOD : STR_VEHICLE_INFO_PROFIT_THIS_YEAR_LAST_YEAR;
					size.width = std::max(size.width, GetStringBoundingBox(GetString(profit, max_value, max_value)).width + WidgetDimensions::scaled.framerect.Horizontal());
				}
				size.height = std::max<uint>(size.height, 3 * GetCharacterHeight(FontSize::Normal) + WidgetDimensions::scaled.framerect.Vertical());
				break;

			case WID_MS_ACTIONS: {
				Dimension icon = this->GetIconSize();
				/* Wide enough for the icon, the longest word of any label, and any cost, so labels wrap between words. */
				int content_width = icon.width;
				for (const MobileAction *action : this->actions) {
					std::string label = GetString(action->label);
					for (std::string_view word : SplitWords(label)) {
						content_width = std::max<int>(content_width, GetStringBoundingBox(word).width);
					}
					if (action->cost != nullptr) content_width = std::max<int>(content_width, GetStringBoundingBox(GetString(STR_JUST_CURRENCY_SHORT, action->cost(this->target))).width);
				}
				const RectPadding &pad = WidgetDimensions::scaled.framerect;
				this->button_width = std::max<int>(ScaleGUITrad(64), content_width + pad.Horizontal() + 2 * WidgetDimensions::scaled.hsep_normal);
				/* The icon, a label of up to two lines, then the cost. */
				size.width = this->button_width * static_cast<int>(this->actions.size());
				size.height = pad.Vertical() + 2 * GetCharacterHeight(FontSize::Normal);
				if (icon.height > 0) size.height += icon.height + WidgetDimensions::scaled.vsep_normal;
				if (this->HasCosts()) size.height += GetCharacterHeight(FontSize::Normal);
				break;
			}
		}
	}

	/**
	 * Draw the information lines of the selection.
	 * @param r Rectangle of the information panel.
	 */
	void DrawInfo(const Rect &r) const
	{
		Rect tr = r.Shrink(WidgetDimensions::scaled.framerect);
		int line = GetCharacterHeight(FontSize::Normal);
		int top = CentreBounds(tr.top, tr.bottom, 3 * line);

		if (const Vehicle *v = this->GetVehicle(); v != nullptr) {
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
		} else if (const Station *st = this->GetStation(); st != nullptr) {
			DrawString(tr.left, tr.right, top, GetString(STR_STATION_NAME, st->index), TextColour::Black);
			std::string waiting = GetMobileStationWaiting(st);
			DrawString(tr.left, tr.right, top + line, waiting.empty() ? GetString(STR_MOBILE_SELECTION_STATION_NOTHING_WAITING) : GetString(STR_MOBILE_SELECTION_STATION_WAITING, waiting));
			std::string ratings = GetMobileStationRatings(st);
			DrawString(tr.left, tr.right, top + 2 * line, ratings.empty() ? GetString(STR_MOBILE_SELECTION_STATION_NO_RATINGS) : GetString(STR_MOBILE_SELECTION_STATION_RATINGS, ratings));
		} else if (const Town *t = this->GetTown(); t != nullptr) {
			DrawString(tr.left, tr.right, top, GetString(STR_TOWN_NAME, t->index), TextColour::Black);
			DrawString(tr.left, tr.right, top + line, GetString(STR_TOWN_VIEW_POPULATION_HOUSES, t->cache.population, t->cache.num_houses));
			bool rated = Company::IsValidID(_local_company) && t->have_ratings.Test(_local_company);
			DrawString(tr.left, tr.right, top + 2 * line, rated ? GetString(STR_MOBILE_SELECTION_TOWN_RATING, GetMobileTownRatingString(t->ratings[_local_company])) : GetString(STR_MOBILE_SELECTION_TOWN_NO_RATING));
		}
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		if (!this->IsTargetValid()) return;

		switch (widget) {
			case WID_MS_INFO:
				this->DrawInfo(r);
				break;

			case WID_MS_ACTIONS: {
				const RectPadding &pad = WidgetDimensions::scaled.framerect;
				int line = GetCharacterHeight(FontSize::Normal);
				bool has_costs = this->HasCosts();
				for (size_t i = 0; i < this->actions.size(); i++) {
					const MobileAction *action = this->actions[i];
					Rect br = this->GetButtonRect(r, i);
					bool available = action->IsAvailable(this->target);
					DrawFrameRect(br, Colours::Grey, action->IsActive(this->target) ? FrameFlag::Lowered : FrameFlags{});

					Rect inner = br.Shrink(pad);
					if (has_costs) {
						if (action->cost != nullptr) DrawString(inner.left, inner.right, inner.bottom - line + 1, GetString(STR_JUST_CURRENCY_SHORT, action->cost(this->target)), TextColour::Black, AlignmentH::Centre);
						inner.bottom -= line;
					}
					if (action->icon != nullptr) {
						SpriteID icon = action->icon(this->target);
						Dimension icon_size = GetSpriteSize(icon);
						DrawSpriteIgnorePadding(icon, PAL_NONE, inner.WithHeight(icon_size.height), {AlignmentH::Centre, AlignmentV::Middle});
						inner.top += icon_size.height + WidgetDimensions::scaled.vsep_normal;
						DrawStringMultiLine(inner, action->label, TextColour::Black, {AlignmentH::Centre, AlignmentV::Top}, false, FontSize::Normal);
					} else {
						/* Without an icon, the label fills the button. */
						DrawStringMultiLine(inner, action->label, TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle}, false, FontSize::Normal);
					}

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

	/** Centre the main view on the selection. */
	void ScrollToTarget() const
	{
		if (const Vehicle *v = this->GetVehicle(); v != nullptr) {
			const Vehicle *moving_front = v->GetMovingFront();
			ScrollMainWindowTo(moving_front->x_pos, moving_front->y_pos, moving_front->z_pos);
		} else if (const Station *st = this->GetStation(); st != nullptr) {
			ScrollMainWindowToTile(st->xy);
		} else if (const Town *t = this->GetTown(); t != nullptr) {
			ScrollMainWindowToTile(t->xy);
		}
	}

	/** Open the original window of the selection. */
	void ShowOriginalWindow() const
	{
		if (const Vehicle *v = this->GetVehicle(); v != nullptr) {
			ShowVehicleViewWindow(v);
		} else if (const Station *st = this->GetStation(); st != nullptr) {
			ShowStationViewWindow(st->index);
		} else if (const Town *t = this->GetTown(); t != nullptr) {
			ShowTownViewWindow(t->index);
		}
	}

	void OnClick(Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		if (!this->IsTargetValid()) return;

		switch (widget) {
			case WID_MS_INFO:
				this->ScrollToTarget();
				break;

			case WID_MS_DETAILS:
				if (const Vehicle *v = this->GetVehicle(); v != nullptr) ShowVehicleDetailsWindow(v);
				break;

			case WID_MS_WINDOW:
				this->ShowOriginalWindow();
				break;

			case WID_MS_ACTIONS: {
				Rect r = this->GetWidget<NWidgetBase>(WID_MS_ACTIONS)->GetCurrentRect();
				for (size_t i = 0; i < this->actions.size(); i++) {
					if (!this->GetButtonRect(r, i).Contains(pt)) continue;
					ExecuteMobileAction(this->actions[i]->id, this->target);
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

	/**
	 * Follow the selection's state; close when it is gone or the mobile interface is turned off, and
	 * rebuild when its buttons change, e.g. a station got an airport. Also runs while paused.
	 */
	const IntervalTimer<TimerWindow> refresh_interval = {std::chrono::milliseconds(250), [this](auto) {
		if (!this->IsTargetValid() || !_settings_client.gui.mobile_ui) {
			this->Close();
			return;
		}
		if (GetShownActions(this->target) != this->actions) {
			MobileSelect(this->target);
			return;
		}
		this->SetWidgetDirty(WID_MS_INFO);
		this->SetWidgetDirty(WID_MS_ACTIONS);
	}};
};

/** Widgets of the selection bar. */
static constexpr std::initializer_list<NWidgetPart> _nested_mobile_selection_widgets = {
	NWidget(NWID_VERTICAL),
		NWidget(NWID_HORIZONTAL),
			NWidget(WWT_PANEL, Colours::Grey, WID_MS_INFO), SetFill(1, 1), SetResize(1, 0), SetToolTip(STR_MOBILE_SELECTION_INFO_TOOLTIP), EndContainer(),
			NWidget(NWID_SELECTION, Colours::Invalid, WID_MS_DETAILS_SEL),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MS_DETAILS), SetFill(0, 1), SetStringTip(STR_MOBILE_SELECTION_DETAILS, STR_MOBILE_SELECTION_DETAILS_TOOLTIP),
			EndContainer(),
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
 * Select something: show the selection bar for it. A bar with the same buttons is reused; otherwise
 * it is rebuilt, since its size depends on its buttons.
 * @param target Vehicle (its front), station or town.
 */
void MobileSelect(const MobileActionTarget &target)
{
	MobileSelectionWindow *w = dynamic_cast<MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	if (w != nullptr) {
		if (w->target.type == target.type && GetShownActions(target) == w->actions) {
			w->SetTarget(target);
			return;
		}
		w->Close();
	}
	new MobileSelectionWindow(_mobile_selection_desc, target);
}

/**
 * Select a vehicle: show the selection bar for it.
 * @param v Vehicle; its front is selected.
 */
void MobileSelectVehicle(const Vehicle *v)
{
	MobileSelect(MobileActionTarget::Vehicle(v->First()->index));
}

/**
 * Select a station: show the selection bar for it.
 * @param station Station (not a waypoint).
 */
void MobileSelectStation(StationID station)
{
	MobileSelect(MobileActionTarget::Station(station));
}

/**
 * Select a town: show the selection bar for it.
 * @param town Town.
 */
void MobileSelectTown(TownID town)
{
	MobileSelect(MobileActionTarget::Town(town));
}

/**
 * A tile was clicked on the map, before its own click action: a house selects its town, which has
 * no click action of its own, so that a whole town can be tapped rather than only its name sign.
 * @param tile The tile.
 * @return Whether the click was taken.
 */
bool MobileClickTile(TileIndex tile)
{
	if (!_settings_client.gui.mobile_ui || !IsTileType(tile, TileType::House)) return false;
	MobileSelectTown(GetTownIndex(tile));
	return true;
}

/**
 * A station is being deleted: hide its coverage, which the bar may have shown without its window,
 * and clear the selection if it is selected.
 * @param st The station, still valid.
 */
void MobileStationDeleted(const Station *st)
{
	extern const Station *_viewport_highlight_station;
	if (_viewport_highlight_station == st) SetViewportCatchmentStation(st, false);
	const MobileActionTarget *selection = GetMobileSelection();
	if (selection != nullptr && selection->type == MobileActionTargetType::Station && selection->station == st->index) MobileClearSelection();
}

/**
 * A town is being deleted: hide its coverage, which the bar may have shown without its window,
 * and clear the selection if it is selected.
 * @param t The town, still valid.
 */
void MobileTownDeleted(const Town *t)
{
	extern const Town *_viewport_highlight_town;
	if (_viewport_highlight_town == t) SetViewportCatchmentTown(t, false);
	const MobileActionTarget *selection = GetMobileSelection();
	if (selection != nullptr && selection->type == MobileActionTargetType::Town && selection->town == t->index) MobileClearSelection();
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

/** @return What is selected, or nullptr when the selection bar is closed. */
const MobileActionTarget *GetMobileSelection()
{
	const MobileSelectionWindow *w = dynamic_cast<const MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	return w != nullptr ? &w->target : nullptr;
}

/** @return The selected vehicle, or VehicleID::Invalid() if none is. */
VehicleID GetMobileSelectedVehicle()
{
	const MobileSelectionWindow *w = dynamic_cast<const MobileSelectionWindow *>(FindWindowById(WindowClass::MobileSelection, 0));
	return w != nullptr && w->target.type == MobileActionTargetType::Vehicle ? w->target.vehicle : VehicleID::Invalid();
}
