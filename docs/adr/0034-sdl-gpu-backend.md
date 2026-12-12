# 0034. SDL's GPU API as a second graphics backend

**Status** · Accepted as the design of [the engine upgrade](../superpowers/specs/2026-12-08-engine-upgrade-design.md)
(§ G1), P3, whose route Emanuel chose on 2026-12-08: SDL3's GPU API beside OpenGL, not replacing it. It amends
[ADR 0028](0028-shared-library-modules.md): the engine now ships a fifth library, `Gpu`. The spike's evidence below is
the proof that G1 works; the number Emanuel still owes (Vulkan against Direct3D 12 on his machine) is Open decision 5
and does not block this ADR. P4, the step that draws, adds its decisions in § The step that draws (P4, 2026-12-10).

## Context

- **What the client had.** One graphics backend, OpenGL 3.3 core (`OpenGL`, `Render/Gl/`), on machines whose OpenGL
  drivers are the part vendors invest in least, and with no road to Windows on Arm or macOS.
- **What G1 asks.** SDL3 is already the platform layer, and its GPU API (`SDL_gpu.h`) gives Vulkan, Direct3D 12 and
  Metal behind one interface. Its hardware floor is roughly any PC GPU from 2012 on; machines below it keep OpenGL,
  which is why this adds a backend and does not replace one.
- **The spike.** A throwaway branch (`claude/spike-sdl-gpu`) drew the 2D and the models through SDL GPU and compared
  them with OpenGL's pictures. What it found:
  - The pictures are equal to OpenGL's on lavapipe (Mesa's software Vulkan); only the animation's timing differs.
  - A game run on Vulkan with SDL's validation on printed 0 validation messages (run 48494106805, the pictures and
    the validation).
  - The `Gpu` library built in 26 s on CI, and weighs `Gpu.dll` 294,912 bytes and `libGpu.so` 217,968 bytes (run
    48494111346, the Windows build).
  - Speed is not measurable on CI: both rasterizers are software. A side-by-side video of both backends is run
    48503723981.
  - Emanuel tried the Windows build on 2026-12-10 and it works. His Vulkan against Direct3D 12 numbers are still to
    come (Open decision 5).

## Decision

1. **SDL's GPU API is a second backend, chosen by the player.** `[Video] Renderer = opengl | gpu | auto` and
   `[Video] GpuDriver = auto | vulkan | direct3d12 | metal` (Task 3 of the plan); the
   library holds the device and the four shaders. Nothing in `app/` or the game uses them yet: the next steps draw
   with it. The parity tolerance against OpenGL's pictures belongs to the step that draws (P4, below).
2. **A fifth library, `Gpu`.** `engine/Render/Gpu/` is its own library (`Gpu.dll`, `libGpu.so`), layer 5 like
   `Render/Gl`, linked by `Main` and by its tests alone. It amends ADR 0028's rule that SDL belongs to `Platform`
   and `Audio`: **`Gpu` sees SDL3 for the GPU API only.** It creates no window and calls no event or audio function
   of SDL's, and no SDL GPU type is seen outside this folder: `Platform` gives out only the `SDL_Window*`
   (`Window::Handle()`), made with `WindowGraphics::None` (no OpenGL context, so the GPU device can claim it). The
   Linux check of CI that the libraries load the one `libSDL3.so` adds `libGpu.so`.
3. **The device.** `GpuDevice::Create(window, options)` asks SDL for SPIR-V and DXIL, with the driver of the options
   (`Auto` passes no name and SDL picks) and SDL's validation layers: on by default in builds without `NDEBUG`, off in
   release ones, and always settable by the options. It claims the window, sets the swapchain to SDR and the present
   mode, and reports the driver, the shader format (SPIR-V where the device takes it, else DXIL), the swapchain's
   format and the VSync it got. A driver that cannot be made names itself in the error.
4. **Presenting.** VSync `on` is `VSYNC`. `off` is `MAILBOX` where the window supports it (no tearing and no wait,
   the better of the two), else `IMMEDIATE`, else `VSYNC`. `adaptive` has no twin in SDL GPU and is `VSYNC`, with a
   note that the caller logs; a fallback that is not what was asked for carries a note too. The rule is
   `PresentModeFor`, a function of the VSync setting and what the window supports, so it is tested without a device.
5. **Shaders: HLSL, compiled with DXC to both blob formats.** HLSL, with DXC writing SPIR-V
   (`-spirv -fspv-target-env=vulkan1.0`) and DXIL (shader model 6.0), both committed as byte arrays, so an ordinary
   build needs no shader tool. This is a call from the spike, and the engine upgrade's § 2 named glslang for the
   SPIR-V instead: glslang compiles `Texture2D` and `SamplerState` as two bindings, and SDL GPU's Vulkan reads one
   combined image sampler, which DXC writes with `[[vk::combinedImageSampler]]`. One compiler for both blobs also
   keeps them from drifting. The HLSL is in `engine/Render/Gpu/Shaders/` (sprite and model, vertex and fragment) and
   `GpuShaders.h` makes an `SDL_GPUShader` from the blobs of the device's format. DXC comes from vcpkg's `directx-dxc`,
   the manifest feature `shader-tools`, which `MURET_COMPILE_SHADERS` (off by default) turns on. With it, two targets
   outside `ALL` exist: `gpu_shaders` rewrites `GpuShaderBlobs.h` (`Client/tools/shaders/compile_gpu_shaders.py`) and
   `check_gpu_shaders` fails when the committed header is not what DXC writes now. CI's Linux Debug job runs the check.
6. **Tests on lavapipe.** `tests/render_gpu/` (label `gpu`, 60 s each) tests the present-mode rule alone, the
   device on a window without graphics, and that each shader loads on the device. CI installs `mesa-vulkan-drivers` and
   `vulkan-validationlayers` and runs the label in Xvfb with `MU_CLIENT_REQUIRE_GPU=1`, which makes a test that cannot
   open a device fail instead of skip, as `MU_CLIENT_REQUIRE_GL` does for OpenGL's. Windows does not run them: its
   runner has no GPU Vulkan or Direct3D 12.
7. **Vulkan in vcpkg.** `sdl3` gains its `vulkan` feature, which SDL's GPU API needs on Linux and Windows.

## Consequences

- **Gained:** a second backend on the road to Direct3D 12, Vulkan and Metal, behind one interface; a library that
  builds in half a minute and adds about 295 KB to the Windows package.
- **Lost:** a fifth library and its DLL in the package; one more CI step and two more system packages on Linux; two
  backends that can drift apart, which the pictures' comparison of the drawing step is there to catch.
- **Not decided here:** which driver `auto` asks for first on Windows (Open decision 5, with Emanuel's numbers); the
  default of `[Video] Renderer` (it stays `opengl`); OpenGL's future (Open decision 4).
- **Checked only by CI:** the CMake and vcpkg changes (no vcpkg in the session that wrote them), the Windows build of
  `Gpu.dll`, and the validation layers' presence on the runner; a build without the layers makes SDL warn and go on.

## The step that draws (P4, 2026-12-10)

P4 draws the game with the library: `GpuFrameTarget`, `GpuBackend` and `[Video] Renderer = gpu | auto`. What it decided:

- **The frame is a queue replayed in one command buffer.** A flush of sprites or models adds its batch to a
  `GpuFrameQueue`, which makes no SDL call. `Present` replays the queue in one command buffer: a copy pass with both
  kinds of vertices, the render passes in order into the frame's own color and depth textures, and a blit of the color
  to the swapchain texture. A render pass ends only where a 3D pass clears the depth. Adjacent draws of the same kind
  with the same pipeline, texture, uniforms and viewport, whose vertices follow each other, merge into one. Nothing is
  sorted or moved, so the order is OpenGL's. A screen read (a screenshot, the tests) replays and submits what the frame
  has so far in its own command buffer and downloads it; the rest of the frame loads the color and the depth and draws
  over them.
- **A texture lives as long as the draws that use it.** A queued draw holds its texture as a
  `shared_ptr<const GpuTexture>`, so a texture the game drops in the middle of a frame stays until the replay, and SDL
  frees it once the GPU is done with it. The texture table owns the samplers and outlives the frame.
- **The depth is `D24_UNORM`, else `D32_FLOAT`,** the first one the device can use as a depth target. OpenGL's window
  asks for 16 bits, but that is a minimum: Mesa on Xvfb gives 24, as common drivers do. With `D16_UNORM` two squares
  0.0001 apart at depth 10 differed in 57,600 pixels (`FrameParityTest.NearlyCoplanarSquares` pins it).
- **Direct3D 12's clear values are the frame's.** SDL gives every color and depth target an optimized clear value of 0,
  and the D3D12 debug layer warned on every clear that did not match it (#820 and #821). The color texture is made
  with `SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_{R,G,B,A}_FLOAT` set to the background it clears to (alpha 1), and made
  again when the background changes (only at a scene change); the depth texture with `..._CLEAR_DEPTH_FLOAT` at 1.
- **The draw count is the queue's, after merging.** On SDL GPU, `--stats`' draws are the real draw calls; on OpenGL
  they count the batches' commands. The two numbers do not mean the same thing.
- **`gpu` is experimental, and `auto` falls back to OpenGL.** `Renderer = gpu` opens SDL GPU or fails with the driver's
  name in the error. `auto` tries SDL GPU first; when its window or device does not open, it logs a warning with the
  reason and opens OpenGL in a fresh window. The log calls SDL GPU experimental, and the default stays `opengl`
  (until P5: see "SDL GPU by default" below).
- **A GPU test fails on any SDL GPU warning.** While a GPU test runs, `GpuMessages` raises `SDL_LOG_CATEGORY_GPU` to
  WARN (SDL drops its warnings by default) and the test fails on any message at WARN or above. The only exceptions are
  the two D3D12 warnings SDL 3.4.18 logs about the machine whenever a device opens in debug mode (no PIX runtime, an
  old D3D12 runtime), which are not about a call of ours. Vulkan's validation layers print to the test's standard
  output, not to SDL's log, so CI's Xvfb step runs the `gpu` label with `ctest -V` and fails when its log has `VUID-`
  or `Validation Error`.
- **The model's vertex shader multiplies as GLSL does.** It takes the view-projection as glm's four columns and sums
  them scaled by the position, as GLSL's `mat4 * vec4` does. HLSL's `mul()` became four dot products, which Mesa
  rounds differently: the positions, the depths and the pixels covered were not OpenGL's.
- **The parity tolerance is 1 level per channel, in any number of pixels.** `tests/render_parity/` (label `gpu`)
  draws the same frames on both backends and compares them pixel by pixel: `FrameParityTest`, 7 frames that test each
  blend and switch, the fog, the depth's clears and precision, the particles and the text, and `RunParityTest`, 7
  frames of the behavior golden's recorded runs played through the client (`support/ScriptedClientRun.h`). The
  measurements are Mesa 25.2.8 with LLVM 20.1.2, Ubuntu 24.04's: llvmpipe for OpenGL and lavapipe for Vulkan, as CI
  runs them.
  - **Task 8's frames.** Six of the seven are equal. `FogAndTextureAdd` differs in 99 pixels by 1 level: llvmpipe's
    OpenGL fuses `fogEnd - distance` with the varying's interpolation into one rounding (`0x416FFFFF` against
    `0x41700000` for the same pixel), and lavapipe does not. Clipped geometry differed by 1 level in about 1 pixel, so
    the tests keep their geometry inside the view; the provoking vertex below (Task 9) takes that difference away.
  - **The recorded runs (Task 9).** Pixels that differ, and the largest difference in a channel:

    | Frame | Before the shader fix | After it | After it, OpenGL on Vulkan's conventions |
    |---|---|---|---|
    | LoginToLorencia 15, the login | 351, 130 | 33, 75 | 0 |
    | LoginToLorencia 29, the character selection | 607, 160 | 14, 16 | 0 |
    | LoginToLorencia 138, Lorencia | 342, 125 | 29, 61 | 0 |
    | WalkAndFight 96, the crowd | 485, 124 | 95, 124 | 0 |
    | InventoryShopAndChat 101, the inventory and the shop | 512, 255 | 397, 255 | 0 |
    | LoginToLorencia at 1920 × 1080, 15 | 1,613, 131 | 170, 131 | 0 |
    | LoginToLorencia at 1920 × 1080, 29 | 3,291, 143 | 155, 77 | 0 |

    What is left after the fix is three conventions in which OpenGL and Vulkan differ, as Mesa implements them. SDL
    GPU has no setting for any of them. Each was isolated on a single quad or triangle:
    - **A pixel whose center lies on a horizontal edge.** Mesa's OpenGL gives it to the triangle below on a window,
      and Vulkan's top-left rule gives it to the one above. Rows here and below are counted from the top of the
      picture. A quad from 10.5 to 20.5 covers rows 11 to 20 on OpenGL and 10 to 19 on SDL GPU; from 10 to 20, both
      cover 10 to 19. Lines of the 2D sit on such edges, as the
      tooltip's in the inventory frame: they are its 255.
    - **The clipper's first vertex.** Mesa's clipper fans a clipped polygon from the provoking vertex, OpenGL's last and
      Vulkan's first: a triangle that crosses only the far plane differs in 25 pixels, one that crosses only the near
      plane in 7, both by 1 level.
    - **The depth range.** OpenGL's clip space goes from −w to w and its depth is z/w · 0.5 + 0.5; SDL GPU's goes
      from 0 to w (the shaders move z there) and its depth is z/w. The same depth rounds differently, and the depth
      test goes the other way where two surfaces are within that rounding: two squares that cross at a shallow angle
      differ in 360 pixels, by up to 179 levels.

    With OpenGL set to Vulkan's three (`glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE)` with y negated, z moved to 0..w
    and the front face clockwise, and `glProvokingVertex(GL_FIRST_VERTEX_CONVENTION)`), all seven frames and every
    single case are equal. `glClipControl` needs OpenGL 4.5 or `ARB_clip_control`, and the OpenGL backend asks for 3.3.
- **OpenGL adopts Vulkan's conventions where its context has clip control** (Emanuel's choice on 2026-12-10, after the
  measurements above, over a pixel-count tolerance for the recorded runs). `Render/Gl/GlConventions.h` holds it:
  - **Where.** The loader asks for `glClipControl` as an optional function (`MU_GL_OPTIONAL_FUNCTIONS`), only from a
    context of OpenGL 4.5 or one that lists `GL_ARB_clip_control`, and leaves it null otherwise; a driver without it,
    as macOS's 4.1, still runs. With it, the context gets `glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE)` and
    `glFrontFace(GL_CW)` (the flipped origin flips the winding, so the same faces stay in front), and both GLSL vertex
    shaders are compiled with `MU_VULKAN_CLIP_SPACE`, which negates y and moves z to 0..w as SDL GPU's shaders do.
    `glProvokingVertex(GL_FIRST_VERTEX_CONVENTION)` is core since 3.2, so every context gets it. Without clip control
    the edge and depth conventions stay OpenGL's.
  - **When.** Each renderer sets that state when it builds its program (`CreateDrawingProgram`), so a program that
    writes Vulkan's clip space never runs on a context that reads OpenGL's. It is the context's state, nothing else in
    the client sets it, and setting it twice changes nothing: once, not per frame.
  - **Why.** The three causes above, each measured on a minimal case, are all that is left, and with the three every
    recorded frame is equal: `RunParityTest` passes its 7 frames at 0 pixels, and `ParityTolerance` stays 1 level in
    any number of pixels. A tolerance of the runs' own was turned down: edge pixels differ by up to 255 levels, so it
    would have been a pixel count (about 400 at 640 × 480, 3,300 at 1920 × 1080), large enough to let a small GPU bug
    through.
  - **The cost.** OpenGL's own pictures move at exact ties: a pixel whose center lies exactly on a horizontal edge
    goes to the polygon above it, on the window and on an offscreen framebuffer alike (rows counted from the top, as
    above: a quad from 10.5 to 20.5 now covers rows 10 to 19 and not 11 to 20), and a depth within one rounding of
    another may compare the other way. One row at a tie is invisible, and no expectation of the `gl` tests moved.
  - **Without clip control** `RunParityTest` skips, naming the missing function, or fails under
    `MU_CLIENT_REQUIRE_GL=1`, as CI's step sets it, so that a CI context without it cannot pass silently.
    `FrameParityTest` runs on any context: its only difference left is the fog's 99 pixels by 1 level, with clip
    control or without it (measured with Mesa told to give 4.1 without `GL_ARB_clip_control`).

## The render scale (2026-12-11)

Step 2 of the resolution plan, as MuMain's `[Render] RenderScale` (its behavior only; MuMain has no license). Emanuel
chose on 2026-12-11 that only the 3D scene is scaled ("Solo el 3D, como MuMain").

- **The mark.** A scene with a world calls `SceneCanvas::endScene` where its 3D ends, as MuMain's `EndSceneGeometry`:
  the login after its sands, the character selection and the game after their world pass. The first call of a frame
  counts; a frame without one is drawn whole at the window's size. OpenGL ignores it.
- **The scene's own textures.** `[Video] RenderScale` (50 to 100 %, `--render-scale`) under 100 makes a second color
  and depth pair of `ScaledSize(area, percent)` (each side rounded half up), made again when the area or the
  background changes, as the frame's. At 100 % there is no pair and `endScene` does nothing: the same draws, flushes
  and pixels (`GpuFrameTargetTest.TheFullScaleFrameIsUnchanged`).
- **The replay.** With a pair, `endScene` flushes the open batches and `GpuFrameQueue::EndScene` notes how many passes
  came before it; the next draw starts a pass of its own, so nothing merges across it. The replay draws those passes
  into the scene's pair, their viewports scaled by the size ratio in floats (`ScaledViewportFromGl`), stretches the
  scene's color onto the frame's, and draws the interface's passes over it at the window's size with the color loaded
  and the depth cleared (`DrawsTheSceneAtTheRenderScale`, `KeepsTheInterfaceSharp`, `ScalesTheViewportOfThePass`).
- **The interface's 3D loses the world's depth below 100 %.** The items of the inventory, the shop and the character
  window draw after the mark and start from a cleared depth, as in MuMain; nothing of the interface is meant to be
  hidden by the world (`TheInterfaceStartsFromAClearedDepth`).
- **A screen read before the mark leaves the frame unscaled.** The replay that a screenshot asks for before the mark
  draws the frame as it is, and the mark that comes later does nothing (`AReadBackBeforeTheMarkLeavesTheFrameUnscaled`);
  after the mark it reads the stretched scene. A discarded frame forgets its mark (`ADiscardForgetsTheMark`), and a mark
  before any draw gives a scene of the background (`AnEmptySceneIsTheBackground`, the login's credits).
- **FSR 1 stretches and sharpens.** The stretch is AMD's FidelityFX Super Resolution 1.0, as in MuMain: EASU upscales
  the scene, and with `[Video] Sharpness` above 0 (0 to 100 %, `--sharpness`, `RcasStops` = 2 × (1 - percent / 100)
  stops) RCAS sharpens it. The shaders port the 32-bit float paths of `ffx_fsr1.h` and `ffx_a.h` (MIT, AMD's notice in
  `Shaders/FsrCommon.hlsli`); `Render/FsrConstants` computes their constants as `FsrEasuCon` and `FsrRcasCon` do. Each
  pass is one triangle over its whole target (`GpuFsr`), with no vertex buffer, depth or blending. With a sharpness,
  EASU writes a window-size texture and RCAS writes the frame's color from it; without, EASU writes the frame's color.
  At 100 % with a sharpness only RCAS runs, on a marked frame: the frame's color is copied to that texture at the mark,
  RCAS writes it back, and the interface keeps the world's depth, as nothing changed size
  (`EasuStretchesTheSceneInsteadOfTheBlit`, `EasuKeepsBothSidesOfAnEdge`, `RcasSharpensAnEdge`,
  `AnUnmarkedFrameIsNotSharpened`, `SharpeningKeepsTheSceneDepth`, `TheInterfaceIsNotSharpened`). The interface is
  never stretched nor sharpened. If FSR's pipelines cannot be made, that is logged once and the scene is stretched with
  the linear blit, unsharpened (`AFailedFsrPipelineFallsBackToTheBlit`). OpenGL logs a scale or a sharpness and ignores
  both.

## SDL GPU by default (P5, 2026-12-12)

Emanuel chose on 2026-12-12 to make `auto` the default before he measured it ("hagamos 1 y luego vemos las otras
dos"): the plan's gates (his look and `--stats` on his Linux and Windows machines, the Direct3D 12 errors at 1920 ×
1080) became checks before this change merges, not before it is written.

- **`auto` is the default.** A config without `[Video] Renderer`, and a command line without `--renderer`, draw with SDL
  GPU, and with OpenGL when SDL GPU does not start. `opengl` and `gpu` stay as the player's explicit choices; the log
  no longer calls SDL GPU experimental.
- **`auto` falls back on any start failure.** Not only the window and the device: a pipeline the driver refuses or a
  font that does not load while the backend opens its frames also logs a warning with the reason and opens OpenGL in a
  fresh window (`OpenTheFirst`, `RendererPlanTest`).
- **On Windows the automatic driver is Vulkan first** (Open decision 5, Emanuel's card of 2026-12-12, "Vulkan
  primero", as MuMain does). SDL's own order puts Direct3D 12 before Vulkan, and MuMain notes that SDL's Direct3D 12
  VSync does not cap the frame rate (not verified here). With `[Video] GpuDriver = auto`, `PlanTheRenderer` tries SDL
  GPU on Vulkan, then SDL GPU with SDL's own pick, then (for `auto`) OpenGL, each in a fresh window, with a warning that
  names the next try. A named driver is the only one asked. Elsewhere SDL picks (Vulkan on Linux, Metal on macOS).
- **A failure inside the game never switches the renderer.** A frame that fails (its command buffer, the swapchain,
  the replay, the submission) is logged once per reason and retried on the next frame; a reason that keeps failing is
  logged again every 10 s with its count. When frames have failed for 5 s with no frame drawn in between and no gap
  over 1 s (a minimized window draws nothing), the device counts as lost: the client closes with a message that names
  `[Video] Renderer = opengl` (`GpuFrameFailures`, `GpuFrameFailuresTest`). SDL GPU has no device-lost event.
- **OpenGL stays.** It is the fallback above and the recorded runs' reference. Whether it goes (Open decision 4, as
  MuMain did) is decided after SDL GPU has run as the default on his machines for a while, in a plan of its own whose
  first task keeps OpenGL's last pictures as goldens.
