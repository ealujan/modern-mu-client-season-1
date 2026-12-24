# Interface Ceiling Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the game's bar and center windows stop at 2×, the side windows and the letters at 2.25×, both times a player
preference of 75 to 150 %, as MuMain.

**Architecture:** `Render::ScreenLayout` computes three scales (fit, windows, hud) instead of one; a new
`Render::Canvas::Hud` carries what the game draws on Center today; capped Hud, Left and Right canvases lie on the
screen's bottom; the preference is one engine value set by `app/` from `[Video] InterfaceScale`.

**Tech Stack:** C++20, GoogleTest, CMake presets (`linux-x64-debug`), the repo's checks (`check_layers.py`,
named values, function length, comment language, clang-format-18, clang-tidy include-cleaner).

**Spec:** [2026-12-11-interface-ceiling-design.md](../specs/2026-12-11-interface-ceiling-design.md)

## Global Constraints

- MuMain has no license: behavior only, no code copied.
- Ceilings: hud `2.0f`, windows and letters `2.25f`; preference 75 to 150 %, default 100; each scale is
  `min(fit, ceiling × percent / 100)`, `fit = min(W / 640, H / 480)`.
- One named home per value (the named-values check); functions at most 60 lines; comments in English without
  Spanish characters; log lines and configuration errors in Spanish.
- At 1920 × 1080 and 100 % the front end (login, selection, loading) draws exactly as on `main`.
- One concept per PR, stacked: docs → Task 1 → Task 2 → Task 3. Claude never merges.

## Review Focus

1. A piece drawn on Hud while its step reads the mouse on Center (or the reverse): clicks off by the scale difference
   at 1080p. Every `OnCanvas`/`HudCanvasScope`/`DrawnOn` pair of a piece must name the same canvas.
2. A caller of `CanvasArea`, `SwitchScreen` or `PanelViewport` reading another canvas than the one it draws on
   (the prototype's "ear 0/0" at 1440p).
3. The selection's dialogs (`Ui::PanelRegistry` is shared with `CharacterSelectScene`) staying on Center.
4. 5:4 screens (1280 × 1024) and sizes below 640 × 480 unchanged at 100 %.
5. A test that changes the preference and does not restore it, leaking into later tests of the same binary.

---

### Task 1: The game's Hud canvas (no visible change)

**Files:**
- Modify: `Client/src/engine/Render/CanvasTransform.h` (enum `Canvas`: add `Hud` after `Scene`, with its comment)
- Modify: `Client/src/engine/Render/ScreenLayout.cpp` (`Transform(Canvas::Hud)` lies as Center)
- Modify (game callers, Center → Hud): `game/Scenes/GameInterfacePass.cpp` (8 stages), `game/Hud/GameUi.cpp` (3),
  `game/Hud/GameHud.cpp` (3, `BarDragonsShown` included), `game/Scenes/GameSceneUi.cpp` (2),
  `game/Scenes/GameSceneMovement.cpp`, `game/Scenes/GameStepStages.cpp`, `game/Tooltips/GameTooltips.cpp`,
  `game/Hud/GameHover.cpp`, `game/Chat/GameMessages.cpp` (if it names Center)
- Modify: `Client/src/game/Ui/PanelRegistry.cpp` (the panels' dialog, lines ~954 and ~988): Hud, after checking that
  `CharacterSelectScene` never reaches `StepTheObjectPanels` or `DrawTheWindows`; if it does, the scene passes its
  canvas to those two calls
- Keep on Center: `LoginScene`, `LoadingScene`, `WorldLoadingScene`, `CharacterSelectScene`
- Test: `Client/tests/render/test_screen_layout.cpp`, the game tests that name `Canvas::Center` (`tests/scenes/
  test_game_hud.cpp`, `test_game_move_window.cpp`, `test_game_item_help.cpp`, `tests/ui/*`)

**Interfaces:**
- Produces: `Render::Canvas::Hud`.

- [ ] **Step 1: Write the failing test** `TEST(ScreenLayout, HudLiesAsCenterAtEverySize)`: at 640 × 480,
  1280 × 720, 1920 × 1080, 1280 × 1024 and 2560 × 1440, `Transform(Canvas::Hud)` has Center's area and offsets and
  `canvas == Canvas::Hud`.
- [ ] **Step 2: Run it:** `cmake --build build -j4 --target test_screen_layout && ./build/bin/test_screen_layout`.
  Expected: compile error (no `Canvas::Hud`).
- [ ] **Step 3: Implement** the enum value, the transform, and the callers' move. Search
  `grep -rn 'Canvas::Center' Client/src` afterwards: only the front-end files and `ScreenLayout.cpp` remain.
- [ ] **Step 4: Run** `test_screen_layout`, `test_game_hud`, `test_game_move_window`, `test_game_item_help`,
  `test_new_ui`, `test_widget`, `test_game_cursor`, `test_slide_banner`, `test_text_cache_drawer`,
  `test_login_scene_session`, `test_character_select_scene`, `test_sprite_batch_canvas`, `test_characterization`
  (Xvfb). Expected: all pass with unchanged expected values (the Hud lies as Center).
- [ ] **Step 5: Checks** `/tmp/rs-checks.sh` and clang-format-18. **Commit** "Give the game's center 2D its own Hud
  canvas"; PR "feat(client): the game's center 2D on its own Hud canvas", base the docs PR.

### Task 2: The ceiling

**Files:**
- Create: `Client/src/engine/Render/InterfaceScale.{h,cpp}`: `MinInterfaceScalePercent = 75`,
  `MaxInterfaceScalePercent = 150`, `DefaultInterfaceScalePercent = 100`, `HudScaleCeiling = 2.0f`,
  `WindowsScaleCeiling = 2.25f`; `bool IsValidInterfaceScale(int percent)`, `void SetInterfaceScalePercent(int)`,
  `int InterfaceScalePercent()` (one value for the process, the engine's only setter)
- Modify: `Client/src/engine/Render/ScreenLayout.{h,cpp}`: members `m_fit`, `m_windows`, `m_hud`; accessors
  `FitScale()`, `WindowsScale()`, `HudScale()` replace `Scale()`; `CanvasArea(Canvas)`; `SwitchScreen(Canvas)`;
  `TextWidth()` = `lround(640 × windows)`; `Transform`: Left, Center, Right at windows, Hud at hud, Scene's rows at fit;
  Hud, Left and Right on the bottom when their scale is below fit; `WorldViewport`/`WorldExtensionBelow` through Hud,
  from the screen's top when Hud is capped; `SceneViewport` through the fit rows
- Modify callers: `CanvasArea()` in `GuildReceive.cpp`, `LetterReplies.cpp`, `FriendReplies.cpp`, `GameMessages.cpp`
  (→ `CanvasArea(Canvas::Hud)`, the old windows' canvas: confirm each); `SwitchScreen()` in `GameMoveWindow.cpp` (Left),
  `GameItemHelp.cpp` (Right, the tooltips' stage), `GameHud.cpp` (Hud); `app/Main/Window.cpp`'s log line
- Modify: `docs/adr/0031-screen-layouts.md` (decision 1's wording, new decision 10)
- Create: `Client/tests/support/ScopedInterfaceScale.h` (sets a percent, restores the previous one)
- Test: `Client/tests/render/test_screen_layout.cpp`, `Client/tests/render/test_interface_scale.cpp`

**Interfaces:**
- Consumes: `Canvas::Hud` (Task 1).
- Produces: `Render::SetInterfaceScalePercent`, `IsValidInterfaceScale`, `MinInterfaceScalePercent`,
  `MaxInterfaceScalePercent`, `DefaultInterfaceScalePercent`; `ScreenLayout::FitScale/WindowsScale/HudScale`.

- [ ] **Step 1: Write the failing tests** (each its own TEST, `ScopedInterfaceScale` where the percent is not 100):

| Screen, % | Expected |
| --- | --- |
| 1920 × 1080, 100 | scales 2.25 / 2.25 / 2.0; Hud area 1280 × 960 at (320, 120); Right 1440 × 1080 at (480, 0); Center at (240, 0); `TextWidth` 1440 |
| 1920 × 1080, 115 | Hud 1440 × 1080 at (240, 0): today's |
| 1920 × 1080, 75 | windows 1.6875: Right 1080 × 810 at (840, 270), Center at (420, 135); Hud 960 × 720 at (480, 360); `TextWidth` 1080 |
| 2560 × 1440, 100 | Right 1440 × 1080 at (1120, 360), Left at (0, 360), Center at (560, 180), Hud 1280 × 960 at (640, 480) |
| 2560 × 1440, 150 | Right 1920 × 1440 at (640, 0); Hud 1920 × 1440 at (320, 0) |
| 1280 × 720, 100 | every canvas as on `main` (fit 1.5) |
| 1280 × 1024, 100 | as on `main`: bands of 32 rows, nothing on the bottom |
| 1600 × 1280, 100 | Right 1440 × 1080 at (160, 200); Hud 1280 × 960 at (160, 320) |

  Plus: `WorldViewport({0, 0, 640, 432})` at 2560 × 1440 is `{0, 0, 2560, 1440}` and at 1920 × 1080 equals `main`'s;
  `SceneViewport` at 2560 × 1440 and 1920 × 1080 equals `main`'s; `SwitchScreen(Hud)` at 1920 × 1080 is 1024 × 960
  and `SwitchScreen(Right)` 1024 × 1080; a mouse round trip on Hud at 2560 × 1440; `IsValidInterfaceScale` at 74, 75,
  150, 151; `ScopedInterfaceScale` restores the previous percent.
- [ ] **Step 2: Run** `test_screen_layout test_interface_scale`. Expected: compile errors, then failures on the
  values above (Hud still lies as Center).
- [ ] **Step 3: Implement** `InterfaceScale` and the layout: a scale is `min(fit, ceiling × p)` and its canvas is
  capped when `ceiling × p < fit` (no epsilon). Replace `HudLiesAsCenterAtEverySize` by the table's tests.
- [ ] **Step 4: Move the callers** to `CanvasArea(Canvas)`/`SwitchScreen(Canvas)`; find the "ear 0/0" path with a
  capture at 2560 × 1440 (`/tmp/uicap/run.sh`-style, `--auto-login` against the lab's fake server).
- [ ] **Step 5: Run** the Task 1 suites plus `test_font_set`, `test_text_cache`, `test_message_area`,
  `test_game_chat`, `test_login_window`, `test_golden_login_scene`, `test_front_end_sides`. Expected: front-end
  suites unchanged; game suites at 1080p updated only where the Hud's 2× moves a pixel, each change explained in the PR.
  A fixed box whose text now overflows (letters at 2.25× on a 2× Hud) is fixed here, with a test.
- [ ] **Step 6: Pictures** for Emanuel: game at 1920 × 1080 (main vs this), 2560 × 1440, dark sheet with Spanish
  labels, in `modernizacion/resolucion/`.
- [ ] **Step 7: Checks, ADR, commit** "Cap the interface's scale as MuMain"; PR "feat(client): cap the interface at
  2× for the bar and 2.25× for the windows", base Task 1.

### Task 3: The preference in config.ini and on the command line

**Files:**
- Modify: `Client/src/app/App/Config.{h,cpp}` (`Key::VideoInterfaceScale`, `KnownKey{"Video", "InterfaceScale", ...}`,
  `ParseInterfaceScale` as `ParseRenderScale`, error "va de 75 a 150", field `int interfaceScale =
  Render::DefaultInterfaceScalePercent`)
- Modify: `Client/src/app/App/CommandLine.{h,cpp}`, `CommandLineValues.h` (`--interface-scale`, help line next to
  `--render-scale`)
- Modify: the start-up wiring that applies `renderScale` (`app/Main/RenderBackends.cpp` or the window's creation):
  `Render::SetInterfaceScalePercent(config.interfaceScale)` before the first layout; Window.cpp's log line gives
  the percent and the three scales after today's fields
- Modify: where `config.ini`'s keys are documented (find with `grep -rn RenderScale docs Client/README* Client/assets`)
- Test: `Client/tests/app/test_config.cpp`, `Client/tests/app/test_command_line.cpp`

- [ ] **Step 1: Write the failing tests** `TEST(Config, ReadsTheInterfaceScale)` (115 → 115),
  `TEST(Config, TheInterfaceScaleDefaultsTo100)`, `TEST(Config, RejectsAnInterfaceScaleOutOfRange)` (74 and 151, the
  message names 75 and 150), `TEST(CommandLine, OverridesTheInterfaceScale)` (`--interface-scale 90`).
- [ ] **Step 2: Run** `test_config test_command_line`. Expected: compile errors.
- [ ] **Step 3: Implement**, mirroring `RenderScale` end to end.
- [ ] **Step 4: Run** `test_config test_command_line` and a start under Xvfb with `--interface-scale 75` and `150`
  (log line read back). Expected: pass; the log gives the scales of the table above.
- [ ] **Step 5: Checks, commit** "Let the player scale the interface from 75 to 150 %"; PR "feat(client): the
  interface scale preference", base Task 2.

### Final review

One fresh reviewer on the whole stack (`main..Task 3`), with this plan's Review Focus.
