# 0035. GPU skinning

**Status** · Accepted as the design of [GPU skinning](../superpowers/specs/2026-12-11-gpu-skinning-design.md), the
engine upgrade's step after P4, with approach A, which Emanuel chose on 2026-12-11: both backends skin in their vertex
shaders. It builds on [ADR 0034](0034-sdl-gpu-backend.md) (the two backends and their exact recorded-run parity). The
numbers below are one CI run on a runner without a GPU; the real FPS come from Emanuel's Windows machine.

## Context

- **What the client did.** Every animated model was skinned on the CPU every frame (`Models/Skinning`: the three rigid
  formulas of 0x4ebc80, one bone per vertex and per normal, no weights), and each pass of each mesh was written as
  world-space triangles into `Render::ModelBatch`, which both backends uploaded whole every frame. In the crowd scene
  (Lorencia, 150 monsters, `Client/tools/crowd/`) that is about 424,000 3D vertices, about 15.3 MB, a frame.
- **What the spec asks.** The engine upgrade spec put GPU skinning right after P4, on MuMain's design, and MuMain
  measured that the frames are in the upload: its characters went from about 1,225 KB to 141 KB a frame (140 to more
  than 180 FPS) and its map objects from 3.85 MB to 117 KB a frame. The goals: a plain textured pass of a skinned
  mesh uploads no vertices per frame, only its bone palette; both backends skin with the same math, so the recorded
  runs stay at 0 px; the goldens do not change; and any CPU reader of a `SkinnedMesh` still gets today's values.
- **Constraints.** No SDL GPU type outside `Render/Gpu`, and `Game` links only `Engine` (ADR 0034); OpenGL 3.3 core;
  shaders in HLSL through DXC with committed blobs (ADR 0034, decision 5).

## Decision

1. **Approach A: a skinned draw in the batch, skinned in a shader on both backends.** `ModelBatch::AddPalette(bones)`
   copies a pose's bones once into the frame's palette arena and returns a `PaletteId` (never a pointer: MuMain's
   stack arrays reuse addresses); `ModelBatch::SkinnedTriangles(MeshKey, mesh, PaletteId, SkinRecipe, SkinnedLook)`
   records a command of its own kind that merges with nothing. SDL GPU skins it in `SkinnedModel.vert.hlsl`, OpenGL in
   a GLSL program with the same expressions in the same order, and both share their model fragment shader. Rejected:
   - **B, OpenGL expands the skinned draw on the CPU:** written once, for the backend that stays, but the CPU and the
     GPU round differently, so the recorded runs would need a tolerance on animated models, the exactness #34 won.
   - **C, keep the triangles and make the CPU faster** (threads, SIMD): the upload stays the same size, and MuMain's
     numbers point at the upload.
2. **The recipe.** `Render::SkinRecipe` names the formula and its values. One expression covers the three formulas:
   position `(R·p·k + t)·s + P`, normal `R·n`. `World` stops at `R·p + t`, with world bones that already carry the
   scale and the origin; `Object` is `k = 1`; `AroundBones` takes the mode's bone scale `k`.
3. **The mesh's key: a serial never reused, plus the mesh's index.** Each model library gives every model a serial when
   it loads it (`IModelLibrary::SerialOf`, 0 for none), and the key adds the mesh's index in 16 bits. Model ids are not
   enough: the game scene releases and reloads ids 0 to 159 on every map change, the login and selection scenes hold
   their own models under the same ids, the fauna is emptied per map, and a cloth's written copy shares the original's
   id. The rest corners (`BuildSkinnedCorners`, 40 bytes a corner: position and bone, normal and bone, uv) go to the
   GPU once per key.
4. **Eviction after `UnusedMeshFrames` (600) frames, not a release notice.** Each backend drops a key's buffers after
   600 frames without a draw (`Render/Skin`, so both use the one constant, ruling R1). The spec's release notice was not
   needed: a reloaded model gets a new serial, so a stale buffer can never be drawn, and an unused one goes on its own.
   The cost is a released model's corners staying up to 600 frames.
5. **The palette: 3 × `float4` a bone, row major.** Row r is `(m[0][r], m[1][r], m[2][r], m[3][r])` of the
   `Math::BoneTransform`: the rotation's row and the translation's r. SDL GPU reads the frame's rows from one storage
   buffer, grown like the vertex ring, as a `ByteAddressBuffer` (row r is `asfloat(Load4(r * 16))`): SDL's Direct3D 12
   backend views every storage buffer as raw bytes, and Vulkan reads the same bits. OpenGL reads them from a
   `GL_TEXTURE_BUFFER` of `GL_RGBA32F`, uploaded per flush.
6. **`precise` on both shaders.** Every operation of the skin, the light and the UV shift is `precise` in HLSL (the
   SPIR-V marks each NoContraction); GLSL 3.30 has no `precise`, so OpenGL's shader uses it where the context has
   `GL_ARB_gpu_shader5` (`MU_PRECISE`). On Mesa it changes nothing (parity is 0 px without it); it is there for drivers
   that fuse a multiply and an add, which would move a vertex off the CPU's bits.
7. **The whole flush falls back to the CPU.** When a flush's palettes do not fit, a mesh's upload fails or, on SDL GPU,
   a skinned pipeline cannot be made (it is made when the flush is prepared, not at Present), every skinned draw of that
   flush is expanded on the CPU (`ExpandSkinnedDraws`, today's functions, bit for bit) and drawn as triangles, with one
   warning per target. A skinned shader or program that cannot be made turns skinning off, not the backend: the
   backend starts, says so once, and expands every flush. A skinned draw is never drawn in part; what fails after the
   flush on SDL GPU (mapping the palettes' transfer buffer at Present) loses the frame, as a vertex arena's failure
   does. The tests' frame target, the digests and the drawing goldens expand the same way, so no golden changed.
8. **SDL GPU stages new corners through one transfer buffer per flush** (ruling R7), not through the vertex ring's three
   slots: a mesh goes up once, so a ring does not help, and the failure is known when the flush is prepared, where the
   whole-flush fallback can still take it.
9. **The game records skinned draws for monster and NPC bodies and plain worn parts only, and decides per mesh,
   before its first pass; all passes of a mesh go the same way in a frame.** Both callers skin with the AroundBones
   recipe (`AroundBonesRecipe`; the Object formula is AroundBones at k = 1), so no game caller records the World
   formula; every other animated model stays on the CPU (decision 10). A mesh goes skinned (`Actors::Drawing::MeshSkin`)
   when its library gives the model a serial, it is the library's own mesh (not a cloth's written copy nor a wave's
   corners), the CPU skin the pass walks is the one the skin was made on (not a flattened or rescaled copy), every bone
   it names is in the pose, and its index fits the key. The glow, shine and chrome passes land on the depth the base
   pass wrote, at less-or-equal, and GPU positions are not the CPU's bits, so when any pass of a mesh stays on the CPU,
   its base pass does too. The guards:
   - monster bodies: none with a cloth on the mesh, none whose decorations draw over the posed body again (the phoenix,
     `MonsterShines`, the chains of 0x49 and 0x4b), none after a case that drew before the common body (the batch's
     fill changed), and not 0x177, whose tail chromes mesh 3;
   - worn parts: none with a cloth frame or a written record, and none when glow passes follow (the excellent and
     ancient options), with Spear10's chrome-first body or with the 0x4000 chrome shell; only the default
     `RenderBody` of a part without a special case takes the skin.
10. **What stays on the CPU:** cloth, shadows flattened on the ground, vertex waves, and the shine and chrome passes,
    whose UVs come from the skinned normal (MuMain moved those into its shader; they follow once the numbers ask). So
    does every animated model outside decision 9, drawn from CPU triangles as before: the world objects (the World
    formula), the plain `SkinMesh` callers, pets and helpers, hanging items, effect models, the login and selection
    libraries' models, and the outlines. The World formula differs from its CPU expansion by one level on a few pixels
    in the synthetic tests (55 px on OpenGL, 119 px on SDL GPU, within `ParityTolerance`): the CPU's World sums are
    `OriginalVectorTransform`'s x87 doubles, which a shader does not repeat. That is acceptable while no game caller
    records the World formula; moving the map objects to the GPU must plan for it, since the recorded runs must stay
    at 0 px.
11. **The CPU skins only what reads it.** A mesh drawn skinned is not skinned on the CPU unless something reads it
    there: the skin leaves it empty in the CPU buffers and skins it, with the pose and the recipe of its draws, the
    first time a reader asks (`MeshSkin::SkinOnTheCpu`), so every reader gets the same `SkinnedMesh` as before. The
    readers that ask are the passes that draw triangles, flatten or wave, the monster cases and the effects that read
    the body's vertices, a part's glow and special cases; the monster's shadow and decorations, which read what the last
    skin left in 0x5786f9c, skin their own copy when the body left any mesh unskinned. The decision is per mesh
    (`MeshSkin::Takes`), but making the skin is not free: the `MeshSkin` constructor runs `BonesExist` over every vertex
    and normal of the model, per object and per frame.

## Consequences

- **Gained:** a skinned mesh's vertices leave the per-frame upload on both backends, OpenGL included, with the recorded
  runs still exact (`RunParityTest` at 0 px, with 601, 1,166, 1,140 and 64 skinned draws in its four runs); the CPU no
  longer skins what only the GPU draws.
- **Lost:** two vertex shaders and two mesh caches that must stay alike; a GLSL program and a texture buffer that P5
  deletes if it removes OpenGL; hand lists for the same-way rule that a new pass over the body must join; a CPU reader
  of a skinned body must ask its skin first.
- **Not decided here:** the shine and chrome UVs on the GPU, and the flattened shadow on the GPU. The second matters for
  the crowd: every monster there draws a shadow, which reads the body on the CPU, so decision 11 saves the crowd's
  monsters nothing until the shadow moves too.

## The measured frames

The crowd scene, before (`01a4e4e`, the crowd tools without GPU skinning) and after (`e8c55ad`, every task of the plan)
in one run of `crowd.yml` (run `48724175694`), on one runner, because runner speed varies by up to about 25% between
runs (ruling R6). Each cell is the last three stats intervals, per presented frame; the full table, with the stage
times, is in [the crowd's README](../../Client/tools/crowd/README.md).

| | `opengl` before | `opengl` after | `gpu` before | `gpu` after |
| --- | --- | --- | --- | --- |
| 3D vertices | about 424,400 | about 223,000 | about 424,500 | about 222,900 |
| 3D vertex bytes (× 36) | 15.28 MB | 8.0 MB | 15.28 MB | 8.0 MB |
| Skinned draws, palette bytes | not printed (no skinning) | 704, 277,200 | not printed (no skinning) | 704, 277,200 |
| FPS | 22.3 to 22.7 | 22.0 to 22.5 | 8.25 to 8.29 | 8.23 to 8.58 |
| Stages that build the frame (world pass, tail, characters) | 50.7 to 51.8 ms | 54.6 to 55.6 ms | 13.3 to 13.4 ms | 9.7 to 9.9 ms |

- **What moved.** A frame uploads 47% fewer 3D vertices on both renderers, 7.2 MB less, for 0.28 MB of palettes.
- **What did not.** On this runner there is no GPU: OpenGL is llvmpipe and SDL GPU's Vulkan is lavapipe, both on the
  CPU, so the milliseconds only compare the two commits. On `gpu` the stages that record the frame take about 3.5 ms
  less and lavapipe's swap still sets the frame time. On `opengl` the frame time does not move, and the stages that
  build the frame rose from 50.7 to 51.8 ms to 54.6 to 55.6 ms, about 3.8 ms more. Why is not verified: that llvmpipe
  runs the vertex shaders on the same CPU cores is a hypothesis, and `crowd.yml` always runs "before" first, so the
  order is not ruled out either. The real FPS come from Emanuel's Windows machine.
- **What is next.** The monsters' shadows are still flattened on the CPU, up to as many vertices as the bodies were,
  and they keep every crowd monster skinned on the CPU too (Consequences, Not decided here).
