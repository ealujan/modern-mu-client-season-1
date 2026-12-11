# GPU skinning: animated models skinned on the GPU

Follows the engine upgrade spec ([2026-12-08-engine-upgrade-design.md](2026-12-08-engine-upgrade-design.md), § Other
engine pieces and § Milestones: "GPU skinning: its own spec and plan, on MuMain's design ... right after P4, before P5
if the numbers say so"). Stacked on P4 (PR #33). Read on 2026-12-11: MuMain's `docs/GPU Skinning/` (README,
`gotchas-and-patterns.md`, `immediate-renderer-architecture.md`) and SDL3's GPU documentation (SDL wiki, through
Context7).

## The ask

Emanuel, 2026-12-11: "sigamos", working stacked as in P3 and P4, with current API documentation looked up through
Context7. The engine spec already fixed the what: the crowd's frames go to the CPU building every animated model's
vertices, and MuMain measured that skinning on the GPU is where the frames are (its characters' upload fell from about
1,225 KB to 141 KB a frame, 140 to more than 180 FPS; map objects from 3.85 MB to 117 KB a frame).

## What exists today

- **Rigid skinning.** A `.bmd` vertex and a normal each name one bone (separate indices), with no weights
  (`Data/Models/Model.h`). `Models/Skinning` has three formulas, all ported from 0x4ebc80:
  - `SkinMesh`: position `(R·p + t)·s + P`, normal `R·n` (characters and most models);
  - `SkinMeshInWorld`: position and normal by world bones that already carry scale and origin, with the x87 roundings
    (`OriginalVectorTransform`; world objects);
  - `SkinMeshAroundBones`: `(R·p·k + t)·s + P` with a bone scale `k` (outlines).
- **The draw.** `game/Actors/Drawing/CharacterDrawing.cpp` (`TrianglesAt`/`Triangles`, 17 call sites) writes each pass
  of a mesh as world-space triangles into `Render::ModelBatch`: per corner the skinned position, a UV (the mesh's plus
  a shift, or a shine UV from the skinned normal) and a color (a constant, or times `NormalLight` of the skinned
  normal). A character is about ten meshes, each drawn in one to four passes, every frame.
- **The backends.** OpenGL uploads the batch's vertices each frame (`GlModelRenderer`); SDL GPU copies them through its
  vertex ring (`GpuFrameQueue`, `GpuFrameTarget`). Neither knows a mesh: there is no per-model matrix.
- **Other readers of skinned vertices.** The pose buffer and effects (`PosePublishing`), pets (`HelperTable`), castle
  weapons, the letter portrait, monster passes, cloth, shadows flattened on the ground and vertex waves read
  `Models::SkinnedMesh` positions or normals on the CPU.
- **Tests read the batches.** The behavior goldens (`FrameDigest` over `RecordingFrameTarget`) and the drawing goldens
  (`test_golden_character_drawing`, `test_golden_skinning_trace`) compare batch vertices; the parity tests (P4) compare
  OpenGL's and SDL GPU's pixels, exact on the recorded runs since #34.

## Goals

1. A plain textured pass of a skinned mesh uploads no vertices per frame: the mesh's rest pose goes to the GPU once,
   and each frame carries only its bone palette (12 floats a bone) and a few values per draw.
2. Both backends skin with the same math (OpenGL in GLSL, SDL GPU in HLSL), so the recorded runs stay at 0 px
   (**pending Emanuel's card**; the alternative is in Approaches, B).
3. The goldens do not change: tests expand a skinned draw on the CPU with today's functions, so they still see the
   vertices they see today.
4. Measured: the crowd scene (fake server `multitud`, 150 monsters) with `--stats`, before and after, for the CPU's
   frame time and the 3D vertices and bytes uploaded; the real FPS come from Emanuel's Windows machine.

## Non-goals

- Weights or several bones per vertex: the format is rigid.
- Computing bones on the GPU, or animation threads (later, per the engine spec).
- In this step, these stay on the CPU as today: cloth, shadows flattened on the ground (`FlattenOnTheGround`), vertex
  waves, and the shine and chrome passes whose UVs come from the skinned normal (MuMain moved those into its shader;
  they follow once the numbers say so).
- Index buffers: rest corners are triangle lists, like everything else in the batch.

## Anti-goals

- Effects that read bones or skinned vertices moving: bones stay computed on the CPU, and any CPU reader still gets the
  same `SkinnedMesh` it gets today.
- A skinned draw recorded with missing pieces (an unknown mesh, a palette that did not fit, a buffer that failed to
  grow): that draw goes the CPU way, whole, never half recorded (MuMain's rule).
- A visible difference from today beyond float rounding.

## Constraints

- No SDL GPU type outside `Render/Gpu`; `Game` links only `Engine` (ADR 0034).
- SDL GPU (SDL wiki, `SDL_CreateGPUShader`): vertex-shader storage buffers at `(t[n], space0)` after any textures,
  uniforms at `(b[n], space1)`, registers from 0 without gaps; storage buffers created with
  `SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ` and bound with `SDL_BindGPUVertexStorageBuffers`. MuMain's two traps:
  pin vertex inputs with `[[vk::location(n)]]` when a shader reads only some attributes, and read the cbuffers before
  any storage load (spirv-cross's MSL numbering).
- OpenGL 3.3 core: palettes in a texture buffer (`GL_TEXTURE_BUFFER`, `GL_RGBA32F`, core since 3.1), rest corners in a
  VBO per mesh. The new shaders take the same Vulkan conventions as the others (`MU_VULKAN_CLIP_SPACE`, R14).
- Shaders: HLSL compiled by DXC behind `MURET_COMPILE_SHADERS`, blobs committed and checked by CI (P3).
- Repo rules: CODING_RULES (functions ≤ 60 lines, named values), Spanish logs and errors, English code and comments;
  one concept per PR, each task on its own `claude/...` branch stacked on the previous; only Emanuel merges.

## Approaches

- **A. A skinned draw in the batch, skinned in a shader on both backends** (recommended). One game change, one batch
  command, two small vertex shaders with the same math. OpenGL, the renderer he plays today, gains too, and the
  recorded runs stay exact. Cost: a GLSL shader and a texture buffer that P5 deletes if it removes OpenGL.
- **B. The same skinned draw, but OpenGL expands it on the CPU.** Written once, for the backend that stays. OpenGL
  looks and runs as today. Cost: CPU and GPU round differently, so the recorded-run parity needs a tolerance on
  animated models, the exactness Emanuel chose for #34.
- **C. Keep the triangles and make the CPU faster** (threads, SIMD). Rejected: the upload stays the same size, and
  MuMain's numbers point at the upload; threads come later anyway.

## The design

1. **Rest corners.** `Models::SkinnedCorners`, built once per mesh from `Data::Models::Mesh`: for each triangle corner
   the rest position and its bone, the rest normal and its bone, and the mesh UV. Kept in an Engine cache keyed by a
   `MeshKey` (Claude's call): a serial the model libraries give each model when it loads, never reused, plus the
   mesh's index. Model ids are not enough: the game scene releases and reloads ids 0..159 on every map change, the
   login and selection scenes hold their own world models with the same ids, the fauna models are emptied per map, and
   `ItemDrawing`'s cloth-written copies share the original's id. A release tells the cache and the backends to drop
   that serial's corners and buffers; a cloth-written copy is never eligible (cloth stays on the CPU).
2. **The recipe.** `Models::SkinRecipe` names the formula and its values: bones, object scale `s`, position `P`, bone
   scale `k`. One expression covers the three: position `(R·p·k + t)·s + P`, normal `R·n`; `SkinMeshInWorld` is
   `k = 1, s = 1, P = 0` with world bones.
3. **The batch.** `ModelBatch::AddPalette(bones) -> PaletteId` copies a pose's bones once into the frame's palette
   arena (3 rows × 4 floats, row major); `ModelBatch::SkinnedTriangles(MeshKey, palette, recipe, look)` records a
   command of a new kind with its state, fog and texture env like any other, and a look: color, whether it is lit by
   `NormalLight`, and the UV shift. A palette is named by its id, never by a pointer (MuMain: a stack array reuses
   addresses). Commands keep submission order; a skinned command merges with nothing.
4. **The CPU expansion.** `Render::ExpandSkinned` turns a skinned command into the vertices `Triangles` writes today,
   bit for bit, with today's functions (including the x87 roundings of the world formula). `RecordingFrameTarget`,
   the digests and the drawing goldens use it, and so does any backend draw that falls back. The digest hashes each
   command's first vertex and count, so the test side merges expanded commands back the way `ModelBatch` merges
   triangles today; a batch that is never given a corner cache (the ~110 test files that build a bare `ModelBatch`)
   records triangles exactly as today.
5. **The game.** `MeshDraw` carries its recipe. `Triangles` records a skinned draw when the pass is eligible:
   positions straight from a recipe (not flattened, not cloth, not waved), UV the mesh's plus a shift (not shine), and
   a constant color, lit or not. Everything else writes triangles as today. Where no CPU reader needs a mesh's
   `SkinnedMesh`, its CPU skinning is skipped; which draws qualify first is the plan's call.
   **All passes of a mesh go the same way in a frame** (Claude's call): the glow, shine and chrome passes are drawn
   with the depth test at less-or-equal and land exactly on the base pass's depth, and GPU positions do not match the
   CPU's bits (the world formula's x87 roundings, fused multiply-adds). So if any pass of a mesh stays on the CPU this
   frame, its base pass does too; the game decides it where the mesh's draw starts, before its first pass.
6. **SDL GPU.** `Render/Gpu` keeps each mesh's corners in a GPU buffer (uploaded once through the staging slots), the
   frame's palettes in one storage buffer grown like the vertex ring, and skinned pipelines per `ModelPipelineKey`
   (the same 64 states). `SkinnedModel.vert.hlsl` reads the corner, the two bones from the palette and the per-draw
   uniforms, and hands the existing fragment shader what the model vertex shader hands it today.
7. **OpenGL.** `Render/Gl` keeps a VBO per mesh, uploads the frame's palettes into a texture buffer once, and draws
   with a GLSL program that does the same math and shares the model fragment shader.
8. **Tests.** The expansion equals today's `Triangles` for each formula, lit and unlit, with and without a shift; the
   batch records and expands; each backend draws a skinned command like its expansion (synthetic parity: every
   formula, culling, fog, blends); the recorded runs stay exact; the goldens stay as they are.
9. **Numbers.** `--stats` adds skinned draws and palette bytes. The crowd scene is measured before and after. It lives
   only on the spike branch (`claude/spike-sdl-gpu`: `labs/godot-mu/muret/FakeLorenciaServer.cpp` with `multitud`,
   driven by `labs/godot-mu/scripts/capture_gpu_spike.sh`), so the plan's first task brings it over and takes the
   "before" numbers before any skinning lands (Claude's call).
10. **If the recorded runs stop being exact under A** (Claude's call): find the cause as in P4's Task 9 (a minimal
   case per difference); a fused multiply-add is pinned with HLSL's `precise` and GLSL's `precise` where the context
   has `GL_ARB_gpu_shader5` (GLSL 3.30 has no `precise`). Only a cause with no such fix gets a tolerance, written in
   ADR 0034 with its measurement; P4's `ParityTolerance` (one level) is not loosened for it.

## Left to the builder

- The corner and palette layouts, as long as both shaders read the same.
- Which game passes become eligible in the first PR (the plain textured body and monster passes first).
- Whether `SkinnedCorners` lives in `Models` or `Render`, and the cache's owner.
- Names.

## Open

- **OpenGL skins too, or expands on the CPU** (Approaches A or B): Emanuel's card of 2026-12-11.
- Shine and chrome UVs on the GPU: after the numbers.
