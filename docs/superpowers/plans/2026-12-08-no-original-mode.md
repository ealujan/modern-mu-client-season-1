# No original mode: one pace, one layout, textures by name, and what is left to port

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** take the original mode out of the client, as ADR 0032 decides: the 60 FPS pace is the only pace, every
window size is anchored, the batch never carries a GL name, and a short audit says which ports are still missing.

**Architecture:** four PRs, one concept each, in ADR 0032's order (the audit is docs only and can go first). Each PR
removes one branch of the original mode and keeps every behavior test and golden green; a test changes only where it
pinned the removed branch or where it stepped the logic through the removed pacer. Tests that compare with the VM
traces keep driving the logic at 25 steps a second through `Kernel::StepTime`, which stays.

**Tech Stack:** C++20, CMake presets, GoogleTest and CTest, Python 3 (standard library) for the audit.

**Spec:** [ADR 0032](../../adr/0032-no-original-mode.md) and the
[engine upgrade design](../specs/2026-12-08-engine-upgrade-design.md) (§ The design, "Raw texture names").

## Global Constraints

- What the server sees does not change: the packets, their order and bytes, the FoxAnti layer, and
  `Kernel::TickCountMs` on the keepalive and the login (ADR 0032, "What stays").
- `Kernel::StepTime`, the step scaling audit (`Client/docs/research/coverage/step-scaling.tsv`) and the effects' own
  25 Hz steps stay.
- A removed config key gets its own error, as `[Server] Obfuscation` does (`Client/src/app/App/Config.cpp`).
- One concept per PR, English code, comments, commits and PR text (`AGENTS.md`); comments follow
  `docs/CODING_RULES.md` and the comment-language check.
- Builds and tests: `cmake --preset linux-x64-debug && cmake --build --preset linux-x64-debug`, then
  `ctest --preset linux-x64-debug -R '<regex>'`. A cloud session cannot build (vcpkg's downloads are refused there):
  push the branch and read the result of the Linux job of `ci.yml` for the same tests.

## Review Focus

1. An old `muret-client.ini` that still says `Pacing = original` (often with `VSync = off`): the client must stop with
   an error that names the line to delete, not start with a VSync it never asked for. Pinned in Task 2.
2. A window the system makes smaller than 640 × 480 (a resize, a tiny display): it was Original; now it must be
   anchored and shrunk, with nothing drawn off screen. Pinned in Task 3.
3. A 5:4 screen (1,280 × 1,024): the 2D gets bars above and below, and a click must still land on the same reference
   point. Pinned in Task 3.
4. A negative texture selector reaching the batch: it must draw untextured, never bind a stale texture or crash.
   Pinned in Task 4.
5. The keepalive's tick after the pacer is gone: the same values on the 15.625 ms grid. Pinned by the moved tests of
   Task 2.

---

### Task 1: The ports still missing (audit)

**Files:**
- Create: `Client/docs/research/scripts/tools/remaining_ports.py`
- Create: `Client/docs/research/scripts/tools/test_remaining_ports.py`
- Create: `Client/docs/research/coverage/remaining-ports.md` (generated)
- Modify: `Client/docs/research/coverage/mainexe-roadmap.tsv` (regenerated)
- Modify: `Client/docs/research/scripts/tools/README.md` (one row for the new script)

**Interfaces:**
- Consumes: `build_roadmap_matrix.py` (unchanged) and its TSV columns `address`, `size_bytes`, `classification`,
  `primary_wave`, `purpose`, `implementation_state`.
- Produces: `remaining-ports.md`, which ADR 0032 (Decision 7) points to.

- [ ] **Step 1: Write the failing tests** in `test_remaining_ports.py` (unittest, like
  `test_check_roadmap_coverage.py`):
  - `test_lists_only_game_functions_not_implemented`: rows with `classification` `game` and `implementation_state`
    `not-started`, `partial` or `unknown` are listed; `implemented`, `not-applicable`, `library`, `thunk` and
    `excluded` rows are not.
  - `test_dead_code_goes_to_its_own_section`: a row whose `purpose` starts with `código muerto` is counted under
    "Probably dead" and not under its wave.
  - `test_groups_by_wave_largest_first`: waves are ordered by their bytes, descending, and each wave's line gives its
    function count and bytes.
- [ ] **Step 2: Run them to see them fail**
  Run: `python3 -I Client/docs/research/scripts/tools/test_remaining_ports.py -v`
  Expected: FAIL, the module does not exist.
- [ ] **Step 3: Implement `remaining_ports.py`**, standard library only, with
  `def summarize(rows: Iterable[dict[str, str]]) -> Summary` and `def render(summary: Summary) -> str`, and a
  command line `--mapping <tsv> --out <md>`. The page has one table per wave (address, name, bytes, purpose, next
  action), the totals at the top (functions and bytes left, and their share of the game bytes), and a "Probably dead"
  section at the end.
- [ ] **Step 4: Run the tests to see them pass** (same command). Expected: PASS.
- [ ] **Step 5: Regenerate the matrix and the page** against `main`, with a clone of the research repository
  (`EmaNLJN/mu-server-repack-research-102i`) in `$RESEARCH`:
  `python3 -I Client/docs/research/scripts/tools/build_roadmap_matrix.py --research "$RESEARCH" --repo . --ref origin/main --out Client/docs/research/coverage/mainexe-roadmap.tsv --summary /tmp/summary.json`
  then `python3 -I Client/docs/research/scripts/tools/remaining_ports.py --mapping Client/docs/research/coverage/mainexe-roadmap.tsv --out Client/docs/research/coverage/remaining-ports.md`.
  Expected: the page's game bytes left are close to the 10.5 % measured on 2026-12-08; a large difference is
  reported in the PR, not hidden.
- [ ] **Step 6: Commit** `docs(research): list the ports still missing (ADR 0032)` and open the PR.

### Task 2: One pace, 60 FPS

**Files:**
- Delete: `Client/src/game/Kernel/FaithfulPacer.h`, `FaithfulPacer.cpp`, `PacingMode.h`, `PacingControl.h`;
  `Client/tests/app/test_faithful_pacer.cpp`
- Create: `Client/src/game/Kernel/TickCount.h`, `TickCount.cpp`; `Client/tests/kernel/test_tick_count.cpp`
- Modify: `Client/src/game/Kernel/LoopTiming.h`; `Client/src/app/App/GameLoop.h`, `GameLoop.cpp`, `GameClient.h`,
  `GameClient.cpp`, `Config.h`, `Config.cpp`, `CommandLine.h`, `CommandLineValues.h`, `CommandLineValues.cpp`;
  `Client/src/app/Main/SceneRuns.cpp`, `Window.cpp`; `Client/src/game/Scenes/SceneContext.h`, `GameInterfacePass.cpp`,
  `GameStepStages.cpp`, `GameSceneUi.cpp`, `ILoopClient.h`; `Client/src/game/Ui/GameUiContext.h`, `GameHudContext.h`;
  `Client/src/game/Hud/Dialogs/GameDialogSteps.cpp`, `GameDialogDrawing.cpp`; the `TickCountMs` includes of
  `FrontEnd/Out/SessionRequests.cpp`, `FrontEnd/In/LoginReplies.cpp`, `Session/Connection.cpp`,
  `Session/SessionContexts.cpp`; `.github/workflows/ci.yml`; `Client/README.md`
- Test: `Client/tests/app/test_config.cpp`, `test_command_line.cpp`, `test_command_line_windows.cpp`,
  `test_game_loop.cpp`, `test_game_client.cpp`, and every other test the build names once the headers are gone (the
  list on `main`: `test_auto_login`, `test_server_session_connection`, `test_server_session_loopback`,
  `test_characterization`, and in `tests/scenes`: `character_select_scene`, `game_dialog_drawing`,
  `game_dialog_steps`, `game_scene`, `game_scene_wait`, `game_t16_support.h`, `golden_login_scene`, `login_replies`,
  `login_scene_session`, `scene_manager`, `server_session_login`, `shared_game_camera`, `sixty_fps_support.h`)

**Interfaces:**
- Produces:
  - `Kernel/TickCount.h`: `inline constexpr Core::Duration TickCountStep = std::chrono::microseconds{15'625};` and
    `[[nodiscard]] GAME_API std::uint32_t TickCountMs(Core::Duration now);`, the same function moved, unchanged.
  - `LoopTiming.h` keeps `LogicStep`, `StepRate`, `StepLength`, `DisplaySnap`, `MaxFrameTime`, `MinFpsLimit`,
    `MaxFpsLimit`, `IsValidMaxFps`; `StepRateOf`, `FaithfulTick`, `FaithfulWaitMs` and
    `FaithfulInitialAccumulatorMs` go.
  - `App::GameLoop(Core::IClock& clock, Scenes::ILoopClient& client, int maxFps = 0, Core::Log* log = nullptr)`;
    `SetMode` and `RunFaithful` go, `RunFrame` runs today's `RunSixty`.
  - `App::GameClientOptions::stepRate` (`Kernel::StepRate`, default `StepRate::Sixty`) replaces `pacing`: the tests
    that compare with the VM traces pass `StepRate::Original`. `GameClient::Time()` returns the `Kernel::StepTime&`
    the world borrows; `Pacing()`, `TakePacingRequest()` and the experimental warning go.
  - `SceneContext`, `GameUiContext` and `GameHudContext` lose `pacing`: only the Options row read it.

- [ ] **Step 1: Write the failing tests**
  - `test_config.cpp`: `ConfigTest.RejectsTheRemovedPacingKey`:
    ```cpp
    const ConfigError error = ErrorOf("[Video]\nPacing = original\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_NE(error.message.find("60 FPS"), std::string::npos);
    EXPECT_EQ(ErrorOf("[video]\npacing = smooth\n").message, error.message);
    ```
    and `ConfigTest.ResolveTurnsVSyncOnWhenNotGiven`, which replaces `ResolveChoosesTheVSyncByThePacing` (Resolve
    with no `VSync` gives `VSyncMode::On`; with `VSync = off` and `MaxFps = 30` it keeps both).
  - `test_command_line.cpp`: `CommandLineTest.PacingIsNoLongerAnOption`: `--pacing smooth` fails with
    `UsageErrorExitCode` and its text contains `unknown option "--pacing"`.
  - `test_tick_count.cpp`: `TickCountTest.FollowsTheGrid` and `TickCountTest.FollowsTheGridBelowZero`, the bodies of
    `FaithfulPacerTest.TickCountMsFollowsTheGrid` and `...BelowZero` moved as they are.
  - `test_game_dialog_steps.cpp`: `GameDialogStepsTest.BarDragonsFollowTheVolume`: a click at `(0x110, 0x96)` turns
    `ui.barDragons` into `Ui::NextBarDragons` of what it was; and the file's `AddedRows` becomes one `AddedRow`
    (`0x1e`) in the clicks that use it.
  - `test_game_dialog_drawing.cpp`: `GameDialogDrawingTest.TheOptionsDrawNoPaceRow`: no drawn text contains `60 FPS`,
    and the bar dragons' text is drawn at `y = 0x9b`.
- [ ] **Step 2: Run them to see them fail**
  Run: `ctest --preset linux-x64-debug -R 'RejectsTheRemovedPacingKey|ResolveTurnsVSyncOn|PacingIsNoLongerAnOption|TickCountTest|BarDragonsFollowTheVolume|TheOptionsDrawNoPaceRow'`
  Expected: FAIL (the key and the option still parse, the row is still there, `TickCount.h` does not exist).
- [ ] **Step 3: Move `TickCountMs`** to `Kernel/TickCount.h/.cpp` and point its four callers and
  `GameInterfacePass.cpp` at the new header.
- [ ] **Step 4: Remove the pace from the config and the command line.** `Config.cpp`: drop `Key::VideoPacing`, its
  `KnownKey` and `ParsePacing`; add `IsRemovedPacingKey(section, name)` beside `IsRemovedObfuscationKey`, with the
  message `Pacing no longer exists: the client always runs at 60 FPS (ADR 0032). Delete the line.` Resolve's step 4
  becomes "without VSync it stays on"; `PaceVideo` and `VideoOfThePace` go. `CommandLine` and its values drop
  `pacing`, `OptionNames::Pacing` and `ParsePacing`. The comments of `Config.h` and `CommandLine.h` lose the
  `Pacing` lines and "original pacing takes only off".
- [ ] **Step 5: One loop.** `GameLoop` keeps only the 60 FPS path (members `m_pacer` and `m_mode` go, and the
  header's paragraph on Original); `ILoopClient.h` loses the "faithful mode" sentences. `GameClient` owns
  `Kernel::StepTime m_time{m_options.stepRate}` and lends it to the world as today. `SceneRuns.cpp` loses
  `SwitchThePace` and the request in `afterFrame`, and builds both loops with the new constructor. `Window.cpp`'s
  comment on Resolve's VSync follows.
- [ ] **Step 6: The Options window loses its pace row.** `GameDialogSteps.cpp`: `SixtyFpsRowY` goes,
  `BarDragonsRowY = 0x96`, and every `AddedRows` becomes `AddedRow` (one added row, the bar dragons', ADR 0031).
  `GameDialogDrawing.cpp`: `SixtyFpsText` and `SixtyFpsY` go, `OptionRows = 8`, `TallOptionRow = 6`,
  `LastOptionRow = 7`, `BarDragonsY = 0x9b`, and `AddedRows` becomes `AddedRow` likewise. The `pacing` fields of the
  three contexts and their initializers go.
- [ ] **Step 7: Delete the pacer** (`FaithfulPacer.*`, `PacingMode.h`, `PacingControl.h`, `test_faithful_pacer.cpp`)
  and adapt the tests the build names: drop the `Original` case of each test that loops over both paces; delete
  `AFaithfulLoopIgnoresTheFpsCap`, `FaithfulDoesNotMeasureThePoll`, `SwitchingThePaceRunsNoBurst`,
  `PacingOriginalNeedsVSyncOff`, `EachPaceAsksForItsVSyncAndCap`, `RejectsAnUnknownPacingValue` (and
  `ReadsEachVSyncAndPacingValue` keeps only its VSync half),
  `PacingTakesOriginalAndSmooth`, `PacingKeepsTheOldNames` and the pace-request tests of `test_game_client.cpp`;
  drop every `.pacing = ...` designator; where a test ran `GameLoop` in `Original` to get one step and one draw
  (`test_game_scene_wait.cpp`), call the client's `Poll()`, `Step(input)` and `Render()` instead; where a test built
  `GameClient` with `.pacing = Original` (`test_characterization.cpp`), pass `.stepRate = Kernel::StepRate::Original`.
- [ ] **Step 8: CI and docs.** `ci.yml`: delete the `--pacing faithful` run of "Ventana de la CL0.3" and its comment
  line. `Client/README.md`: the options lose `Pacing` and `--pacing`, and 60 FPS loses "experimental".
- [ ] **Step 9: Run the whole suite**
  Run: `ctest --preset linux-x64-debug`, then the GL tests as CI runs them
  (`xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -L '^gl$'`) and
  `build/linux-x64-debug/bin/main --frames 60` and `--frames 60 --vsync off` under Xvfb.
  Expected: PASS, with the goldens and the characterization unchanged.
- [ ] **Step 10: Commit** `refactor(loop): run the client at 60 FPS only (ADR 0032)` and open the PR.

### Task 3: Every window size anchored

**Files:**
- Modify: `Client/src/engine/Render/ScreenLayout.h`, `ScreenLayout.cpp`, `Render/Text/FontSet.cpp`;
  `Client/src/game/Terrain/TerrainCulling.h`, `TerrainCulling.cpp` and its callers; `Client/src/game/Ui/UiCanvas.cpp`,
  `GameCursor.cpp`; `Client/src/game/Session/HeroMovementHooks.cpp`; `Client/src/game/Scenes/GameStepStages.cpp`,
  `GameScene.h`, `GameFrame.h`; `Client/src/app/App/GameClient.h/.cpp` (`TakeCursorWarp`);
  `Client/src/app/Main/SceneRuns.cpp`, `Window.cpp`
- Test: `Client/tests/render/test_screen_layout.cpp`, `Client/tests/world/test_culling_width.cpp`,
  `test_wide_screen_coverage.cpp`, `Client/tests/app/test_window_plan.cpp`, and the tests that pinned an Original
  value (Step 5)

**Interfaces:**
- Produces: `Render::LayoutKind` and `ScreenLayout::Kind()` go; `ScreenLayout::For(Core::PixelSize)` always
  anchors, below 640 × 480 too. `Terrain::CullingWidthOf(std::int32_t worldWidth, const glm::ivec4& viewport,
  std::int32_t referenceHeight)` loses its first parameter. `Scenes::TakeTheCursorRequests` still clears the requests
  but returns `void`; `GameFrame::cursorWarp` and `GameClient::TakeCursorWarp` go.

- [ ] **Step 1: Write the failing tests** in `test_screen_layout.cpp`, replacing `OriginalSizesAreOriginal`,
  `BelowReferenceIsOriginal`, `StretchIsScaleXBitForBit` and `WorldViewportOriginalMatchesMakePass3D`:
  - `ScreenLayout.TheOriginalSizesAreAnchored` (the ADR's test): at 640 × 480 the world keeps the whole width under the
    windows, `For({640, 480}).WorldViewport(ViewportRect{.width = 450, .height = 432}) == glm::ivec4{0, 0, 640, 480}`;
    at 1,024 × 768, `CanvasArea() == Core::PixelSize{1024, 768}` and `Transform(Canvas::Right).offsetX == 0`.
  - `ScreenLayout.FiveFourGetsBarsAboveAndBelow`: at 1,280 × 1,024, `Scale() == 2.0f`,
    `CanvasArea() == Core::PixelSize{1280, 960}`, and the center canvas puts reference `(320, 0)` at pixel `(640, 32)`
    (`transform.X(320.0f) == 640.0f`, `transform.Y(0.0f) == 32.0f`).
  - `ScreenLayout.BelowTheReferenceShrinks`: at 600 × 400, `CanvasArea() == Core::PixelSize{533, 400}` and every
    canvas's area fits the screen.
  - `CullingWidth.OriginalKeepsTheWorldWidth` becomes `CullingWidth.FourThreeKeepsTheWorldWidth`: at a 4:3 viewport
    the result is the world width (640, 450 or 260).
- [ ] **Step 2: Run them to see them fail**
  Run: `ctest --preset linux-x64-debug -R 'ScreenLayout|CullingWidth'`. Expected: FAIL (640 × 480 still narrows,
  1,280 × 1,024 still stretches).
- [ ] **Step 3: Anchor every size.** `ScreenLayout`: `IsOriginalSize`, `IsBelowReference`, the `m_kind` member and
  every `if (m_kind == LayoutKind::Original)` branch go; the header's paragraph says one layout.
  `FontStepFor(const ScreenLayout&)` and `FontHeightFor(FontKind, const ScreenLayout&)` call the anchored functions
  with `layout.TextWidth()`. `CullingWidthOf` drops `kind`. `OnCanvas` and `HudCanvasScope` always map the mouse
  onto the canvas; `MousePixelOverTheWorld` always returns the raw pixel; `HeroMovementHooks::WorldWidth` always
  returns `Render::ReferenceWidth`. The cursor warp goes (it only followed a world the windows narrowed).
  `Window.cpp`'s log line drops `layout {}`.
- [ ] **Step 4: Run Step 2's tests to see them pass.** Expected: PASS.
- [ ] **Step 5: Run the whole suite and sort what fails.** Run: `ctest --preset linux-x64-debug` and the GL tests.
  A failing test is fixed in this PR only if it pinned an Original-layout value: the world narrowed by the windows,
  the per-axis stretch at 1,280 × 1,024 or 1,600 × 1,200, the 0x5bb8d0 culling width, the cursor warp, or the
  hero's narrowed world width. Each such test takes the anchored value and is listed in the PR body with its old and
  new value. Any other failure is a bug in Steps 3 and 4.
- [ ] **Step 6: Commit** `refactor(layout): anchor every window size (ADR 0032)` and open the PR, with a screenshot
  of 640 × 480 and 1,280 × 1,024 from `main --frames` under Xvfb.

### Task 4: The batch names textures, never GL names

**Files:**
- Modify: `Client/src/engine/Render/ModelBatch.h`, `ModelBatchParticleBackend.cpp`, `ModelBatchParticleState.h`,
  `Render/Gl/GlModelRenderer.cpp`; `Client/src/game/MapScripts/Kalima/KalimaSurfaceDecal.cpp`; the nine
  `state.rawTextureName.reset()` lines in `game/` (`DamageNumberDrawing`, `TerrainDecal`, `GameDrawTail`,
  `MonsterHelpers`, `KalimaWorld`, `GroundEffectDrawing`, `RibbonDrawing`, `GameCharacters`, `GameJointDrawing`)
- Test: `Client/tests/render/test_particle_material_backend.cpp`, `Client/tests/world/test_kalima_surface_decal.cpp`,
  `Client/tests/support/FrameDigest.cpp`

**Interfaces:**
- Produces: `ModelDrawState::rawTextureName` and `ModelBatchParticleState::rawTextureName` go. A negative selector
  (the particle backend's NEG32 path, or a Kalima decal slot below 0) leaves `texture` empty, so the draw is
  untextured. `ModelDrawState::HasValidTextureBinding` goes with the field it checked, and so do its callers' checks.

- [ ] **Step 1: Audit the producers.** List every caller that can hand `ModelBatchParticleBackend::BindTexture` a
  negative selector (through `request.selector` in `Effects/ParticleDrawServices.cpp`) and every writer of a negative
  `TerrainDecal::slot`, and look each one up in the research and the VM traces: does the 1.02 data ever reach it, and
  which texture did the original show? Write the result in the PR body. If one is reached with a texture the trace
  names, stop and bring it to Emanuel with the trace: this plan assumes none is (the NEG32 path binds a name the
  driver never handed out, which core OpenGL refuses).
- [ ] **Step 2: Write the failing tests.**
  - `ParticleMaterialBackendTest.ANegativeSelectorDrawsUntextured` (replacing the `0x01234568U` expectation): after
    `BindTexture(-0x01234568)`, `State().texture` is empty and the published draw has no texture.
  - `KalimaSurfaceDecalTest.ANegativeSlotDrawsUntextured` (replacing the `rawTextureName` expectation):
    `batch.State().texture` is empty for each negative slot of the file's cases.
- [ ] **Step 3: Run them to see them fail**
  Run: `ctest --preset linux-x64-debug -R 'ParticleMaterialBackendTest|KalimaSurfaceDecalTest'`. Expected: FAIL to compile
  while the field exists, then FAIL on the expectation.
- [ ] **Step 4: Remove the field.** The two writers reset `texture` instead; the nine resets go; the GL renderer binds
  only `texture`; `FrameDigest` stops hashing the field (the goldens' digests that included an empty optional are
  regenerated in this PR only if they change, and the PR says which).
- [ ] **Step 5: Run the whole suite and the GL tests.** Expected: PASS.
- [ ] **Step 6: Commit** `refactor(render): name textures, never GL names, in the batch (ADR 0032)` and open the PR.

The crash handler (`MuError.dmp`) leaves with the crash reports
([plan](2026-12-08-tracy-and-crash-reports.md), Task 3), and the ported interface with the HD interface's milestones.
