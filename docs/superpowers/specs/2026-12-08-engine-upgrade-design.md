# Engine upgrade: Vulkan and Direct3D, Godot, crash reports and the rest

- **Status:** decided by Emanuel on 2026-12-08 18:21Z, on a card: "Propio + probar Godot en un lab" (keep MuRet's
  engine, the SDL GPU spike beside OpenGL, Tracy and crash reports with BugSplat, and a separate Godot lab). The
  decisions his tap did not name take this spec's recommendation until he says otherwise (§ Open decisions).
  A minute later (18:22Z, a second card) he removed the original mode: "lo moderno es el único camino". This spec was
  rewritten for it; what leaves the code and the docs is in [ADR 0032](../../adr/0032-no-original-mode.md).
- **Plans:** [no original mode](../plans/2026-12-08-no-original-mode.md) (ADR 0032's removals and the audit of the
  remaining ports), [Tracy and crash reports](../plans/2026-12-08-tracy-and-crash-reports.md) (P1, P2) and
  [the SDL GPU seam](../plans/2026-12-10-sdl-gpu-seam.md) (P3) and [the SDL GPU backend that
  draws](../plans/2026-12-10-sdl-gpu-backend.md) (P4). The spike is throwaway and has no plan (branch
  `claude/spike-sdl-gpu`); P5 gets its plan after P4, and the Godot lab its own when it starts.
- **Revised on 2026-12-10** after reading MuMain's renderer documents (§ What MuMain's renderer teaches), with
  Emanuel's go-ahead ("sigamos con tus recomendaciones", 05:46Z): the shaders take MuMain's toolchain, the spike no
  longer asks for GPU timestamps (SDL's GPU API has none) and measures Vulkan against Direct3D 12 instead, P4 takes
  MuMain's resource and merge rules, and GPU skinning comes right after P4 on MuMain's design.
- **Measured on:** `main` at `e4b5ed1` (2026-12-08), with the vcpkg ports of the pinned `builtin-baseline`
  (`9a5dfef5`, 2026-10-30).
- **Touches:** the plans of 2026-12-07 (HD interface, free camera, interactive map). They keep their designs, minus
  what they kept for the original mode (ADR 0032); the HD interface's renderer for its GUI batch depends on the
  answer here (§ 7 of the design).

## The ask

Emanuel, 2026-12-08 17:57Z, on where to start modernizing the client: "lo primero es evaluar si podemos actualizar el
motor, podemos usar vulkan/directx, bugsplash ect para esto fijate si conviene hacerlo, ect arma un spec hace un
analisis profundo". A minute later: "mi idea era usar godot, pero veamos".

**How this was read.** "bugsplash" is BugSplat, the crash reporting service. "Actualizar el motor" is read at two
depths, both answered here: change what draws (the graphics API under MuRet's own engine) or change the engine itself
(Godot). "ect" is read as the other pieces a modern engine has and MuRet may lack: profiling, debugging tools, GPU
work, texture formats (§ Other engine pieces).

Earlier decisions that still hold:

- 2026-10-30, D-C3 of the client roadmap (his decision): SDL3 for window, input and audio, and OpenGL 3.3 core with
  its own shaders behind `Render::`, "the modern graphics pipeline without the complexity of Vulkan".
- 2026-11-08 (an analysis in the project's thread, recorded in
  [the note on frame rate and time](../../engine/2026-12-05-frame-rate-and-time.md) § If MuRet moved to Godot): keep
  MuRet's own loop and swap only the render backend (`Render/Gl`, with SDL3 GPU or bgfx) if a modern API is ever
  needed. The 60 FPS work confirmed its three reasons.
- 2026-12-08 18:22Z, his tap: **no original mode**. The original pace (25 steps, 21.33 draws), the stretched
  interface and the byte-for-byte rule go; what the 1.02 GameServer needs (the packets, the attack and walk timings in
  wall time) stays. 18:23Z: "del original quedan las trazas y los ports que faltan [...] quedan las trazas del VM y
  algún que otro cambio chico". This replaces the 2026-12-04 rule that fidelity binds the original mode.
- 2026-12-07: the modern interface on RmlUi (route C), the free camera, the interactive map, each with its plan.
- `CODING_RULES.md` § 10: look for a library first (vcpkg, Context7); a heavy dependency takes an ADR; no vendored
  code.
- MuRet is a learning project: C++, MU (the original binary included) and distributed systems.

**Intent.** Decide, with evidence, whether to replace what sits under the game (the graphics API, or the whole
engine) before the modern interface starts writing a renderer, and add what a 2026 game engine is expected to have
where MuRet lacks it, starting with crash reports from players' machines. The client is modern by default and only:
what must not change is what the server sees, and the VM traces stay the reference the tests compare against.

## What exists today

1. **The shape.** `Client/src/engine` is about 30,000 lines in 13 modules (`Render` 7,054, `Network` 3,707, `Data`
   3,521, `Models` 3,008, `Diagnostics` 2,626, `Math` 2,413, `Platform` 2,210 and the rest). `Client/src/game` is
   262,741 lines in 1,399 files and 44 modules, ported function by function from `main.exe` (`Ui` 22,036, `Actors`
   21,634, `Effects` 20,780, `Monsters` 15,391, `Hud` 13,327, `Scenes` 12,124 and the rest). The tests are 346,276
   lines. The editor is 15,020.
2. **Rendering is CPU batches over a thin GL backend.** The game draws into `Render::SpriteBatch`, `ModelBatch`,
   the particle backend (`IParticleDrawBackend`) and the text cache, in the original's units and order. The frame is
   reached through interfaces that name no API: `Frame::IFrameTarget` (begin, present, discard), `SceneCanvas`,
   `ITextureStore`, `IScreenReader`. `Render/Gl` (1,913 lines) implements them (`GlFrameTarget`, `TextureTable`,
   `GlScreenReader`) with the GL part of `Platform/Sdl` (764 lines: the loader's 51 functions, the context, the swap
   interval). They upload each flush with `glBufferData` and draw it with `glDrawArrays`, no indices, through two GLSL
   330 programs that stand in for the original's fixed function (`GL_MODULATE`, `GL_ADD`, the alpha test at 0.25,
   linear fog). Three leaks: `app/` calls GL itself (`Main/Window.cpp` prints `GL_VERSION`, `Main/WindowLoop.cpp` sets
   the viewport, `Main/SceneRuns.cpp` clears the screen and builds `GlFrameTarget`, whose `GlFrameCounts` feed
   `--stats`); and two paths put a raw OpenGL texture name in the batch, `ModelDrawState::rawTextureName`, which
   `GlModelRenderer` binds as it is: the original's NEG32 selectors (`ModelBatchParticleBackend.cpp`) and Kalima's
   surface decal (`KalimaSurfaceDecal.cpp`). Otherwise the game and the engine mention GL only in comments that cite
   the original's calls.
3. **The tests read the batches, not pixels.** The goldens and the behavior tests compare vertices, commands and
   state. The 2,989 lines of `tests/render_gl` need a context: Linux CI runs them under Xvfb with Mesa's llvmpipe
   (`MU_CLIENT_REQUIRE_GL=1`) and opens `main` for 60 frames three times (default, without VSync, faithful pacing);
   Windows CI compiles them and skips them.
4. **Where a frame's time goes: the CPU.** PRs #730 and #733 (old repository) profiled a replica of a crowded spot
   (120 monsters, about 450,000 vertices per frame). In #730 one held sine per vertex had taken 93 % of the frame, and
   working out each vertex's light and shadow once took the `characters` stage from about 11.2 to 10.5 ms per frame. In
   #733 the per-triangle calls into the batch were 40 % of that stage and the index checks 19 %. The skinning runs on
   the CPU, as the original's. `--stats`
   prints per frame the draw time, the swap's share, and the 3D and 2D vertices, draws and flushes. Not measured yet:
   the GPU's time and the driver's time per frame (there are no timer queries).
5. **Crashes.** `Diagnostics::CrashHandler` ports the original's handler (02 § El manejador de caídas): one filter or
   one set of signal handlers that writes `MuError.dmp` in the original's own record (x86 fields, 32 bits, up to 64
   frames and 48 modules; Q-C241 to Q-C245) and a log line. It is local only: no standard minidump, no upload, no
   symbols, and `Install` fails if a handler is already installed.
6. **Platforms.** Windows x64 (MSVC) and Linux x64 (GCC). CI builds Linux Debug, Windows Debug and a Windows Release
   with `MU_MONOLITHIC=ON`, plus an includes check with clang-tidy. No macOS, no Windows on Arm, no web build.
7. **What the baseline already offers** (ports read in `microsoft/vcpkg` at `9a5dfef5`): `sdl3` 3.4.18 (with a
   `vulkan` feature), `sdl3-shadercross` 3.0.0-preview2 (Zlib; pulls `directx-dxc`, which builds only on Windows x64
   and Linux x64, and `spirv-cross`), `bgfx` 1.129.8940, `crashpad` 2026-07-02 (Apache-2.0; Windows, Linux, macOS,
   Android), `sentry-native` 0.17.4 (MIT; `backend` feature with Crashpad), `tracy` 0.14.1 (BSD-3-Clause; not on
   Windows on Arm), `rmlui` 6.3, `imgui` 1.93.0, `godot-cpp` 4.4 (behind Godot 4.7), `nvrhi` (Windows x64 and Linux
   only), `llgl` (a 2023 snapshot), `dawn` (WebGPU), `ktx` 4.4.2. No `diligent-engine`.

## What a new graphics API would give, and what it would not

**Not more frames per second today.** MU 1.02 draws little geometry by today's standards, and the measured lag is
the CPU building the frame (skinning, lighting each vertex, filling batches). Vulkan and Direct3D 12 cut the driver's
cost per draw and let several threads record commands; MuRet makes few draws per frame and records them on one
thread. A backend swap with the same CPU work would show the same frame time until the GPU's and the driver's share
are measured and found large (the spike measures them).

**What it would give:**

- **Direct3D 12 on Windows**, the API Windows drivers are tuned for. Godot 4.6 made it the default for new Windows
  projects "for more stable driver support and fewer platform quirks".
- **Windows on Arm.** Windows 11 on Arm has no native OpenGL: it needs Microsoft's OpenCL and OpenGL Compatibility
  Pack, a mapping layer over Direct3D 12. Qualcomm's porting guide lists native drivers for "DirectX 12.2 Ultimate,
  Vulkan 1.4, OpenCL 3.0 and SYCL" on the Adreno X2, and no OpenGL.
- **macOS through Metal**, where OpenGL stopped at 4.1 and is deprecated. MuMain ships a macOS arm64 build on it.
- **The browser**, later: SDL's GPU API now lists a WebGPU backend.
- **The explicit model** (command buffers, pipelines, render passes, transfer buffers, compute) that GPU skinning and
  GPU particles want. OpenGL 4.3 has compute too, so this is a convenience, not a requirement.
- **Tools:** PIX on Direct3D 12, RenderDoc and Nsight on both.
- **MuMain's stack.** Its fixes and its mistakes apply to MuRet directly (below).

**What it costs:** a shader build step (one source compiled to SPIR-V, DXIL and MSL); a second backend kept beside
OpenGL; GPU tests on Linux CI through Mesa's Vulkan driver (lavapipe) and none on Windows, as today; a higher hardware
floor for the new path (§ Approaches); and the young API's bugs (MuMain's #620 below).

## What other projects do

| Project | Engine and graphics | What it teaches |
| --- | --- | --- |
| [MuMain](https://github.com/sven-n/MuMain) (OpenMU's C++ client, Season 6) | Its own engine on **SDL3's GPU API**: "SDL GPU rendering with deferred draw batching, indexed geometry, growable buffers"; the driver is chosen in `config.ini` (`default`, `vulkan`, `direct3d12`, `metal`); hosted builds for Windows x64, Linux x64 and macOS arm64. Its interface is RmlUi ([#580](https://github.com/sven-n/MuMain/pull/580), "Rmlui on sdl gpu") | The closest sibling made the move this spec recommends, and kept its own engine. [#620](https://github.com/sven-n/MuMain/issues/620): on Linux with NVIDIA (SDL 3.4.8, Vulkan) the texture loader ran out of file descriptors at startup, because it made a transfer buffer, a submit and a sampler per bitmap; the fix shares samplers and reuses staging buffers. [#1080](https://github.com/sven-n/MuMain/issues/1080) is the issue to drop the desktop OpenGL headers from shared code. [#745](https://github.com/sven-n/MuMain/issues/745) assesses GPU skinning |
| [NextMU](https://github.com/kuncarous/nextmu) | Its own C++ engine; the build asks for the Vulkan SDK; NoesisGUI (commercial) | An open MU client that also stayed off a general engine |
| [bernatvadell/muonline](https://github.com/bernatvadell/muonline), xulek/muonline | C# on MonoGame | A framework, not an engine; rewritten clients without the original's pace |
| [rose-godot](https://github.com/rminderhoud/rose-godot) | A ROSE Online client in Godot with importers for the original's data | Abandoned: the author found Godot "was not a good fit for this project (godot ~v3.0.1)". Godot 4 is a different engine, but the lesson holds: importing an old MMO's formats into a general engine is where the time goes |
| DevilutionX, OpenRCT2, OpenMW | Their own engines (SDL; OpenSceneGraph for OpenMW) | Reimplementations of classics keep the original's code shape and swap what is under it; a DevilutionX pull request adds an SDL3 GPU shader scaler ([#8737](https://github.com/diasurgical/DevilutionX/pull/8737)) |
| Godot 4.6 and 4.7 | Forward+ and Mobile on Vulkan, Direct3D 12 or Metal through `RenderingDevice`; Compatibility on OpenGL 3.3 (ANGLE on Windows where needed). 4.6: Direct3D 12 by default for new Windows projects, Jolt physics by default. 4.7 (June 2026): HDR output | A full engine for new content; § The engine weighs it for MuRet |

### What MuMain's renderer teaches (read on 2026-12-10)

MuMain finished the move this spec plans. Its documents (`docs/build/rendering-parity.md` and `docs/GPU Skinning/`)
and issues record what it cost. What this spec takes from them:

- **One renderer, OpenGL gone.** SDL's GPU API is its only renderer; the old `[Render] CoreProfile` key is deleted
  from `config.ini` when it loads. It supports the recommendation of Open decision 4.
- **Vulkan by default on Windows.** Direct3D 12 runs only when `[Render] Backend` names it, and two switches
  (`MU_D3D12_DISABLE_CULLING`, `MU_D3D12_DISABLE_TRIANGLE_MERGING`) isolate that driver's faults. SDL's own order
  (`SDL_gpu.c`) tries Direct3D 12 before Vulkan, and `SDL_gpu.h` warns that on some older or integrated hardware
  Direct3D 12 copies texture data whose rows are not 256-byte aligned. The spike measures both drivers on his machine
  (Open decision 5).
- **Shaders in HLSL, compiled with glslang, DXC and spirv-cross, with the blobs committed,** so an ordinary build
  needs none of those tools (its `MU_ENABLE_SHADER_COMPILATION` is off by default). `sdl3-shadercross` wraps the same
  SPIRV-Cross and DXC and is still a preview: § 2 now takes MuMain's route. Two traps it records: glslang numbers HLSL
  vertex inputs in declaration order and ignores `TEXCOORDn`, so a shader that reads only some attributes pins them
  with `[[vk::location(n)]]`; and a vertex shader with uniform and storage buffers reads its cbuffers before any
  storage load, or spirv-cross's MSL numbering fails SDL's checks.
- **No GPU timer queries.** `SDL_gpu.h` has none, and MuMain's #745 says the GPU's frame time cannot be measured; its
  statistics report CPU replay and submit times only. The spike's old question about timestamps is answered: no.
- **A deferred queue replayed in submission order, never sorted by texture,** because terrain overlays and effects
  rely on the order. Only adjacent commands with the same pipeline, texture, sampler, matrices, fog and contiguous
  vertices merge. Merging terrain draws took Noria from 2,376 to 1,151 submitted draws and from 4.98 to 3.45 ms a frame
  on Vulkan (#751, quoted in #745). MuRet's batches already replay in order; the merge is new.
- **Resources.** Texture uploads go through three persistent 4 MiB staging slots, a large image in bands of rows;
  samplers are shared; a failed start names its stage (#620: a transfer buffer and a sampler per bitmap exhausted the
  file descriptors on Linux with NVIDIA, and the client exited as if nothing had failed). Debug builds turn SDL's GPU
  validation on.
- **GPU skinning is where the frames are.** Rest-pose meshes cached on the GPU; bones as packed 3 × 4 rows (12 floats a
  bone) in a storage buffer; separate bone indices for positions and normals; a palette identified by its pointer and
  a version; CPU skinning kept for cloth, shadow volumes and vertex waves. The characters' upload fell from about
  1,225 KB to 141 KB a frame (from 140 to more than 180 FPS); the map objects' palettes from 3.85 MB to 117 KB a frame,
  and Noria from 3.52 to 2.93 ms (#743, #749, #769, quoted in #745). The bones are still computed on the CPU, so the
  effects that read them stay where they are.
- **Threads later.** Its animation task pool is off by default and turns on only with 20 or more visible characters.
- **Interface.** RmlUi's layers run with one sample (`RMLUI_SDL_GPU_NUM_MSAA_SAMPLES=1`): multisampled layers were
  linked to device loss on NVIDIA with Vulkan.
- **What is not taken: its code.** MuMain keeps the 5.2 source's GL-shaped helpers as wrappers over `IMuRenderer`.
  MuRet's game already draws only through its batches and the Engine interfaces, so its new backend replaces a
  flusher, not a call surface.

## Goals

1. A decision with evidence on each layer: the engine, the graphics API, crash reports and the tools.
2. Whatever changes, the server sees the same client: the same packets in the same order, and the timings it checks
   (ADR 0030's attack intervals, the walk, the 300 ms brake) in wall time. A new backend stays behind a setting until
   it has proved itself on his machine, then becomes the default.
3. The plans of 2026-12-07 keep going: only the HD interface's GUI renderer depends on this, and the free camera and
   the map do not.
4. Crash reports from players' machines with symbols, sent only with the player's consent and never with an account
   or a password.
5. Each step leaves something he can try or read: a picture, a number, a crash in a dashboard.

## Non-goals and anti-goals

- **Not here:** rewriting the game in Godot (§ The engine says why, and offers a lab instead); HD textures or new
  lighting for the 3D world; HDR output (MU's art is SDR); shipping macOS, Windows on Arm or web builds (this makes
  them possible, it does not do them); physics; scripting; any server change.
- **A failure even if it runs:** a packet that changes; a new backend whose pictures differ from OpenGL's beyond the
  agreed tolerance while both exist; a crash dump that carries a password; a reporter that sends without
  consent; two backends that drift with no test that sees it; a dependency that breaks one of the CI build jobs; a
  switch that leaves an older machine with no way to run the game.

## Constraints

- There is no original mode to keep (ADR 0032). The wire with the 1.02 GameServer is still the contract, and the
  behavior tests that compare the logic with the VM traces keep running (they drive the logic in 40 ms steps
  themselves; the runtime no longer offers that pace).
- Dependencies through `vcpkg.json`, checked with Context7, an ADR for each heavy one. Host tools (the shader
  compiler) through vcpkg too. Every new library passes the four CI build jobs, the monolithic Release included.
- The layers of `modules.tsv` and ADR 0028's library split: no SDL GPU or Crashpad type outside the libraries that
  own them; MSVC `/W4` and GCC warnings as errors, third-party headers as system headers.
- English, few comments, no magic numbers, lint before each push, one concept per PR, never merged without his yes.

## Approaches

### The engine: keep MuRet's, or move to Godot

| | Route | What he gets | What it costs |
| --- | --- | --- | --- |
| E1 | **Keep MuRet's engine and replace only what is under the batches (recommended)** | Vulkan, Direct3D 12 and Metal through one new backend (§ The graphics API); everything ported so far keeps working, with its tests | The backend and its shader step |
| E2 | Godot as the host: the game in a GDExtension, Godot owns the window, the loop, input and audio, and draws MuRet's batches every frame | Godot's platform layer and renderer | See below: the same backend work plus friction |
| E3 | A Godot-native client: MU's data imported as Godot resources, the game rebuilt as nodes and scripts | Godot's editor, lighting, materials, animation and post-processing on MU's world | Years; the 262,741 lines of ported behavior become reference reading |
| E4 | Two clients: MuRet as it is; a separate Godot "remaster" reuses MuRet's lower modules through a GDExtension | A remastered look on MU's data, without touching MuRet | A second product with its own life |

**Why not E2.** What Godot would provide in E2 is what SDL3 already provides plus a renderer MuRet would bypass:

- **It owns the loop.** With the original pace gone this is no longer a blocker: MuRet's 60 FPS step fits Godot's
  fixed tick (`physics_ticks_per_second` 60, at most `max_physics_steps_per_frame` steps per drawn frame, 8 by
  default). It still means the game's step runs inside Godot's callbacks, with Godot deciding when to present, and the
  effects' own 25 Hz steps (ADR 0030) inside that.
- **It owns the draw order.** MU draws in painter's order, with depth clears between passes and the alpha test in
  every textured draw. Godot's scene renderer sorts transparent geometry by depth. Feeding it MuRet's batches means
  one instance per flush with forced priorities, or bypassing the scene renderer with `RenderingDevice` inside a
  compositor effect, which makes Godot a heavier SDL GPU that cannot be stepped from a test.
- **It owns the build.** `godot-cpp` builds with CMake now (API files up to 4.8), but vcpkg's port is 4.4, so it
  would come as a submodule (vendored code, against § 10). Godot's headless mode has no renderer for GPU tests.
- The 60 FPS note already found the deeper reason: MU's content counts steps and frames, so "the content is the cost,
  not the engine".

**Why not E3.** It is the "content" cost at full size. MU's effects, monsters, joints and windows (about 89,000
lines in `Effects`, `Monsters`, `Joints`, `Particles`, `Ui` and `Hud` alone) are written against the original's
steps, frames and fixed-function look; in Godot each family is redesigned, not ported. Dropping the original mode
does not change that: the 60 FPS mode runs the same ported code. Godot's strengths (lights, PBR materials, global
illumination, an editor for building new levels) serve new content, and MU 1.02's content is fixed.

**Where Godot fits: E4, as a lab first.** A remaster that drops the original pace and re-authors the presentation is
the shape Godot suits, and MuRet's lower modules carry over: `engine/Data` (the `.bmd`, terrain, OZJ and OZT readers),
`engine/Models`, `engine/Network`, `game/Protocol`, `engine/Crypto` and the pathfinding, about 22,000 lines, with
`Core`, `Math` and `Crt` under them. The
server contract (the packets) is the same for both clients. That is a different product, and its worth is a matter
of taste he can only judge by looking. So the recommendation is E1 for the client, plus an optional, time-boxed Godot
lab (§ Milestones): a GDExtension that shows Lorencia's terrain and objects and a walking character, read through
MuRet's own readers, lit by Godot 4.7. It answers "what would Godot give MU" with a picture, and it costs MuRet nothing.

### The graphics API under the batches

| | Route | For | Against |
| --- | --- | --- | --- |
| G0 | Stay on OpenGL 3.3 (later 4.x where present) | Free; runs on very old machines; RmlUi has a GL3 renderer | No Windows on Arm without the mapping layer; no macOS future; GL is where vendors invest least |
| G1 | **SDL3's GPU API, as a second backend beside OpenGL (recommended)** | One backend gives Vulkan, Direct3D 12 and Metal (and WebGPU); SDL3 is already the platform layer, 3.4.18 in the baseline; glslang, DXC and `spirv-cross` in vcpkg; MuMain runs it in production as its only renderer; RmlUi has an `SDL_GPU` renderer ("basic rendering and transforms only") and Dear ImGui an `sdlgpu3` backend | Shaders compiled per backend at build time; vertex, fragment and compute stages only (MuRet needs no other); no GPU timer queries; the hardware floor below; MuMain's #620 shows the pitfalls of per-texture resources |
| G2 | bgfx | Mature; Direct3D 11 and OpenGL in the same API (older machines); in vcpkg | Its own shader dialect and compiler; a view and sort model that reorders draws unless told not to; its own platform glue beside SDL3; more abstraction than a batch flusher needs |
| G3 | Native Vulkan and native Direct3D 12, as asked | Full control; the most learning | Two backends of several thousand lines each (memory, descriptors, synchronization, swap chains), both to keep; § 10 asks for the library first. Offered as a lab (below), not as product code |
| G4 | Others | | Diligent Engine is not in vcpkg; NVRHI has no macOS; LLGL's port is from 2023; Dawn (WebGPU) is a large build, and SDL's GPU API now reaches WebGPU itself |

**The hardware floor of G1** (SDL's `CategoryGPU`): Vulkan 1.0 with `VK_KHR_swapchain`, `VK_KHR_maintenance1` and a
few core features; Direct3D 12 on Windows 10 or newer with feature level 11_0 and resource binding tier 2 (waivable
for Intel Haswell and Broadwell); Metal on macOS 10.14 or newer. That is roughly any PC GPU from 2012 on. Machines
below it keep OpenGL 3.3, which is why G1 adds a backend and does not replace one.

**Learning without the maintenance.** If he wants to learn Vulkan or Direct3D 12 themselves, a lab in `labs/` (like
`cl5.0-pipeline`) draws the CL5.0 quad with raw Vulkan, then the same quad with SDL's GPU API, and its guide maps each
SDL GPU call to what it hides. Optional, his call.

### Crash reports

| | Route | Notes |
| --- | --- | --- |
| C0 | The original's `MuError.dmp` only (today) | Local, the original's own format, no symbols; with no original mode, nothing needs that format |
| C1 | **Crashpad directly, with the upload URL choosing the service (recommended)** | Google's out-of-process handler (`crashpad` in vcpkg, Apache-2.0; Windows, Linux, macOS). Writes standard minidumps; a `crashpad_handler` executable ships next to `main`. BugSplat and Sentry both take its uploads: BugSplat at `https://<database>.bugsplat.com/post/bp/crash/crashpad.php` with the annotations `format`, `database`, `product` and `version`, and attachments; Sentry at its minidump endpoint, without custom attachments for standalone Crashpad. The handler sends at most one report per hour unless told otherwise |
| C2 | `sentry-native` with its Crashpad backend | Adds breadcrumbs, logs, sessions and attachments, tied to Sentry's protocol. Worth it if he also wants non-crash errors reported |
| C3 | BugSplat's own C++ SDK | Windows only; Crashpad covers the rest anyway |

**The services** (pricing pages read on 2026-12-08):

| Service | Free plan | First paid plan |
| --- | --- | --- |
| [BugSplat](https://www.bugsplat.com/pricing/) | 10,000 crashes a month, 60 days kept, 1 user | Starter: 24 USD a month (290 a year), 25,000 crashes, 180 days, 5 users |
| [Sentry](https://sentry.io/pricing/) | Developer: 5,000 errors, 30 days, 1 user, 1 GB of attachments | Team: 29 USD a month (26 on yearly billing), 50,000 errors |
| Sentry self-hosted | No fee; a server to run | |

**Recommended:** C1 with BugSplat, the service he named: its free plan is twice Sentry's in crashes and days, it is
built for games, and it takes the log as an attachment. Because Crashpad does not care where it sends, moving to
Sentry later is a change of URL and annotations. C2 is the follow-up if he wants errors that are not crashes.

### Other engine pieces ("ect")

| Piece | Verdict | Why |
| --- | --- | --- |
| **Tracy profiler** (vcpkg 0.14.1) | **Yes, first** | A timeline of the frame by stage, with memory and locks, behind a build option that compiles to nothing when off. `RunTheStages` already times each stage for `--stats`; the same hook feeds Tracy. GPU zones on OpenGL through timer queries; on the new backend through PIX or RenderDoc only, since SDL's GPU API has no timer queries (checked 2026-12-10) |
| RenderDoc in-application API | Yes, small | A key that captures a frame in development builds; a header, no dependency |
| Dear ImGui developer overlay (vcpkg 1.93.0) | Later | Already ranked in the HD interface spec as the tool for a developer overlay; backends for OpenGL 3 and `sdlgpu3` |
| Indexed geometry, persistent and growable buffers, a transfer ring, merged adjacent draws | Yes, in the new backend from its first PR | What MuMain's renderer does, and the cure for #620 |
| GPU skinning and particles | Its own spec, right after P4, on MuMain's design (§ What MuMain's renderer teaches); particles one family at a time after it | The crowd's cost is CPU skinning and lighting, and MuMain's numbers show skinning is where the frames are. With no original mode, the bits the batches carry may change; what must hold is that effects placed on bones (which read the bone matrices, not the skinned vertices) stay where they are |
| Worker threads for skinning and particles | Later, after GPU skinning | Same cost, without changing bits; harder to keep the original's order. MuMain keeps its pool off by default, on only from 20 visible characters |
| Compressed textures (KTX2 with BC7) | With the HD art, if its size matters | The HD interface pack is about 50 MB of PNG; `ktx` 4.4.2 is in vcpkg |
| MSAA, anisotropic filtering, sRGB-correct blending | Video settings | Cheap in both backends (MuMain ships MSAA 4 and anisotropy 8, and keeps its interface at one sample); sRGB changes the colors of MU's art, so it is his look to approve, not a default |
| HDR output, physics, scripting | No | MU's art is SDR; MU has no physics; the game is C++ |
| Audio (SDL3_mixer), network, input | Keep | Nothing to gain |

## The design (for E1, G1 and C1)

### 1. Two backends behind the seam that exists

- `Render/Gl` stays as it is. A new library, **`Render/Gpu`**, implements the same interfaces with SDL's GPU API: the
  frame target with its flushes of `SpriteBatch` and `ModelBatch`, the texture store and the screen reader. The game
  and the rest of the engine do not change; the particle backend and `ITextureSlots` already sit above the batch.
- **Our call:** `Render/Gpu` is a fifth shared library, `Gpu`, beside `OpenGL`, and it links SDL3 for the GPU API
  only. ADR 0028 already cites engines that ship "one library per graphics backend"; the backend's ADR amends 0028's
  rule that only `Platform` and `Audio` see SDL.
- `Platform/Sdl/Window` splits creating the window from choosing its graphics: a GL context (today) or a GPU device
  claimed for the window (`SDL_CreateGPUDevice`, `SDL_ClaimWindowForGPUDevice`). The GL loader stays in its own file.
- **`app/` stops calling GL.** The version print, the viewport, the clear and the frame target's creation go behind a
  small `Render::Backend` factory that `app/` picks from the setting; `--stats` reads counts from an API-neutral
  struct both frame targets fill.
- **Raw texture names.** The GPU backend has no GL names. The two places that put one in the batch (a negative
  selector `-N` in the NEG32 path and in Kalima's surface decal) bind GL name `N`, whatever texture the driver gave
  that name. With no original mode, a small refactor before the backend makes them name, through the texture store,
  the texture the VM traces show the original bound for `N` (or none), and `rawTextureName` leaves `ModelDrawState`.
- **Presenting.** The 60 FPS pace runs with VSync (ADR 0030): `SDL_GPU_PRESENTMODE_VSYNC`; `[Video] VSync = off`
  maps to `MAILBOX` where the driver has it and `IMMEDIATE` otherwise. The adaptive VSync mode has no SDL GPU twin: on
  the GPU backend it becomes plain VSync, logged.
- **Settings:** `[Video] Renderer = opengl | gpu | auto` (default `opengl` until the last milestone, then `auto`) and
  `--renderer`; `[Video] GpuDriver = auto | vulkan | direct3d12 | metal`, passed to `SDL_HINT_GPU_DRIVER`. `auto`
  tries the GPU device and falls back to OpenGL, and the log says which one runs. Which driver `auto` asks for first on
  Windows (Vulkan, as MuMain, or Direct3D 12, SDL's own first choice) is Open decision 5. Debug builds create the
  device with SDL's validation on; release builds without it.

### 2. Shaders

- The three programs (sprite, model and, with the HD interface, the GUI batch) are written once in HLSL for the GPU
  backend and compiled to SPIR-V with glslang, to DXIL with DXC, and to MSL with `spirv-cross` when macOS comes, as
  MuMain does. The compiled blobs are committed beside their sources and embedded as byte arrays, so an ordinary build
  needs none of those tools; a CMake option (off by default) recompiles them, and a CI job recompiles them and checks
  that the committed blobs are current. OpenGL keeps its GLSL 330.
- MuMain's two traps hold here: vertex inputs pinned with `[[vk::location(n)]]` where a shader reads only some
  attributes, and cbuffers read before any storage buffer.
- Each program reproduces today's GLSL exactly: the color clamp before the texture, `GL_ADD`'s arithmetic, the alpha
  test at 0.25, the linear fog on eye depth, the same uniforms.
- `sdl3-shadercross` is not used: it wraps the same SPIRV-Cross and DXC, is still a preview, and would add a build
  step to every job.

### 3. The frame

- One command buffer per frame and one render pass per target. MU's depth clears between passes (the 3D pass's
  `glClear(GL_DEPTH_BUFFER_BIT)` at the start of a material pass) end the pass and begin the next with a cleared
  depth.
- Vertices go into a ring of transfer buffers sized to the largest frame seen, copied into growable vertex buffers;
  draws are indexed where the batch allows. Adjacent draws with the same state and contiguous vertices merge;
  nothing is sorted by texture, since terrain overlays and effects rely on the order.
- Textures are uploaded at load through a few persistent staging slots, reused once the GPU is done with them
  (MuMain: three of 4 MiB, a large image in bands of rows), with rows aligned to 256 bytes for Direct3D 12. Samplers
  are created once per state (the original's `GL_NEAREST` or `GL_LINEAR` with clamp or repeat), never per texture. A
  failed load stops the start with the stage that failed, never with a clean exit: MuMain's #620.
- Pipelines are cached by the batch's whole state: the sprite batch's three blends, the model batch's eight
  `ModelBlend`s with their switches (culling, depth write, depth test, texturing), and the topology. The alpha test
  and texturing stay in the fragment shader as uniforms, as on OpenGL, so they do not multiply pipelines.
- `IScreenReader` (screenshots, tests) downloads the swap target through a transfer buffer.

### 4. Parity

- **The batches do not change between backends**, so every golden and behavior test reads the same data on both.
- **Pictures:** a replay test renders the same recorded frames (the login, the selection, Lorencia, a crowd, the
  interface at 1,920 × 1,080) through OpenGL on llvmpipe and through the GPU backend on lavapipe (Mesa's Vulkan), on
  Linux CI, and compares the pixels. Both drivers share Mesa's rasterizer, so the difference should be zero or near it;
  the tolerance is set from the spike's measurement and written in the ADR.
- **If OpenGL goes** (Open decision 4), the replay's last OpenGL pictures are kept as goldens first, so the GPU
  backend keeps a reference.
- **Speed:** `--stats` on both backends at the crowded spot; the GPU backend may not be slower in CPU time per frame.
- Windows CI compiles the Direct3D 12 path and runs the non-GPU tests, as today. His machine has the final word on
  Direct3D 12 and Vulkan on real hardware.

### 5. Crash reports

- `Diagnostics::CrashReporter`, a port in `engine/Diagnostics`; the Crashpad adapter in its own library linked only
  by `app/` (as FoxAnti's layer is).
- **One handler.** Crashpad replaces the port of the original's handler (`MuError.dmp`, its x86 record and its log
  line go with the original mode, ADR 0032). The log line that says a dump was written stays, naming the minidump.
- **Settings:** `[Diagnostics] CrashReports = off | local | send`. `off` starts no handler. `local` keeps a standard
  minidump in `Crashes/`. `send` uploads it. The upload URL and BugSplat's database name come from the config
  (`[Diagnostics] CrashUploadUrl`); nothing is sent while it is empty. The default is an open decision.
- **Privacy (our proposal, his to confirm):** no indirectly referenced heap memory in the dump; the password's bytes
  are cleared as soon as the login request is written (no original mode asks to keep them); and a crash in the login
  scene, where the window may still hold them, is kept locally and never sent, whatever the setting. The account name is
  personal data too: it is not attached and not annotated. The attachments are the session log (which already never
  prints the login request, `FrontEnd/LoginWindow.h`) and the `[Video]` and `[Diagnostics]` settings, nothing else. A
  test crashes a child process with a known password typed and checks that its bytes are in no file the reporter would
  send.
- **Symbols:** today the only package is `windows-build.yml`'s zip (no `Data`, kept 14 days, no debug information),
  and the repository has no tags. P2 adds debug information to that package (PDBs on Windows; `-g` and a build ID on
  Linux), uploads the symbols with BugSplat's `symbol-upload` tool from the same workflow, and stamps each build's
  version (the commit) in the `version` annotation, so every build he downloads can be symbolicated. The client ID and
  secret live in the repository's secrets; the BugSplat database is his, created on his account.

### 6. Tracy

`MURET_PROFILER` (CMake, off by default) links Tracy's client into `app/` and the engine; with it off, the zones
compile to nothing. Zones: each scene stage (`RunTheStages`), the batch flushes, the texture loads, the network
reads; plots for vertices and draws per frame; GL timer zones on OpenGL. The GPU backend has no GPU zones: SDL's GPU
API has no timer queries, so its GPU time is read in PIX or RenderDoc.

### 7. What changes in the plans of 2026-12-07

- **HD interface:** `Gui::GuiBatch` stays CPU-side, as designed. Its `Render/Gl/GlGuiRenderer` gets a twin in
  `Render/Gpu` (premultiplied alpha, scissors, the same batch). If G1 is taken before the HD interface's M1, M1 writes
  both renderers; otherwise the GPU one lands with the backend's milestone. The GUI pipelines start with one sample,
  as MuMain's RmlUi layers do after multisampled layers were linked to device loss on NVIDIA with Vulkan. RmlUi's own
  `SDL_GPU` renderer is not used, as its GL3 one is not: MuRet renders RmlUi's output from its own batch. With no
  original mode, the RmlUi interface replaces the ported one piece by piece, as MuMain's did: a ported piece's drawing
  is deleted once its document is merged, no `[Video] Interface` setting is needed because each family's documents
  replace its ported drawing when its PR merges (Emanuel's card, 2026-12-09), and the parity suite stays the gate of
  each move (the same click sends the same packet).
- **Free camera and interactive map:** they no longer need an "off means byte for byte" path; whether each is on by
  default is his look to decide. The map's top-down pass is written against the backend interfaces, so it runs on
  both.

## The server

Nothing here needs it.

## Testing

- Every existing test and golden unchanged, on both backends where a backend runs.
- The pixel parity replay on Linux CI (OpenGL on llvmpipe against Vulkan on lavapipe).
- The GPU backend's own tests in `tests/render_gpu`, labelled like the GL ones, required on Linux CI.
- `main` opened for 60 frames with `--renderer gpu` in the three pacings, as CI does for OpenGL today.
- Crash reports: a crash writes the minidump and the log line; the password test; `off` writes no minidump and
  starts no handler process.
- Tracy: a build with `MURET_PROFILER=ON` compiles on the four build jobs; with it off, the binary does not link Tracy.

## Milestones

| PR | What | Why in this order |
| --- | --- | --- |
| Spike (not merged) | SDL's GPU API drawing the login and Lorencia (the sprite and model programs), with the shaders in HLSL through glslang and DXC on the CI build jobs | Measures before the dependencies are taken: build time and binary size added, CPU frame time at the crowd against OpenGL, the pixel difference on lavapipe, and Vulkan against Direct3D 12 on his Windows machine (CI has no GPU there). Shown to him with pictures and numbers |
| P1 | Tracy behind `MURET_PROFILER`, and the GPU time per frame on OpenGL in `--stats` | Small; tells where a frame's time goes before any optimization |
| P2 | Crash reports: Crashpad in place of the `MuError.dmp` port, BugSplat, the settings, the privacy test, the symbols workflow, its ADR | Independent of the backend; the first thing a player's machine gives back |
| P3 | The seam: the window's graphics choice, the backend factory that takes GL out of `app/`, `[Video] Renderer` and `GpuDriver`, the shader build step, the `Gpu` library and an ADR for SDL's GPU API (amending ADR 0028) | No new picture yet; OpenGL remains the only working backend |
| P4 | `Render/Gpu`: sprites, models, particles, text, the screen reader, with MuMain's resource and merge rules (§ 3); the parity replay and `tests/render_gpu` | `gpu` works by config and command line, logged as experimental |
| P5 | `auto` by default after his look on his own machine; then OpenGL's future (§ Open decisions, 4) | Offered only when it has proved itself on real hardware |
| GPU skinning | Its own spec and plan, on MuMain's design: rest-pose meshes on the GPU, packed bone palettes, CPU fallback for cloth, shadow volumes and waves | Right after P4, before P5 if the numbers say so: the crowd's frames are there, and it is written once, for the backend that stays |
| Lab (optional) | `labs/godot-mu`: Godot 4.7 with a GDExtension that shows Lorencia and a walking character through MuRet's readers | His call; answers "what would Godot give MU" with a picture, outside the client |
| Lab (optional) | `labs/` Vulkan quad: the CL5.0 quad in raw Vulkan, then in SDL's GPU API | His call; the learning of G3 without its upkeep |

P1 and P2 can start at once and in any order (both merged on 2026-12-10). P3 to P5 come after the spike and his yes.
Against the plans of 2026-12-07: the free camera can run beside any of these; the HD interface's M1 should start
after P3, so that its GUI renderer is written once for each backend from the start.

## Risks

| Risk | Answer |
| --- | --- |
| SDL's GPU API is young and has bugs on some drivers (MuMain's #620) | OpenGL stays as the fallback and `auto` falls back on device failure; MuMain's issues are read before each backend PR; the backend shares samplers and staging buffers from the start |
| The shader blobs drift from their sources | A CI job recompiles them with glslang and DXC and fails when a committed blob is stale (MuMain validates its blobs the same way) |
| No GPU time on the new backend | SDL's GPU API has no timer queries: PIX or RenderDoc on his machine, and OpenGL's `--stats` GPU time while OpenGL exists |
| Direct3D 12's driver faults (MuMain added switches to turn its culling and triangle merging off) | The spike measures Vulkan and Direct3D 12 on his machine; `[Video] GpuDriver` picks either; uploads are 256-byte aligned |
| The two backends drift | The same batches in both; the pixel replay on every PR that touches `Render/` |
| CI cannot test Direct3D 12 | Compiled on Windows CI; checked on his machine before P5; Vulkan on lavapipe covers the shared logic |
| A crash dump leaks credentials | No indirect memory, zeroed fields, a test that looks for a typed password, `send` only with consent |
| Crashpad's handler process fails to start on a player's machine | The client logs it and runs without reports; a test starts the client with the handler missing |
| Tracy's client in a release build | Off by default; compiled out |
| The move to Godot is wanted after all | The lab gives him a picture before any decision; nothing in E1 blocks a later E4 |

## Open decisions

1. **The engine:** decided (his tap, 2026-12-08 18:21Z): MuRet's engine (E1), and the Godot lab is built.
2. **The graphics API:** decided with it: SDL's GPU API as a second backend beside OpenGL (G1), starting with the
   spike.
3. **Crash reports:** BugSplat, decided with it. Still his, taken as recommended until he says otherwise: the default of
   `[Diagnostics] CrashReports` (recommended: `local`, and `send` only when the player writes it in the config: no
   prompt, since the original interface has no place for one and the modern one does not exist yet); and the privacy
   rule of § 5 (never send a crash from the login scene, never attach the account). Today he is the only player, so
   `send` in his own config is the whole rollout.
4. **OpenGL's future:** still his, decided at P5 at the latest: removed once the GPU backend has proved itself on
   his machine, as MuMain did (it ships SDL's GPU API as its only renderer; now recommended: with no original mode
   nothing needs it as a reference, and one backend halves the renderer work of the HD interface), or kept as the
   fallback for GPUs older than about 2012.
5. **The first driver on Windows:** Vulkan (MuMain's default) or Direct3D 12 (SDL's own first choice), set at the
   spike from his machine's numbers; the other stays one `[Video] GpuDriver` line away.

## Left to the builder

Type and function names; the transfer
ring's size and growth; the pipeline cache's key layout; the parity tolerance once measured; the ADR numbers; the
release workflow's file name.

## Sources

Read on 2026-12-08 unless a page gave an older copy date.

- MuMain: [README](https://github.com/sven-n/MuMain), [#580](https://github.com/sven-n/MuMain/pull/580),
  [#620](https://github.com/sven-n/MuMain/issues/620), [#745](https://github.com/sven-n/MuMain/issues/745),
  [#1080](https://github.com/sven-n/MuMain/issues/1080). Read on 2026-12-10: `docs/build/rendering-parity.md`,
  `docs/GPU Skinning/` (README, `immediate-renderer-architecture.md`, `gotchas-and-patterns.md`,
  `glperf/README.md`), the root `CMakeLists.txt` (shader compilation) and #745's measurements.
- SDL GPU, read on 2026-12-10: `include/SDL3/SDL_gpu.h` (no timer queries; Direct3D 12's row alignment) and
  `src/gpu/SDL_gpu.c` (driver order) on `libsdl-org/SDL` main;
  [SDL_shadercross's README](https://github.com/libsdl-org/SDL_shadercross).
- SDL: [GPU API category](https://wiki.libsdl.org/SDL3/CategoryGPU),
  [`SDL_HINT_GPU_DRIVER`](https://wiki.libsdl.org/SDL3/SDL_HINT_GPU_DRIVER),
  [SDL 3.4.0 announcement](https://discourse.libsdl.org/t/announcing-sdl-3-4-0/65438).
- RmlUi backends: [readme](https://github.com/mikke89/RmlUi/blob/master/readme.md).
- Godot: [4.6 release](https://godotengine.org/releases/4.6/), [4.7 release](https://godotengine.org/releases/4.7/),
  [`Engine.max_physics_steps_per_frame`](https://docs.godotengine.org/en/stable/classes/class_engine.html),
  [renderers](https://docs.godotengine.org/en/stable/tutorials/rendering/renderers.html),
  [`ProjectSettings`](https://docs.godotengine.org/en/stable/classes/class_projectsettings.html);
  [rose-godot](https://github.com/rminderhoud/rose-godot); godot-cpp's CMake (`cmake/godotcpp.cmake`).
- Windows on Arm: [Microsoft Q&A on OpenGL](https://learn.microsoft.com/en-us/answers/questions/2108070/is-windows-11-arm-native-support-opengl),
  [Qualcomm's porting guide](https://www.qualcomm.com/content/dam/qcomm-martech/dm-assets/documents/porting-games-to-windows-on-snapdragon.pdf).
- Crash reports: [BugSplat pricing](https://www.bugsplat.com/pricing/),
  [BugSplat and Crashpad](https://docs.bugsplat.com/integrations/desktop/crashpad),
  [BugSplat on Linux](https://docs.bugsplat.com/integrations/desktop/linux),
  [Sentry pricing](https://sentry.io/pricing/),
  [Sentry and Crashpad](https://docs.sentry.io/platforms/native/guides/crashpad/),
  [sentry-native's Crashpad backend](https://docs.sentry.io/platforms/native/configuration/backends/crashpad).
- vcpkg: the `ports/*/vcpkg.json` files at `9a5dfef5`.
