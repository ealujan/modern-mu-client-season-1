# SDL GPU by Default (P5) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `[Video] Renderer = auto` (SDL GPU, falling back to OpenGL) becomes the client's default, once the GPU
backend survives every failure a player's machine can give it and Emanuel has looked at it on his own machines.

**Architecture:** `auto` already tries SDL GPU and then OpenGL, but only around the device: Task 1 moves the whole start
(device, pipelines, text) inside the try. Task 2 pins the frame replay with the tests P4 left out and splits it out of
`GpuFrameTarget.cpp`. Task 3 makes failures inside frames visible once, retried, and fatal only when they last. Task 4
sends a frame's texture uploads in one submission instead of one per load. Task 5 flips the default, after the gates
below.

**Tech Stack:** C++20, SDL3 3.4.18 GPU API, OpenGL 3.3 core, GoogleTest, Mesa llvmpipe/lavapipe under Xvfb.

**Spec:** `docs/superpowers/specs/2026-12-08-engine-upgrade-design.md` (Milestones, row P5; § 1 "Settings"; § 4
"Speed"; Open decisions 4 and 5), plus the "Para P5" list of P4 (project file `motor/p4/decisiones-p4.md`).

## Gates (before Task 5, none of them code in this plan)

1. **The Direct3D 12 errors at 1920 × 1080 on his AMD RX 6800** (52 `D3D12 ERROR` on the swapchain buffers in
   `LoginToLorenciaAt1920x1080`, and `D3D12CreateDevice` failing with `0x887A0007` when that test runs alone) are
   explained, and fixed in their own PR if the fault is ours. The experiment branch `claude/parity-d3d12-experiment`
   is the way in; #59's comment is reworded with the real cause.
2. **His look and his numbers:** the client with `--renderer gpu --stats` on his Linux (release build) and his Windows,
   at the crowded spot, beside `--renderer opengl`. § 4 "Speed": the GPU backend may not take more CPU time per frame
   ("dibujo") than OpenGL.
3. **Open decision 5** (which driver `auto` asks for first on Windows), on a card with those numbers.

## Global Constraints

- The default stays `opengl` until Task 5; `[Video] Renderer = opengl` written by the player keeps OpenGL after it.
- `auto` falls back to OpenGL only at start. A failure after the first frame never switches backend mid-game (the
  textures and the frame target would have to be rebuilt under the game); it is logged, retried, and fatal when it
  lasts.
- Module layers (`Client/modules.tsv`): `Render/Gpu` and `Render/Gl` never include each other; no SDL GPU type outside
  `Render/Gpu`; `Game` links only `Engine`; `app/Main` is the only place that knows both backends.
- The recorded runs (`RunParityTest`, `FrameParityTest`) stay at 0 px on Mesa; no golden changes.
- Debug builds open the device with SDL's validation, release builds without (unchanged).
- SDL GPU has no device-lost event (the SDL wiki, through Context7, lists `SDL_EVENT_RENDER_DEVICE_LOST` only for
  `SDL_Renderer`): a lost device shows as calls that keep failing, which is what Task 3 watches.
- The SDL wiki's pattern for uploads: a second command buffer per frame for copy passes, submitted before the frame's;
  "all commands in the submission are guaranteed to begin executing before any command in a subsequent submission".
- Look up current API documentation (SDL3 GPU, GoogleTest) with Context7 before writing code that uses it.
- Repo rules: `docs/CODING_RULES.md` (functions ≤ 60 lines, named values, English comments, Spanish logs and errors),
  clang-format-18, misc-include-cleaner on every touched file, `check_comment_language`; one concept per PR, each task
  on its own branch stacked on the previous: `claude/p5-auto-fallback` (base `claude/p5-plan`),
  `claude/p5-replay-split`, `claude/p5-frame-failures`, `claude/p5-upload-batch`, `claude/p5-auto-default`. Only
  Emanuel merges.
- Builds and tests: `cmake --preset linux-x64-debug`, `ctest --preset linux-x64-debug -R '<regex>'`; gl and gpu tests
  under `xvfb-run -a -s '-screen 0 800x600x24'` with `MU_CLIENT_REQUIRE_GL=1` / `MU_CLIENT_REQUIRE_GPU=1`. A cloud
  session cannot run vcpkg: the local kit (`/tmp/depth-kit`) builds Engine, Platform, GL, Gpu and the named tests; CI on
  the top PR is the final gate.

## Review Focus

1. **The GPU device opens but a later start step fails on a player's machine** (a pipeline the driver rejects, the font
   texture): today the client exits; with `auto` it must come up on OpenGL in a fresh window (Task 1,
   `AutoGoesOnToOpenGlWhenTheGpuFails`).
2. **The device is lost mid-game** (a Windows TDR, a driver update, a laptop switching GPUs): one error, not one per
   frame, and after 5 s of failed frames the client stops with a message that names `Renderer = opengl`, not a frozen
   window (Task 3, `ALostDeviceStopsAfterFiveSeconds`, `LogsEachFailureOnce`).
3. **A minimized window** gives no swapchain texture: that frame is skipped, never counted as a failure, so minimizing
   for a minute does not stop the client (Task 3, `SkippedFramesAreNotFailures`).
4. **Many text uploads in one frame** (a chat flood, the inventory's tooltips): no wait on a fence per load, and every
   glyph still arrives before the draw that reads it (Task 4, `LoadsBetweenFramesGoUpTogether`,
   `ATextureLoadedThisFrameIsDrawnThisFrame`).
5. **A config that says `Renderer = opengl`** keeps OpenGL after the default flips, and one without the key gets `auto`
   (Task 5, `TheDefaultIsAuto`, `AWrittenOpenGlStays`).

---

### Task 1: `auto` falls back on any start failure

**Files:**
- Modify: `Client/src/app/App/RendererPlan.h`, `Client/src/app/App/RendererPlan.cpp`
- Modify: `Client/src/app/Main/RenderBackends.h`, `Client/src/app/Main/RenderBackends.cpp`, `Client/src/app/main.cpp`
- Test: `Client/tests/app/test_renderer_plan.cpp`

**Interfaces:**
- Produces, in `App/RendererPlan.h`:
  ```cpp
  // Opens one kind of backend: nothing when it opened, or why it did not.
  using RendererOpener = std::function<Core::Expected<void, std::string>(Render::RendererKind)>;
  // Runs the plan's tries in order and stops at the first that opens. A failure with a try left is a warning, the
  // last one an error (the messages RenderBackends.cpp logs today). The kind that opened, or nullopt.
  [[nodiscard]] std::optional<Render::RendererKind> OpenTheFirst(const RendererPlan& plan, const RendererOpener& open,
                                                                 Render::GpuDriver driver, Core::Log& log);
  ```
- Produces, in `Main/RenderBackends.h`: `OpenGraphics(const App::ClientConfig& config,
  const std::optional<Render::Frame::RasterizerFactory>& fonts, Core::IClock& clock, Core::Log& log)`. With `fonts`, a
  try also calls `backend->OpenFrames(*fonts)` and fails with its error; `RunScenes`'s own `OpenFrames` then returns the
  same devices (`IRenderBackend` already promises that). The test scene passes `std::nullopt`.

- [ ] **Step 1: Write the failing tests** in `test_renderer_plan.cpp`, with `RecordingSink` and an opener that
  records the kinds it was asked for:
  - `AutoGoesOnToOpenGlWhenTheGpuFails`: `Auto`, GPU fails with `"no se pudo crear el pipeline"`, OpenGL opens →
    returns `OpenGl`; one warning `"SDL GPU no abrió (no se pudo crear el pipeline): sigue con OpenGL"`; no error.
  - `StopsAtTheFirstThatOpens`: `Auto`, GPU opens → returns `Gpu`; the opener was asked for `Gpu` only.
  - `TheLastFailureIsAnError`: `Gpu` with `GpuDriver::Vulkan`, fails with `"x"` → `nullopt`; error
    `"SDL GPU (vulkan) no abrió: x"`. With `OpenGl` failing: `"OpenGL no abrió: x"`.
- [ ] **Step 2: Run them to see them fail** (`ctest -R RendererPlanTest`): `OpenTheFirst` is not declared.
- [ ] **Step 3: Implement `OpenTheFirst`**, moving `KindLabel` and `LogTheFailure` from `RenderBackends.cpp`; then
  make `OpenGraphics` a caller of it whose opener keeps the window and backend of the try that opened, and open the
  frames inside `TryGpu`/`TryOpenGl` when `fonts` has a value. `main.cpp` passes
  `App::FontFactory(startup->config, scenes->fonts)` when `scenes` has a value.
- [ ] **Step 4: Run the tests** (`RendererPlanTest`, and under Xvfb `-L '^gpu$'` and `-L '^gl$'`): all pass. CI's
  `main --renderer auto --frames 60` run still logs `Renderer: SDL GPU`.
- [ ] **Step 5: Commit** `feat(client): fall back to OpenGL when any part of the GPU start fails`.

### Task 2: Pin the frame replay with tests, then move it out of `GpuFrameTarget.cpp`

`GpuFrameTarget.cpp` is 1,091 lines: the replay of the queued passes and the render-scale state (scene targets, FSR,
the sharpening target) go to their own units. No behavior changes; the new tests are written first and pass before
and after the move.

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuPassReplay.h/.cpp` (today's `Replay`, `UploadVertices`, `RecordPass`,
  `RecordPasses`, `RecordPassInto`, `RecordDraw`, `BindVertices`, `PushDrawUniforms`, `PipelineOf`, `PassState`,
  `PassTarget`, `VertexBindings`)
- Create: `Client/src/engine/Render/Gpu/GpuSceneScale.h/.cpp` (today's `MakeTheSceneTargets`,
  `FollowTheSceneBackground`, `ReleaseTheSceneTargets`, `HasSceneTargets`, `MakeTheFsr`, `MakeTheSharpeningTarget`,
  `ReplayScaled`, `FinishTheScene`, `CopyTheFrameColor`, `Stretch`, and their members)
- Modify: `Client/src/engine/Render/Gpu/GpuFrameTarget.h/.cpp`
- Test: `Client/tests/render_gpu/test_gpu_vertex_ring.cpp` (new), `test_gpu_frame_queue.cpp`,
  `test_gpu_frame_target.cpp`

**Interfaces:**
- Produces: `class GpuPassReplay` and `class GpuSceneScale`. The moved functions keep their names and parameters and
  take their members with them (the vertex rings, pipeline lookups and pass state go to `GpuPassReplay`; the scene,
  FSR and sharpening textures to `GpuSceneScale`); `GpuFrameTarget` owns one of each and calls them where it calls the
  functions today. `GpuFrameTarget`'s public header does not change.

- [ ] **Step 1: Write the missing tests** (the P4 list):
  - `GpuVertexRingTest`: `GrowsToTheNextPowerOfTwo` (an upload of 5,000 bytes after one of 1,000 leaves a buffer of
    8,192), `NeverShrinks`, `RefusesMoreThanItsMost` (the error names the bytes), `NoBytesGiveNoBuffer`.
  - `GpuFrameQueueTest`: `DoesNotMergeAcrossADepthClear`, `DoesNotMergeDifferentUniforms` (fog color, alpha test),
    `DoesNotMergeNonContiguousVertices`, `MergesThreeInARow`.
  - `GpuFrameTargetTest`: `TheFirstPassClearsColorAndDepth`, `ALaterPassLoadsColorAndClearsDepth`,
    `APassAfterTheSceneLoadsBoth`, read back as pixels (a red square drawn, a depth clear, a green square behind it
    still drawn).
- [ ] **Step 2: Run them** under Xvfb: they pass on today's code (they pin behavior; if one fails, the bug is real:
  stop and report it before moving code).
- [ ] **Step 3: Move the code** into the two units, `GpuFrameTarget` keeping the queue, the batches, the canvas and
  `DrawToTheWindow`. Each new file under 500 lines.
- [ ] **Step 4: Run** `-L '^gpu$'`, `RunParityTest` and `FrameParityTest` under Xvfb: all pass, 0 px.
- [ ] **Step 5: Commit** in two: `test(gpu): pin the frame replay's merges, passes and vertex rings` and
  `refactor(gpu): move the pass replay and the render scale out of the frame target`.

### Task 3: Failures inside frames: logged once, retried, fatal when they last

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuFrameFailures.h/.cpp`
- Modify: `GpuFrameTarget.h/.cpp`, `GpuBackend.h/.cpp`, `Client/src/engine/Render/IRenderBackend.h`,
  `Client/src/engine/Render/Gl/GlBackend.h` (returns none), `Client/src/app/Main/SceneRuns.cpp`
- Test: `Client/tests/render_gpu/test_gpu_frame_failures.cpp` (CPU only, a fake `Core::IClock`)

**Interfaces:**
- Produces:
  ```cpp
  // What went wrong in the frames, so that a lost device neither floods the log nor freezes the window.
  class GpuFrameFailures
  {
  public:
      GpuFrameFailures(Core::IClock& clock, Core::Log& log);
      void Failed(std::string_view why);   // A frame that could not be drawn, and why.
      void Drew();                         // A frame that reached the window: the streak ends.
      void Skipped();                      // No swapchain texture (a minimized window): neither.
      [[nodiscard]] std::optional<std::string> Lost() const;  // Set once the streak passes LostAfter.
  };
  ```
  Values: `LostAfter = 5 s` of failed frames with no `Drew` between; a repeated `why` is logged again at most every
  `RepeatInterval = 10 s`, as `"{why} (se repitió {n} veces)"`. `Lost()` is
  `"SDL GPU dejó de dibujar hace {s} s: {first why}. Probá con [Video] Renderer = opengl"`.
- Produces: `[[nodiscard]] virtual std::optional<std::string> IRenderBackend::Failure() const` (OpenGL: always none).
  `RunTheClient`'s stop also checks it; on a failure the client logs it, shows it with `window.ShowErrorMessage` and
  exits with `EXIT_FAILURE`.

- [ ] **Step 1: Write the failing tests**: `LogsEachFailureOnce` (100 `Failed("a")` within 1 s → one error),
  `LogsARepeatAfterTenSeconds` (one more error, with the count), `ALostDeviceStopsAfterFiveSeconds` (failures for
  4.9 s → no `Lost`; 5 s → `Lost` names the first reason and `Renderer = opengl`), `ADrawnFrameEndsTheStreak`,
  `SkippedFramesAreNotFailures` (a minute of `Skipped` → no `Lost`, nothing logged).
- [ ] **Step 2: Run them to see them fail** (`ctest -R GpuFrameFailuresTest`).
- [ ] **Step 3: Implement `GpuFrameFailures`**, and route `DrawToTheWindow`'s four `m_log.Error` calls through it (a
  null swapchain texture with a successful acquire is `Skipped`). A frame without its targets (the drawing area failed)
  is `Failed` and retries the targets on the next frame at the same size, instead of waiting for a new size.
- [ ] **Step 4: Run** `GpuFrameFailuresTest`, `-L '^gpu$'` and `RunParityTest` under Xvfb: all pass.
- [ ] **Step 5: Commit** `feat(gpu): log a failing frame once, retry it, and stop when the device is lost`.

### Task 4: A frame's texture uploads in one submission

Today each `GpuTextureTable::Load` sends its own command buffer with a fence, and a fourth load before the first's
fence signals waits on the GPU: a frame that loads many text textures stalls.

**Files:**
- Modify: `Client/src/engine/Render/Gpu/GpuTextureTable.h/.cpp`, `GpuFrameTarget.cpp` (or `GpuPassReplay.cpp`)
- Test: `Client/tests/render_gpu/test_gpu_texture_table.cpp`, `test_gpu_frame_target.cpp`

**Interfaces:**
- Produces, on `GpuTextureTable`: `[[nodiscard]] Core::Expected<void, std::string> SendPending()` (the copies waiting
  in the current staging buffer go up in one command buffer with one fence; nothing waiting sends nothing) and
  `[[nodiscard]] std::uint64_t Submissions() const` (command buffers sent so far, for the tests and `--stats`).
  `Load` stops sending at its end; a full staging buffer still sends before the next one, as today.

- [ ] **Step 1: Write the failing tests**: `LoadsBetweenFramesGoUpTogether` (20 loads of 4 × 4 textures, then
  `SendPending` → `Submissions()` grew by 1), `SendPendingWithNothingSendsNothing`, and in the frame target
  `ATextureLoadedThisFrameIsDrawnThisFrame` (load a red texture after `BeginFrame`, draw it, `Present`, read back: red).
- [ ] **Step 2: Run them to see them fail.**
- [ ] **Step 3: Implement**: `DrawToTheWindow` and `ReadBack` call `SendPending()` before acquiring their own command
  buffer; its failure is a `Failed` frame (Task 3). `GpuTextureTable::Create` still sends the white pixel at once.
- [ ] **Step 4: Run** `-L '^gpu$'`, `RunParityTest`, `FrameParityTest` under Xvfb, and the crowd workflow on the
  branch: the frame-cost numbers of `--renderer gpu` do not grow.
- [ ] **Step 5: Commit** `perf(gpu): send a frame's texture uploads in one submission`.

### Task 5: `auto` by default (after the gates)

**Files:**
- Modify: `Client/src/app/App/Config.h` (default), `Client/src/app/App/RendererPlan.cpp` (comment),
  `Client/src/app/Main/RenderBackends.cpp` (no "experimental"), `Client/src/engine/Render/Gpu/GpuDevice.cpp` (only for
  decision 5's Vulkan answer), `Client/README.md` (the `--renderer` and `[Video] Renderer` rows),
  `docs/adr/0034-sdl-gpu-backend.md` (a "Default" section: the date, the gates and his numbers)
- Test: `Client/tests/app/test_config.cpp` (or the file that holds the `[Video]` tests), `test_gpu_device.cpp`

**Interfaces:**
- Consumes: Task 1's `OpenTheFirst`; Task 3's `Failure()`.
- Decision 5 on a card: **Direct3D 12 first** (SDL's own order) changes no code; **Vulkan first** makes
  `GpuDriver::Auto` on Windows try `"vulkan"` and then SDL's own choice, in `GpuDevice::Create`, logged as a warning
  when it falls to the second.

- [ ] **Step 1: Write the failing tests**: `TheDefaultIsAuto` (a config without `[Video] Renderer` reads `Auto`),
  `AWrittenOpenGlStays` (`Renderer = opengl` reads `OpenGl`); with the Vulkan answer, `AutoOnWindowsAsksForVulkanFirst`
  (the driver list `GpuDevice` tries, as a pure function `DriversToTry(GpuDriver, Platform)`).
- [ ] **Step 2: Run them to see them fail.**
- [ ] **Step 3: Implement** the default, drop ", experimental" from the `Renderer:` log line, update the README rows
  and ADR 0034.
- [ ] **Step 4: Run** `ConfigTest`, `RendererPlanTest`, `-L '^gpu$'`, and CI's `main` runs (they pass `--renderer`
  explicitly and keep doing so).
- [ ] **Step 5: Commit** `feat(client): draw with SDL GPU by default, OpenGL as the fallback`.

## Left out

The P4 list's "the queue reallocates its lists every frame" (`GpuFrameQueue::Clear` drops each pass's draw list): it
becomes a task only if Task 4's crowd numbers show the queue's allocations.

## After this plan

**Open decision 4, OpenGL's future**, goes on a card once Task 5 has run on his machines for a while: remove OpenGL
(the spec's recommendation, as MuMain) or keep it as the fallback for GPUs older than about 2012. A removal gets its
own plan, whose first task keeps the recorded runs' last OpenGL pictures as goldens (spec § 4).
