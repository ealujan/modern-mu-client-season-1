# World editor, stage 4: the Qt window Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `muworldeditor`, a Qt 6 window over stage 3's core: create or open a project, see a world from above, edit
it with every tool (sculpt, tiles, attributes, objects, spawns, gates) on that top view, with the docks the spec
names (tools, inspector, browser, problems, history), undo, save and export. No 3D yet: that is stage 5.

**Architecture:** two new modules of the static `EditorLib`, both without Qt: `editor/Session` (the project open in
the window: its document, the world shown, the selection, the active tool and what a press, a drag or a drop does
with it, strokes as one undo step, the problems, save, export and who listens) and `editor/TopView` (a world seen from
above as pixels and shapes, and the viewport's arithmetic). `Tools` gains picking and the spawn and gate tools by
click that stage 3 left for this stage, and `Project` reads a world's tile textures. A new `editor/Ui`, the static
`EditorUi` and the only library that links Qt, is thin: a Qt event becomes a call of `Session::ToolInput` through
`TopView::Viewport`, and a session event becomes a widget update. `editor/App` gains `muworldeditor`'s main. Qt comes
from a vcpkg manifest feature, built only with `MU_BUILD_EDITOR`; a separate workflow builds and tests the window on
Linux and Windows.

**Tech Stack:** C++20, CMake, GoogleTest; Qt 6 Widgets and Qt Test (qtbase 6.11.2 from vcpkg at the baseline
`9a5dfef5`; the cloud container compiles against Ubuntu 24.04's 6.4.2, decision 1); stage 3's modules; `glm`;
`Data::Textures`' OZJ and OZT loaders.

**Spec:** [`docs/superpowers/specs/2026-11-27-world-editor-design.md`](../specs/2026-11-27-world-editor-design.md):
stage 4 of "Stages", "Where it lives", "Layers", "The views", "Build, dependencies and CI" and "Tests"; and what stage
3 left for it ([its plan](2026-11-28-world-editor-stage-3.md), decision 9).

## Global Constraints

- Qt only in `Client/src/editor/Ui/`, `Client/src/editor/App/MuWorldEditorMain.cpp` and `Client/tests/editor/ui/`:
  only `EditorUi`, `muworldeditor` and the Ui tests link Qt. `EditorLib` never does, so a Qt include anywhere else
  does not compile. No `QUndoStack`: the undo stack is `Document`'s.
- A build without `MU_BUILD_EDITOR` never asks for Qt: the client's CI does not build it, and its jobs pass as they
  do today. `EditorLib`, `muworld` and `Client/tests/editor/` stay in every build (decision 2).
- The window is thin: what a test can check without a window lives in `Session`, `TopView` or `Tools` and is tested
  with GoogleTest in the client's CI. A widget maps events and draws.
- Qt calls that exist in 6.4 (the container) and in 6.11.2 (CI). Before a Qt call whose behavior is not certain, look
  it up with Context7 (`/websites/doc_qt_io_qt-6`). `Q_OBJECT` only on a class that declares its own signals;
  `AUTOMOC` only on `EditorUi`. moc's output compiles under the same `/W4 /WX` and `-Werror`.
- Every dialog goes through `Ui::Prompts` (folders, questions, errors), so no test opens a modal dialog.
- Stage 3's constraints keep holding: the originals are read only, byte-exact, only `Project` touches files (a
  widget never reads data with `std::filesystem`), `Core::Expected` below the adapters, paths through
  `Core::PathFromUtf8` and `Core::PathText` (a `QString` through `toStdU16String`/`fromStdU16String`, never the local
  code page), English, comments only when strictly necessary, every narrowing a `static_cast`, one behavior one test
  with red first, commits with the scope `editor` (`build` for vcpkg and CMake, `ci` for workflows). The stage is one
  PR to `main`, assigned to Emanuel, who merges it.

## Decisions taken in this plan

Emanuel reads these before any code.

1. **Qt from vcpkg, only what the window needs.** `vcpkg.json` gains a feature `editor` with `qtbase` 6.11.2,
   `default-features: false` and the features `gui`, `widgets`, `opengl` (stage 5 draws with it: one Qt build serves
   both stages), `png`, `freetype`, `testlib` (Qt Test, which the spec's Ui tests need and its list forgot), and on
   Linux `xcb`, `xkb`, `wayland` and `fontconfig` (without it Qt finds no system font on Linux). The Linux triplet
   builds `qtbase` shared, as it does `sdl3` (LGPL v3, linked dynamically); Windows' triplet is dynamic already.
   vcpkg builds Qt from source the first time (long on both runners, then cached). The cloud container has no vcpkg,
   so there the window compiles against Ubuntu's `qt6-base-dev` 6.4.2 from apt; CI with 6.11.2 is the final word.
2. **`MU_BUILD_EDITOR` adds only the window.** Off by default. On, it finds Qt 6 and adds `EditorUi`, `muworldeditor`
   and `Client/tests/editor/ui/`. `EditorLib`, `muworld` and their tests build as they do since stage 2, so every PR
   tests the editing core in the client's CI. Two presets turn it on with `VCPKG_MANIFEST_FEATURES=editor`:
   `linux-x64-editor-debug` and `windows-x64-ninja-editor-debug` (configure, build and test presets).
3. **The window runs from `bin/`.** On Windows vcpkg copies the Qt DLLs beside each executable, but not Qt's plugins,
   so Qt finds no platform plugin. CMake writes `bin/qt.conf` naming vcpkg's plugin folder for the build type
   (`<installed>/debug/Qt6/plugins` in Debug, `<installed>/Qt6/plugins` otherwise); the system Qt of the container
   needs none. `windeployqt` and a release zip join the release workflow when it lands (PR #535 is still a draft).
4. **Two modules without Qt, so the window stays thin.** `editor/Session` holds what the window does: the open
   project, the world shown, the selection, the tool and its settings, and what a press, a drag or a drop does with
   them. `editor/TopView` holds what the top view shows: a world's pixels in each mode, the markers, the brush
   preview, and the viewport's arithmetic. Both are tested without a window in the client's CI. The spec's "the
   document publishes what changed" becomes the session publishing it: every change goes through the session, which
   also knows the selection and the world shown.
5. **The top view is the central view in stage 4.** Pixel (x, y) of a world's image is cell (x, y): x to the right,
   y down, cell (0, 0) at the top left, as the files lay cells out (`CellIndex`) and as `CellRect` names its sides.
   Stage 5 puts the 3D view in the middle and this view becomes the spec's minimap dock, unchanged. Modes:
   - Heights: `v = h(x, y) + (h(x−1, y) − h(x+1, y)) + (h(x, y−1) − h(x, y+1))`, neighbors clamped to the grid, `v`
     clamped to 0 to 255, gray `(v, v, v)`.
   - Tiles: each tile value's color is the average of its texture's image (not the power-of-2 padding); a value with
     no texture, or with an empty image (an OZT may say 0 × 0), gets `((37v) mod 256, (91v) mod 256, (53v) mod 256)`.
     A cell is `c1 + (c2 − c1) × alpha / 255` per channel, `c1` and `c2` the colors of `layer1` and `layer2`, rounded
     toward zero.
   - Attributes and server attributes: the heights' gray halved, then the first that applies of blocked `0x04` red
     `(200, 40, 40)`, hidden `0x08` black `(20, 20, 20)`, safe zone `0x01` green `(40, 160, 70)`.
   - A layer the originals lack is a checker of 8-cell squares, `(255, 0, 255)` and `(0, 0, 0)`.
6. **A stroke is one undo step, and you see it while you drag.** A brush tool runs on the whole path at each mouse
   move: the session undoes the stroke's previous command, runs the tool on the state from before the press (a tool
   run on the state with the previous command applied would raise the path's start twice and undo to the wrong
   bytes) and executes the new command, so the history shows one entry when the button goes up. A stroke that ends
   with a null command (it changed nothing) leaves no entry, not even one to redo. Undo of a stroke gives back the
   bytes from before its press.
7. **Problems refresh after a change, not during one.** The originals' findings are computed once, when the project
   opens. The current ones are computed 500 ms after the last change, never during a stroke: `muworld check` (both
   loads and both runs) takes 0.84 s on the repo's install in the container's Debug build, one run well under that.
8. **What the selection survives.** A tool says what it selects (a placed object, spawn or gate selects itself; a
   move keeps the selection; a delete clears it). Undo, redo, a jump in the history and showing another world clear
   it, since rows may have moved. So the inspector never shows an index that is gone.
9. **Spawns and gates by click.** A spawn goes at the end of the section the tool's settings name. In arrangements 1
   and 3 a drag draws its rectangle (`x`, `y`, `x2`, `y2`) with the settings' count; in 0, 2 and 4 a click puts it on
   a cell. Its map is the settings' map, by default the lowest server map of the world shown: World12 is maps 11 to
   17 and World19 is 18 to 23, so a spawn of Blood Castle 3 needs map 13 chosen. A gate is a drag: the lowest number
   from 1 to 255 that has neither side gets both sides with the same fields, a landing (`flag` 2, `target` 0) by
   default or an entrance (`flag` 1) to the settings' target. Moving a gate moves both sides' rectangles. A map's
   spawns and gates show on its world's view, each labeled with its map.
10. **What waits.** The 3D view, its camera and every tool in 3D are stage 5. Model and monster thumbnails, the light
    brush, the path preview and the per-map behavior are stage 6. The free-slot check still waits for a command that
    puts a new model in a slot (stage B): the browser places only the world's own model types.

## Findings (measured 2026-11-29)

- vcpkg's `qtbase` at the baseline is 6.11.2; its features are listed in `ports/qtbase/vcpkg.json` at `9a5dfef5`.
  Ubuntu 24.04's `qt6-base-dev` is 6.4.2 (`apt-cache policy`).
- The document holds the 18 worlds the server loads (stage 3, decision 2). Two hold several server maps: World12
  (maps 11 to 17) and World19 (maps 18 to 23); each other world holds one.
- Lorencia's folder has 9 of the 14 tiles `WorldTileTextures(0)` names: TileGrass01 and 02, TileGround01 to 03,
  TileWater01, TileWood01, TileRock01 and 02 (no TileRock03 to 07). A tile value `v` is texture slot `0x23 + v`.
- Lorencia's `MonsterSetBase.txt` areas reach 231 × 231 cells. With a rectangle at distance 0 beating points (this
  plan's first rule), a click on 2592 of Lorencia's 2870 objects picked a spawn (PR #612's review); points first, it
  picks the object for 2869.
- `muworld check` on a project over `Client/assets/Data` and `Client/assets/ServerData` takes 0.84 s, `info` 0.22 s,
  `project create` 0.63 s, in the container's Debug build (`-Og`).
- `.github/workflows/ci.yml`'s include check reads every `Client/src/*.h` and `Client/tests/*.h` with the client's
  compile database. Without `MU_BUILD_EDITOR` that database has no Qt, so Ui's headers would fail there: they are
  left out of it and checked by the editor workflow (Task 1).

## Review Focus

1. **Qt's plugins on Windows:** run from `bin/`, `muworldeditor` and the Ui tests find the platform plugin (the
   window opens, offscreen in CI). Tests: `MuWorldEditor.Starts` (`muworldeditor -platform offscreen --version`) and
   every Ui test on the Windows job (Task 1).
2. **A stroke and its undo:** a drag of several moves is one history entry, and undo gives back the bytes from before
   the press. Tests: `AStrokeIsOneHistoryEntry` and `UndoOfAStrokeRestoresTheBytesBeforeIt` (Task 4),
   `ADragSculptsOneStroke` (Task 6).
3. **A selection that outlives its rows:** undo of a placement, then the inspector. Tests: `UndoClearsTheSelection`
   (Task 4), `ShowsNothingAfterTheSelectionGoes` (Task 7).
4. **Unsaved work:** closing the window or opening another project with changes asks first, and Cancel keeps
   everything. Tests: `CloseAsksToSaveUnsavedChanges` and `OpeningAnotherProjectAsksToSaveFirst` (Task 6).
5. **A world with several server maps:** spawns of Blood Castle 3 go to map 13 when it is chosen, and every map's
   spawns show on World12. Tests: `SpawnsOnBloodCastleUseTheChosenMap` (Task 5), `ShowsEveryMapOfTheWorld` (Task 3).

## File structure

```text
vcpkg.json, CMakePresets.json, CMakeLists.txt, cmake/triplets/x64-linux-shared-sdl.cmake   Qt, MU_BUILD_EDITOR
Client/CMakeLists.txt                     EditorLib without Ui/; EditorUi, muworldeditor, bin/qt.conf
Client/modules.tsv                        + editor/Session, editor/TopView, editor/Ui; editor/App may use editor/Ui
.github/workflows/editor.yml              the window on Linux and Windows (Task 1); ci.yml leaves Ui's headers out
Client/src/editor/Tools/                  + WorldMaps, Picking, SpawnPlacement, GatePlacement, Edits
Client/src/editor/Project/WorldTiles.{h,cpp}   a world's tile textures
Client/src/editor/TopView/                Image, TileColors, Viewport, Markers, BrushCells
Client/src/editor/Session/                Selection, Subscription, EditorSession, ToolSettings, ToolInput
Client/src/editor/Ui/                     MainWindow, Prompts, QtConversions, TopViewWidget, the five docks
Client/src/editor/App/MuWorldEditorMain.cpp   muworldeditor's main
Client/tests/editor/                      test_*.cpp of Tools, Project, TopView, Session (GoogleTest, every build)
Client/tests/editor/ui/                   test_*.cpp of Ui (GoogleTest and Qt Test, with MU_BUILD_EDITOR)
```

Running tests: configure again after adding a file, then build the test's target and run its suite
(`cmake --build --preset linux-x64-debug --target test_tool_input && ctest --preset linux-x64-debug -R
'^ToolInputTest\.'`). Ui tests: configure the container's build again with `-DMU_BUILD_EDITOR=ON` once
`qt6-base-dev` is installed from apt, and run them with `QT_QPA_PLATFORM=offscreen`. The cloud container builds with
the stub recipe of the project memory (`cloud-container-build`); CI (GCC and MSVC, and the editor workflow) is the
final word.

---

### Task 1: Qt in the build, the editor workflow and an empty window

**Files:**
- Modify: `vcpkg.json` (feature `editor`, decision 1), `cmake/triplets/x64-linux-shared-sdl.cmake` (`qtbase`
  dynamic), `CMakePresets.json` (decision 2's presets), `CMakeLists.txt` (`option(MU_BUILD_EDITOR "Build the world
  editor's window (Qt 6)" OFF)`), `Client/CMakeLists.txt`, `Client/tests/editor/CMakeLists.txt`,
  `.github/workflows/ci.yml`, `Client/modules.tsv`
- Create: `.github/workflows/editor.yml`, `Client/src/editor/Ui/MainWindow.{h,cpp}`,
  `Client/src/editor/App/MuWorldEditorMain.cpp`, `Client/tests/editor/ui/CMakeLists.txt`,
  `Client/tests/editor/ui/support/TestApplication.{h,cpp}`, `Client/tests/editor/ui/test_main_window.cpp`

**Interfaces:**
- Produces: CMake targets `EditorUi` (static, `src/editor/Ui/*.cpp`, `AUTOMOC`, links `EditorLib` and
  `Qt6::Widgets` PUBLIC) and `muworldeditor` (links `EditorUi`); `EditorLib`'s glob leaves out `src/editor/Ui/` as it
  leaves out `src/editor/App/`; with `MU_BUILD_EDITOR`, `find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Test)` and
  `add_subdirectory(ui)` in `Client/tests/editor/`, whose tests link `EditorUi`, `EditorTestSupport` and `Qt6::Test`.
- Produces (`namespace Client::Ui`): `class MainWindow final : public QMainWindow` with
  `explicit MainWindow(QWidget* parent = nullptr);` (title `MuRet World Editor`; Task 6 gives it its content).
- Produces: `muworldeditor [project]` with `QCommandLineParser`'s `--help` and `--version` (`muworldeditor 0.1.0`, the
  root project's version through a compile definition).
- Produces (tests, `namespace Client::Tests`): `QApplication& TestApplication();` in `ui/support/TestApplication.h`:
  one `QApplication` for the test executable, created on first use, offscreen unless `QT_QPA_PLATFORM` is set.
- Produces: `Client/modules.tsv` rows
  `editor/Ui	editor	12	editor/Ui/**	*layer<12;editor/Checks;editor/Document;editor/Project;editor/ServerData;editor/Session;editor/Tools;editor/TopView	the window: Qt widgets over the session; the only module with Qt`
  and `editor/App`'s `may_use` gains `editor/Ui`.

- [ ] **Step 1: Install Qt in the container and write the failing tests.** `apt-get install qt6-base-dev`, configure
  the container's build with `-DMU_BUILD_EDITOR=ON` (it fails: no `EditorUi`). Tests:
  `MainWindowTest.ShowsItsTitle`, and the ctest `MuWorldEditor.Starts`, added with `add_test` in
  `Client/tests/editor/ui/CMakeLists.txt`: `$<TARGET_FILE:muworldeditor> -platform offscreen --version` passes when
  its output matches `^muworldeditor 0\.1\.0`.
- [ ] **Step 2: Build files and the empty window**, as the Interfaces say; `bin/qt.conf` from decision 3 is written
  with `file(GENERATE)` only when the Qt found is vcpkg's (its prefix is under `VCPKG_INSTALLED_DIR`). Run them to
  see them pass.
- [ ] **Step 3: The editor workflow**, `.github/workflows/editor.yml`, never a required check:
  - On `pull_request` and on `push` to `main` when any of these change: `Client/src/editor/**`,
    `Client/src/engine/**`, `Client/src/game/**`, `Client/tests/editor/**`, `Client/CMakeLists.txt`,
    `Client/tests/CMakeLists.txt`, `CMakeLists.txt`, `CMakePresets.json`, `cmake/**`, `vcpkg.json`,
    `.github/workflows/editor.yml`; and `workflow_dispatch`. A push to `main` fills the caches the PRs read.
  - Two jobs, `Linux (GCC, Debug)` with `linux-x64-editor-debug` and `Windows (MSVC, Debug)` with
    `windows-x64-ninja-editor-debug`, each with `ci.yml`'s steps for vcpkg at the baseline, its binary cache (key
    `vcpkg-editor-<image>-<hash of vcpkg.json and cmake/triplets/*>`), the MSVC environment and ccache. Linux adds the
    system packages vcpkg's `qtbase` asks for with `xcb` (its port prints them).
  - Configure with `-DMU_WARNINGS_AS_ERRORS=ON`; build `muworldeditor`, `muworld` and the targets under
    `Client/tests/editor/` (Ninja's `Client/tests/editor/all`); `ctest --test-dir build/<preset>/Client/tests/editor`
    with `QT_QPA_PLATFORM=offscreen`.
  - Linux also runs `misc-include-cleaner` (the client job's command) on `Client/src/editor/Ui/`,
    `Client/src/editor/App/MuWorldEditorMain.cpp` and `Client/tests/editor/ui/`, with this build's database.
- [ ] **Step 4: Keep the client's CI as it is.** In `ci.yml`'s two header loops, leave out `Client/src/editor/Ui/`
  and `Client/tests/editor/ui/` (`':(exclude)...'` pathspecs), with a one-line comment naming the editor workflow.
  `check_layers.py` and `misc-include-cleaner` on the new files.
- [ ] **Step 5: Commit** `build(editor): Qt 6 for the window, behind MU_BUILD_EDITOR` and
  `ci(editor): build and test the window on Linux and Windows`.

### Task 2: Tools by click: the world's maps, picking, spawns, gates and edits

**Files:**
- Create: `Client/src/editor/Tools/WorldMaps.{h,cpp}`, `Picking.{h,cpp}`, `SpawnPlacement.{h,cpp}`,
  `GatePlacement.{h,cpp}`, `Edits.{h,cpp}`; `Client/tests/editor/test_world_maps.cpp`, `test_picking.cpp`,
  `test_spawn_placement.cpp`, `test_gate_placement.cpp`, `test_edits.cpp`
- Modify: `Client/src/editor/Tools/Brush.h` (`ToolError` gains `OutsideTheGrid`, `NoFreeNumber` and `InvalidValue`)

**Interfaces:**
- Consumes: stage 3's `ToolResult`, `InsertSpawn`, `EraseSpawn`, `SetSpawn`, `SetGate`, `GateOf`, `GateSides`,
  `SetObject`, `ServerData::ServerAttributesNumber`.
- Produces (`namespace Client::Tools`):
  - `[[nodiscard]] std::vector<int> ServerMapsOfWorld(std::uint8_t world);` (the maps `m` from 0 to 255 whose
    `ServerAttributesNumber(m)` is `world`, ascending).
  - `struct PickedObject { std::size_t index = 0; };` `struct PickedSpawn { std::size_t section = 0; std::size_t index = 0; };`
    `struct PickedGate { int number = 0; };` (each with `operator==`),
    `using Pick = std::variant<std::monostate, PickedObject, PickedSpawn, PickedGate>;`
  - `[[nodiscard]] Pick PickAt(const Document::DocumentState& state, std::uint8_t world, glm::vec2 point, float reach);`
    (world units; first the nearest point within `reach`, an object at its x and y or a fixed spawn at its cell's
    center, ties to the spawn, then the lowest object index; with no point in reach, the smallest rectangle, a gate's
    or an area spawn's, with `point` inside, by cells; only spawns and gates of `ServerMapsOfWorld(world)`. A
    rectangle never beats a point: Lorencia has area spawns of 231 × 231 cells, see Findings).
  - `[[nodiscard]] std::vector<std::size_t> ObjectsIn(const Document::World& world, glm::vec2 a, glm::vec2 b);` (the
    objects whose x and y lie in the rectangle of corners `a` and `b`, ascending; a NaN position is never inside).
  - `ToolResult PlaceSpawn(const Document::DocumentState& state, std::size_t section, ServerData::MonsterSpawn spawn);`
    (at the end of the section; `IndexOutOfRange` for a section that is not there, `OutsideTheGrid` for a cell or a
    rectangle corner outside 0 to 255),
    `ToolResult MoveSpawn(const Document::DocumentState& state, PickedSpawn spawn, int dx, int dy);` (`x`, `y` and, in
    arrangements 1 and 3, `x2`, `y2`; `OutsideTheGrid` when one would leave the grid),
    `ToolResult DeleteSpawn(const Document::DocumentState& state, PickedSpawn spawn);`
  - `[[nodiscard]] std::optional<int> FreeGateNumber(const Document::DocumentState& state);` (1 to 255),
    `ToolResult PlaceGate(const Document::DocumentState& state, const ServerData::ServerGate& gate);` (both sides with
    `gate`'s fields, the client's as `Tables::GateRecord`; `InvalidValue` for a field outside 0 to 255; the number is
    `gate.number`, taken from `FreeGateNumber` by the caller),
    `ToolResult MoveGate(const Document::DocumentState& state, int number, int dx, int dy);` (each side's `x1`, `y1`,
    `x2`, `y2`), `ToolResult DeleteGate(const Document::DocumentState& state, int number);` (both sides gone).
  - `ToolResult EditObject(const Document::World& world, std::size_t index, Data::Terrain::TerrainObject object);`,
    `ToolResult EditSpawn(const Document::DocumentState& state, PickedSpawn spawn, ServerData::MonsterSpawn after);`,
    `ToolResult EditGate(const Document::DocumentState& state, int number, Document::GateSides after);` (a null
    command when nothing changes; `IndexOutOfRange` for a row that is not there).

- [ ] **Step 1: Write the failing tests** on `Tests::SmallInstall()`, each tool's command applied and reverted to the
  same bytes (`Tests::WrittenFiles`):
  - `WorldMapsTest`: `BloodCastleIsSevenMaps` (World12 → 11 to 17), `LorenciaIsMapZero`, `AWorldTheServerLacksHasNone`
    (World26).
  - `PickingTest`: `PicksTheNearestObjectWithinReach`, `PicksNothingOutOfReach`, `ASpawnWinsATie`,
    `APointInAGateIsAtDistanceZero`, `AnObjectInsideAGateWinsOverTheGate`,
    `AnObjectInsideAnAreaSpawnWinsOverTheArea`, `TheSmallestRectangleAroundThePointWins` (a gate inside an area of the
    whole grid), `IgnoresSpawnsOfAnotherWorld`, `ObjectsInARectangle`, `ANaNObjectIsNeverPicked`.
  - `SpawnPlacementTest`: `PlacesAtTheEndOfItsSection`, `AnUnknownSectionIsIndexOutOfRange`,
    `ACellOutsideTheGridIsRefused`, `MovingAnAreaMovesItsRectangle`, `AMoveOffTheGridIsRefused`,
    `DeleteRevertsToTheSameBytes`.
  - `GatePlacementTest`: `TheFreeNumberIsTheLowestWithNoSide`, `NoFreeNumberWhenAllAreTaken`,
    `PlaceWritesBothSides`, `AFieldOverAByteIsInvalid`, `MoveMovesBothSides`, `DeleteRemovesBothSides`.
  - `EditsTest`: `EditingAnObjectIsOneSetObject`, `TheSameValuesAreANullCommand`, `EditingASpawnKeepsItsSection`,
    `EditingAGateCanDropASide`.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then `check_layers.py` and
  `misc-include-cleaner` on the new files.
- [ ] **Step 3: Commit** `feat(editor): picking and the spawn and gate tools by click`.

### Task 3: The top view and a world's tiles

**Files:**
- Create: `Client/src/editor/Project/WorldTiles.{h,cpp}`, `Client/src/editor/TopView/Image.{h,cpp}`,
  `TileColors.{h,cpp}`, `Viewport.{h,cpp}`, `Markers.{h,cpp}`, `BrushCells.{h,cpp}`;
  `Client/tests/editor/test_world_tiles.cpp`, `test_top_view_image.cpp`, `test_tile_colors.cpp`, `test_viewport.cpp`,
  `test_markers.cpp`, `test_brush_cells.cpp`
- Modify: `Client/modules.tsv`
  (`editor/TopView	editor	12	editor/TopView/**	*layer<12;editor/Document;editor/ServerData;editor/Tools	a world seen from above as pixels and shapes, and the viewport; no Qt`)

**Interfaces:**
- Consumes: Task 2's `Pick`, `ServerMapsOfWorld`; stage 3's `DabBounds`, `BrushWeight`, `Origins`, `ProjectError`;
  `Terrain::WorldTileTextures`, `Maps::WorldFolderNumber`, `Data::ResolveDataPath`, `LoadOzjTexture`,
  `LoadOztTexture`.
- Produces (`namespace Client::Project`):
  `struct WorldTiles { std::vector<std::string> paths; std::vector<std::optional<Data::Textures::Texture>> textures; };`
  (both indexed by tile value) and
  `Core::Expected<WorldTiles, ProjectError> ReadWorldTiles(const Origins& origins, std::uint8_t world);` (the tiles of
  the lowest client map whose `WorldFolderNumber` is `world`; a missing or unreadable texture is `std::nullopt`, a
  folder that cannot be read is `Io`).
- Produces (`namespace Client::TopView`):
  - `struct Rgb { std::uint8_t r = 0; std::uint8_t g = 0; std::uint8_t b = 0; };` (with `operator==`),
    `struct RgbaImage { int width = 0; int height = 0; std::vector<std::uint8_t> pixels; };` (row by row, four bytes
    a pixel), `enum class ViewMode : std::uint8_t { Heights, Tiles, Attributes, ServerAttributes };`
  - `[[nodiscard]] std::array<Rgb, 256> TileColors(std::span<const std::optional<Data::Textures::Texture>> textures);`
  - `[[nodiscard]] RgbaImage WorldImage(const Document::World& world, ViewMode mode, const std::array<Rgb, 256>& tileColors);`
    (256 × 256, decision 5's formulas).
  - `class Viewport` with `explicit Viewport(glm::vec2 size);` (pixels; the whole grid fits, centered),
    `void Resize(glm::vec2 size);`, `[[nodiscard]] glm::vec2 ToWorld(glm::vec2 pixel) const;`,
    `[[nodiscard]] glm::vec2 ToPixel(glm::vec2 world) const;`, `[[nodiscard]] float PixelsPerCell() const;`,
    `void ZoomAt(glm::vec2 pixel, float factor);` (the world point under `pixel` stays there; 0.5 to 64 pixels a
    cell), `void Pan(glm::vec2 pixels);`, `void CenterOn(glm::vec2 world);`, `void Fit();`
  - `enum class MarkerKind : std::uint8_t { Object, FixedSpawn, AreaSpawn, Gate };`
    `struct Marker { MarkerKind kind = MarkerKind::Object; glm::vec2 a{}; glm::vec2 b{}; bool selected = false; std::string label; };`
    (world units; `a == b` for a point) and
    `[[nodiscard]] std::vector<Marker> WorldMarkers(const Document::DocumentState& state, std::uint8_t world, std::span<const Tools::Pick> selected);`
    (objects labeled by type, spawns by monster name from `Monster.txt` and map, gates by number and map).
  - `struct CellWeight { std::uint8_t x = 0; std::uint8_t y = 0; float weight = 0.0f; };` and
    `[[nodiscard]] std::vector<CellWeight> BrushCells(glm::vec2 center, float radius, bool vertices);` (what a dab
    touches, weight over 0, inside the grid).

- [ ] **Step 1: Write the failing tests**:
  - `WorldTilesTest`: `ReadsLorenciasNineTiles` (over `Client/assets/Data`: values 0 to 13 named, 9 textures, the
    Findings' names), `AMissingTileIsEmpty`, `AnUnreadableFolderIsIo`.
  - `TileColorsTest`: `AveragesTheImageNotThePadding` (a 3 × 2 RGB image in a 4 × 2 buffer), `AnRgbaTextureIgnoresAlpha`,
    `AValueWithoutTextureGetsItsFallback` (value 2 → (74, 182, 106)).
  - `TopViewImageTest`: `AFlatWorldIsItsHeight`, `AStepShadesItsSides`, `TilesBlendByAlpha` (alpha 0, 128 and 255),
    `BlockedIsRedOverHalfTheHeight`, `BlockedWinsOverSafe`, `ServerAttributesReadTheServersCopy`,
    `AMissingLayerIsTheChecker`.
  - `ViewportTest`: `ToWorldAndBackIsTheSamePoint`, `ZoomKeepsThePointUnderTheCursor`, `ZoomStopsAtItsLimits`,
    `FitShowsTheWholeGrid`, `CenterOnPutsThePointInTheMiddle`.
  - `MarkersTest`: `ShowsEveryMapOfTheWorld` (a spawn of map 11 and one of map 17 on World12),
    `AnAreaSpawnIsItsRectangle`, `MarksTheSelected`, `LabelsASpawnWithItsMonstersName`.
  - `BrushCellsTest`: `CoversTheDab`, `StaysInTheGrid` (a dab at (0, 0)).
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then `check_layers.py` and
  `misc-include-cleaner` on the new files.
- [ ] **Step 3: Commit** `feat(editor): the top view of a world and its tiles' colors`.

### Task 4: The session

**Files:**
- Create: `Client/src/editor/Session/Selection.h`, `Subscription.{h,cpp}`, `EditorSession.{h,cpp}`,
  `Location.{h,cpp}`; `Client/tests/editor/test_subscription.cpp`, `test_editor_session.cpp`, `test_location.cpp`
- Modify: `Client/src/editor/Document/Document.{h,cpp}` (`void DropRedo();`: drops the commands an undo left to
  redo, as `Execute` does before it applies), `Client/tests/editor/test_document.cpp`, `Client/modules.tsv`
  (`editor/Session	editor	12	editor/Session/**	*layer<12;editor/Checks;editor/Document;editor/Project;editor/ServerData;editor/Tools	the project open in the window: document, world shown, selection, tools' input, problems, save, export; no Qt`)

**Interfaces:**
- Consumes: Task 2's `Pick`; Task 3's `ReadWorldTiles`; stage 3's `Project`, `Export`, `RunChecks`, `NewMarks`,
  `Document`.
- Produces (`namespace Client::Session`):
  - `using Selection = std::vector<Tools::Pick>;` (never a `std::monostate`; objects of the world shown).
  - `enum class EventKind : std::uint8_t { Document, World, Selection, Saved };`
    `struct Event { EventKind kind = EventKind::Document; Document::DocumentChange change; };` (`change` only for
    `Document`).
  - `class Subscription` (move only; unsubscribes when destroyed or `Reset()`; harmless after its session is gone: it
    holds a `std::weak_ptr` to the listeners).
  - `struct Location { std::uint8_t world = 0; glm::vec2 point{}; Tools::Pick pick; };` and
    `[[nodiscard]] std::optional<Location> Locate(const Document::DocumentState& state, const Checks::Place& place);`
    (an object at its x and y; a spawn on the world of `ServerAttributesNumber(map)`, at its cell's or rectangle's
    center; a gate at its side's rectangle; a cell at its center; a file nowhere).
  - `struct Problem { Checks::Finding finding; bool original = false; std::optional<Location> where; };`
  - `class EditorSession` with
    `static Core::Expected<EditorSession, Project::ProjectError> Open(const std::filesystem::path& folder);`,
    `static Core::Expected<EditorSession, Project::ProjectError> Create(const std::filesystem::path& folder, const Project::Origins& origins);`,
    `[[nodiscard]] const Project::Project& GetProject() const;`, `[[nodiscard]] const Document::Document& GetDocument() const;`,
    `[[nodiscard]] const Document::DocumentState& State() const;`, `[[nodiscard]] std::vector<std::uint8_t> Worlds() const;`,
    `[[nodiscard]] std::uint8_t ShownWorld() const;` (the lowest at open), `void ShowWorld(std::uint8_t world);`,
    `[[nodiscard]] const Selection& GetSelection() const;`, `void Select(Selection selection);`,
    `Core::Expected<void, Tools::ToolError> Apply(Tools::ToolResult result, Selection after);` (one history entry; a
    null command adds none and keeps the selection),
    `void BeginStroke();`,
    `Core::Expected<void, Tools::ToolError> Stroke(const std::function<Tools::ToolResult(const Document::DocumentState&)>& tool);`
    (undoes the stroke's previous command, then runs `tool` on the state from before the press; an error leaves the
    previous command undone), `void EndStroke();` (decision 6; a stroke that executed a command and ends null calls
    `DropRedo`), `bool Undo();`, `bool Redo();`, `void GoTo(std::size_t position);` (decision 8),
    `[[nodiscard]] bool HasUnsavedChanges() const;` (`Changed()` is not empty),
    `Core::Expected<void, Project::ProjectError> Save();`,
    `Core::Expected<Project::ExportResult, Project::ProjectError> Export(const std::filesystem::path& out);` (saves
    first), `[[nodiscard]] const std::vector<Project::ProjectFile>& StaleOriginals() const;` (as found at open),
    `[[nodiscard]] std::vector<Problem> Problems() const;` (decision 7),
    `[[nodiscard]] const Project::WorldTiles& Tiles(std::uint8_t world) const;` (read once per world; an `Io` error
    gives no tiles), `[[nodiscard]] Subscription Subscribe(std::function<void(const Event&)> listener);`

- [ ] **Step 1: Write the failing tests**, the session ones on `Tests::CopyOrigins` in a `Tests::TemporaryFolder`:
  - `DocumentTest.DropRedoForgetsWhatAnUndoLeft` (execute, undo, `DropRedo`: `Redo()` is empty, `History()` has no
    entry).
  - `SubscriptionTest`: `AListenerHearsEachEvent`, `ADestroyedSubscriptionHearsNothing`,
    `ASubscriptionOutlivesItsSession`.
  - `LocationTest`: `AnObjectIsAtItsPosition`, `AnAreaSpawnIsAtItsCenter`, `ASpawnOfBloodCastleIsOnWorld12`,
    `AGateIsAtItsSide`, `AFileIsNowhere`.
  - `EditorSessionTest`: `OpenShowsTheLowestWorld`, `ShowWorldClearsTheSelectionAndTellsTheListeners`,
    `ApplyIsOneHistoryEntryAndSelectsWhatItSays`, `ANullCommandAddsNoEntry`, `AStrokeIsOneHistoryEntry` (three
    `Stroke` calls: one entry, the bytes of the third), `UndoOfAStrokeRestoresTheBytesBeforeIt`,
    `EachStrokeRunsOnTheStateBeforeThePress` (three moves of a raise: the bytes of one `Sculpt` over the three
    points on the state from before the press), `AStrokeThatEndsAsANullCommandLeavesNothing` (nor anything to redo; a redo entry from before a stroke that
    never changed anything stays), `UndoClearsTheSelection`, `RedoClearsTheSelection`,
    `GoToWalksTheHistory`, `ListenersHearEveryDocumentChange` (apply, undo and redo, each with its files),
    `SaveClearsUnsavedChanges`, `ExportSavesFirst`, `ProblemsMarkTheOriginals`, `ANewProblemIsNotOriginal`,
    `StaleOriginalsAreFoundAtOpen`.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then `check_layers.py` and
  `misc-include-cleaner` on the new files.
- [ ] **Step 3: Commit** `feat(editor): the session the window edits through`.

### Task 5: What a press, a drag and a drop do

**Files:**
- Create: `Client/src/editor/Session/ToolSettings.h`, `ToolInput.{h,cpp}`; `Client/tests/editor/test_tool_input.cpp`

**Interfaces:**
- Consumes: Task 2's tools and picking; Task 4's `EditorSession`; stage 3's `Sculpt`, `PaintTiles`,
  `PaintAttributes`, `PlaceObject`, `MoveObjects`, `CopyObjects`, `DeleteObjects`.
- Produces (`namespace Client::Session`):
  - `enum class ToolKind : std::uint8_t { Select, Sculpt, PaintTiles, PaintAttributes, Objects, Spawns, Gates };`
    `struct Modifiers { bool shift = false; bool ctrl = false; };`
  - `struct SpawnSettings { std::size_t section = 1; std::optional<int> map; int type = 0; int count = 1; int distance = 0; int direction = 0; };`
    `struct GateSettings { int flag = 2; int target = 0; int direction = 0; int level = 0; };`
    `struct ToolSettings { Tools::SculptBrush sculpt{Tools::SculptMode::Raise, 300.0f, 0.5f, 0}; Tools::TileBrush tiles{Tools::TileLayer::Base, 0, 300.0f, 1.0f}; Tools::AttributeBrush attributes{0x04, 0, 150.0f, Tools::AttributeSides::Both}; Tools::Snap snap{true, 0.0f}; std::int16_t objectType = 0; SpawnSettings spawn; GateSettings gate; float pickReach = 150.0f; };`
  - `struct Preview { enum class Kind : std::uint8_t { None, Brush, Rectangle }; Kind kind = Kind::None; glm::vec2 a{}; glm::vec2 b{}; float radius = 0.0f; };`
  - `class ToolInput` with `explicit ToolInput(EditorSession& session);`, `[[nodiscard]] ToolKind Tool() const;`,
    `void SetTool(ToolKind tool);`, `[[nodiscard]] const ToolSettings& Settings() const;`,
    `void SetSettings(ToolSettings settings);`, and, with `point` in world units of the world shown,
    `Core::Expected<void, Tools::ToolError> Press(glm::vec2 point, Modifiers modifiers);`, `Move(...)`,
    `Release(...)` (same signature), `Core::Expected<void, Tools::ToolError> DropModel(std::int16_t type, glm::vec2 point);`,
    `Core::Expected<void, Tools::ToolError> DropMonster(int type, glm::vec2 point);`,
    `Core::Expected<void, Tools::ToolError> DeleteSelection();`,
    `Core::Expected<void, Tools::ToolError> DuplicateSelection();` (objects, one cell right and down, the copies
    selected), `[[nodiscard]] Preview PreviewAt(glm::vec2 point) const;`, `[[nodiscard]] std::string_view Hint() const;`
- What each tool does (decisions 6, 8 and 9; the hints are the status bar's text):

  | Tool | Press, drag, release | Hint |
  | --- | --- | --- |
  | Select | A press on a thing selects it (Ctrl adds it); a drag from it moves the selection on release; a drag from nothing selects the objects in the rectangle | `Click to select; Ctrl adds; drag to move` |
  | Sculpt | A stroke of the settings' brush; Shift lowers, Ctrl smooths, for that stroke | `Drag to raise; Shift lowers; Ctrl smooths` |
  | PaintTiles | A stroke of the tile brush | `Drag to paint the chosen tile` |
  | PaintAttributes | A stroke of the attribute brush; Shift swaps its set and clear bits | `Drag to paint the bits; Shift clears them` |
  | Objects | A click places an object of the settings' type, snapped, and selects it | `Click to place the chosen model` |
  | Spawns | Arrangements 1 and 3: a drag draws the area; 0, 2 and 4: a click places one; it is selected | `Click or drag to place the chosen monster` |
  | Gates | A drag draws a gate with the free number; it is selected | `Drag to draw a gate` |

- [ ] **Step 1: Write the failing tests** (`ToolInputTest`, on a session over `Tests::CopyOrigins`):
  `SculptDragIsOneStroke`, `ShiftLowers`, `CtrlSmooths`, `PaintTilesPaintsTheChosenTile`,
  `ShiftClearsTheAttributeBits`, `SelectPicksTheNearest`, `CtrlAddsToTheSelection`, `DragMovesTheSelectedObjects`,
  `DragMovesASelectedSpawnByCells`, `ARectangleSelectsObjects`, `ObjectsToolPlacesAndSelects`,
  `DropModelPlacesThatType`, `AnAreaSpawnByDrag` (section 1), `AFixedSpawnByClick` (section 0),
  `SpawnsOnBloodCastleUseTheChosenMap` (World12, map 13 chosen; the default is 11), `DropMonsterUsesTheSpawnSettings`,
  `AGateByDragTakesTheFreeNumber`, `AnEntranceGetsItsTarget`, `DeleteSelectionDeletesEachKind`,
  `DuplicateSelectsTheCopies`, `PreviewOfABrushIsItsCircle`, `PreviewOfADragIsItsRectangle`, `EachToolHasItsHint`.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then `check_layers.py` and
  `misc-include-cleaner` on the new files.
- [ ] **Step 3: Commit** `feat(editor): what a press, a drag and a drop do with each tool`.

### Task 6: The main window and the top view widget

**Files:**
- Create: `Client/src/editor/Ui/Prompts.{h,cpp}`, `QtConversions.{h,cpp}`, `TopViewWidget.{h,cpp}`;
  `Client/tests/editor/ui/support/FakePrompts.{h,cpp}`, `Client/tests/editor/ui/test_qt_conversions.cpp`,
  `test_top_view_widget.cpp`
- Modify: `Client/src/editor/Ui/MainWindow.{h,cpp}`, `Client/src/editor/App/MuWorldEditorMain.cpp`,
  `Client/tests/editor/ui/test_main_window.cpp`

**Interfaces:**
- Consumes: Tasks 3 to 5.
- Produces (`namespace Client::Ui`):
  - `struct NewProject { std::filesystem::path folder; Project::Origins origins; };`
    `enum class SaveChoice : std::uint8_t { Save, Discard, Cancel };`
    `class Prompts` (abstract: `virtual std::optional<std::filesystem::path> ProjectToOpen() = 0;`,
    `virtual std::optional<NewProject> ProjectToCreate() = 0;`, `virtual std::optional<std::filesystem::path> ExportFolder() = 0;`,
    `virtual SaveChoice AskToSave() = 0;`, `virtual void ShowError(std::string_view title, std::string_view message) = 0;`,
    `virtual void ShowWarning(std::string_view title, std::string_view message) = 0;`) and
    `class QtPrompts final : public Prompts` (`QFileDialog`, a small dialog with the three folders, `QMessageBox`).
  - `[[nodiscard]] QImage ToQImage(const TopView::RgbaImage& image);`, `[[nodiscard]] glm::vec2 ToGlm(QPointF point);`,
    `[[nodiscard]] QPointF ToQt(glm::vec2 point);`, `[[nodiscard]] QString ToQString(const std::filesystem::path& path);`,
    `[[nodiscard]] std::filesystem::path ToPath(const QString& text);`, `[[nodiscard]] Session::Modifiers ModifiersOf(Qt::KeyboardModifiers modifiers);`
  - `class TopViewWidget final : public QWidget` with `TopViewWidget(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);`,
    `void SetMode(TopView::ViewMode mode);`, `void CenterOn(glm::vec2 world);`, and a signal
    `void HoveredCell(int x, int y);` (−1 when outside the grid). It paints the world's image scaled without
    smoothing, the markers, the grid lines from 8 pixels a cell, and the preview under the cursor; the left button
    goes to `ToolInput`, the middle button or Space with the left one pans, the wheel zooms at the cursor, Delete and
    Ctrl+D go to `DeleteSelection` and `DuplicateSelection`, Escape clears the selection; it takes drops of
    `application/x-muworld-model` and `application/x-muworld-monster` (the type as decimal text). It recomputes the
    image when a `Document` event names the shown world's `.map`, `.att`, heights or server attributes, or on a
    `World` event (then `Fit`).
  - `MainWindow` becomes `MainWindow(std::unique_ptr<Prompts> prompts, QWidget* parent = nullptr);` with
    `bool OpenProject(const std::filesystem::path& folder);`, `[[nodiscard]] Session::EditorSession* GetSession();`
    and `closeEvent`. Title `MuRet World Editor - <project folder's name>[*]` with `setWindowModified` while
    `HasUnsavedChanges()`. Menus: File (New Project… Ctrl+N, Open Project… Ctrl+O, Save Ctrl+S, Export… Ctrl+E,
    Quit Ctrl+Q), Edit (Undo Ctrl+Z, Redo Ctrl+Y and Ctrl+Shift+Z, Delete, Duplicate Ctrl+D), View (the four modes,
    F1 to F4, and the docks of Task 7). A toolbar's combo box shows the worlds (`World 1` …). The status bar shows the
    tool's hint on the left and `x 128 y 97` on the right. With no project open, only New, Open and Quit are enabled.
    An error from the session goes to `ShowError`; stale originals at open go to `ShowWarning` naming them.
  - `muworldeditor [project]` opens the project when given one.

- [ ] **Step 1: Write the failing tests** (`FakePrompts` answers what each test sets and records what it was shown):
  - `QtConversionsTest`: `AnImageKeepsItsPixels`, `APathSurvivesANonAsciiName` (`ñandú`), `ShiftAndControlMap`.
  - `MainWindowTest`: `ShowsItsTitle` (Task 1), `OpenShowsTheProjectInTheTitle`, `AnEditMarksTheTitle`,
    `CloseAsksToSaveUnsavedChanges` (Cancel keeps it open; Discard closes; Save saves, then closes),
    `OpeningAnotherProjectAsksToSaveFirst`, `UndoIsDisabledWithNothingToUndo`, `SaveSavesAndClearsTheMark`,
    `AStaleOriginalIsWarnedAtOpen`, `ExportShowsTheNewErrorsInsteadOfWriting`, `OnlyNewOpenAndQuitWithoutAProject`,
    `TheWorldsComboShowsAnotherWorld`.
  - `TopViewWidgetTest` (`QTest::mousePress`, `mouseMove`, `mouseRelease`, a `QWheelEvent` and a `QDropEvent` sent
    with `QApplication::sendEvent`): `ADragSculptsOneStroke`, `WheelZoomsAtTheCursor`, `HoverReportsTheCell`,
    `ADropOfAModelPlacesIt`, `TheImageFollowsAnUndo` (the pixel of an edited cell comes back), `MiddleDragPans`.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass** (offscreen), then
  `check_layers.py` and `misc-include-cleaner` with the Qt build's database.
- [ ] **Step 3: Commit** `feat(editor): the main window and the top view`.

### Task 7: The docks

**Files:**
- Create: `Client/src/editor/Ui/ToolsDock.{h,cpp}`, `InspectorDock.{h,cpp}`, `BrowserDock.{h,cpp}`,
  `BrowserModels.{h,cpp}`, `ProblemsDock.{h,cpp}`, `HistoryDock.{h,cpp}`; `Client/tests/editor/ui/test_tools_dock.cpp`,
  `test_inspector_dock.cpp`, `test_browser_dock.cpp`, `test_problems_dock.cpp`, `test_history_dock.cpp`
- Modify: `Client/src/editor/Ui/MainWindow.{h,cpp}` (the docks, left and right as the spec's sketch, bottom for the
  browser, problems and history; View lists them)

**Interfaces:**
- Consumes: Tasks 2 to 6.
- Produces (`namespace Client::Ui`), each a `QDockWidget` built from `(Session::EditorSession&, Session::ToolInput&, QWidget* parent)`:
  - `ToolsDock`: the seven tools as checkable actions of one `QActionGroup`, with the shortcuts V (Select), H
    (Sculpt), T (PaintTiles), A (PaintAttributes), O (Objects), M (Spawns) and G (Gates); each tool tip is
    `<name> (<key>): <hint>`.
  - `InspectorDock`: the active tool's settings (radius, strength, mode, the tile value with its color, the attribute
    bits `0x01`, `0x04`, `0x08` and `0x40` as set, clear or keep, the sides, snapping, the model type, the spawn's
    section, map, type, count, distance and direction, the gate's flag, target, direction and level), each change
    through `ToolInput::SetSettings`; and, when exactly one thing is selected, its fields, each `editingFinished`
    one `EditObject`, `EditSpawn` or `EditGate` through `Session::Apply` (spin boxes bounded as the files store the
    fields: bytes for gates, the server's ranges for spawns).
  - `BrowserDock`: three tabs over `QSortFilterProxyModel`s, each with a filter box (case-insensitive, any column):
    Models (type, file name, present in the originals), Tiles (value, path, a 32 × 32 thumbnail from the texture or
    its color), Monsters (number and name from `Monster.txt`). Rows of Models and Monsters drag with the mime types of
    Task 6. A double click chooses: a model sets the model type and the Objects tool, a tile the tile value and
    PaintTiles, a monster the spawn type and Spawns.
  - `ProblemsDock`: a table of severity, code, place and message, the new ones only unless "Show the originals' own"
    is checked; refreshed at open and 500 ms after the last `Document` event (one single-shot `QTimer`, restarted);
    a double click shows the problem's world, selects its pick and centers the top view on it.
  - `HistoryDock`: the history's descriptions, the undone ones grayed; a click goes there with `GoTo`.

- [ ] **Step 1: Write the failing tests**:
  - `ToolsDockTest`: `ChoosingAToolTellsTheInput`, `EachToolHasATooltipWithItsShortcut`.
  - `InspectorDockTest`: `BrushRadiusReachesTheToolInput`, `EditingAnObjectsXIsOneCommand`,
    `ShowsNothingAfterTheSelectionGoes` (place, then undo), `AGatesFieldsAreBytes`.
  - `BrowserDockTest`: `FiltersTheMonstersByName` (`spider` keeps Spider), `ModelsShowWhichArePresent`,
    `DoubleClickOnATileChoosesIt`, `ADraggedModelCarriesItsType`.
  - `ProblemsDockTest`: `ListsTheNewProblemsOnly`, `TheCheckboxShowsTheOriginals`, `RefreshesAfterAnEdit`,
    `DoubleClickGoesToThePlace` (a new spawn of type 999: its world shown and the spawn selected).
  - `HistoryDockTest`: `ListsUndoneEntriesToo`, `ClickingAnEntryGoesThere`.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass** (offscreen), then
  `check_layers.py` and `misc-include-cleaner` with the Qt build's database.
- [ ] **Step 3: Commit** `feat(editor): the tools, inspector, browser, problems and history docks`.

### Task 8: The documents

**Files:**
- Modify: `docs/superpowers/specs/2026-11-27-world-editor-design.md` (stage 4 of "Stages" says "Done" with this
  plan's link and what it moved: decisions 2, 3, 4, 5 and 9), `docs/CODING_RULES.md` (§5: 82 modules, a row each for
  `editor/Session`, `editor/TopView` and `editor/Ui` with what it does not do, and `editor/App`'s row names
  `muworldeditor`), `.claude/skills/muret-world/SKILL.md` (one line: the window is `muworldeditor`, built with the
  editor presets; agents keep to `muworld`), this plan's Findings if a count moved.

- [ ] **Step 1: Write them**, then the whole editor suite in the container (Qt build), `check_layers.py`,
  `check_named_values.py`, `check_rounded_math.py`, `misc-include-cleaner` and `clang-format-18` on the changed files.
- [ ] **Step 2: Commit** `docs(editor): stage 4 done in the spec, the coding rules and the skill`.
