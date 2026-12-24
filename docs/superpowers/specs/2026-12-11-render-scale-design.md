# Render scale: the 3D drawn smaller and stretched to the window

- **Status:** draft for Emanuel's approval (2026-12-11). He chose the approach on a card at 02:32Z: "Solo el 3D, como
  MuMain". Plan: [2026-12-11-render-scale.md](../plans/2026-12-11-render-scale.md). A builder check read it against the code; the calls it settled are
  marked "(builder's call)".
- **Part of:** step 2 of the resolution plan he approved on 2026-12-10 21:44Z ("me parece bien la propuesta"), in the
  Claude Doc [Cómo manejan la resolución MuMain y otros juegos](https://claude.ai/artifact/GhCFeQ7rTcP8Dsof8EfhQ7):
  1 the 1920 × 1080 cap (PR #31), **2 render scale**, 3 a ceiling on the interface's scale, 4 optional integer
  interface scale, 5 the system's display scale, 6 live changes from Options, 7 lifting the cap.
- **Builds on:** P4, the SDL GPU backend (PRs #23 to #34, [ADR 0034](../../adr/0034-sdl-gpu-backend.md)), not merged
  yet. The branches stack on `claude/p4-run-parity`.
- **Measured on:** `claude/p4-run-parity` at `943a6eb`; MuMain (`sven-n/MuMain`) at `622d08d` (2026-12-09).

## The ask

Emanuel, 2026-12-11 02:09Z: "recordá que esto se tenía que seguir el tema del escalado de resolución como en mumain o
parecidos". The plan's step 2 said: draw into a texture and stretch it to the window, "primero con filtro bilineal y
FSR 1 más adelante, como MuMain".

## Why

The window's size is today the only knob for how much the GPU draws: every pixel of the window is drawn at full cost,
and the cap of 1080p is there partly because of it. A render scale draws the 3D world on fewer pixels and stretches it,
so a weak GPU keeps its frame rate at 1080p, and, once the cap is lifted (step 7), a 1440p or 4K window stays playable
without changing the monitor's mode. MuMain, the reference he named, does exactly this.

## What MuMain does

Read from `src/source/Render/PostProcessing/RenderScale.h`, `SceneBoundary.h`, `Render/Renderer/FrameDescription.cpp`
and `MuRendererSDLGpu.cpp`. MuMain has no license file: this design takes its behavior, not its code.

- `[Render] RenderScale`, 50 to 100 % (default 100), and `Sharpness`, 0 to 100 % (default 0). Out of range is clamped.
- Only the 3D scene is drawn at the scale. A scene calls `EndSceneGeometry` where its 3D world ends (the login after
  its world, sprites and particles; the game after `RenderGameWorld`; the character scene after its world). The
  recorded frame splits there: what came before is the scene, drawn into a texture of the render size; what comes after
  is the interface, drawn at the window's size on top of the stretched scene. The first mark of a frame wins; a frame
  without one is drawn whole at the window's size.
- The scene is stretched with FSR 1: EASU upscales, RCAS sharpens (also alone at 100 %). Viewports recorded for the
  window are scaled to the render size by the ratio of the two sizes.
- "A scene drawn at the render size has its own depth: the UI then starts from a cleared one."
- Only on SDL GPU, and only in its "Enhanced" look.

## Goals

- `[Video] RenderScale` from 50 to 100 % draws the 3D world at that share of the window, in each dimension, and
  stretches it to the window. The interface, its letters and its 3D items stay at the window's size, sharp.
- At 100 % with no sharpening (both defaults) nothing changes: the same draws, the same pixels, the same
  characterization goldens.
- Bilinear stretch first; FSR 1 (EASU + RCAS) with `[Video] Sharpness` after it, as the plan says.
- What the server sees does not change: the camera, picking and the mouse ray stay in window pixels.

## Non-goals and anti-goals

- **Not** a fixed internal resolution for the whole frame (DevilutionX's way): the interface would blur. That is the
  card's other option.
- **Not** on OpenGL. OpenGL is still the default renderer, but its future is decided at P5, and the engine spec's rule
  for new GPU work (GPU skinning) is "written once, for the backend that stays". With OpenGL a scale under 100 % is
  logged once and the frame is drawn at full size.
- **Not** live from the game yet: the value is read at start. Changing it live belongs to step 6 (Options).
- **Not** a dynamic resolution that follows the frame time.
- **Anti-goal:** a scaled frame whose 2D interface (windows, letters, cursor) is not pixel-for-pixel what the unscaled
  frame draws on top. The interface's 3D items are the one exception (§ 3, last point).

## Constraints

- No original mode (ADR 0032), but the research's draw order stays: the 2D drawn before the world (the login's sky,
  0x15 and 0x16, and the selection's 0x717 and 0x718) belongs to the scene, and the 2D after it to the interface.
- The 3D items of the interface (inventory, shops, the card portrait) are 3D passes after the world. Only the card
  portrait clears depth (`Pass3D::clearDepth`, 0x495949); the others draw over the world's depth in the original.
- `GpuFrameTarget` queues the whole frame and replays it at `Present` (and at `ReadBack`), so the split is known when
  the passes are recorded into the command buffer. Viewports are queued as GL numbers (bottom-left, integers);
  `SDL_GPUViewport` takes floats.
- The frame's color texture is already `COLOR_TARGET | SAMPLER` and is blitted to the swapchain; `SDL_BlitGPUTexture`
  takes a filter (nearest today).
- FSR 1 is AMD's FidelityFX code under the MIT license; the shaders go through `compile_gpu_shaders.py` (DXC, SPIR-V and
  DXIL), whose header is committed.

## Approaches

1. **Only the 3D, MuMain's way (recommended).** The scene marks where its 3D ends; the backend draws what came before
   into a smaller texture and stretches it; the interface draws on top at full size. Sharp interface and text, the
   same rule MuMain uses, and it keeps working when the cap is lifted. Costs a mark in each scene with a world and a
   split in the GPU replay.
2. **The whole frame at an internal resolution (DevilutionX's way).** No marks: the frame target draws everything at
   up to 1080p and stretches it. Simplest, but the interface and the letters blur on big windows, and the interface's
   own scale (step 3) would be measured against the internal size, not the window.
3. **Both backends.** Approach 1 on OpenGL as well (a framebuffer of the render size, `glBlitFramebuffer` at the mark).
   OpenGL draws as it goes, so it would need the mark before the frame starts or a frame of delay; and FSR would need
   GLSL ports. Rejected for the cost on a backend whose future is open.

## The design

### 1. The mark: `SceneCanvas::endScene`

`Render::Frame::SceneCanvas` gets `std::function<void()> endScene`: "the end of the 3D scene: what was drawn before is
the scene, drawn at the render scale; what comes after is the interface, at the window's size. The first call of a
frame counts; a frame without one is drawn whole at the window's size." It flushes the open sprite and model batches
first, so everything recorded before it belongs to the scene.

The scenes call it once per frame, as a stage of their draw tables, right after the stage that ends their world:

| Scene | After | Before |
| --- | --- | --- |
| Login (`LoginScene`) | "sands" (0x6352cd) | "texts" (0x6353e1) |
| Character selection (`CharacterSelectScene`) | "world pass" (0x634785) | "messages" (0x634949) |
| Game (`GameDrawStages`) | "world pass" (0x637410, with its tail of eye passes) | "picking" (0x637641) |

The login's logo is a 3D model of its world pass (`LoginModels`): it is drawn at the render scale. The credits screen,
the loading screens and any scene without a world never mark, so they draw at full size. `GlFrameTarget`'s
`endScene` only flushes.

### 2. The setting

- `[Video] RenderScale = 100` in the config and `--render-scale N` on the command line, a whole percent from 50 to 100.
  A value outside the range, or not a number, is an error that names the range, as `[Video] MaxFps` does (MuMain
  clamps instead; MuRet's config rejects, builder's call).
- `Render::ScaledSize(PixelSize window, int percent)`: each side `round(side × percent / 100)`, at least 1; 100 returns
  the window unchanged. 1920 × 1080 at 75 % is 1440 × 810; at 50 % it is 960 × 540.
- The start log says the scale and the size it gives, or, with OpenGL and a scale under 100, that it is ignored.

### 3. The GPU replay (bilinear)

- `GpuFrameQueue::EndScene()` closes the current pass so the next draw starts a new one, and remembers how many passes
  the scene has; a second call in the frame does nothing. `Clear()` forgets it.
- `GpuFrameTarget` keeps a second pair of color and depth textures, of `ScaledSize(area, percent)`, made and released
  as the frame's own pair follows the drawing area. At 100 % there is no second pair and nothing below happens.
- With a scale under 100 and a marked frame, `Replay` records:
  1. the scene's passes into the scene pair, the first one clearing the color to the background and the depth;
     each viewport scaled by `sceneSize / area` on both axes, as floats, from GL's bottom-left to SDL's top-left;
  2. a blit of the whole scene color onto the whole frame color, `SDL_GPU_FILTER_LINEAR`;
  3. the interface's passes into the frame pair, loading the color and clearing the depth in the first one (MuMain's
     rule: the scene's depth stays at the render size).
- A frame that is not marked replays as today. A frame is scaled only when its mark comes before any `ReadBack`: a
  `ReadBack` before the mark draws the frame whole at the window's size, and the later mark is ignored (builder's call;
  nothing reads that early today, screenshots read after the draw). A `ReadBack` after the mark reads the stretched
  scene with the interface so far, and the rest of the frame goes on in the frame pair.
- At 100 % with no sharpening, `GpuFrameTarget`'s `endScene` does nothing, so the frame keeps its flushes and draws.
- The interface's 3D items lose the world's depth under a scale below 100: an item that the world's depth would have
  hidden in part is drawn whole. This is MuMain's rule; stretching the depth too would need a pass that writes depth
  from a sampled depth texture, for a difference that only shows when the player lowers the scale (builder's call). At
  100 % the depth is shared as today.

### 4. FSR 1 (after the bilinear stretch works)

- `[Video] Sharpness = 0`, 0 to 100 %, clamped like the scale.
- The blit of step 3.2 becomes EASU: a full-window triangle into an intermediate color texture of the window's size,
  reading the scene color with a linear sampler and FSR's four `uint4` constants for the two sizes (`FsrEasuCon` with
  the whole input as its viewport).
- With a sharpness above 0, RCAS reads that texture and writes the frame color; with 0 the EASU pass writes the frame
  color directly.
- At 100 % with a sharpness above 0 only RCAS runs, as in MuMain, and only on a marked frame (builder's call): the
  scene's passes draw into the frame pair as today; at the mark the frame color is copied to a window-size texture
  (`SDL_CopyGPUTextureToTexture`), RCAS reads it and writes the frame color, and the interface's passes go on with the
  world's depth, as the size did not change. Milestone 4 keys its second pair on a scale below 100; milestone 5 adds
  this path beside it.
- The strength: RCAS's `sharpness` in stops is `2 × (1 − percent / 100)` (0 stops, the strongest, at 100 %).
- The two shaders are ported from AMD's `ffx_fsr1.h` (MIT, its notice kept in the HLSL) to the HLSL of
  `Render/Gpu/Shaders/`, compiled by `compile_gpu_shaders.py` like the others.

## Testing

- **Unit:** `ScaledSize` (the 100 % identity, rounding, the 1-pixel floor), the viewport scaling (bottom-left to
  top-left, fractions kept), the config's clamping, `GpuFrameQueue::EndScene` (splits the passes, the first mark wins,
  no mark keeps one list, a mark with nothing before it).
- **Scenes:** each of the three scenes calls `endScene` once per frame, after its world and before its first 2D on
  top; a recorded login frame's sprites before the mark are the sky and the sands, and after it the texts.
- **GPU (lavapipe, as the other `render_gpu` tests):** at 50 % a scene quad of one-pixel stripes comes out blended and
  an interface quad on top keeps its exact edges; at 100 % the frame equals the unscaled path byte for byte; a
  `ReadBack` after the mark reads the stretched scene, and one before it leaves the frame unscaled.
- **Unchanged:** the characterization goldens and the OpenGL vs SDL GPU parity tests run at 100 % and sharpness 0.
  The recording frame target of the scene tests keeps where the mark came as a field of the recorded frame, not as an
  event, so `FrameDigest` and every frame's digest stay the same.
- **Pictures for Emanuel:** the login, the selection and Lorencia at 1920 × 1080, at 100, 75 and 50 %, bilinear and
  then FSR, as the earlier rounds.

## Milestones

Stacked pull requests on `claude/p4-run-parity`, one concept each:

1. This spec and its plan (docs only).
2. The mark: `SceneCanvas::endScene` and the three scenes (no visible change).
3. The setting and the sizes: `[Video] RenderScale`, `--render-scale`, `ScaledSize`, the start log.
4. The bilinear stretch in the GPU replay, with its GPU tests and pictures.
5. FSR 1 (EASU and RCAS) and `[Video] Sharpness`, with its tests and pictures.

## Left to the builder

- Where the scaling helpers live (`Render/` next to `ScreenLayout`, or `Render/Gpu/`), and their names.
- The exact float rounding of a scaled viewport, as long as an edge at the window's border stays at the scene's border.
- Whether the frame counts report the scene's size.
- The wording of the logs (Spanish, as the rest of the client's log).
