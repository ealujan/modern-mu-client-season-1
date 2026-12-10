# 0034. SDL's GPU API as a second graphics backend

**Status** · Accepted as the design of [the engine upgrade](../superpowers/specs/2026-12-08-engine-upgrade-design.md)
(§ G1), P3, whose route Emanuel chose on 2026-12-08: SDL3's GPU API beside OpenGL, not replacing it. It amends
[ADR 0028](0028-shared-library-modules.md): the engine now ships a fifth library, `Gpu`. The spike's evidence below is
the proof that G1 works; the number Emanuel still owes (Vulkan against Direct3D 12 on his machine) is Open decision 5
and does not block this ADR.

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
   with it. The parity tolerance against OpenGL's pictures belongs to the step that draws (P4), not to this ADR.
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
