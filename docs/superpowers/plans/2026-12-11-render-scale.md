# Render scale Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `[Video] RenderScale` (50 to 100 %) draws only the 3D scene at that share of the window on SDL GPU and
stretches it, bilinear first and then FSR 1 with `[Video] Sharpness`, while the interface stays at the window's size.

**Architecture:** each scene with a world calls `SceneCanvas::endScene` where its 3D ends. `GpuFrameQueue` remembers
how many passes came before that mark; `GpuFrameTarget` replays them into a second color and depth pair of the render
size, stretches that color onto the frame's (a linear blit, later EASU and RCAS), and replays the interface's passes
on top. At 100 % with no sharpening nothing of this runs.

**Tech Stack:** C++20, SDL3 GPU (Vulkan, Direct3D 12), HLSL through DXC (`compile_gpu_shaders.py`), GoogleTest, lavapipe
for the `gpu` tests.

**Spec:** [docs/superpowers/specs/2026-12-11-render-scale-design.md](../specs/2026-12-11-render-scale-design.md)

## Global Constraints

- Only the 3D scene is scaled; the interface, its letters and its 3D items draw at the window's size (Emanuel's card,
  2026-12-11 02:32Z: "Solo el 3D, como MuMain").
- `[Video] RenderScale`: whole percent, 50 to 100, default 100. `[Video] Sharpness`: 0 to 100, default 0. Out of range
  or not a number is a config error naming the range, as `[Video] MaxFps`.
- At 100 % with sharpness 0 nothing changes: the same draws and flushes, the characterization goldens and the parity
  tests unchanged.
- SDL GPU only. With OpenGL a scale under 100 is logged once at start and ignored.
- What the server sees does not change: `Pass3D`, picking and the mouse ray stay in window pixels; only the replay
  scales viewports.
- MuMain has no license: take its behavior, never its code. FSR 1 is ported from AMD's MIT code with its notice.
- Repo rules: `docs/CODING_RULES.md` (functions up to 60 lines, comments in English only when needed, no accented
  characters in code comments, log lines in Spanish), `clang-format-18`, `misc-include-cleaner`, and the architecture
  checks of `Client/tools/architecture/`. Look up SDL3 GPU and FidelityFX APIs with Context7 before using them.
- Stacked branches, one PR per milestone, each on the previous one: `claude/project-thread-pea5qf-scene-end` (Task 1)
  on `claude/project-thread-pea5qf-render-scale`, then `-render-scale-setting` (Task 2), `-render-scale-gpu` (Tasks 3
  and 4), `-fsr` (Tasks 5 to 7). Commit trailers and PR bodies as the project's other PRs.

## Review Focus

1. A window that changes size or mode mid-session (borderless, fullscreen): the scene pair follows the drawing area.
   Test `FollowsTheDrawingAreaAtTheRenderScale` in Task 4.
2. Odd sizes: 1366 × 768 at 75 % is 1025 × 576; a viewport that touches the window's border must touch the scene's.
   Test `AFullViewportCoversTheWholeTarget` in Task 3.
3. A frame marked before it drew anything (the login's credits skip the world): the scene is the background, as
   unscaled. Test `AnEmptySceneIsTheBackground` in Task 4.
4. `SetBackground` between frames: the scene color is made again with the new clear value (D3D12 warns #820/#821 on a
   mismatch). Test `ClearsTheSceneToTheNewBackground` in Task 4.
5. Two marks in a frame, and a `Discard` after a mark: the first mark wins, and the next frame starts unmarked. Tests
   `TheFirstMarkWins` (Task 3) and `ADiscardForgetsTheMark` (Task 4).

---

### Task 1: The scene's end mark

**Files:**
- Modify: `Client/src/engine/Render/Frame/SceneCanvas.h` (the field), `Client/src/engine/Render/Gl/GlFrameTarget.cpp`,
  `Client/src/engine/Render/Gpu/GpuFrameTarget.cpp` (both set it to a function that does nothing)
- Modify: `Client/tests/support/RecordingFrameTarget.h` (records where the mark came)
- Modify: `Client/src/game/Scenes/LoginScene.cpp/.h`, `CharacterSelectScene.cpp/.h`, `GameDrawStages.cpp` (a stage)
- Test: `Client/tests/scenes/test_login_scene.cpp`, `test_character_select_scene.cpp`, `test_game_scene.cpp` (or the
  files where each scene's draw-order tests live)

**Interfaces:**
- Produces: `std::function<void()> SceneCanvas::endScene`, after `flushModels`, documented as the spec's § 1 says.
  `RecordedFrame::sceneEnd`, a `std::optional<std::size_t>`: the number of events recorded when the first mark came
  (after syncing the open batch). `FrameDigest` does not read it.
- Produces: stages `{"scene end", 0, &OnTheScene<&LoginScene::EndTheScene>}` after "sands",
  `{"scene end", 0, &OnTheScene<&CharacterSelectScene::EndTheScene>}` after "world pass", and
  `{"scene end", 0, &EndTheScene}` after "world pass" in `GameDrawStages.cpp`'s `DrawStages` (the array grows to 9).
  Each stage calls `canvas.endScene()` and returns `FrameFlow::Next`.

- [ ] **Step 1: Write the failing tests.** For each scene, a drawn frame has `sceneEnd` set, every `World` and
  `Models` event of its world pass comes before it, and the first `Text` event comes after it:
  `TheLoginMarksTheSceneAfterTheSands` (the sky's and the sands' quads before, the version text after),
  `TheSelectionMarksTheSceneAfterItsWorld`, `TheGameMarksTheSceneAfterItsWorldPass`. One more,
  `TheMarkLeavesTheDigestAlone`: a frame's `DigestOf` is the same with `sceneEnd` set or cleared.
- [ ] **Step 2: Run them.** `ninja -C build test_login_scene test_character_select_scene test_game_scene` then the
  three binaries with `--gtest_filter='*Mark*'`. Expected: build error (no `endScene`, no `sceneEnd`).
- [ ] **Step 3: Implement** the field, the three frame targets' lambdas (`RecordingFrameTarget`: `Sync()`, then set
  `sceneEnd` if empty), and the three stages.
- [ ] **Step 4: Run** the three scene test binaries whole and `test_characterization`. Expected: all pass, the goldens
  untouched (`git status` shows no change under `Client/tests/characterization/`).
- [ ] **Step 5: Checks and commit.** Run the architecture checks, `clang-format-18 --dry-run --Werror` and
  `clang-tidy-18 -p build -quiet -checks='-*,misc-include-cleaner'` on the changed files, then commit
  `feat(client): mark where each scene's 3D ends`.

### Task 2: The setting and the sizes

**Files:**
- Create: `Client/src/engine/Render/RenderScale.h`, `RenderScale.cpp`
- Modify: `Client/src/app/App/Config.h/.cpp`, `CommandLine.h/.cpp`, `CommandLineValues.h/.cpp`,
  `Client/src/app/Main/RenderBackends.cpp` (the OpenGL warning), `Client/src/engine/Render/Gpu/GpuBackend.h/.cpp`
  (passes the percent on)
- Test: `Client/tests/render/test_render_scale.cpp`, `Client/tests/app/test_config.cpp`, `test_command_line.cpp`

**Interfaces:**
- Produces, in `namespace Client::Render` (`ENGINE_API`): `inline constexpr int MinRenderScalePercent = 50;`,
  `inline constexpr int MaxRenderScalePercent = 100;`, `[[nodiscard]] bool IsValidRenderScale(int percent);`,
  `[[nodiscard]] Core::PixelSize ScaledSize(Core::PixelSize window, int percent);` (each side
  `std::round(side * percent / 100.0)`, at least 1; 100 returns `window`; a 0 side stays 0).
- Produces: `ClientConfig::renderScale` (`int`, default `Render::MaxRenderScalePercent`), `[Video] RenderScale`,
  `CommandLine::renderScale` (`std::optional<int>`) from `--render-scale N`, which wins over the config.
- Produces: `GpuBackend::Create(..., Core::Log& log, int renderScalePercent = Render::MaxRenderScalePercent)` and
  `GpuFrameTarget::Create(..., Core::Log& log, int renderScalePercent = Render::MaxRenderScalePercent)`; the target
  stores it (Task 4 uses it).

- [ ] **Step 1: Write the failing tests.** `ScaledSizeKeepsTheWindowAt100`, `ScaledSizeRoundsEachSide`
  (1920 × 1080 at 75 → 1440 × 810; at 50 → 960 × 540; 1366 × 768 at 75 → 1025 × 576), `ScaledSizeNeverGoesUnderOne`
  (1 × 1 at 50 → 1 × 1), `ScaledSizeKeepsAnEmptyArea` (0 × 0 → 0 × 0). Config, following `ReadsMaxFps`,
  `RejectsAMaxFpsOutOfRange` and `TheCommandLineMaxFpsWins`: `ReadsRenderScale` (default 100; 50, 75, 100 read),
  `RejectsARenderScaleOutOfRange` (`49`, `101`, `0` → `"[Video] RenderScale: va de 50 a 100"`; `-1`, `75%` →
  `"[Video] RenderScale: tiene que ser un número"`), `TheCommandLineRenderScaleWins`. Command line:
  `ParsesRenderScale` and `RejectsABadRenderScale` (`"Main: --render-scale needs a number from 50 to 100, not \"49\""`).
- [ ] **Step 2: Run them.** Expected: build errors.
- [ ] **Step 3: Implement** `RenderScale.h/.cpp`, the config key, the option (help text: `"The share of the window the
  3D is drawn at, 50 to 100 (SDL GPU), instead of [Video] RenderScale"`), the override in `Resolve`, and in `Main`:
  pass `config.renderScale` to `GpuBackend::Create`; when OpenGL draws and the scale is under 100, log once
  `"la escala de render ({} %) es de SDL GPU: con OpenGL el 3D se dibuja al 100 %"`.
- [ ] **Step 4: Run** `test_render_scale`, `test_config`, `test_command_line`. Expected: pass.
- [ ] **Step 5: Checks and commit** (as Task 1 step 5; `check_layers.py` places `engine/Render/RenderScale.*`; add a
  `module-map.tsv` row if it asks), `feat(client): the render scale setting`.

### Task 3: The queue's split and the scaled viewports

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuViewport.h`, `GpuViewport.cpp` (`ViewportFromGl` moves here from
  `GpuFrameTarget.cpp`'s anonymous namespace)
- Modify: `Client/src/engine/Render/Gpu/GpuFrameQueue.h/.cpp`, `GpuFrameTarget.cpp` (uses the moved function)
- Test: `Client/tests/render_gpu/test_gpu_frame_queue.cpp`, `Client/tests/render_gpu/test_gpu_viewport.cpp`

**Interfaces:**
- Produces: `void GpuFrameQueue::EndScene();` (closes the current pass, so the next queued draw starts a new
  `GpuQueuedPass` with `clearDepth = false` unless its batch clears; a second call before `Clear()` does nothing) and
  `[[nodiscard]] std::optional<std::size_t> GpuFrameQueue::SceneEnd() const;` (the number of passes before the mark).
- Produces: `[[nodiscard]] SDL_GPUViewport ViewportFromGl(const GpuViewport& viewport, int targetHeight);` and
  `[[nodiscard]] SDL_GPUViewport ScaledViewportFromGl(const GpuViewport& viewport, Core::PixelSize from,
  Core::PixelSize to);` (GL's bottom-left integers of a `from`-sized target to SDL's top-left floats on a `to`-sized
  one: x, width by `to.width / from.width`, y, height by `to.height / from.height`, `y = to.height - (gl.y + gl.height)
  * ratioY`; depth 0 to 1 as `ViewportFromGl`).

- [ ] **Step 1: Write the failing tests.** Queue: `EndSceneSplitsThePasses` (sprites, `EndScene`, sprites → 2 passes,
  `SceneEnd() == 1`), `TheFirstMarkWins`, `NoMarkKeepsOneList` (`SceneEnd()` empty), `AMarkBeforeAnyDrawIsZero`,
  `ClearForgetsTheMark`, `DrawsAfterTheMarkNeverMergeIntoTheScene` (same state on both sides still gives 2 draws).
  Viewport: `ScalesAGlViewportToTheTarget` (GL (0, 0, 320, 240) of 640 × 480 onto 320 × 240 → x 0, y 120, w 160,
  h 120), `KeepsFractions` (GL (1, 1, 3, 3) of 4 × 4 onto 2 × 2 → x 0.5, y 0, w 1.5, h 1.5),
  `AFullViewportCoversTheWholeTarget` (GL (0, 0, 1366, 768) onto 1025 × 576 → exactly 0, 0, 1025, 576), and
  `MatchesViewportFromGlAtTheSameSize`.
- [ ] **Step 2: Run** `ninja -C build test_gpu_frame_queue test_gpu_viewport` and the binaries. Expected: build errors.
- [ ] **Step 3: Implement** `EndScene`/`SceneEnd` (a `std::optional<std::size_t> m_sceneEnd` and a "start a new pass"
  flag read by `CurrentPass()`) and the viewport file.
- [ ] **Step 4: Run** both binaries and `test_gpu_frame_target` (the move must not change it). Expected: pass.
- [ ] **Step 5: Checks and commit**, `feat(gpu): split the queued frame at the scene's end`.

### Task 4: The scaled replay with a bilinear stretch

**Files:**
- Modify: `Client/src/engine/Render/Gpu/GpuFrameTarget.h/.cpp`
- Modify: `docs/adr/0034-sdl-gpu-backend.md` (a numbered decision "Render scale" naming the pinned tests, in the ADR's
  format)
- Test: `Client/tests/render_gpu/test_gpu_frame_target.cpp`

**Interfaces:**
- Consumes: `ScaledSize`, `MaxRenderScalePercent` (Task 2), `GpuFrameQueue::EndScene`/`SceneEnd`,
  `ScaledViewportFromGl` (Task 3).
- Produces (private): `m_sceneColor`, `m_sceneDepth`, `m_sceneArea` (`ScaledSize(m_area, m_renderScale)`), made and
  released with the frame's pair (none at 100 % or for a 0 × 0 area) and remade with the background like
  `FollowTheBackground`; a per-frame state `enum class SceneState : std::uint8_t { Open, Stretched, Unscaled }`, reset
  by `BeginFrame` and `Discard`. The canvas's `endScene` flushes models then sprites and calls `m_queue.EndScene()`
  only when the scene pair exists and the state is `Open`.
- Replay rule: `Open` with `SceneEnd()` → the scene's passes into the scene pair (the first clears color to the frame's
  background and depth; viewports through `ScaledViewportFromGl(draw.viewport, m_area, m_sceneArea)`), a linear blit of
  the whole scene color onto the whole frame color, the rest into the frame pair with the color loaded and the depth
  cleared in its first pass, then `Stretched`. `Open` without a mark → as today, then `Unscaled` (a later mark does
  nothing). `Stretched` or `Unscaled` → as today, loading.
- Log once per size: `"escala de render: {} % ({} × {} de {} × {})"`.

- [ ] **Step 1: Write the failing tests** (a `GpuFrameTargetTest` variant whose target is made at 50 %; `Side` is
  64): `DrawsTheSceneAtTheRenderScale` (one-pixel white stripes on black in the scene → after the mark every read pixel
  is between 32 and 223, none pure), `KeepsTheInterfaceSharp` (the same stripes after the mark read exactly 0 and 255),
  `ScalesTheViewportOfThePass` (`UsesTheViewportOfThePass` at 50 % → `Cells{Red, Black, Black, Black}`),
  `TheFullScaleFrameIsUnchanged` (at 100 % a frame with `endScene` reads byte for byte as the same frame without it),
  `TheInterfaceStartsFromAClearedDepth` (a near opaque model in the scene, a farther one of another color after the
  mark: the farther one shows at 50 %, not at 100 %), `AReadBackBeforeTheMarkLeavesTheFrameUnscaled` (stripes, a
  `ReadBack`, `endScene`, `Present` → exact stripes), `AReadBackAfterTheMarkReadsTheStretchedScene`,
  `AnEmptySceneIsTheBackground` (`endScene` first, an interface quad, `Present` → background and the quad),
  `ClearsTheSceneToTheNewBackground` (`ClearsToTheNewBackgroundOfTheNextFrame` at 50 %, with a mark, no validation
  error), `ADiscardForgetsTheMark` (a marked discarded frame, then an unmarked frame of stripes → exact),
  `FollowsTheDrawingAreaAtTheRenderScale` (`FollowsTheDrawingArea` at 50 %, the stripes test passing at both sizes),
  and `LogsTheRenderScaleOnce`.
- [ ] **Step 2: Run** `ninja -C build test_gpu_frame_target && ./build/bin/test_gpu_frame_target` under the lavapipe
  setup the `gpu` label uses. Expected: the new tests fail.
- [ ] **Step 3: Implement** the pair, the state, `endScene`, and the replay rule. Split `Replay` so each function stays
  under 60 lines (`ReplayScaled`, `RecordPassInto(commands, pass, vertices, PassTarget)` with the target's textures,
  size, viewport scale and load ops).
- [ ] **Step 4: Run** `test_gpu_frame_target`, `test_gpu_backend`, the `render_parity` tests and the full suite
  (`cd build && ctest -j8 -E "Lab|lab|CrashReports"`). Expected: pass.
- [ ] **Step 5: Pictures.** Run the client with `--renderer gpu --resolution 1920x1080` and `--render-scale 100`, `75`,
  `50` on the login, the selection and Lorencia; save a sheet to
  `/mnt/project-files/modernizacion/resolucion/` for Emanuel.
- [ ] **Step 6: Checks, commit and PR**, `feat(gpu): draw the 3D at the render scale and stretch it`.

### Task 5: FSR's constants and the sharpness setting

**Files:**
- Modify: `Client/src/engine/Render/RenderScale.h/.cpp`, `Client/src/app/App/Config.h/.cpp`, `CommandLine.h/.cpp`,
  `CommandLineValues.h/.cpp`, `RenderBackends.cpp`, `GpuBackend.h/.cpp`, `GpuFrameTarget.h/.cpp` (stores it)
- Test: `Client/tests/render/test_render_scale.cpp`, `test_config.cpp`, `test_command_line.cpp`

**Interfaces:**
- Produces: `MinSharpnessPercent = 0`, `MaxSharpnessPercent = 100`, `IsValidSharpness(int)`,
  `[[nodiscard]] float RcasStops(int percent);` (`2 × (1 − percent / 100)`),
  `[[nodiscard]] std::array<std::uint32_t, 16> EasuConstants(Core::PixelSize input, Core::PixelSize output);`
  (AMD's `FsrEasuCon` with the whole input as its viewport, as float bits: con0 = in/out, 0.5·in/out − 0.5; con1 =
  1/inW, 1/inH, 1/inW, −1/inH; con2 = −1/inW, 2/inH, 1/inW, 2/inH; con3 = 0, 4/inH, 0, 0),
  `[[nodiscard]] std::array<std::uint32_t, 4> RcasConstants(float stops);` (AMD's `FsrRcasCon`: `exp2(−stops)` as
  float bits, then the same as two packed halves, then 0, 0).
- Produces: `ClientConfig::sharpness` (`[Video] Sharpness`, default 0), `--sharpness N`, passed through
  `GpuBackend::Create(..., int renderScalePercent, int sharpnessPercent = Render::MinSharpnessPercent)` to the target.

- [ ] **Step 1: Write the failing tests:** `EasuConstantsFor960x540To1920x1080` (every one of the 16 values above,
  through `std::bit_cast<float>`), `RcasStopsGoFromTwoToZero` (0 → 2, 50 → 1, 100 → 0), `RcasConstantsAtZeroStops`
  (`con[0]` is 1.0f, `con[1]` is two halves of 1.0 = `0x3c003c00`), and the config and command-line pairs as in Task 2
  (`"[Video] Sharpness: va de 0 a 100"`).
- [ ] **Step 2: Run them.** Expected: build errors.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** the three binaries. Expected: pass.
- [ ] **Step 5: Checks and commit**, `feat(client): the sharpness setting and FSR's constants`.

### Task 6: The FSR shaders and pipelines

**Files:**
- Create: `Client/src/engine/Render/Gpu/Shaders/Fullscreen.vert.hlsl` (a triangle from `SV_VertexID`, no vertex
  buffer), `FsrCommon.hlsli` (EASU and RCAS ported from `GPUOpen-Effects/FidelityFX-FSR`'s `ffx_a.h`/`ffx_fsr1.h`,
  32-bit float paths only, AMD's MIT notice kept), `FsrEasu.frag.hlsl`, `FsrRcas.frag.hlsl` (each takes its constants
  as a fragment uniform block and one texture with sampler)
- Modify: `Client/tools/shaders/compile_gpu_shaders.py` (`NAMES`), `GpuShaderBlobs.h` (regenerated),
  `GpuShaders.h/.cpp`, `GpuPipelines.h/.cpp`
- Test: `Client/tests/render_gpu/test_gpu_shaders.cpp`, `test_gpu_pipelines.cpp`

**Interfaces:**
- Produces: `Core::Expected<SDL_GPUGraphicsPipeline*, std::string> GpuPipelines::Easu();` and `Rcas();`, built on first
  use for the frame color's format, no depth target, no blending, triangle list of 3 vertices; a linear clamp sampler
  for EASU and a nearest clamp one for RCAS, owned by `GpuPipelines`.

- [ ] **Step 1: Write the failing tests:** the four new blobs load as shaders on the test device
  (`test_gpu_shaders.cpp`'s pattern), and `BuildsTheFsrPipelines` (both `HasValue()`, no validation message).
- [ ] **Step 2: Run them.** Expected: build errors.
- [ ] **Step 3: Implement,** then `python3 Client/tools/shaders/compile_gpu_shaders.py --dxc <vcpkg dxc>` and
  `--check`.
- [ ] **Step 4: Run** `test_gpu_shaders` and `test_gpu_pipelines`. Expected: pass.
- [ ] **Step 5: Checks and commit**, `feat(gpu): FSR 1's EASU and RCAS shaders`.

### Task 7: The FSR stretch and the sharpening

**Files:**
- Modify: `Client/src/engine/Render/Gpu/GpuFrameTarget.h/.cpp`, `docs/adr/0034-sdl-gpu-backend.md`
- Test: `Client/tests/render_gpu/test_gpu_frame_target.cpp`

**Interfaces:**
- Consumes: `EasuConstants`, `RcasConstants`, `RcasStops` (Task 5), `GpuPipelines::Easu`/`Rcas` (Task 6).
- Replay rule, replacing Task 4's blit: EASU from the scene color into a window-size intermediate color texture
  (`m_upscaled`); with a sharpness above 0, RCAS from it into the frame color, else EASU writes the frame color
  directly. At 100 % with a sharpness above 0, on a marked frame only: the scene's passes into the frame pair as today,
  then `SDL_CopyGPUTextureToTexture` of the frame color into `m_upscaled`, RCAS into the frame color, and the
  interface's passes load the color and the depth. If a pipeline fails, log once and keep the linear blit.

- [ ] **Step 1: Write the failing tests:** `EasuKeepsAFlatColor` (a red scene at 50 % reads red within ±1 everywhere),
  `EasuKeepsBothSidesOfAnEdge` (left half red, right half black: the cells away from the edge exact),
  `RcasKeepsAFlatColor` (100 %, sharpness 100, a red scene, red within ±1), `RcasSharpensAnEdge` (the edge's
  neighbors at 100 % sharpness differ more than at 0), `NoSharpnessAtFullScaleIsUnchanged` (100 %, 0 → byte for byte
  as unmarked), `AFailedFsrPipelineFallsBackToTheBlit`.
- [ ] **Step 2: Run them.** Expected: fail.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `test_gpu_frame_target`, the `render_parity` tests and the full suite. Expected: pass.
- [ ] **Step 5: Pictures:** Task 4 step 5's set at 75 % and 50 % with sharpness 0 and 50, next to the bilinear ones.
- [ ] **Step 6: Checks, commit and PR**, `feat(gpu): stretch the scene with FSR 1 and sharpen it`.
