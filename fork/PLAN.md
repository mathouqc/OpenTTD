# Incremental plan: OpenTTD mobile-ui

Branch `mobile-ui`, based on OpenTTD 16.0. Research and design reference:
https://claude.ai/artifact/1YegBtveSisR5zaNtdX9gD

## Ground rules for every step
- Each step ships a playable build in a few sessions, behind a setting, so the original UI stays one toggle away.
- No savegame or multiplayer changes: new UI only sends existing commands, so saves and servers stay compatible.
- Each step ends with: unit/regression tests green, a short playtest script (e.g. "clone a train"), and a yes/no on "does this feel better?".
- Test on PC in a phone-sized window (landscape, large interface scale); test on the phone once the port exists.
- Each step adds new files with small hooks into existing ones, to keep merges from 16.x and 17 cheap.

## Where fork files live
- `src/mobile/`: the fork's C++ code (windows as `*_gui.cpp`, plus input, undo...). Upstream folder style: one lowercase word, role in the file suffix.
- `src/os/android/`: Android entry point, next to the other platforms.
- `os/android/`: Android Gradle project and build script, next to upstream's packaging for other platforms.
- `fork/`: this plan, dev tools and local screenshots; nothing here is built into the game.
- Avoid editing upstream's hottest files where a hook elsewhere works: `*_gui.cpp`, `*_cmd.cpp`, `saveload/`, `network/`. Fork strings go in one block at the end of `src/lang/english.txt`: upstream adds strings next to related ones mid-file and rarely touches the end, so merges seldom conflict there (a separate-file approach is parked on branch `WIP--mobile-ui-strings`).

## Phase 0: test bench (1-2 sessions)
- Fix automated screenshots and a phone-sized window preset, for before/after comparisons.
- Add a "mobile UI" setting that later steps check.

## Phase 1: Android trial (time-boxed, 2-4 sessions)
- Unmodified 16.0 starting, drawing, accepting taps and saving on your phone.
- Measure speed, battery and readability; stop and rethink if any is a blocker.

## Phase 2: action system (no visible change)
- One action = name, icon, availability check, and the existing command it runs.
- Start with ~10 high-value actions now hidden behind Ctrl (clone vehicle, full load, max loan, start/stop, join station...).
- Test: each action gives the same result as the old Ctrl-click path.
- Done (2026-12-24): `src/mobile/mobile_action.*` with 10 actions: vehicle start/stop, go to depot, service at depot, clone, clone with shared orders, turn around, skip order, full load (current order); borrow maximum, repay loan. Join station is a build-tool modifier, so it moves to Phase 7.
  - Console command `mobile_action list|run|state|vehicles|company` (`src/mobile/mobile_action_console.cpp`) runs actions without buttons.
  - Tests: unit tests in `src/mobile/mobile_action_test.cpp`; ctest `mobile_actions` loads `src/mobile/regression/test.sav`, runs every action and compares the state before and after with `result.txt`. `make_test_save.ps1` rebuilds the save if needed.

## Phase 3: visible context actions (plan item 1)
- Selecting a vehicle, station or town shows a small action strip with 3-5 actions.
- Test: common tasks take fewer clicks; nothing needs Ctrl anymore.
- First add an optional "is active" state to actions (from the Phase 2 review): "Go to depot" and "Full load" are toggles, and the original shows them as pressed buttons when on; the strip must too, or clicking cancels with nothing on screen saying so.
- Icons: use existing base-set sprites only, so high-resolution graphics packs replace them too; a custom icon would stay low resolution. "Full load" keeps the goods cargo icon.
- Step 1, vehicles (2026-12-24): with the mobile interface on, clicking a vehicle on the map selects it instead of opening its window. A bar at the bottom (`src/mobile/mobile_selection_gui.cpp`) shows its name and status, all vehicle actions as labelled buttons (greyed when unavailable, pressed when on), buttons for the original windows, and a close button; clicking empty map clears it. Actions got the "is active" state. Hooks: `WindowClass::MobileSelection` in `window_type.h`, two lines in `HandleViewportClicked` (`viewport.cpp`).
  - Dev: `mobile_action select <vehicle>` selects from the console; `openttd-preview.ps1 -Save ... -Commands ...` runs console commands before the screenshot.
  - Phone test feedback: the bar feels fine. Fixed: dragging the map no longer closes it, only a tap on empty map does; in the Android app tooltips default to right click only, since a tap leaves the cursor in place and hover tooltips covered the buttons.
  - Vehicle details: the bar shows profit this year and last year; "Details" opens the original details window (profit, reliability, cargo) directly, and a new "Window" button opens the full vehicle window. Hook: `ShowVehicleDetailsWindow` in `vehicle_gui.cpp` is no longer static.
  - Highlight (2026-12-24): white corner marks around each part of the selected train or road vehicle (only the vehicle itself for ships and aircraft), drawn on top of signs and inside the vehicle's own bounding box so they leave no trail. Hook: one line at the end of `ViewportDoDraw` (`viewport.cpp`). `mobile_action select` now moves the view at once, so preview screenshots show the vehicle. Known limits: the marks also show in vehicle window viewports and in full-map screenshots; on long trains seen from afar, marks on every wagon can look busy.
  - Stations and towns (2026-12-25): tapping a station (its sign or any of its tiles) or a town's name sign selects it in the same bar; waypoints and hangars keep opening their windows. Station bar: name, waiting cargo (three largest amounts), cargo ratings; actions "Coverage" (catchment toggle), one vehicle list button per vehicle type the station serves, and "Close airport" for airports. Town bar: name, population and houses, your rating; all eight local authority actions with their cost on the button, greyed when not allowed or not affordable, bribe included (one tap does it, like "Do it"). "Window" opens the original window; "Details" is for vehicles only. Actions got two optional fields: `is_shown` (hidden buttons, e.g. the list for a vehicle type the station lacks) and `cost`; icons are now optional (label-only buttons). Hooks: the station and town cases of `CheckClickOnViewportSign` (`viewport.cpp`) and `ClickTile_Station` (`station_cmd.cpp`), one line each. Console: `mobile_action ... station <id>` / `town <id>`, plus `stations` and `towns`. Known limits: no map highlight for stations and towns (Coverage shows the station).
  - Houses (2026-12-29): tapping a house selects its town, not only its name sign. Hook: one line in `CheckClickOnLandscape` (`viewport.cpp`).
  - Airport test (2026-12-29): the setup game script also builds a city airport (the small one expires in 1959, before the test save starts), and the regression test closes and opens it.
  - Town coverage (2026-12-26): "Coverage" button first in the town bar, the town window's catchment toggle (`town.catchment`).
  - Coverage safety (2026-12-29, from a security review): the map keeps a pointer to the station or town whose coverage it shows, and upstream clears it only when that station's or town's window closes. Coverage shown from the bar now hides when the bar closes (unless the original window is open), and when the station or town is deleted. Hooks: one line each in `Station::~Station` (`station.cpp`) and `Town::~Town` (`town_cmd.cpp`). The deletion path has no regression test: a demolished station is only deleted days later.
  - Phase 3 done.

## Text size (between Phase 3 steps, 2026-12-24)
- Graphics packs with large interface icons (abase) force a small interface size, which made text too small. New setting Interface > General > "Text size" (`gui.text_scale`, 50-200%, `src/mobile/mobile_text_scale.cpp`) multiplies the resizable fonts only; 125% by default in the Android app, 100% on PC. Hooks: one line in `GetFontCacheFontSize` (`fontcache.cpp`), the setting entry in `settingentry_gui.cpp`, an include in `settings_table.cpp`. The traditional sprite font is not affected.
- The Android build had no FreeType, so it could only use the sprite font; `freetype` is now in `os/android/vcpkg/vcpkg.json`. Without fontconfig there is no fallback font search for scripts the OpenTTD fonts do not cover.
- Phone test: the smooth font is a clear win. With text size away from 100%, buttons sized from icons and buttons sized from text no longer match (some too small, some too big). Parked: staying on OpenGFX for now; revisit large-icon packs (abase) later.

## Phase 4: context side panel (plan item 2) - parked
- Parked (2026-12-29): the first try, docking the original windows on the side (4a), did not feel good on the phone and is not the priority. Kept on branch `WIP--mobile-ui-dock`.
- One docked panel, two levels (summary, then details); first trains, then stations, then towns.
- Reuse existing window content inside the panel before redesigning it.

## Phase 5: actionable problems (plan item 4) - parked
- Parked (2026-12-29): not the priority for now.
- Turn lost, stuck and unprofitable vehicle news into alerts that jump to the problem and offer a fix action.
- Later: problem icons on the map.

## Phase 6: build tools (plan item 6)
- Autorail by default, cost shown before building, click-click placement alongside drag, snapping to track ends and stations.

## Phase 7: undo (plan item 5) - parked
- Parked (2026-12-29): not the priority for now.
- First only track build/remove, single player; then signals and stations.
- Done by recording the inverse command, so no save format change.

## Phase 8: routes (plan item 3)
- Create a route by clicking stations in order, which generates shared orders under the hood; route list in the side panel.

## Controller track (runs alongside, after Phase 2)
- C1: gamepad input with a free cursor (fully playable, not yet comfortable).
- C2: map mode: crosshair, snapping, A/B, bumpers cycle vehicles, LT centres.
- C3: window mode: back stack and automatic D-pad movement between widgets.
- C4: action wheel on RT and context buttons X/Y, using the action system.

## Android track
- After Phase 1, rebuild the phone version at the end of each phase and playtest with your controller.
- Keyboard (2026-12-24, mobile interface only): windows that focus their text box on opening no longer pop up the on-screen keyboard; it opens on a tap on the text box, and a second tap reopens it after it was dismissed. The console keeps the original behaviour. `src/mobile/mobile_text_input.cpp`; hooks in `EditBoxGainedFocus` (`video/sdl2_v.cpp`) and `QueryString::ClickEditBox` (`misc_gui.cpp`).
- Touch gestures (from the Phase 3 phone test): pinch to zoom.
- Tooltips on touch: parked (2026-12-25). Hover tooltips are off in the app and right click needs a mouse, so touch players cannot see tooltips. A long press was tried and dropped: buttons act on the press, so the press had to be held back on a guessed list of "tap" widgets, which felt too specific and easy to break. The hope is that labelled actions (Phases 3, 4, 6) make tooltips unnecessary. If they are still missed: a one-shot right-click button (next touch is a right click), and a gamepad button for right click in the controller track, as pelya's Android port maps right click to L1/R2. Keep from the attempt: after a touch-made right click the tooltip must stay open, since the finger covers it.
  - Pinch to zoom (2026-12-24, mobile interface only): `src/mobile/mobile_touch.cpp` follows SDL finger events; when a second finger lands it releases the first finger's mouse press, then each 1.1875x (19/16) change in finger distance (1.5x until 2026-12-26, which needed too much finger travel) zooms the main view one level around the midpoint. Only pinches that start over the map zoom. Hook: three finger event cases in `PollEvent` (`video/sdl2_v.cpp`). The finger logic has unit tests (`mobile_touch_test.cpp`). Touch screens only (no trackpads or mouse-made touches). A pinch during a build or demolish drag cancels the tool rather than building. Known limits: the first finger's press is handled before the pinch is recognised, so a pinch starting on a vehicle or button also taps it; the finger left after a pinch does not drag the map until lifted.
  - Windows for fingers (2026-12-26, from pelya's port, `src/mobile/mobile_window.cpp`): in windows with a title bar, small buttons are at least "Smallest button size" (Interface > Mobile interface, 20 by default, 0 = original), and so are dropdown list items in height (2026-12-29; dividers keep their height; hook: the base `DropDownListItem::Height` in `dropdown_type.h`); a press acts when the finger lifts, moving first drags the window from anywhere or scrolls a list, holding still 0.4 s acts on the press (drag a wagon, an order, a slider); letting go with the finger at the left or right edge closes the window, drawn darker while it would. A map view inside a window (vehicle, station, town) does the same (2026-12-29): a tap acts on it, moving drags the window instead of scrolling the map view. Hooks: `MouseLoop`, `HandleWindowDragging` and `DrawOverlappedWindow` (`window.cpp`), `NWidgetLeaf::SetupSmallestSize` (`widget.cpp`). Known limits: no pressed look while the finger is down; the multiplayer client list dropdown may close at once.
  - Map presses (2026-12-26, same file): with one-finger map dragging (the app's scroll mode), a press on the map waits too. Without a build tool, lifting acts (select, close the bar) and moving drags the map, even from a vehicle or station. With a build tool, lifting places one piece and moving draws from where the finger landed, so a depot or station is built when the finger starts moving; two fingers drag the map (and still zoom). Hook: one line before `HandleViewportClicked` in `MouseLoop` (`window.cpp`). The pinch's old limit (a pinch starting on a vehicle also tapped it) is gone on the map.
  - Fake fingers for tests (2026-12-26, `src/mobile/mobile_touch_console.cpp`): console command `mobile_touch` (down/move/up per finger, tap, drag, wait; positions in pixels, `tile <x> <y>`, `widget <window> <n>` or `by <dx> <dy>`; state, tile, window, toolbar, reset). Fingers take the path SDL gives them on Android (first finger also drives the mouse), so the logic is tested on PC; SDL and Android themselves are not. The regression script now covers map taps and drags, the depot and autoroad tools, two-finger dragging, and dragging and closing a window. Window drags now also follow the whole finger movement, not just what comes after the drag threshold.

## Risks to watch
- Upstream changes to the window code: merge 16.x releases early and often.
- Undo across multiplayer is hard: keep it single-player only.
- Scope creep: one object type per step, extend only after it feels right.
