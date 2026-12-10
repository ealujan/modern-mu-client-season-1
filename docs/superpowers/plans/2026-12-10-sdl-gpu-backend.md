# The SDL GPU backend that draws (P4 of the engine upgrade)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `Render/Gpu` draws everything OpenGL draws (sprites, models, particles, text, the screen reader) with SDL's
GPU API, `[Video] Renderer = gpu` runs it (logged as experimental), `auto` tries it and falls back to OpenGL, and a
replay test on Linux CI proves both backends give the same pixels.

**Architecture:** the GPU frame target records each flush of `SpriteBatch` and `ModelBatch` into a CPU queue (vertices
in two arenas, draws with their pipeline key, texture and uniforms, adjacent ones merged) and replays the queue at
`Present` in one command buffer: one copy pass through a ring of transfer buffers, then render passes split only where
a 3D pass clears depth. It draws into its own color and depth textures, so the screen reader can download them at any
moment, and blits to the swapchain. Textures live in `std::shared_ptr`s, so a slot replaced mid-frame keeps the old
texture alive for the draws queued before. How a model draw's switches follow from its command moves out of
`GlModelRenderer` into the engine, so both backends read it from one place.

**Tech Stack:** C++20, SDL 3.4.18 (`SDL_gpu.h`), the HLSL programs and `GpuShaderBlobs.h` of P3, Mesa's llvmpipe
(OpenGL) and lavapipe (Vulkan) for the tests, GoogleTest.

**Spec:** [engine upgrade design](../specs/2026-12-08-engine-upgrade-design.md), § 1, § 3 (The frame), § 4 (Parity),
§ Testing, § Milestones (P4). **Base:** P3's stack (PRs #16 to #21, plan
[2026-12-10-sdl-gpu-seam.md](2026-12-10-sdl-gpu-seam.md)); P4's PRs stack on #21. **Evidence:** the throwaway spike,
branch `claude/spike-sdl-gpu`: its `GpuTextureTable`, `GpuPipelines`, `GpuStreamBuffer` and `GpuFrameTarget` drew the
login and Lorencia pixel-identical to OpenGL on Mesa, and are the starting point of Tasks 2, 3 and 5 (they flushed
each batch in a render pass of its own, which § 3 replaces with the queue). P3's final review deferred five items to
P4; they are in Tasks 1, 3, 6 and 7.

## Global Constraints

- The game and the rest of the engine do not change. What changes: `Render/Gpu`, `app/Main`, `Render/IRenderBackend.h`,
  the model draw's switches (Task 4, which `Render/Gl` then reads), tests and CI.
- No SDL GPU type outside `Render/Gpu` (ADR 0034); tests may use SDL directly. `Gpu` links `Engine` and SDL3 only.
- One command buffer per frame; render passes split only at a 3D pass that clears depth; nothing sorted by texture.
  Adjacent draws merge only with the same pipeline, texture (and so sampler), uniforms, viewport and contiguous
  vertices.
- Vertices: a ring of transfer buffers sized to the largest frame seen, copied into growable vertex buffers. No index
  buffer: both batches hand out triangle lists already (sprites in sixes, models in threes).
- Textures: three persistent staging slots of 4 MiB (`4 * 1024 * 1024`), a larger image in bands of rows; rows aligned
  to 256 bytes (Direct3D 12); an OZJ's RGB goes up as RGBA; four samplers (nearest or linear, clamp to edge or repeat)
  created once and shared. A failed load names its slot and the stage that failed, and stops the start: never a clean
  exit (MuMain's #620).
- Pipelines cached by state: the sprite batch's three `BlendMode`s (no depth, no culling); for models, the
  `ModelBlend` (the factors of `GlModelRenderer::SetBlend`) × culling × depth test × depth write, built on first use.
  Depth compares less-or-equal (`GL_LEQUAL`); culling is GL's default (back faces, counter-clockwise front). The alpha
  test and texturing stay uniforms, as on OpenGL. Triangle lists only.
- Counts: the GPU frame target fills `Frame::FrameCounts`; `presentTime` is the swapchain wait plus the submit;
  `gpuTime` and `gpuTimedFrames` stay 0 (SDL's GPU API has no timer queries).
- Settings: `[Video] Renderer` keeps its default `opengl` (P5 moves it to `auto`). `gpu` runs SDL GPU and logs that it
  is experimental; `auto` tries SDL GPU and falls back to OpenGL in a fresh window, and the log says which runs and
  why. `gpu` that cannot open is an error that names the driver and SDL's reason, and the client exits.
- Debug builds create the device with SDL's validation on (P3's `GpuDevice`); a validation message fails the GPU
  tests (Task 1).
- Logs and errors in Spanish; code, comments, commits and PRs in English. One concept per PR, each task on its own
  `claude/...` branch stacked on the previous; only Emanuel merges.
- Builds and tests: `cmake --preset linux-x64-debug`, `cmake --build --preset linux-x64-debug`,
  `ctest --preset linux-x64-debug -R '<regex>'`; the gl and gpu tests under `xvfb-run -a -s '-screen 0 800x600x24'`
  with `MU_CLIENT_REQUIRE_GL=1` / `MU_CLIENT_REQUIRE_GPU=1`. A cloud session cannot run vcpkg: CI on the top PR is the
  final gate, and the controller reads it after each push.
- Not in P4: GPU skinning (its own spec), `auto` by default and OpenGL's future (P5), the CPU-time comparison at the
  crowd (`--stats` on his machine, P5), MSL for macOS.

## Review Focus

1. A texture slot replaced or released after a draw that uses it was queued, before the frame replays (the text cache
   does it mid-frame): the earlier draw shows the old texture, with no crash and no validation message. Pinned in
   Task 5 (`GpuFrameTargetTest.KeepsAReplacedTextureForTheDrawsBeforeIt`).
2. A minimized window or a drawing area of 0 × 0 (no swapchain texture): the frame is dropped without an error and the
   next frames draw again. Pinned in Task 5 (`GpuFrameTargetTest.DropsAFrameWithoutADrawingArea`).
3. A screenshot mid-frame (`Screenshots::AfterTheDraw` flushes, then reads): the picture holds what was drawn so far,
   and the frame goes on drawing onto it. Pinned in Task 5 (`GpuFrameTargetTest.ReadsTheScreenMidFrameAndGoesOn`).
4. `Renderer = auto` where SDL GPU cannot open (no Vulkan, or `GpuDriver = metal` on Linux): the client runs OpenGL in
   a fresh window and says why; `Renderer = gpu` there exits with an error naming the driver. Pinned in Task 7 (CI's
   main runs with `GpuDriver = metal`).
5. A texture larger than one staging slot (2048 × 2048 RGBA is 16 MiB) or a frame with more vertices than the ring
   holds: the texture goes up in bands and the ring grows, with nothing cut. Pinned in Task 2
   (`GpuTextureTableTest.UploadsATextureLargerThanAStagingSlotInBands`) and Task 5
   (`GpuFrameTargetTest.GrowsTheRingForALargerFrame`).

---

### Task 1: A GPU validation message fails the tests

**Files:**
- Modify: `Client/tests/support/GpuTestContext.h`, `.github/workflows/ci.yml` (the "Tests de SDL GPU en Xvfb (Linux)"
  step)
- Test: `Client/tests/render_gpu/test_gpu_messages.cpp`

**Interfaces:**
- Produces: `class Tests::GpuMessages` (in `GpuTestContext.h`): while alive, it takes SDL's log output and keeps the
  messages of `SDL_LOG_CATEGORY_GPU` at `SDL_LOG_PRIORITY_WARN` or above (passing every message on to the output it
  replaced, which it restores when destroyed); `const std::vector<std::string>& Messages() const`. `GpuWindowTest`
  owns one from `SetUp` and, in `TearDown`, fails with the messages if there are any.

- [ ] **Step 1: Write the failing test** `GpuMessagesTest.KeepsTheGpuWarningsAndErrors`: after
  `SDL_LogWarn(SDL_LOG_CATEGORY_GPU, "a")`, `SDL_LogError(SDL_LOG_CATEGORY_GPU, "b")`,
  `SDL_LogInfo(SDL_LOG_CATEGORY_GPU, "c")` and `SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "d")`, `Messages()` is
  `{"a", "b"}`.
- [ ] **Step 2: Run it to see it fail.** Run: `ctest --preset linux-x64-debug -R GpuMessagesTest`. Expected: FAIL to
  compile.
- [ ] **Step 3: Implement `GpuMessages`** and the `GpuWindowTest` check. Vulkan's validation layers print to the test's
  stdout, not through SDL's log: the CI step runs ctest with `--output-log "$RUNNER_TEMP/gpu-tests.log"` and fails
  when that log holds `VUID-` or `Validation Error`, printing the lines.
- [ ] **Step 4: Run the gpu tests.** Run: `MU_CLIENT_REQUIRE_GPU=1 xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -L '^gpu$'`.
  Expected: PASS, with P3's device and shader tests unchanged.
- [ ] **Step 5: Commit** `test(gpu): fail the GPU tests on a validation message`.

### Task 2: The textures on the GPU

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuTextureTable.h`, `GpuTextureTable.cpp`
- Modify: `Client/tests/support/GpuTestContext.h` (a download helper)
- Test: `Client/tests/render_gpu/test_gpu_texture_table.cpp`

**Interfaces:**
- Consumes: `GpuDevice` (P3), `Render::ITextureStore`, `Data::Textures::LoadedTexture`.
- Produces:
  - `class GPU_API GpuTexture`: move-only, owns its `SDL_GPUTexture*` (released on destruction); holds the shared
    sampler its `Sampling` picks; `SDL_GPUTextureSamplerBinding Binding() const`; `std::uint32_t Width() const`,
    `Height() const`.
  - `class GPU_API GpuTextureTable final : public ITextureStore`:
    `static Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> Create(GpuDevice& device)`; `Load` and
    `Release` as `ITextureStore` says; `std::shared_ptr<const GpuTexture> Find(TextureSlot slot) const` (null for an
    empty slot); `const std::shared_ptr<const GpuTexture>& White() const` (one white pixel, what an untextured draw
    binds, since the programs always declare their sampler).
  - In `GpuTestContext.h`: `std::vector<std::uint8_t> DownloadTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture,
    std::uint32_t width, std::uint32_t height)` (RGBA rows, top first).

- [ ] **Step 1: Write the failing tests** (label gpu, the `GpuWindowTest` device):
  `LoadsAndFindsATexture` (a 2 × 2 RGBA in slot 7: `Find` has it and its download is the four pixels);
  `KeepsAReplacedTextureWhileItIsHeld` (hold `Find(7)`, load another texture in slot 7: the held one still downloads
  the old pixels); `ReleasesASlot`; `UploadsATextureLargerThanAStagingSlotInBands` (2048 × 2048 RGBA with a gradient:
  the download equals it); `UploadsAnOzjAsRgba` (a 3 × 2 RGB comes down with alpha 255);
  `SharesFourSamplers` (forty textures with every `Sampling`: their bindings hold at most four distinct samplers);
  `NamesTheSlotOfAFailedLoad` (a texture of a size the device refuses: the error holds `0x7` and the stage).
- [ ] **Step 2: Run them to see them fail.** Run: `MU_CLIENT_REQUIRE_GPU=1 xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -R GpuTextureTableTest`.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** the table from the spike's, with the Global Constraints' staging slots, bands, row
  alignment, OZJ rule and shared samplers. A slot holds `std::shared_ptr<const GpuTexture>`, so a pending copy or a
  queued draw keeps a replaced texture alive (the spike's `m_retired` goes). Sizes follow `Render/Gl/TextureTable` and
  `GlTexture` (read them: `textureWidth`/`textureHeight`, an OZT of zero or negative size).
- [ ] **Step 4: Run the tests.** Expected: PASS, and no validation message.
- [ ] **Step 5: Commit** `feat(gpu): textures on the GPU through shared staging slots and samplers`.

### Task 3: The pipelines

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuPipelines.h`, `GpuPipelines.cpp`
- Modify: `Client/CMakeLists.txt` (`GpuShaderBlobs.h` leaves `Gpu`'s public header set: `list(FILTER gpu_headers
  EXCLUDE REGEX ...)`; P3's final review)
- Test: `Client/tests/render_gpu/test_gpu_pipelines.cpp`

**Interfaces:**
- Consumes: `CreateGpuShader`, `GpuProgram` (P3).
- Produces:
  - `struct ModelPipelineKey { ModelBlend blend; bool cull; bool depthTest; bool depthWrite; }` with `operator==`.
  - `class GPU_API GpuPipelines`: `static Core::Expected<GpuPipelines, std::string> Create(const GpuDevice& device,
    SDL_GPUTextureFormat color, SDL_GPUTextureFormat depth)`; `SDL_GPUGraphicsPipeline* Sprite(BlendMode blend)
    const`; `Core::Expected<SDL_GPUGraphicsPipeline*, std::string> Model(const ModelPipelineKey& key)` (built on first
    use, then the same one); `std::size_t ModelPipelinesBuilt() const`. Move-only; releases its pipelines and shaders.

- [ ] **Step 1: Write the failing tests:** `GpuPipelinesTest.BuildsTheThreeSpritePipelines` (three distinct non-null
  pipelines) and `BuildsEachModelPipelineOnce` (all 64 keys give pipelines; asking again gives the same pointers and
  `ModelPipelinesBuilt()` stays 64).
- [ ] **Step 2: Run them to see them fail.** Run: `... ctest --preset linux-x64-debug -R GpuPipelinesTest` under Xvfb.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** from the spike's, with the Global Constraints' blend table, depth compare and culling; the
  vertex layouts are `SpriteVertex` and `ModelVertex` as the HLSL locations read them.
- [ ] **Step 4: Run the tests.** Expected: PASS, and no validation message.
- [ ] **Step 5: Commit** `feat(gpu): the sprite and model pipelines, cached by state`.

### Task 4: The frame queue

**Files:**
- Create: `Client/src/engine/Render/ModelDrawSwitches.h`, `ModelDrawSwitches.cpp`,
  `Client/src/engine/Render/Gpu/GpuFrameQueue.h`, `GpuFrameQueue.cpp`
- Modify: `Client/src/engine/Render/Gl/GlModelRenderer.cpp` (reads the switches from `SwitchesOf`)
- Test: `Client/tests/render/test_model_draw_switches.cpp`, `Client/tests/render_gpu/test_gpu_frame_queue.cpp`

**Interfaces:**
- Consumes: `GpuTexture` (Task 2), `ModelPipelineKey` (Task 3).
- Produces:
  - `struct Render::ModelDrawSwitches { bool cull; bool depthTest; bool depthWrite; bool alphaTest; bool texture2d;
    bool textureAdd; }` and `ModelDrawSwitches Render::SwitchesOf(const ModelDrawCommand& command)`: what a `Draw`
    command sets, with `ModelBlend`'s legacy profile where the state leaves an axis unset (culling for Opaque and
    Shadow, depth write for Opaque and Alpha, the alpha test for Alpha, texturing on). A `Draw` sets every switch, so
    the partial operations before it never reach a draw. `GlModelRenderer` draws exactly as before.
  - `using GpuTextureLookup = std::function<std::shared_ptr<const GpuTexture>(TextureSlot)>` (null: the slot is
    empty; the frame target's lookup warns once per slot).
  - `class GPU_API GpuFrameQueue` (no SDL calls): `void Clear()`; `void AddSprites(const SpriteBatch& batch, const
    GpuTextureLookup& lookup)` (a range whose slot is empty is skipped, as `GlSpriteRenderer` does); `void
    AddModels(const ModelBatch& batch, const GpuTextureLookup& lookup)` (a draw whose slot is empty draws untextured,
    Q-C29; a pass that `InitializesMaterial()` and `clearDepth` starts a new `GpuQueuedPass`); `std::span<const
    GpuQueuedPass> Passes() const`; `std::span<const std::byte> SpriteVertexBytes() const`, `ModelVertexBytes() const`;
    `std::size_t DrawCount() const`.
  - `struct GpuQueuedDraw`: sprite or model; the `BlendMode` or `ModelPipelineKey`; the texture
    (`std::shared_ptr<const GpuTexture>`, null for the white one); the uniforms the GL programs set (sprite:
    projection, textured, alpha test; model: view-projection of its coordinate space, eye depth axis and offset,
    textured, alpha test, texture add, the fog); the viewport; first vertex and count in its arena.
    `struct GpuQueuedPass { bool clearDepth; std::vector<GpuQueuedDraw> draws; }`.

- [ ] **Step 1: Write the failing tests.** `ModelDrawSwitchesTest.FollowsEachBlendsLegacyProfile` (the eight blends,
  every axis unset: the table above) and `TakesTheStatesOwnAxes` (each set axis wins). `GpuFrameQueueTest` (CPU only,
  textures made with null SDL handles): `MergesAdjacentDrawsWithTheSameState` (two sprite ranges, same state,
  contiguous: one draw of both counts), `KeepsDrawsWithAnotherTextureApart`, `NeverReorders` (textures A, B, A: three
  draws in that order), `StartsAPassAtADepthClear`, `SkipsASpriteRangeWithoutItsTexture`,
  `DrawsAModelWithoutItsTextureUntextured`, `HoldsEachDrawsTexture` (the queued draw shares the texture:
  `use_count()` grows) and `ClearEmptiesIt`.
- [ ] **Step 2: Run them to see them fail.** Run: `ctest --preset linux-x64-debug -R 'ModelDrawSwitchesTest|GpuFrameQueueTest'`.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** `SwitchesOf`, then `GlModelRenderer::SetDrawState` and the per-draw alpha test and texture
  env read it; then the queue (the uniforms as `GlSpriteRenderer` and `GlModelRenderer::SetViewProjection` compute
  them, so both backends start from the same numbers).
- [ ] **Step 4: Run the tests and the GL ones.** Expected: PASS, and `-L '^gl$'` under Xvfb unchanged
  (`GlModelRendererTest` pins that OpenGL draws as before).
- [ ] **Step 5: Commit** `feat(gpu): queue a frame's draws, merging only adjacent equal ones`.

### Task 5: The frame target and the screen reader

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuVertexRing.h`, `.cpp`, `GpuFrameTarget.h`, `.cpp`, `GpuScreenReader.h`,
  `.cpp`
- Test: `Client/tests/render_gpu/test_gpu_frame_target.cpp`

**Interfaces:**
- Consumes: Tasks 2 to 4.
- Produces:
  - `class GpuVertexRing`: a ring of three transfer buffers, each sized to the largest frame seen, copied into a
    growable vertex buffer; `Core::Expected<SDL_GPUBufferBinding, std::string> Upload(SDL_GPUCopyPass* pass,
    std::span<const std::byte> bytes)`.
  - `class GPU_API GpuFrameTarget final : public Frame::IFrameTarget`: `static
    Core::Expected<std::unique_ptr<GpuFrameTarget>, std::string> Create(GpuDevice& device, GpuTextureTable& textures,
    Frame::RasterizerFactory fonts, std::function<Core::PixelSize()> screen, Core::IClock& clock, Core::Log& log)`;
    `SetBackground`, `BeginFrame`, `Present`, `Discard` as `IFrameTarget` says; `const Text::ITextMeasure&
    TextMeasure() const`; `Frame::FrameCounts TakeCounts()`; `Core::Expected<std::vector<std::uint8_t>, std::string>
    ReadBack(Core::PixelSize screen)` (replays what is queued, submits, waits and downloads; RGB rows from the bottom
    one, without padding, as `IScreenReader` says).
  - `class GPU_API GpuScreenReader final : public Frame::IScreenReader`: `explicit GpuScreenReader(GpuFrameTarget&
    frame, Core::Log& log)`; `ReadTheScreen` is `ReadBack`, or empty after logging its error (and empty for a 0 size,
    like `GlScreenReader`).

- [ ] **Step 1: Write the failing tests** (the expected pixels are `GlFrameTargetTest`'s for the same draws: read it
  and mirror its cases): `ClearsToTheBackground`, `DrawsASpriteInEachBlend`, `DrawsModelsWithDepth`,
  `ClearsDepthBetweenPasses`, `DiscardDrawsNothing`, `ReadsTheScreenMidFrameAndGoesOn` (flush, read: the first quad;
  draw a second one, present, read: both), `KeepsAReplacedTextureForTheDrawsBeforeIt` (a quad with slot 7, then slot
  7 replaced, then a quad with the new one: each shows its own), `DropsAFrameWithoutADrawingArea` (a 0 × 0 screen:
  `Present` gives no error and the next frame at 64 × 64 draws), `FollowsTheDrawingArea` (64 × 64, then 96 × 48),
  `GrowsTheRingForALargerFrame` (a frame with ten times the vertices of the first draws all of them),
  `WarnsOnceForAMissingSlot` and `CountsTheFrame` (frames, flushes, vertices, merged draws, `presentTime` above 0,
  `gpuTime` 0). Every test ends with no validation message (Task 1).
- [ ] **Step 2: Run them to see them fail.** Run: `... ctest --preset linux-x64-debug -R GpuFrameTargetTest` under
  Xvfb. Expected: FAIL to compile.
- [ ] **Step 3: Implement.** The frame draws into its own color texture (`SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM`) and
  depth texture (D24 where the device supports it as a depth target, else D32 float), made again when the drawing
  area changes. Flushes add to the queue; `Present` replays it as the Architecture says (the frame's first pass clears
  color to the background and depth to 1), takes the swapchain texture, blits, submits and clears the queue;
  `Discard` clears the queue and presents nothing. `ReadBack` replays and submits what is queued so far, then the frame
  goes on loading what it drew. A frame without a swapchain texture (minimized) submits without the blit.
- [ ] **Step 4: Run the tests.** Expected: PASS.
- [ ] **Step 5: Commit** `feat(gpu): the frame target, replayed in one command buffer, and its screen reader`.

### Task 6: The GPU backend

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuBackend.h`, `GpuBackend.cpp`
- Modify: `Client/src/engine/Render/IRenderBackend.h` (`VSyncError` becomes `VSyncNote`; P3's final review),
  `Render/Gl/GlBackend.h` and `.cpp`, `Client/src/app/Main/RenderBackends.cpp` (the rename)
- Test: `Client/tests/render_gpu/test_gpu_backend.cpp`, `Client/tests/render_gl/test_gl_backend.cpp` (the rename)

**Interfaces:**
- Consumes: Tasks 2 to 5, `GpuDevice`, `GpuDeviceOptions` (P3).
- Produces:
  - `IRenderBackend::VSyncNote() const -> const std::string&`: why `VSync()` is not what was asked for; empty if it is.
  - `class GPU_API GpuBackend final : public IRenderBackend`: `static Core::Expected<std::unique_ptr<GpuBackend>,
    std::string> Create(SDL_Window* window, const GpuDeviceOptions& options, std::function<Core::PixelSize()>
    pixelSize, Core::IClock& clock, Core::Log& log)`. `Describe()` gives `SDL GPU: <driver>` and, where SDL names it
    (`SDL_GetGPUDeviceProperties`, `SDL_PROP_GPU_DEVICE_NAME_STRING`), `GPU: <device name>`; `VSync`/`VSyncNote` from
    the device; `Resize` does nothing (the frame follows `pixelSize`); `PresentColor` clears the swapchain and
    presents; `Textures`, `ScreenReader`, `OpenFrames` (once) and `TakeCounts` from Tasks 2 and 5.

- [ ] **Step 1: Write the failing tests:** `GpuBackendTest.DescribesTheDriver` (the first line is `SDL GPU: vulkan`),
  `OpensTheFramesOnce`, `PresentsAColor` and `ReadsWhatTheFrameDrew` (a frame cleared to a background, read through
  `ScreenReader()`); `GlBackendTest` reads `VSyncNote`.
- [ ] **Step 2: Run them to see them fail.** Expected: FAIL to compile.
- [ ] **Step 3: Implement** the backend and the rename.
- [ ] **Step 4: Run the gpu and gl tests.** Expected: PASS.
- [ ] **Step 5: Commit** `feat(gpu): the SDL GPU render backend`.

### Task 7: `Renderer = gpu` and `auto` in the client

**Files:**
- Modify: `Client/src/app/App/RendererPlan.h` and `.cpp`, `Client/src/app/Main/RenderBackends.h` and `.cpp`,
  `Client/src/app/Main/Window.h` and `.cpp`, `Client/src/app/main.cpp`, `.github/workflows/ci.yml`
- Test: `Client/tests/app/test_renderer_plan.cpp`

**Interfaces:**
- Consumes: `GpuBackend` (Task 6), `GlBackend`, `WindowGraphics` (P3).
- Produces:
  - `App::RendererPlan PlanTheRenderer(Render::RendererKind asked)`: `{ std::vector<Render::RendererKind> tries; }`:
    `opengl` → `{OpenGl}`, `gpu` → `{Gpu}`, `auto` → `{Gpu, OpenGl}`. P3's note goes.
  - `struct Main::Graphics { std::unique_ptr<GameWindow> window; std::unique_ptr<Render::IRenderBackend> backend; }`
    (the backend is declared after the window, so it closes first) and `std::optional<Graphics>
    Main::OpenGraphics(const App::ClientConfig& config, Core::IClock& clock, Core::Log& log)`: for each kind the plan
    tries, it opens the window with that kind's graphics (`None` for SDL GPU) and its backend; a failure that leaves
    another kind to try logs a warning with the reason, closes the window and goes on; the last failure is an error.
    It logs `Info` `"Renderer: SDL GPU (<driver>), experimental"` or `"Renderer: OpenGL"`, and the VSync warning from
    `VSyncNote`. It prints `MuRet Client` and the `Describe` lines (P3's `OpenAndDescribe` leaves `main.cpp`).

- [ ] **Step 1: Write the failing tests:** `RendererPlanTest.OpenGlTriesOnlyOpenGl`, `GpuTriesOnlyTheGpu`,
  `AutoTriesTheGpuThenOpenGl`.
- [ ] **Step 2: Run them to see them fail.** Run: `ctest --preset linux-x64-debug -R RendererPlanTest`. Expected: FAIL
  to compile.
- [ ] **Step 3: Implement** the plan, `OpenGraphics` and `main.cpp`'s call.
- [ ] **Step 4: CI.** In the Linux build job, after the CL0.3 window: `main --renderer gpu --frames 60` in three
  pacings (VSync on; `--vsync off`; `--vsync off --max-fps 60`), each printing `SDL GPU: vulkan`;
  `main --renderer auto --frames 60` printing `SDL GPU: vulkan`; with a config of `GpuDriver = metal`,
  `--renderer auto` prints `GL_RENDERER:` and exits 0, and `--renderer gpu` exits non-zero with `metal` in its error;
  and the "Main with the data folder" step runs again with `--renderer gpu` and greps `^frames: 300,`.
- [ ] **Step 5: Run the tests** (the app ones build on CI only: syntax-check them here). Expected: PASS.
- [ ] **Step 6: Commit** `feat(app): run SDL GPU with Renderer = gpu, and try it first with auto`.

### Task 8: The parity test on synthetic frames

**Files:**
- Create: `Client/tests/render_parity/CMakeLists.txt`, `Client/tests/support/ParityPictures.h`, `.cpp`
- Modify: `Client/tests/CMakeLists.txt` (the folder)
- Test: `Client/tests/render_parity/test_frame_parity.cpp`

**Interfaces:**
- Produces:
  - `struct Tests::PictureDifference { std::size_t differingPixels = 0; int largestChannelDifference = 0; }` and
    `PictureDifference Tests::ComparePictures(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b)`.
  - `class Tests::ParityTargets`: a GL window (llvmpipe) with `GlBackend` and a window without graphics with
    `GpuBackend` (lavapipe), both of one size; `Load` puts the same textures in both stores; `Draw(std::function<void
    (Frame::SceneCanvas&)> frame)` draws the same frame through both and returns both screens read back. When
    `MU_PARITY_OUTPUT` names a folder, a difference writes both pictures there as PNG.
  - `inline constexpr Tests::PictureDifference ParityTolerance{}`: zero, the spike's measurement on Mesa (Task 9
    writes it in ADR 0034).

- [ ] **Step 1: Write the failing tests** (label gpu, `TIMEOUT 120`; links `OpenGL Gpu Platform`):
  `ComparePicturesTest.CountsTheDifferingPixels`, and `FrameParityTest.SpritesInEveryBlend`,
  `ModelsInEveryBlendAndSwitch` (the eight blends × culling × depth test × depth write), `FogAndTextureAdd`,
  `DepthClearsBetweenPasses`, `Particles` (through `ModelBatchParticleBackend`), `Text` (`SceneText` with
  `TinyTrueTypeFont`): each `ComparePictures` is within `ParityTolerance`.
- [ ] **Step 2: Run them to see them fail.** Run: `MU_CLIENT_REQUIRE_GL=1 MU_CLIENT_REQUIRE_GPU=1 xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -R 'ComparePicturesTest|FrameParityTest'`.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** the helpers. A difference is a backend bug: fix it in `Render/Gpu`, never by loosening
  the tolerance; if Mesa itself differs (the same draw, the two rasterizers), stop and report the measurement.
- [ ] **Step 4: Run the tests.** Expected: PASS.
- [ ] **Step 5: Commit** `test(gpu): OpenGL and SDL GPU draw the same pixels`.

### Task 9: The parity of recorded runs, and the ADR

**Files:**
- Create: `Client/tests/support/ScriptedClientRun.h`, `.cpp` (the run of
  `tests/characterization/test_characterization.cpp`, moved), `Client/tests/render_parity/test_run_parity.cpp`
- Modify: `Client/tests/characterization/test_characterization.cpp` (uses the run),
  `Client/tests/render_parity/CMakeLists.txt` (the run test also links `ClientLib` and `Game`),
  `docs/adr/0034-sdl-gpu-backend.md`
- Test: `test_run_parity.cpp`; `test_characterization` with its goldens unchanged

**Interfaces:**
- Consumes: `ParityTargets` (Task 8).
- Produces: `class Tests::ScriptedClientRun`: runs a `scenes/<Name>.tsv` through `App::GameClient` frame by frame, as
  the behavior golden does, with the frame target, texture store, screen reader and screen size given to it, and a
  callback after each frame's draw.

- [ ] **Step 1: Move the run** out of `test_characterization.cpp` without changing what it does. Run:
  `ctest --preset linux-x64-debug -R CharacterizationTest`. Expected: PASS with every golden unchanged.
- [ ] **Step 2: Write the failing tests:** `RunParityTest.LoginToLorencia` (a frame of the login, one of the character
  selection and one in Lorencia), `WalkAndFight` (the frame with the most living actors: the crowd),
  `InventoryShopAndChat` (a frame with the inventory and the shop open) and `LoginToLorenciaAt1920x1080` (the frames
  before the scene's first mouse event, since its positions are the 640 × 480 screen's). Each runs the scene twice
  with the same clock and seed, once per backend, and compares the chosen frames within `ParityTolerance`. The frame
  numbers come from `MU_CHARACTERIZATION_TRACE=1`, written beside each test.
- [ ] **Step 3: Run them to see them fail**, then make them pass (a difference is a backend bug, as in Task 8).
- [ ] **Step 4: ADR 0034:** the frame (the queue, one command buffer, passes split at depth clears, merging), textures
  kept alive by the draws that use them, `gpu` as experimental, and the parity tolerance with its measurement.
- [ ] **Step 5: Commit** `test(gpu): the recorded runs draw the same on OpenGL and SDL GPU`.
