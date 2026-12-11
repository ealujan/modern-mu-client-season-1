# GPU Skinning Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Animated models' plain textured passes are skinned in a vertex shader on OpenGL and SDL GPU, so each mesh's
rest pose goes to the GPU once and a frame carries only bone palettes, while the goldens and the recorded-run parity
stay exact.

**Architecture:** `Render/Skin` (Engine, layer 4) holds the skinning math, the rest-pose corners and the CPU expansion;
`ModelBatch` gains palettes and a skinned command; each backend caches corners per mesh serial and skins in its own
shader with the same math; the game records a skinned draw where every pass of a mesh qualifies, and stops skinning on
the CPU where nothing reads the result.

**Tech Stack:** C++20, glm, SDL3 3.4.18 GPU API (HLSL compiled by DXC, blobs committed), OpenGL 3.3 core (GLSL 330),
GoogleTest, Mesa llvmpipe/lavapipe under Xvfb.

**Spec:** `docs/superpowers/specs/2026-12-11-gpu-skinning-design.md` (approved by Emanuel 2026-12-11, approach A), under
`docs/superpowers/specs/2026-12-08-engine-upgrade-design.md`.

## Global Constraints

- Both backends skin with the same math; the recorded runs (`RunParityTest`) stay at 0 px with `ParityTolerance`
  unchanged. A difference is first traced to a cause on a minimal case (P4 Task 9's method); a fused multiply-add is
  pinned with HLSL `precise` and GLSL `precise` (where the context has `GL_ARB_gpu_shader5`); only a cause with no such
  fix gets a tolerance, written in the ADR with its measurement.
- The goldens do not change: every golden, digest and drawing test sees the vertices it sees today, through the CPU
  expansion.
- All passes of a mesh go the same way in a frame: if any pass of a mesh stays on the CPU, its base pass does too.
- A skinned draw is never recorded with missing pieces; a backend that cannot draw one (growth or upload failure)
  draws its CPU expansion instead, whole.
- A mesh is identified by `Render::MeshKey{serial, mesh}`: the serial is given when a model loads and never reused;
  0 means "no serial", and such a mesh is never drawn skinned.
- Kept on the CPU in this plan: cloth, flattened shadows (`FlattenOnTheGround`), vertex waves, shine and chrome UVs.
- Module layers (`Client/modules.tsv`): `engine/Render` is layer 4 and may use only lower layers (Data, Math, Core);
  `engine/Models`, `engine/Render/Gl` and `engine/Render/Gpu` are layer 5 and may not include each other. No SDL GPU type
  outside `Render/Gpu`; `Game` links only `Engine`.
- SDL GPU (SDL wiki via Context7): vertex storage buffers at `(t[n], space0)`, uniforms at `(b[n], space1)`, from 0 with
  no gaps; storage buffers made with `SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ` and bound with
  `SDL_BindGPUVertexStorageBuffers`; vertex inputs pinned with `[[vk::location(n)]]`; cbuffers read before any storage
  load.
- OpenGL 3.3 core, no GLAD: new functions go in `Platform/Sdl/GlFunctionList.h`; the new shaders honour
  `MU_VULKAN_CLIP_SPACE` like the existing ones (R14).
- Look up current API documentation (SDL3 GPU, OpenGL, glm, GoogleTest) with Context7 before writing code that uses it.
- Repo rules: `docs/CODING_RULES.md` (functions ≤ 60 lines, named values, English comments, Spanish logs and errors),
  clang-format-18, misc-include-cleaner on every touched .cpp and header alone, CI's Python checks; one concept per PR,
  each task on its own `claude/skin-...` branch stacked on the previous (Task 1 on `claude/skin-design`, #35); only
  Emanuel merges.
- Builds and tests: `cmake --preset linux-x64-debug`, `ctest --preset linux-x64-debug -R '<regex>'`; gl and gpu tests
  under `xvfb-run -a -s '-screen 0 800x600x24'` with `MU_CLIENT_REQUIRE_GL=1` / `MU_CLIENT_REQUIRE_GPU=1`. A cloud
  session cannot run vcpkg: the local kit checks Engine/Platform/GL/Gpu/Game, and CI on the top PR is the final gate.
- Shaders: a new `.hlsl` is compiled with `-DMURET_COMPILE_SHADERS=ON` (target `gpu_shaders`) and its blobs committed
  in `GpuShaderBlobs.h`; CI's `check_gpu_shaders` must match.

## Review Focus

1. A map change releases models and loads others under the same ids: no stale mesh may be drawn, and GPU memory may not
   grow map after map (Task 4 and Task 5: a serial unused for `UnusedMeshFrames` frames is evicted; Task 6: a reload
   gives a new serial).
2. A mesh naming a bone the palette lacks: today `SkinMesh` returns false and the mesh is not drawn; skinned, it must
   not be drawn either (Task 6 test `AMeshWithAMissingBoneIsNotDrawn`).
3. A mesh with a shine, chrome or glow pass this frame: its base pass must stay on the CPU too (Task 6 test
   `AMeshWithAShinePassStaysOnTheCpu`).
4. A frame whose palettes outgrow the storage or texture buffer, or whose upload fails: the draw is expanded on the
   CPU, whole (Task 4 and Task 5 tests `DrawsTheExpansionWhenThePaletteCannotGrow`).
5. An empty mesh (no triangles) or an empty palette: no command and no crash (Task 3 test
   `RecordsNothingForAnEmptyMesh`).

---

### Task 1: The crowd scene and its frame costs

**Files:**
- Create: `Client/tools/crowd/CrowdServer.cpp`, `Client/tools/crowd/CMakeLists.txt`, `Client/tools/crowd/README.md`
- Create: `Client/tools/crowd/crowd_stats.sh`, `.github/workflows/crowd.yml`
- Modify: `Client/CMakeLists.txt` (option `MURET_CROWD_SERVER`, default OFF), the selection scene and app options for
  `--auto-enter`, `Client/README.md` (options table)

**Interfaces:**
- Produces: `CrowdServer <port>` (Lorencia with 150 monsters around the hero, from the spike's `multitud`);
  `main --auto-enter` (enters with the first character once the selection is ready); `crowd_stats.sh <bin> <keys>
  <out>` printing the client's `--stats` lines for `opengl` and `gpu`; workflow `crowd.yml` (push to `claude/skin-*`,
  `workflow_dispatch`) whose log carries those lines.

- [ ] **Step 1:** Port from `origin/claude/spike-sdl-gpu`: `labs/godot-mu/muret/FakeLorenciaServer.cpp` (only what login,
  selection, world entry and `multitud` need), the crowd part of `labs/godot-mu/scripts/capture_gpu_spike.sh`, the
  `MURET_SPIKE_AUTOENTER` hook in `CharacterSelectScene.cpp` as the option `--auto-enter`, and the job setup of
  `.github/workflows/gpu-spike.yml` (packages, vcpkg, Xvfb, Mesa) for `crowd.yml`.
- [ ] **Step 2:** Test for the option: `AppOptionsTest.ReadsAutoEnter` (`--auto-enter` sets it; absent leaves it off).
- [ ] **Step 3:** Run the option test and the Python checks locally; push; read `crowd.yml`'s log.
- [ ] **Step 4:** Record the "before" numbers (frame time, 3D vertices and draws per frame, for opengl and gpu, at
  1280x720, 20 s) in `Client/tools/crowd/README.md` with the run's id.
- [ ] **Step 5:** Commit: `tools: a crowd scene to measure frame costs`.

### Task 2: The skinning math, the rest corners and the CPU expansion

**Files:**
- Create: `Client/src/engine/Render/Skin/SkinRecipe.h`, `SkinMath.h/.cpp`, `SkinnedCorners.h/.cpp`,
  `SkinExpansion.h/.cpp`
- Modify: `Client/src/engine/Models/Skinning.cpp` (the three formulas and `NormalLight` call `Render/Skin`)
- Test: `Client/tests/render/test_skin_expansion.cpp`, `Client/tests/render/test_skinned_corners.cpp`

**Interfaces:**
- Produces:
  - `enum class Render::SkinFormula { Object, World, AroundBones };`
  - `struct Render::SkinRecipe { SkinFormula formula; glm::vec3 position{}; float scale = 1.0f; float boneScale = 1.0f; };`
  - `glm::vec3 Render::SkinPosition(const SkinRecipe&, const Math::BoneTransform& bone, const glm::vec3& rest);`
  - `glm::vec3 Render::SkinNormal(const SkinRecipe&, const Math::BoneTransform& bone, const glm::vec3& rest);`
  - `float Render::NormalLight(const glm::vec3& normal);` (moved from Models, same value)
  - `struct Render::SkinnedCorner { glm::vec3 position; float positionBone; glm::vec3 normal; float normalBone; glm::vec2 uv; };`
    (40 bytes, `static_assert`)
  - `std::vector<SkinnedCorner> Render::BuildSkinnedCorners(const Data::Models::Mesh&);` (three corners per triangle,
    in the mesh's order, as `TrianglesAt` walks them)
  - `struct Render::SkinnedLook { Color color; bool lit = false; glm::vec2 uvShift{}; };`
  - `bool Render::ExpandSkinned(const Data::Models::Mesh&, std::span<const Math::BoneTransform> bones, const SkinRecipe&,
    const SkinnedLook&, std::span<ModelVertex> out);` (false, writing nothing, if a vertex or a normal names a missing
    bone; `out.size()` is `3 * triangles`)
- `Models::SkinMesh`, `SkinMeshInWorld`, `SkinMeshAroundBones` keep their signatures and results; `Models::NormalLight`
  forwards.

- [ ] **Step 1: Failing tests** in `test_skin_expansion.cpp`: for each formula, lit and unlit, with and without a shift,
  `ExpandSkinned` gives exactly (`==` on every float) the vertices today's path gives: `Models::SkinMesh` /
  `SkinMeshInWorld` / `SkinMeshAroundBones` then the corner walk of `CharacterDrawing.cpp`'s `TrianglesAt` (reproduce it
  in the test from a small mesh with 3 bones, rotations not multiple of 90°, scale 1.3, bone scale 1.2).
  `ExpandSkinnedRefusesAMissingBone`: a vertex naming bone 3 of 3 returns false and leaves `out` untouched.
  `test_skinned_corners.cpp`: `CornersFollowTheTriangles` (positions, bones, normals and UVs by the triangle's indices).
- [ ] **Step 2:** Run them: FAIL (missing headers).
- [ ] **Step 3:** Move the per-vertex math of the three formulas (x87 roundings of the world one included) and
  `NormalLight` into `SkinMath`; make `Models::Skinning` call it; write `BuildSkinnedCorners` and `ExpandSkinned`.
- [ ] **Step 4:** Run the new tests and every existing skinning, drawing and characterization test: all pass, goldens
  unchanged (`test_golden_skinning_trace`, `test_golden_character_drawing`, `test_characterization`).
- [ ] **Step 5:** Commit: `refactor(render): the skinning math, rest corners and CPU expansion in Render/Skin`.

### Task 3: Skinned draws in the model batch

**Files:**
- Modify: `Client/src/engine/Render/ModelBatch.h/.cpp`, `Client/src/engine/Render/Frame/FrameCounts.h`, the `--stats`
  line (`App/FrameRateMeter`)
- Create: `Client/src/engine/Render/Skin/SkinnedDraws.h/.cpp`
- Modify: `Client/tests/support/RecordingFrameTarget.*` and `FrameDigest.cpp` (expand before recording),
  `Render/Gl/GlModelRenderer.cpp` and `Render/Gpu/GpuFrameQueue.cpp` (draw the expansion for now)
- Test: `Client/tests/render/test_model_batch_skinned.cpp`

**Interfaces:**
- Consumes: Task 2's `SkinRecipe`, `SkinnedLook`, `ExpandSkinned`.
- Produces:
  - `struct Render::MeshKey { std::uint64_t serial = 0; std::uint16_t mesh = 0; };` (equality, hash)
  - `enum class Render::PaletteId : std::uint32_t {};`
  - `PaletteId ModelBatch::AddPalette(std::span<const Math::BoneTransform> bones);`
  - `std::span<const Math::BoneTransform> ModelBatch::Palette(PaletteId) const;`
    `std::span<const Math::BoneTransform> ModelBatch::PaletteBones() const;` (every palette of the frame, in order)
  - `void ModelBatch::SkinnedTriangles(MeshKey, const Data::Models::Mesh&, PaletteId, const SkinRecipe&, const SkinnedLook&);`
  - `struct Render::SkinnedDraw { MeshKey key; const Data::Models::Mesh* mesh; PaletteId palette; SkinRecipe recipe;
    SkinnedLook look; };` and `std::optional<SkinnedDraw> ModelDrawCommand::skinned` (with it, `vertexCount` is
    `3 * triangles` and `firstVertex` is unused)
  - `void Render::ExpandSkinnedDraws(const ModelBatch& source, ModelBatch& target);` (replays every command; skinned
    ones through `ExpandSkinned`; the target merges as `ModelBatch` merges today)
  - `FrameCounts::skinnedDraws`, `FrameCounts::paletteBytes`

- [ ] **Step 1: Failing tests:** `RecordsASkinnedDrawWithItsPalette`; `ASkinnedDrawMergesWithNothing` (two equal
  skinned draws → two commands); `RecordsNothingForAnEmptyMesh`; `ExpandingABatchWithoutSkinnedDrawsChangesNothing`
  (same vertices, same commands); `ExpandingGivesWhatTrianglesWrite` (a batch with triangles, a skinned draw and
  triangles again expands to the batch today's code builds, merges included).
- [ ] **Step 2:** Run them: FAIL.
- [ ] **Step 3:** Implement. `RecordingFrameTarget` and `FrameDigest` record `ExpandSkinnedDraws`'s result; both
  backends call it before drawing a batch that holds skinned commands (the fallback that stays).
- [ ] **Step 4:** Run the new tests, render_gl, render_gpu, render_parity, characterization: all pass, goldens unchanged.
- [ ] **Step 5:** Commit: `feat(render): skinned draws and bone palettes in the model batch`.

### Task 4: SDL GPU skins in its vertex shader

**Files:**
- Create: `Client/src/engine/Render/Gpu/Shaders/SkinnedModel.vert.hlsl`, `Client/src/engine/Render/Gpu/GpuSkinnedMeshes.h/.cpp`
- Modify: `GpuPipelines.*` (skinned pipelines per `ModelPipelineKey`), `GpuFrameQueue.*`, `GpuFrameTarget.cpp`,
  `GpuShaders.*`, `GpuShaderBlobs.h`, `Client/tools/shaders/compile_gpu_shaders.py`
- Test: `Client/tests/render_gpu/test_gpu_skinned_draw.cpp`

**Interfaces:**
- Consumes: Task 3's `SkinnedDraw`, `ModelBatch::PaletteBones`, `MeshKey`; Task 2's `BuildSkinnedCorners`,
  `SkinnedCorner`.
- Produces: `class Render::Gpu::GpuSkinnedMeshes` (corners per `MeshKey` in a GPU buffer, uploaded once through the
  staging slots; `constexpr std::uint64_t UnusedMeshFrames = 600;` frames unused before eviction); the frame's palettes
  as rows (3 × `float4` per bone, row major) in one storage buffer grown like the vertex ring; per-draw uniforms
  `SkinnedDrawUniforms` at `(b1, space1)` (formula, position, scale, bone scale, first palette row, lit, color, UV
  shift), `static_assert`ed against the HLSL.

- [ ] **Step 1: Failing tests:** `DrawsLikeTheExpansion` for each formula, lit and unlit, with a shift, culling, fog and
  the additive and alpha blends (pixels equal to the same frame drawn from `ExpandSkinnedDraws`, within `ParityTolerance`; positions chosen so no
  edge falls on a pixel-centre tie); `UploadsAMeshOnce` (two frames, one upload); `EvictsAMeshUnusedFor600Frames`;
  `DrawsTheExpansionWhenThePaletteCannotGrow`; each test ends with no SDL GPU message.
- [ ] **Step 2:** Run them under Xvfb with `MU_CLIENT_REQUIRE_GPU=1`: FAIL.
- [ ] **Step 3:** Implement; compile the blobs; replay binds the mesh's buffer, the palette storage buffer and pushes
  the per-draw uniforms; the vertex shader hands `Model.frag.hlsl` what `Model.vert.hlsl` hands it.
- [ ] **Step 4:** Run render_gpu, render_parity, characterization: pass; `compile_gpu_shaders.py --check` matches.
- [ ] **Step 5:** Commit: `feat(gpu): skin animated models in the vertex shader`.

### Task 5: OpenGL skins in its vertex shader

**Files:**
- Create: `Client/src/engine/Render/Gl/GlSkinnedMeshes.h/.cpp`
- Modify: `Render/Gl/Shaders.h` (skinned model vertex shader, sharing the model fragment shader),
  `GlModelRenderer.*`, `Platform/Sdl/GlFunctionList.h` (`glTexBuffer`)
- Test: `Client/tests/render_gl/test_gl_skinned_draw.cpp`, `Client/tests/render_parity/test_frame_parity.cpp`

**Interfaces:**
- Consumes: as Task 4.
- Produces: `class Render::Gl::GlSkinnedMeshes` (a VBO and VAO per `MeshKey`, same `UnusedMeshFrames` eviction); the
  frame's palette rows in one `GL_TEXTURE_BUFFER` (`GL_RGBA32F`) read with `texelFetch`; per-draw uniforms with the same
  names and meaning as `SkinnedDrawUniforms`.

- [ ] **Step 1: Failing tests:** the same four tests as Task 4 for OpenGL; in `test_frame_parity.cpp`,
  `SkinnedModelsInEveryFormula` (OpenGL vs SDL GPU, both skinning in shaders, 0 px).
- [ ] **Step 2:** Run under Xvfb with `MU_CLIENT_REQUIRE_GL=1`: FAIL.
- [ ] **Step 3:** Implement, with the GLSL doing the HLSL's operations in the same order.
- [ ] **Step 4:** Run render_gl, render_gpu, render_parity (all 0 px where they were), characterization: pass.
- [ ] **Step 5:** Commit: `feat(render): OpenGL skins animated models in the vertex shader`.

### Task 6: The game records skinned draws

**Files:**
- Modify: `Client/src/engine/Models/IModelLibrary.h` (`virtual std::uint64_t SerialOf(ModelId) const { return 0; }`),
  `game/Assets/GameModels.*`,
  `game/Assets/WorldModels.*` (stamp a serial at each load), `game/Actors/Drawing/CharacterDrawing.cpp` (`MeshDraw`
  carries a recipe, the palette and the key; `Triangles` records skinned when the mesh qualifies)
- Create: `Client/src/engine/Models/ModelSerials.h/.cpp` (`std::uint64_t NextModelSerial();`, from 1, never repeats)
- Test: `Client/tests/scenes/test_skinned_mesh_draws.cpp`

**Interfaces:**
- Consumes: Tasks 2 and 3.
- Produces: a mesh qualifies when its library gives a serial, the drawn model is the library's own object
  (`library.Find(id) == &model`), its bones all exist, and none of its passes this frame is flattened, cloth, waved,
  shine or chrome; then every one of its passes records `SkinnedTriangles` and a pose adds its
  palette once (`AddPalette`) for all its meshes.

- [ ] **Step 1: Failing tests:** `APlainMonsterBodyIsDrawnSkinned`; `AMeshWithAShinePassStaysOnTheCpu` (all its passes
  write triangles); `AMeshWithAMissingBoneIsNotDrawn`; `ALibraryWithoutSerialsDrawsTriangles`;
  `AClothWrittenCopyDrawsTriangles`; `AReloadedModelGetsANewSerial` (`GameModels` releases and loads id 5: a new,
  non-zero serial); `APoseAddsItsPaletteOnce`.
- [ ] **Step 2:** Run: FAIL.
- [ ] **Step 3:** Implement; CPU skinning stays as today in this task (every reader keeps its `SkinnedMesh`).
- [ ] **Step 4:** Run every test, the goldens unchanged, and `RunParityTest` under Xvfb: 4/4 at 0 px.
- [ ] **Step 5:** Commit: `feat(game): draw animated models through skinned draws`.

### Task 7: Skip CPU skinning nothing reads, and measure

**Files:**
- Modify: `game/Actors/Drawing/CharacterDrawing.cpp` and the pose code that fills `SkinnedMesh` for drawing
- Modify: `docs/adr/` (new ADR 0035 "GPU skinning"), `docs/adr/README.md`, `Client/tools/crowd/README.md`
- Test: `Client/tests/scenes/test_skinned_mesh_draws.cpp`

**Interfaces:**
- Consumes: Task 6.
- Produces: a qualifying mesh with no CPU reader this frame (no effect, pet, cloth, shadow or portrait asks for its
  `SkinnedMesh`) is not skinned on the CPU.

- [ ] **Step 1: Failing tests:** `AMonsterNobodyReadsIsNotSkinnedOnTheCpu`; `AMeshAnEffectReadsIsStillSkinned`.
- [ ] **Step 2:** Run: FAIL.
- [ ] **Step 3:** Implement; every reader that needs a `SkinnedMesh` still gets it, computed when asked.
- [ ] **Step 4:** Run every test, the goldens and `RunParityTest`; commit: `perf(game): skin on the CPU only what
  reads it`.
- [ ] **Step 5:** Push; read `crowd.yml`'s log; write the "after" numbers beside Task 1's and this plan's decisions in
  ADR 0035 (and its line in `docs/adr/README.md`); commit: `docs(adr): GPU skinning and the measured frames`.
