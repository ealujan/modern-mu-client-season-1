# Options panel: Aceptar, Cancelar and the screen without a restart — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The options panel applies its changes only on Aceptar (Cancelar, Esc and the X drop them), and the
resolution, the display mode and the interface size apply while the game runs, with a 15 s "¿Mantener esta
resolución?" that goes back when nobody answers.

**Architecture:** The engine already follows a window size change; Task 1 lets the SDL window change size and mode
while it runs, Task 2 makes every screen-keyed cache follow the interface percent too. Task 3 turns the panel model
into a pending copy with `accept()`/`cancel()`, Task 4 adds the keep-screen countdown, Task 5 draws both in the season1
skin, Task 6 wires app/ and checks the real client in the three scenes.

**Tech Stack:** C++20, SDL3 3.4 (window), RmlUi 6.3 (skin documents), GoogleTest, CMake/Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-options-accept-and-live-screen-design.md`

## Global Constraints

- Nothing a row changes applies before Aceptar; Cancelar, Esc and the X drop every change; Esc with a list open closes
  only the list.
- Aceptar applies every changed row once, saves the client's rows in one config write, and closes the panel.
- Resolution, display mode and interface size apply live in the login, the selection and the game.
- A change of resolution or display mode opens "¿Mantener esta resolución?" with "Vuelve a <before> en N s." from 15;
  Mantener or Enter keep and save it; Volver, Esc or 0 s go back and the config keeps the old screen. The interface size
  never asks.
- The restart line ("Se aplica al reiniciar el juego.") shows only for the sounds or the music turned on when they
  started off.
- What the server sees does not change (`C1 F3 30` bytes and timing).
- The window planning rules stay those of `Platform::WindowPlanFor` (valid sizes, the 1920 x 1080 cap, borderless at
  the desktop's size).
- Skin data stays in the skin (`season1/*.rml/.rcss`); the model's contract is `Client/assets/Interface/contracts.md`,
  generated and compared byte for byte.
- docs/CODING_RULES.md, .clang-format, functions <= 60 lines, comments only for why, in English; one behavior per
  test; CI Debug builds with -Werror and MSVC.
- MuMain has no license: behavior only.

## Review Focus

1. A resolution the monitor refuses (fullscreen at a size it lacks): the window stays as it was, the log says why, no
   keep window, the config keeps the old screen.
2. Aceptar with a screen change while a list is open, or a second Aceptar during the countdown: one countdown only.
3. The scene changes while the countdown runs (Esc menu → another character): the countdown goes back first, nothing
   is left half-applied.
4. Interface size changed at a capped screen (1920 x 1080, 115 % and up): the Hud and the panel do not move or blur;
   texts re-rasterize at the new letter scale (no stretched 1-bit letters).
5. Cancelar after a slider moved: the volume heard and the glow seen are those from before the panel opened.

---

### Task 1: The window changes size and display mode while it runs

**Files:**
- Modify: `Client/src/engine/Platform/Sdl/Window.h`, `Window.cpp`
- Create: `Client/src/app/Main/LiveScreen.h`, `LiveScreen.cpp` (or put the planner in app/App if it needs tests:
  app/Main has none)
- Test: `Client/tests/platform/test_window.cpp`, `Client/tests/app/test_window_plan.cpp` (or a new app test)

**Interfaces:**
- Produces: `Core::Expected<void, std::string> Platform::Sdl::Window::ChangeScreen(const WindowPlan& plan)`:
  windowed leaves fullscreen and takes `plan.size` (centered on its display), borderless covers the desktop,
  fullscreen takes the display's closest mode; it waits for the window manager (`SDL_SyncWindow`) so the next frame
  reads the size it got. On an error the window keeps its old size and mode.
- Produces: an app-side `ScreenChanger` (name free) that plans `(Resolution, DisplayMode)` with `WindowPlanFor`
  (monitor modes and desktop read as at start) and calls `ChangeScreen`; it returns the plan it applied or the error.

- [ ] Step 1: Failing tests on Xvfb: a windowed 1920 x 1080 window changed to 1600 x 900 reports `PixelSize()`
  1600 x 900; borderless then windowed again returns to the asked size; a plan the display cannot take leaves the size.
- [ ] Step 2: Implement with SDL3's `SDL_SetWindowFullscreen`, `SDL_SetWindowSize`, `SDL_SetWindowPosition`,
  `SDL_SetWindowFullscreenMode`, `SDL_SyncWindow` (Context7 first); share `CoverTheDisplay` with `Create`.
- [ ] Step 3: Planner tests (valid size, cap, borderless at desktop size, invalid size names the error).
- [ ] Step 4: Checks (README), commit.

### Task 2: Screen-keyed caches follow the interface size too

**Files:**
- Modify: `engine/Render/Frame/SceneText.{h,cpp}`, `engine/Gui/GuiHost.{h,cpp}`,
  `engine/Gui/Season1/Season1Services.{h,cpp}`, `app/App/GameClient.cpp`, any other cache that compares only a
  screen size (find them: `grep -rn "m_screen\|m_guiScreen\|FollowScreen" Client/src`).
- Test: `tests/scenes/test_scene_text.cpp`, `tests/gui/test_gui_host.cpp`, `tests/gui/test_season1_elements.cpp`

**Interfaces:**
- Produces: one comparable key for "the screen as laid out" (e.g. `Render::ScreenKey{Core::PixelSize size; int
  interfacePercent;}` or `ScreenLayout::operator==`), used by every follower instead of the bare size.

- [ ] Step 1: Failing tests: after `Render::SetInterfaceScalePercent(150)` at the same screen, `SceneText` opens its
  fonts for the new layout; `GuiHost` lays its documents out again at the new density; sized mu-text letters
  re-rasterize at the new size. Restore the percent in each test's teardown.
- [ ] Step 2: Implement; keep the old behavior when only the size changes.
- [ ] Step 3: Checks, commit.

### Task 3: The panel keeps a pending copy; accept() and cancel() replace close()

**Files:**
- Modify: `game/Gui/OptionsPanel.{h,cpp}`, `OptionsTarget.h`, `WorldOptions.{h,cpp}`, `ClientSettings.h`,
  `OptionsPanelWindow.{h,cpp}`, `Client/assets/Interface/contracts.md` (regenerated), the scenes' Esc handling if it
  calls the panel's close.
- Test: `tests/gui/test_options_panel.cpp`, `test_options_panel_window.cpp`, `test_world_options.cpp`,
  `tests/scenes/test_options_panel_scenes.cpp`

**Interfaces:**
- Produces: actions `accept()` and `cancel()` (no `close()`); `set(field, value)` changes only the view.
  `OptionsOutcome` gains `std::optional<ScreenChange> screen` with `{Platform::Resolution before, after; int
  beforeMode, afterMode}` when accept changed the resolution or the mode.
- Produces: `OptionsTarget::SetScreen(Platform::Resolution size, int displayMode) -> bool` (false: refused, logged)
  and `OptionsTarget::SetInterfaceSize(int percent)`; `IClientSettings` gains the same two.
- Consumes: Task 1's planner and Task 2's followers only through app/ (Task 6).

- [ ] Step 1: Failing tests: set() of the volume does not call ApplyOption; accept() applies each changed row once, in
  the field table's order, and saves them in one outcome; accept() with nothing changed saves nothing and closes;
  cancel() applies nothing and closes; restartNeeded turns true only for sounds/music the target could not apply;
  Esc = cancel through `OptionsPanelWindow::Escape`; the window writes the config once on accept and never on cancel.
- [ ] Step 2: Implement (the panel keeps `m_start` and compares field by field through its table).
- [ ] Step 3: Regenerate contracts.md as its test says; the season1 document's `close()` calls become `cancel()` in
  this task so the strict load stays green (the buttons are Task 5).
- [ ] Step 4: Checks, full gui + game suites, commit.

### Task 4: "¿Mantener esta resolución?" counts down 15 s

**Files:**
- Create: `game/Gui/KeepScreen.{h,cpp}` (model + countdown), contract lines in contracts.md
- Modify: `game/Gui/OptionsPanelWindow.{h,cpp}` (opens it after an accept with a screen change; `Step` takes the
  game's time), the scenes that step the panel
- Test: `tests/gui/test_keep_screen.cpp`, `tests/gui/test_options_panel_window.cpp`,
  `tests/scenes/test_options_panel_scenes.cpp`

**Interfaces:**
- Produces: model `keepScreen` with fields `keepBefore` (string, "1920 x 1080" as resolutions are named, or the mode's
  name when only the mode changed) and `keepSecondsLeft` (15 → 0), actions `keep()` and `revert()`; Enter = keep,
  Esc = revert; at 0 it reverts. Revert calls `SetScreen(before)`; keep saves `[Video]` width/height/mode.
- Consumes: Task 3's `OptionsOutcome::screen`.

- [ ] Step 1: Failing tests with a fake clock: opens only on a screen change; shows 15 then 14 after 1 s; reverts at
  15 s and saves nothing for the screen; keep() saves the new screen once; revert() and Esc call SetScreen(before);
  a refused SetScreen opens nothing; a scene change during the countdown reverts first.
- [ ] Step 2: Implement.
- [ ] Step 3: Checks, commit.

### Task 5: The season1 skin draws Aceptar, Cancelar and the keep window

**Files:**
- Modify: `Client/assets/Interface/skins/season1/opciones.rml`, `opciones.rcss`
- Create: `Client/assets/Interface/skins/season1/mantener.rml` (+ `.rcss` if not shared)
- Test: `tests/gui/test_season1_options.cpp` (+ pictures test)

- [ ] Step 1: Failing tests: the panel has Aceptar and Cancelar where the mockup puts them (two 92 x 24 texel
  buttons, 14 apart, centered, 41 texels above the bottom), the X sends `cancel()`; the keep window is 250 x 140
  texels in the same art, centered on the Hud canvas, its texts and buttons as `maqueta_aceptar.py` draws them; both
  load strictly at 75/100/150 %.
- [ ] Step 2: Write the documents (sized letters as in PR #89).
- [ ] Step 3: Pictures (`MU_GUI_PICTURES`) and a sheet against the mockup (`modernizacion/opciones/aceptar/`).
- [ ] Step 4: Checks, commit.

### Task 6: app/ applies the screen live; the real client in the three scenes

**Files:**
- Modify: `app/App/ClientSettings.{h,cpp}` (SetScreen through Task 1's changer, SetInterfaceSize through
  `Render::SetInterfaceScalePercent`, Fill reads what is live), `app/Main/*` wiring, `Client/README.md` (what applies
  live), ADR 0031 (decision: live screen change) or 0036.
- Test: `tests/app/test_client_settings.cpp`

- [ ] Step 1: Failing tests: SetScreen asks the changer and keeps what it got for Fill; a refused change leaves Fill as
  it was and returns false; SetInterfaceSize changes the engine's percent and Fill.
- [ ] Step 2: Implement and wire.
- [ ] Step 3: Real client under Xvfb (recipe `/tmp/optsize/cap.sh`, never two at once): in the game, the selection and
  the login, change 1920 x 1080 → 1600 x 900 through the panel and compare with a fresh start at 1600 x 900 (same
  HUD/panel pixels, animations aside); the keep window at 15 and after Volver; interface size 100 → 150 live vs
  fresh. Pictures to project files `modernizacion/opciones/aceptar/en-el-juego/`.
- [ ] Step 4: Full suite, checks, commit.
