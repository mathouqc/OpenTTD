/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_touch_console.cpp Console command of the mobile-ui fork that plays fake fingers.
 * Tests and preview screenshots use it to check touch handling without a touch screen.
 *
 * The fingers go the way SDL delivers a touch screen on Android: every finger is sent to
 * #MobileHandleTouch, and the first finger on the screen also moves the mouse and holds its left
 * button, as SDL's touch to mouse emulation does. What it does not test is SDL and Android themselves.
 */

#include "../stdafx.h"
#include "mobile_touch_console.h"
#include "mobile_action.h"
#include "mobile_selection_gui.h"
#include "mobile_touch.h"
#include "../console_func.h"
#include "../console_internal.h"
#include "../console_type.h"
#include "../core/string_consumer.hpp"
#include "../gfx_func.h"
#include "../landscape.h"
#include "../map_func.h"
#include "../rail_gui.h"
#include "../road_gui.h"
#include "../road_map.h"
#include "../station_map.h"
#include "../tile_map.h"
#include "../tilehighlight_func.h"
#include "../tilehighlight_type.h"
#include "../toolbar_gui.h"
#include "../viewport_func.h"
#include "../window_func.h"
#include "../window_gui.h"
#include "../zoom_func.h"

#include <chrono>
#include <map>
#include <thread>

#include "../safeguards.h"


/** Windows the tests look at, by the name the command takes. */
static const std::map<std::string_view, WindowClass> _window_classes = {
	{"build_toolbar", WindowClass::BuildToolbar},
	{"build_depot", WindowClass::BuildDepot},
	{"selection", WindowClass::MobileSelection},
	{"station", WindowClass::StationView},
	{"town", WindowClass::TownView},
	{"town_authority", WindowClass::TownAuthority},
	{"vehicle", WindowClass::VehicleView},
	{"vehicle_details", WindowClass::VehicleDetails},
};

static std::map<int, Point> _fingers; ///< Fake fingers on the screen, by number.
static std::optional<int> _mouse_finger; ///< The finger that moves the mouse, being first on the screen.

/**
 * Find the first window of a class named on the command line.
 * @param name Name from #_window_classes.
 * @return The window, or nullptr after printing why.
 */
static Window *FindNamedWindow(std::string_view name)
{
	auto it = _window_classes.find(name);
	if (it == _window_classes.end()) {
		IConsolePrint(CC_ERROR, "Unknown window '{}'.", name);
		return nullptr;
	}
	for (Window *w : Window::Iterate()) {
		if (w->window_class == it->second) return w;
	}
	IConsolePrint(CC_ERROR, "No {} window is open.", name);
	return nullptr;
}

/**
 * Screen position of the middle of a tile in the main view.
 * @param tile The tile.
 * @return The position, which may be off screen.
 */
static Point TileOnScreen(TileIndex tile)
{
	/* Move the view to where it was scrolled now, as the next frame would. */
	UpdateViewportPosition(GetMainWindow(), 0);
	const Viewport &vp = *GetMainWindow()->viewport;
	int x = TileX(tile) * TILE_SIZE + TILE_SIZE / 2;
	int y = TileY(tile) * TILE_SIZE + TILE_SIZE / 2;
	Point pt = RemapCoords(x, y, GetSlopePixelZ(x, y));
	return {vp.left + UnScaleByZoom(pt.x - vp.virtual_left, vp.zoom), vp.top + UnScaleByZoom(pt.y - vp.virtual_top, vp.zoom)};
}

/**
 * Parse a position on the screen: 'X Y' in pixels, 'tile X Y' for the middle of a tile
 * in the main view, 'widget WINDOW WIDGET' for the middle of a widget, or 'by DX DY'
 * relative to a finger.
 * @param argv The arguments; the position's are removed from the front.
 * @param from Where the finger is, for a relative position; std::nullopt if it is not down.
 * @return The position, or std::nullopt after printing an error.
 */
static std::optional<Point> ParsePosition(std::span<std::string_view> &argv, std::optional<Point> from = std::nullopt)
{
	auto take_int = [&argv]() -> std::optional<int> {
		if (argv.empty()) return std::nullopt;
		auto value = ParseInteger<int>(argv[0]);
		argv = argv.subspan(1);
		return value;
	};

	if (!argv.empty() && argv[0] == "tile") {
		argv = argv.subspan(1);
		auto x = take_int();
		auto y = take_int();
		if (!x.has_value() || !y.has_value() || *x < 0 || *y < 0 || static_cast<uint>(*x) >= Map::SizeX() || static_cast<uint>(*y) >= Map::SizeY()) {
			IConsolePrint(CC_ERROR, "Give a tile as 'tile <x> <y>' inside the map.");
			return std::nullopt;
		}
		return TileOnScreen(TileXY(*x, *y));
	}

	if (!argv.empty() && argv[0] == "by") {
		argv = argv.subspan(1);
		auto dx = take_int();
		auto dy = take_int();
		if (!from.has_value() || !dx.has_value() || !dy.has_value()) {
			IConsolePrint(CC_ERROR, "Give a move as 'by <dx> <dy>', for a finger that is down.");
			return std::nullopt;
		}
		return Point{from->x + *dx, from->y + *dy};
	}

	if (!argv.empty() && argv[0] == "widget") {
		if (argv.size() < 3) {
			IConsolePrint(CC_ERROR, "Give a widget as 'widget <window> <widget number>'.");
			return std::nullopt;
		}
		Window *w = FindNamedWindow(argv[1]);
		auto index = ParseInteger<int>(argv[2]);
		argv = argv.subspan(3);
		if (w == nullptr) return std::nullopt;
		const NWidgetBase *nw = index.has_value() ? w->GetWidget<NWidgetBase>(*index) : nullptr;
		if (nw == nullptr || nw->current_x == 0) {
			IConsolePrint(CC_ERROR, "That window has no visible widget with that number.");
			return std::nullopt;
		}
		return Point{w->left + nw->pos_x + static_cast<int>(nw->current_x) / 2, w->top + nw->pos_y + static_cast<int>(nw->current_y) / 2};
	}

	auto x = take_int();
	auto y = take_int();
	if (!x.has_value() || !y.has_value()) {
		IConsolePrint(CC_ERROR, "Give a position as '<x> <y>', 'tile <x> <y>', 'widget <window> <widget number>' or 'by <dx> <dy>'.");
		return std::nullopt;
	}
	return Point{*x, *y};
}

/**
 * Move the mouse, as a mouse motion event of the video driver does.
 * @param pt New position of the mouse on the screen.
 */
static void MouseMotion(Point pt)
{
	_cursor.UpdateCursorPosition(pt.x, pt.y);
	HandleMouseEvents();
}

/**
 * Press or release the left mouse button, as the video driver does.
 * @param down Whether the button is pressed.
 */
static void MouseButton(bool down)
{
	_left_button_down = down;
	if (!down) _left_button_clicked = false;
	HandleMouseEvents();
}

/**
 * Put a finger down.
 * @param finger Number of the finger.
 * @param pt Where it lands on the screen.
 */
static void FingerDown(int finger, Point pt)
{
	_fingers[finger] = pt;
	if (_fingers.size() == 1) {
		/* SDL sends the emulated mouse events before the finger event. */
		_mouse_finger = finger;
		MouseMotion(pt);
		MouseButton(true);
	}
	MobileHandleTouch(MobileTouchEvent::Down, finger, pt.x, pt.y, static_cast<int>(_fingers.size()));
}

/**
 * Move a finger in a few steps, as a real finger sends several motion events.
 * @param finger Number of the finger, which is down.
 * @param to Where it moves to on the screen.
 */
static void FingerMove(int finger, Point to)
{
	static constexpr int STEPS = 4;
	Point from = _fingers[finger];
	for (int i = 1; i <= STEPS; i++) {
		Point pt = {from.x + (to.x - from.x) * i / STEPS, from.y + (to.y - from.y) * i / STEPS};
		_fingers[finger] = pt;
		if (_mouse_finger == finger) MouseMotion(pt);
		MobileHandleTouch(MobileTouchEvent::Motion, finger, pt.x, pt.y, static_cast<int>(_fingers.size()));
	}
}

/**
 * Lift a finger.
 * @param finger Number of the finger, which is down.
 */
static void FingerUp(int finger)
{
	Point pt = _fingers[finger];
	_fingers.erase(finger);
	if (_mouse_finger == finger) {
		_mouse_finger.reset();
		MouseButton(false);
	}
	MobileHandleTouch(MobileTouchEvent::Up, finger, pt.x, pt.y, static_cast<int>(_fingers.size()));
}

/** Print what touches change: the main view, the selection and whether a tool waits for the map. */
static void PrintState()
{
	UpdateViewportPosition(GetMainWindow(), 0);
	const ViewportData &vp = *GetMainWindow()->viewport;
	std::string selection = "none";
	if (const MobileActionTarget *target = GetMobileSelection(); target != nullptr) {
		switch (target->type) {
			case MobileActionTargetType::Vehicle: selection = fmt::format("vehicle {}", target->vehicle); break;
			case MobileActionTargetType::Station: selection = fmt::format("station {}", target->station); break;
			case MobileActionTargetType::Town: selection = fmt::format("town {}", target->town); break;
			default: selection = "company"; break;
		}
	}
	bool tool = (_thd.place_mode & HT_DRAG_MASK) != HT_NONE || (_thd.place_mode & HT_VEHICLE);

	/* The tile in the middle of the view, to find tiles to touch near it. */
	Point cursor = _cursor.pos;
	_cursor.pos = {vp.left + vp.width / 2, vp.top + vp.height / 2};
	Point centre = GetTileBelowCursor();
	_cursor.pos = cursor;

	IConsolePrint(CC_DEFAULT, "view: x={} y={} zoom={} centre_tile={},{} selection={} tool={}", vp.scrollpos_x, vp.scrollpos_y, to_underlying(vp.zoom),
			centre.x / static_cast<int>(TILE_SIZE), centre.y / static_cast<int>(TILE_SIZE), selection, tool ? "on" : "off");
}

/**
 * Describe a tile, to see what a tool built.
 * @param tile The tile.
 */
static void PrintTile(TileIndex tile)
{
	std::string_view type;
	switch (GetTileType(tile)) {
		case TileType::Clear: type = "clear"; break;
		case TileType::Railway: type = "rail"; break;
		case TileType::Road: type = IsRoadDepot(tile) ? "road depot" : "road"; break;
		case TileType::House: type = "house"; break;
		case TileType::Trees: type = "trees"; break;
		case TileType::Station: type = "station"; break;
		case TileType::Water: type = "water"; break;
		case TileType::Industry: type = "industry"; break;
		case TileType::TunnelBridge: type = "tunnel or bridge"; break;
		case TileType::Object: type = "object"; break;
		default: type = "other"; break;
	}
	IConsolePrint(CC_DEFAULT, "tile {},{}: {} owner={}", TileX(tile), TileY(tile), type, GetTileOwner(tile));
}

/**
 * Parse a finger number.
 * @param arg The argument.
 * @return The finger, or std::nullopt after printing an error.
 */
static std::optional<int> ParseFinger(std::string_view arg)
{
	auto finger = ParseInteger<int>(arg);
	if (!finger.has_value() || *finger < 0 || *finger > 9) {
		IConsolePrint(CC_ERROR, "'{}' is not a finger: give 0 to 9.", arg);
		return std::nullopt;
	}
	return finger;
}

/**
 * Console command 'mobile_touch'.
 * @param argv Arguments.
 * @return Whether the arguments were understood.
 */
static bool ConMobileTouch(std::span<std::string_view> argv)
{
	if (argv.size() < 2) {
		IConsolePrint(CC_HELP, "Play fake fingers on a touch screen, for tests. Usage:");
		IConsolePrint(CC_HELP, "  A <pos> is '<x> <y>' in pixels, 'tile <x> <y>' in the main view, 'widget <window> <widget number>',");
		IConsolePrint(CC_HELP, "  or 'by <dx> <dy>' from where the finger is.");
		IConsolePrint(CC_HELP, "  'mobile_touch down <finger> <pos>', 'move <finger> <pos>', 'up <finger>' put a finger 0-9 down, move it, lift it.");
		IConsolePrint(CC_HELP, "  'mobile_touch tap <pos>' and 'drag <pos> <pos>' do the same with finger 0.");
		IConsolePrint(CC_HELP, "  'mobile_touch wait <milliseconds>' waits, to hold a finger still.");
		IConsolePrint(CC_HELP, "  'mobile_touch state' prints the main view, the selection, and whether a tool waits for the map.");
		IConsolePrint(CC_HELP, "  'mobile_touch tile <x> <y>' prints what is on a tile. 'window <window>' prints where a window is.");
		IConsolePrint(CC_HELP, "  'mobile_touch toolbar road|rail' opens a build toolbar.");
		IConsolePrint(CC_HELP, "  'mobile_touch reset' lifts all fingers and closes all windows but the toolbars, so touches reach the map.");
		IConsolePrint(CC_HELP, "  Windows: build_toolbar, build_depot, selection, station, town, town_authority, vehicle, vehicle_details.");
		return true;
	}

	std::string_view sub = argv[1];
	std::span<std::string_view> args = argv.subspan(2);

	if (sub == "down" || sub == "move") {
		if (args.empty()) return false;
		auto finger = ParseFinger(args[0]);
		args = args.subspan(1);
		if (!finger.has_value()) return true;
		bool down = _fingers.contains(*finger);
		auto pos = ParsePosition(args, down ? std::optional<Point>(_fingers[*finger]) : std::nullopt);
		if (!pos.has_value()) return true;
		if (sub == "down" && down) {
			IConsolePrint(CC_ERROR, "Finger {} is already down.", *finger);
		} else if (sub == "move" && !down) {
			IConsolePrint(CC_ERROR, "Finger {} is not down.", *finger);
		} else if (sub == "down") {
			FingerDown(*finger, *pos);
		} else {
			FingerMove(*finger, *pos);
		}
		return true;
	}

	if (sub == "up") {
		if (args.size() != 1) return false;
		auto finger = ParseFinger(args[0]);
		if (!finger.has_value()) return true;
		if (!_fingers.contains(*finger)) {
			IConsolePrint(CC_ERROR, "Finger {} is not down.", *finger);
			return true;
		}
		FingerUp(*finger);
		return true;
	}

	if (sub == "tap" || sub == "drag") {
		if (!_fingers.empty()) {
			IConsolePrint(CC_ERROR, "Lift all fingers first.");
			return true;
		}
		auto from = ParsePosition(args);
		if (!from.has_value()) return true;
		std::optional<Point> to = from;
		if (sub == "drag") {
			to = ParsePosition(args, from);
			if (!to.has_value()) return true;
		}
		FingerDown(0, *from);
		if (sub == "drag") FingerMove(0, *to);
		FingerUp(0);
		return true;
	}

	if (sub == "wait") {
		auto ms = args.size() == 1 ? ParseInteger<uint>(args[0]) : std::nullopt;
		if (!ms.has_value() || *ms > 5000) {
			IConsolePrint(CC_ERROR, "Give a time up to 5000 milliseconds.");
			return true;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(*ms));
		/* Let held presses notice the time, as the next tick would. */
		HandleMouseEvents();
		return true;
	}

	if (sub == "reset") {
		/* Lift the fingers left down, then clear the screen so touches reach the map. */
		while (!_fingers.empty()) FingerUp(_fingers.begin()->first);
		CloseAllNonVitalWindows();
		return true;
	}

	if (sub == "state") {
		PrintState();
		return true;
	}

	if (sub == "tile") {
		auto x = args.size() == 2 ? ParseInteger<uint>(args[0]) : std::nullopt;
		auto y = args.size() == 2 ? ParseInteger<uint>(args[1]) : std::nullopt;
		if (!x.has_value() || !y.has_value() || *x >= Map::SizeX() || *y >= Map::SizeY()) {
			IConsolePrint(CC_ERROR, "Give a tile as '<x> <y>' inside the map.");
			return true;
		}
		PrintTile(TileXY(*x, *y));
		return true;
	}

	if (sub == "window") {
		if (args.size() != 1) return false;
		if (_window_classes.find(args[0]) == _window_classes.end()) {
			IConsolePrint(CC_ERROR, "Unknown window '{}'.", args[0]);
			return true;
		}
		bool found = false;
		for (const Window *w : Window::Iterate()) {
			if (w->window_class != _window_classes.at(args[0])) continue;
			IConsolePrint(CC_DEFAULT, "{}: left={} top={} width={} height={}", args[0], w->left, w->top, w->width, w->height);
			found = true;
			break;
		}
		if (!found) IConsolePrint(CC_DEFAULT, "{}: closed", args[0]);
		return true;
	}

	if (sub == "toolbar") {
		if (args.size() == 1 && args[0] == "road") {
			ShowBuildRoadToolbar(_last_built_roadtype);
		} else if (args.size() == 1 && args[0] == "rail") {
			ShowBuildRailToolbar(_last_built_railtype);
		} else {
			return false;
		}
		return true;
	}

	return false;
}

/** Register the fake finger console command. */
void RegisterMobileTouchConsoleCommands()
{
	IConsole::CmdRegister("mobile_touch", ConMobileTouch);
}
