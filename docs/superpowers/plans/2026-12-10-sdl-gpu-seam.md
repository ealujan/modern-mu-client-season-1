# The SDL GPU seam (P3 of the engine upgrade)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** everything the GPU backend needs before it draws: a window that can open without OpenGL, a backend
interface that takes OpenGL out of `app/`, the `[Video] Renderer` and `GpuDriver` settings, the `Gpu` library with its
device, and the shaders with their build step. OpenGL stays the only backend that draws (P4 adds the GPU one).

**Architecture:** `Platform/Sdl/Window` opens with OpenGL (today) or with no graphics of its own, for a GPU device to
claim. `app/` talks to one `Render::IRenderBackend`; `Render::Gl::GlBackend` implements it with what `app/Main` does
with GL today (the version lines, the viewport, the test scene's clear, the frame target, the swap's time). The `Gpu`
library holds SDL's GPU device and the shaders, compiled from HLSL by DXC and committed as byte arrays. § 1's raw
texture names already left the batch (PR #8), so nothing here touches the game.

**Tech Stack:** C++20, SDL 3.4.18 (`SDL_gpu.h`, the `vulkan` feature of vcpkg's `sdl3`), DXC 1.9.2602 (vcpkg's
`directx-dxc`, a host tool behind a manifest feature), Mesa's lavapipe for the tests, GoogleTest, Python 3 for the
shader script.

**Spec:** [engine upgrade design](../specs/2026-12-08-engine-upgrade-design.md), § 1 (Two backends behind the seam),
§ 2 (Shaders), § Testing, § Milestones (P3) and § Open decisions 4 and 5. **Evidence:** the throwaway spike, branch
`claude/spike-sdl-gpu` (never merged): its `Render/Gpu`, its HLSL, `Client/tools/shaders/compile_gpu_shaders.py` and
its `gpu-spike.yml` are the starting point of Tasks 1, 4 and 5; its environment hooks (`MURET_RENDERER`,
`MURET_GPU_DRIVER`, `MURET_GPU_DEBUG`, `MURET_SPIKE_AUTOENTER`) do not come to `main`.

## Global Constraints

- P3 draws nothing new: OpenGL is the only working backend. `gpu` and `auto` run OpenGL, and the log says so in one
  Info line, until P4.
- `[Video] Renderer = opengl | gpu | auto`, default `opengl`, and `--renderer MODE`.
  `[Video] GpuDriver = auto | vulkan | direct3d12 | metal`, default `auto`; the names are SDL's driver names
  (`SDL_HINT_GPU_DRIVER`); `auto` passes none and SDL picks. Both values are case-insensitive, like the other
  `[Video]` values.
- Which driver `auto` asks for first on Windows is Open decision 5: it waits for Emanuel's numbers from the spike's
  Windows build and lands with P5, not here.
- No SDL GPU type outside `Render/Gpu` (the `Gpu` library, ADR 0034). `Platform` gives out only the `SDL_Window*`.
- Presenting on the GPU: VSync `on` is `SDL_GPU_PRESENTMODE_VSYNC`; `off` is `MAILBOX` where the driver has it, else
  `IMMEDIATE`, else `VSYNC`; `adaptive` has no twin and becomes `VSYNC` with a note for the log.
- Debug builds create the GPU device with SDL's validation on; release builds without it.
- Shaders: HLSL, compiled with DXC to SPIR-V (`-spirv -fspv-target-env=vulkan1.0`) and to DXIL (shader model 6.0), both
  committed as byte arrays; an ordinary build needs no shader tool. Our call from the spike: DXC writes the SPIR-V too,
  not glslang (§ 2 named it), because glslang compiles `Texture2D` and `SamplerState` as two bindings and SDL GPU's
  Vulkan reads one combined image sampler (`[[vk::combinedImageSampler]]` in DXC). ADR 0034 records it.
- Logs and errors in Spanish, like the rest of the client's; code, comments, commits and PRs in English.
- One concept per PR, each task on its own `claude/...` branch stacked on the previous; only Emanuel merges.
- Builds and tests: `cmake --preset linux-x64-debug`, `cmake --build --preset linux-x64-debug`,
  `ctest --preset linux-x64-debug -R '<regex>'`; the gl and gpu tests under
  `xvfb-run -a -s '-screen 0 800x600x24'`. A cloud session cannot run vcpkg: push and read the CI job instead.

## Review Focus

1. `[Video] Renderer = gpu` (or `GPU`) on a build where the GPU backend does not draw yet: the client runs OpenGL and
   says why, never a black window or an exit. Pinned in Task 3 (`RendererPlanTest.RunsOpenGlUntilTheGpuBackendDraws`).
2. A window opened without OpenGL that something still asks to swap or for its GL functions: no crash; `Swap` does
   nothing and `Gl()` is null. Pinned in Task 1 (`WindowTest.OpensWithoutOpenGl`) and Task 2
   (`GlBackendTest.RefusesAWindowWithoutOpenGl`).
3. A machine with no Vulkan, or a `GpuDriver` the platform lacks (`metal` on Linux): the device's error names the
   driver asked for and SDL's reason. Pinned in Task 4 (`GpuDeviceTest.AnUnavailableDriverNamesIt`).
4. The scripts and CI steps that grep the start lines (`GL_RENDERER`) and `--stats`: OpenGL prints the same lines
   through the backend. Pinned in Task 2 (`GlBackendTest.DescribesTheContext`) and by CI's "Main with the data folder"
   step, which still greps `^frames: 300,`.
5. A committed shader blob older than its HLSL: CI fails. Pinned in Task 5 (the `check_gpu_shaders` target in the
   Linux Debug job).

---

### Task 1: A window without OpenGL

**Files:**
- Modify: `Client/src/engine/Platform/Sdl/Window.h`, `Client/src/engine/Platform/Sdl/Window.cpp`
- Test: `Client/tests/platform/test_window.cpp`

**Interfaces:**
- Produces, in `Platform/Sdl/Window.h`:
  - `enum class WindowGraphics : std::uint8_t { OpenGl, None };` and `WindowOptions::graphics` (default `OpenGl`).
    `None`: the window has no graphics of its own (no `SDL_WINDOW_OPENGL`, no context, no GL functions); a GPU device
    claims it.
  - `[[nodiscard]] const GlFunctions* Gl() const;` (was a reference): null without OpenGL.
  - `[[nodiscard]] SDL_Window* Handle() const;` for the GPU device to claim.
  - `Swap()` does nothing without OpenGL; `VSync()` reports the mode asked for, with an empty `VSyncError()`.

- [ ] **Step 1: Write the failing test** `WindowTest.OpensWithoutOpenGl`: `Window::Create(sdl, {.graphics =
  WindowGraphics::None})` succeeds; `Gl() == nullptr`; `Handle() != nullptr`; `PixelSize()` is 640 × 480; `Swap()`
  returns. It runs in `WindowTest`, whose `SetUp` has SDL up, and opens this second window itself.
- [ ] **Step 2: Run it to see it fail.** Run: `xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -R WindowTest`.
  Expected: FAIL to compile (`graphics` is not a member).
- [ ] **Step 3: Implement.** `Create` sets the GL attributes, creates the context, loads GL and applies the swap
  interval only for `OpenGl` (the spike's `Window.cpp` is the shape). Every caller of `Gl()` dereferences the pointer
  for now (`*window.Gl()`); Task 2 moves them behind the backend.
- [ ] **Step 4: Run the platform and render_gl tests.** Expected: PASS.
- [ ] **Step 5: Commit** `feat(platform): a window that opens without OpenGL` and open the PR.

### Task 2: The render backend seam

**Files:**
- Create: `Client/src/engine/Render/IRenderBackend.h`, `Client/src/engine/Render/Frame/FrameCounts.h`,
  `Client/src/engine/Render/Gl/GlBackend.h`, `Client/src/engine/Render/Gl/GlBackend.cpp`,
  `Client/src/app/Main/RenderBackends.h`, `Client/src/app/Main/RenderBackends.cpp`
- Modify: `Client/src/engine/Render/Gl/GlFrameTarget.h` and `.cpp` (`GlFrameCounts` becomes `Frame::FrameCounts`),
  `Client/src/app/Main/Window.h` and `.cpp`, `WindowLoop.h` and `.cpp`, `SceneRuns.h` and `.cpp`,
  `Client/src/app/main.cpp`
- Test: `Client/tests/render_gl/test_gl_backend.cpp`, `Client/tests/render_gl/test_gl_frame_target.cpp` (the
  type's name)

**Interfaces:**
- Consumes: `WindowGraphics`, `Window::Gl()` as a pointer (Task 1).
- Produces:
  - `Render::Frame::FrameCounts`: `GlFrameCounts`'s fields, plus `Core::Duration presentTime{}` (the time spent
    presenting: the swap on OpenGL). `DrawCostMeter` reads its swap share from it, and its `AddSwap` goes.
  - `Render::FrameDevices { Frame::IFrameTarget& frame; const Text::ITextMeasure& textMeasure; }`
  - `class Render::IRenderBackend` (in `Render/IRenderBackend.h`), pure virtual:
    `std::vector<std::string> Describe() const` (the start lines: on OpenGL `GL_VERSION:  …` and `GL_RENDERER: …`,
    spelled as today); `Platform::VSyncMode VSync() const` and `const std::string& VSyncError() const` (what stuck);
    `void Resize(Core::PixelSize size)` (the drawing area follows the window); `void PresentColor(const glm::vec3&
    color)` (the test scene: clear to a color and present); `ITextureStore& Textures()`;
    `Frame::IScreenReader& ScreenReader()`; `Core::Expected<FrameDevices, std::string>
    OpenFrames(Frame::RasterizerFactory fonts)` (creates the frame target once; a second call returns the same
    devices); `Frame::FrameCounts TakeCounts()`.
  - `class Render::Gl::GlBackend final : public IRenderBackend` with
    `static Core::Expected<std::unique_ptr<GlBackend>, std::string> Create(Platform::Sdl::Window& window,
    Core::IClock& clock, Core::Log& log)`; it fails, naming it, for a window without OpenGL. It owns the
    `TextureTable`, the `GlFrameTarget` and the `GlScreenReader`, and times each swap with `clock`.
  - In `app/Main/RenderBackends.h`: `std::unique_ptr<Render::IRenderBackend> OpenRenderBackend(const App::ClientConfig&
    config, Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log)`: null after logging the error. It
    logs the VSync warning that `OpenWindow` logs today ("se pidió … y quedó …").
  - `RunScenes` and `RunTheTestScene` take `Render::IRenderBackend&` in place of reading GL from the window;
    `RunWindowLoop` takes it too and calls `Resize`; `LoopMaxFps(const App::ClientConfig&, Platform::VSyncMode,
    Core::Log&)`.

- [ ] **Step 1: Write the failing tests** in `test_gl_backend.cpp` (label gl, the render_gl fixture's window):
  `GlBackendTest.DescribesTheContext` (two lines, starting `"GL_VERSION:  "` and `"GL_RENDERER: "`),
  `GlBackendTest.FollowsThePixelSize` (`Resize({320, 200})`, then `glGetIntegerv(GL_VIEWPORT)` is `{0, 0, 320, 200}`),
  `GlBackendTest.RefusesAWindowWithoutOpenGl` (`Create` on a `WindowGraphics::None` window is an error),
  `GlBackendTest.OpensTheFramesOnce` (two `OpenFrames` give the same `&frame`).
- [ ] **Step 2: Run them to see them fail.** Run: `xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -R 'GlBackendTest|GlFrameTargetTest'`.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** the interfaces above, moving the code from `app/Main` without changing what it does:
  `PrintGlInfo`'s lines come from `Describe()` (main.cpp still prints `MuRet Client` first), `SetViewport` becomes
  `Resize`, `Present`'s clear becomes `PresentColor`, `RunScenes`' table, frame target and screen reader come from the
  backend, and `DrawCostMeter::Print` takes `Frame::FrameCounts`.
- [ ] **Step 4: Check that app/ no longer calls GL.**
  Run: `grep -rn 'GlLoader\|Render/Gl/\|GlFunctions' Client/src/app`.
  Expected: only `Main/RenderBackends.cpp`.
- [ ] **Step 5: Run the tests and the window.** Expected: the gl tests PASS, and
  `xvfb-run -a -s '-screen 0 800x600x24' build/linux-x64-debug/bin/main --frames 60 --stats` prints `GL_RENDERER:` and
  `frames: 60,` as before.
- [ ] **Step 6: Commit** `refactor(app): draw through a render backend, with OpenGL behind it` and open the PR.

### Task 3: The Renderer and GpuDriver settings

**Files:**
- Create: `Client/src/engine/Render/RendererChoice.h`, `Client/src/engine/Render/RendererChoice.cpp`,
  `Client/src/app/App/RendererPlan.h`, `Client/src/app/App/RendererPlan.cpp`
- Modify: `Client/src/app/App/Config.h` and `.cpp` (the keys and their documentation block), `CommandLine.h` and
  `.cpp`, `CommandLineValues.h` and `.cpp`,
  `Client/src/app/Main/RenderBackends.cpp`
- Test: `Client/tests/render/test_renderer_choice.cpp`, `Client/tests/app/test_config.cpp`,
  `Client/tests/app/test_command_line.cpp`, `Client/tests/app/test_renderer_plan.cpp`

**Interfaces:**
- Consumes: `OpenRenderBackend` (Task 2), `WindowGraphics` (Task 1).
- Produces:
  - In `Render/RendererChoice.h`: `enum class RendererKind : std::uint8_t { OpenGl, Gpu, Auto };`,
    `enum class GpuDriver : std::uint8_t { Auto, Vulkan, Direct3D12, Metal };`,
    `std::optional<RendererKind> ParseRendererKind(std::string_view)` (`opengl`, `gpu`, `auto`),
    `std::optional<GpuDriver> ParseGpuDriver(std::string_view)` (`auto`, `vulkan`, `direct3d12`, `metal`), both
    case-insensitive; `std::string_view RendererKindName(RendererKind)`; `std::string_view GpuDriverName(GpuDriver)`
    (SDL's name; empty for `Auto`).
  - `ClientConfig::renderer` (default `OpenGl`) and `ClientConfig::gpuDriver` (default `Auto`);
    `CommandLine::renderer`, read from `--renderer MODE`, which overrides the config in `Resolve` (step 3).
  - In `App/RendererPlan.h`: `struct RendererPlan { Render::RendererKind runs; std::string note; };` and
    `RendererPlan PlanTheRenderer(Render::RendererKind asked)`: `runs` is `OpenGl` for every value until P4; `note` is
    empty for `opengl` and, for `gpu` and `auto`, says in Spanish that SDL GPU does not draw yet and OpenGL runs.
  - `OpenRenderBackend` logs a non-empty note at Info. The window keeps `WindowGraphics::OpenGl`, since the plan runs
    OpenGL; P4 opens it with `None` when the plan runs `Gpu`.

- [ ] **Step 1: Write the failing tests:** `RendererChoiceTest.ParsesEveryName` (each name in any case; `"vulkan"`
  is not a renderer and `"d3d12"` is not a driver), `RendererChoiceTest.DriverNamesAreSdlNames`
  (`"vulkan"`, `"direct3d12"`, `"metal"`, and `""` for `Auto`), `ConfigTest.ReadsTheRendererAndDriver`
  (`Renderer = GPU`, `GpuDriver = Direct3D12`), `ConfigTest.DefaultsToOpenGl`, `ConfigTest.RejectsAnUnknownRenderer`
  (the error names the line and the value), `CommandLineTest.ReadsTheRenderer` (`--renderer auto`, and it overrides
  the config's `opengl` in `Resolve`), `RendererPlanTest.RunsOpenGlUntilTheGpuBackendDraws` (`Gpu` and `Auto` run
  `OpenGl` with a note; `OpenGl` runs `OpenGl` without one).
- [ ] **Step 2: Run them to see them fail.** Run: `ctest --preset linux-x64-debug -R 'RendererChoiceTest|ConfigTest|CommandLineTest|RendererPlanTest'`.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** the interfaces above; the config's documentation block gains the two keys after `VSync`.
- [ ] **Step 4: Run the tests and the app suites.** Expected: PASS.
- [ ] **Step 5: Commit** `feat(config): choose the renderer and the GPU driver` and open the PR.

### Task 4: The Gpu library and its device

**Files:**
- Create: `Client/src/engine/Render/Gpu/GpuDevice.h`, `Client/src/engine/Render/Gpu/GpuDevice.cpp`,
  `Client/src/engine/Render/Gpu/PresentMode.h`, `Client/src/engine/Render/Gpu/PresentMode.cpp`,
  `Client/tests/render_gpu/CMakeLists.txt`, `Client/tests/support/GpuTestContext.h`,
  `docs/adr/0034-sdl-gpu-backend.md`
- Modify: `vcpkg.json` (`sdl3` gains its `vulkan` feature), `Client/CMakeLists.txt` (`Render/Gpu` joins
  `backend_folders`; `mu_add_library(Gpu … LINK Engine SDL3::Headers)` with SDL3 linked privately; `Main` links
  `Gpu`), `Client/tests/CMakeLists.txt`, `Client/modules.tsv` (a row `engine/Render/Gpu`, layer 5, "SDL3's GPU API:
  the GPU backend of Render; the library Gpu (ADR 0034)"), `docs/adr/README.md`,
  `docs/adr/0028-shared-library-modules.md` (a line pointing to 0034's amendment), `.github/workflows/ci.yml`
- Test: `Client/tests/render_gpu/test_present_mode.cpp`, `Client/tests/render_gpu/test_gpu_device.cpp`

**Interfaces:**
- Consumes: `Window::Handle()` and `WindowGraphics::None` (Task 1), `Render::GpuDriver` and `GpuDriverName` (Task 3).
- Produces:
  - In `PresentMode.h`: `struct PresentModeSupport { bool mailbox = false; bool immediate = false; };`,
    `struct PresentModeChoice { SDL_GPUPresentMode mode; std::string note; };` and
    `PresentModeChoice PresentModeFor(Platform::VSyncMode vsync, PresentModeSupport support)`, by the Global
    Constraints' rule; the note is empty unless the mode is not what was asked.
  - In `GpuDevice.h`: `struct GpuDeviceOptions { Render::GpuDriver driver = Render::GpuDriver::Auto; bool validation =
    GpuValidationByDefault; Platform::VSyncMode vsync = Platform::VSyncMode::On; };` with
    `inline constexpr bool GpuValidationByDefault` true in builds without `NDEBUG`; `class GPU_API GpuDevice` with
    `static Core::Expected<std::unique_ptr<GpuDevice>, std::string> Create(SDL_Window* window, const GpuDeviceOptions&
    options)` (SPIR-V or DXIL, claims the window, sets the present mode and SDR), accessors `SDL_GPUDevice* Device()`,
    `SDL_GPUShaderFormat ShaderFormat()` (SPIR-V where the device takes it, else DXIL),
    `SDL_GPUTextureFormat SwapchainFormat()`, `std::string_view Driver()`, `Platform::VSyncMode VSync()` and
    `const std::string& VSyncNote()`; the destructor waits for the GPU, releases the window and destroys the device.
  - In `support/GpuTestContext.h`: `RequireGpuVariable = "MU_CLIENT_REQUIRE_GPU"`; like `GlTestContext.h`, a test
    without a device skips, and fails with the reason when the variable is 1.

- [ ] **Step 1: Write the failing tests** (the `render_gpu` folder, label `gpu`, 60 s each):
  `PresentModeTest.OnIsVSync`, `PresentModeTest.OffPrefersMailbox`, `PresentModeTest.OffFallsBackToImmediate`,
  `PresentModeTest.OffWithNeitherIsVSync` (with a note), `PresentModeTest.AdaptiveIsVSyncWithANote`;
  `GpuDeviceTest.ClaimsAWindowOnLavapipe` (a `None` window, `Vulkan`: `Driver() == "vulkan"`, `ShaderFormat() ==
  SDL_GPU_SHADERFORMAT_SPIRV`); `GpuDeviceTest.AnUnavailableDriverNamesIt` (`Metal` on Linux: the error contains
  `"metal"`).
- [ ] **Step 2: Run them to see them fail.** Run: `MU_CLIENT_REQUIRE_GPU=1 xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -L '^gpu$'`.
  Expected: FAIL to compile.
- [ ] **Step 3: Implement** the library from the spike's `GpuDevice` (driver and validation now from the options, the
  present mode from `PresentModeFor`).
- [ ] **Step 4: CI.** The Linux packages gain `mesa-vulkan-drivers` and `vulkan-validationlayers`; a step "Tests de
  SDL GPU en Xvfb (Linux)" beside the GL one runs `ctest … -L '^gpu$' --no-tests=error` with
  `MU_CLIENT_REQUIRE_GPU=1`; "Who owns each outside library" adds `libGpu.so` to the libraries that must load
  `libSDL3.so`.
- [ ] **Step 5: Write ADR 0034** "SDL's GPU API as a second graphics backend": the decision (§ G1), the `Gpu` library
  and its amendment to 0028 (`Gpu` sees SDL for the GPU API only), DXC for both blob formats and why (Global
  Constraints), and the spike's evidence: pictures equal to OpenGL's on lavapipe, no validation messages, `Gpu`
  built in 26 s, `Gpu.dll` 294,912 bytes and `libGpu.so` 217,968 bytes, speed not measurable on CI's software
  rasterizers (runs 48494106805, 48494111346 and 48503723981). The parity tolerance is P4's.
- [ ] **Step 6: Run the gpu and platform tests and the layer check**
  (`python3 Client/tools/architecture/check_layers.py`).
  Expected: PASS.
- [ ] **Step 7: Commit** `feat(render): the Gpu library and SDL's GPU device (ADR 0034)` and open the PR.

### Task 5: The shaders and their build step

**Files:**
- Create: `Client/src/engine/Render/Gpu/Shaders/Sprite.vert.hlsl`, `Sprite.frag.hlsl`, `Model.vert.hlsl`,
  `Model.frag.hlsl`, `Client/src/engine/Render/Gpu/GpuShaderBlobs.h` (generated),
  `Client/src/engine/Render/Gpu/GpuShaders.h`, `Client/src/engine/Render/Gpu/GpuShaders.cpp`,
  `Client/tools/shaders/compile_gpu_shaders.py`
- Modify: `CMakeLists.txt` (the option, before `project()`), `vcpkg.json` (a `shader-tools` feature),
  `Client/CMakeLists.txt`, `.github/workflows/ci.yml`
- Test: `Client/tests/render_gpu/test_gpu_shaders.cpp`

**Interfaces:**
- Consumes: `GpuDevice` (Task 4).
- Produces:
  - `enum class GpuProgram : std::uint8_t { SpriteVertex, SpriteFragment, ModelVertex, ModelFragment };`
  - `class GPU_API GpuShader` (move-only, releases its `SDL_GPUShader*`), `SDL_GPUShader* Get() const`.
  - `Core::Expected<GpuShader, std::string> CreateGpuShader(const GpuDevice& device, GpuProgram program)`: the blob in
    the device's format, stage, entry point `main`, one uniform buffer each, one sampler for the fragment programs.
  - CMake: `option(MURET_COMPILE_SHADERS "Recompile the GPU shaders with DXC" OFF)`; when on, the `shader-tools`
    manifest feature (`directx-dxc`, `"host": true`) and two targets: `gpu_shaders` (rewrites `GpuShaderBlobs.h`) and
    `check_gpu_shaders` (fails when the committed header differs from a fresh compile).
  - `compile_gpu_shaders.py --dxc PATH [--check]`; the header it writes carries `// clang-format off`.

- [ ] **Step 1: Write the failing test** `GpuShadersTest.EveryProgramLoadsOnLavapipe`: each `GpuProgram` gives a shader
  on a Vulkan device.
- [ ] **Step 2: Run it to see it fail.** Run: `MU_CLIENT_REQUIRE_GPU=1 xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -R GpuShadersTest`.
  Expected: FAIL to compile.
- [ ] **Step 3: Bring the HLSL and the script from the spike.** The programs reproduce `Render/Gl/Shaders.h` (the
  color clamp before the texture, `GL_ADD`'s arithmetic, the alpha test at 0.25, the linear fog on eye depth, the same
  uniforms), with clip depth remapped to [0, 1], vertex inputs pinned with `[[vk::location(n)]]`, the sampler as
  `[[vk::combinedImageSampler]]`, SDL's sets and spaces (vertex uniforms 1, fragment samplers 2, fragment uniforms
  3) and no `float3` that Vulkan 1.0's layout would pad (separate floats). DXC flags: `-spirv
  -fspv-target-env=vulkan1.0` for SPIR-V and `-T vs_6_0`/`ps_6_0` for both; `-Wno-ignored-attributes` for DXIL.
- [ ] **Step 4: Regenerate the blobs** with vcpkg's DXC (`cmake --build … --target gpu_shaders` in a configure with
  `-DMURET_COMPILE_SHADERS=ON`; if the port's `dxc` does not find `libdxcompiler.so`, the command passes its `lib`
  folder in `LD_LIBRARY_PATH`) and implement `CreateGpuShader`.
- [ ] **Step 5: CI.** The `Linux (GCC, Debug)` entry configures with `-DMURET_COMPILE_SHADERS=ON` and builds
  `check_gpu_shaders` before its tests; the other jobs stay without DXC.
- [ ] **Step 6: Run the test and the check.** Expected: PASS, and `check_gpu_shaders` passes on the committed header.
- [ ] **Step 7: Commit** `feat(render): the GPU shaders in HLSL, compiled by DXC at build time` and open the PR; its
  body says how to recompile them on Windows (`-DMURET_COMPILE_SHADERS=ON`, then the `gpu_shaders` target).
