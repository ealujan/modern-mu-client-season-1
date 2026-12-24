# Interface as data and skins, steps 1 to 3: RmlUi, the base, the options panel — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** RmlUi in main, a GUI base that draws skin documents on both backends, and the approved options panel as the
first window built as a view model plus a season1 document, replacing both options windows of today.

**Architecture:** `engine/Gui` (Engine library, the only RmlUi user) hosts one RmlUi context per open window and turns
its output into a `Render::GuiDrawList` that `Render/Gl` and `Render/Gpu` draw at the window's point of the frame.
`game/Gui` binds each window's view model and intents through `Gui::GuiModel`, which has no RmlUi type. Skins are
folders of `.rml`/`.rcss` read from the repository in development builds and embedded in the executable otherwise.

**Tech Stack:** C++20, RmlUi 6.3 (vcpkg, `freetype`), SDL3 GPU and OpenGL 3.3, GoogleTest, CMake presets.

**Spec:** [`docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md`](../specs/2026-12-12-interface-data-and-skins-design.md)

## Global Constraints

- What the server sees does not change: packet bytes, their order and timing; the `rand()` stream.
- RmlUi 6.3 from the pinned baseline (`9a5dfef5`), default features only; private to `Engine` (ADR 0028). No file
  outside `src/engine/Gui/` includes an RmlUi header.
- Layers (`Client/modules.tsv`): `engine/Gui` layer 5 `*layer<5`; `game/Gui` layer 10 `*layer<10`.
- Look up RmlUi, SDL3 GPU and vcpkg APIs with Context7 before using them (Emanuel, 2026-12-11).
- MuMain has no license: behavior only, never its code or RCSS.
- season1 must give the same pixels as the ported drawing it replaces; the options panel matches the approved mockup:
  360 × 265 texels at 5/6 of a reference unit per texel on the Hud canvas (600 × 442 px at 1920 × 1080, 100 %).
- Development tools (`--skin`, folder reads, reload, Ctrl+R, debugger) exist only with `MU_SKIN_FOLDER=ON`.
- English, few comments, CODING_RULES, `.clang-format`, `check_layers.py`, clang-tidy `misc-include-cleaner` clean.
- One `claude/...` branch and PR per task, stacked; Emanuel merges (squash). PR bodies end with the session footer.

## Review Focus

1. **A broken skin document** (syntax error, missing file, unknown field): the window falls back to season1 and the
   log says why; the game never stops. Test in Task 7 (`ABrokenDocumentFallsBackToSeason1`).
2. **The window resized while a document is open** (display mode change, Alt+Enter): documents re-lay at the new
   canvas, no stale scissor. Test in Task 5 (`ResizeMovesTheDocumentToTheNewCanvas`).
3. **A click on the panel's empty margin or outside it** must reach the world or the ported windows. Test in Task 5
   (`AClickOutsideEveryDocumentIsNotTaken`) and Task 12.
4. **`config.ini` with comments, unknown keys, other line endings or a missing section** survives a save untouched but
   for the changed keys. Tests in Task 9.
5. **Opening the panel at login, then in game, then the Esc menu's other buttons**: each sends the option packet
   exactly when the old dialog did (closing it, leaving the game). Test in Task 12.

---

## Files

| Path | Task | Responsibility |
| --- | --- | --- |
| `vcpkg.json`, `Client/CMakeLists.txt` | 1 | `rmlui` dependency, linked privately into `Engine`; `MU_SKIN_FOLDER` option (Task 8) |
| `docs/adr/0036-rmlui.md`, `Client/README.md` | 1 | the decision and its costs; the license line |
| `Client/modules.tsv` | 1, 10 | rows `engine/Gui`, `game/Gui` |
| `Client/src/engine/Gui/GuiVersion.{h,cpp}` | 1 | `RmlUiVersion()` |
| `Client/src/engine/Render/GuiDrawList.{h,cpp}` | 2 | meshes, commands, scissors as data |
| `Client/src/engine/Render/TextureSlot.h` | 2 | GUI image and GUI text slot ranges |
| `Client/src/engine/Render/Frame/SceneCanvas.h` | 2 | `gui` and `flushGui` |
| `Client/src/engine/Render/Gl/GlGuiRenderer.{h,cpp}` | 3 | OpenGL draws a `GuiDrawList` |
| `Client/src/engine/Render/Gpu/GpuGuiRenderer.{h,cpp}`, `Gpu/Shaders/Gui.{vert,frag}.hlsl` | 4 | SDL GPU draws it |
| `Client/src/engine/Gui/GuiRenderInterface.{h,cpp}` | 5 | `Rml::RenderInterface` into a `GuiDrawList` |
| `Client/src/engine/Gui/GuiSystemInterface.{h,cpp}` | 5 | the game's clock and log for RmlUi |
| `Client/src/engine/Gui/GuiTextures.{h,cpp}` | 5 | `Data/...` art and font pages into GUI slots |
| `Client/src/engine/Gui/GuiHost.{h,cpp}` | 5 | contexts per window, render, input |
| `Client/src/engine/Gui/Season1/MuImage.*`, `MuText.*`, `MuRect.*` | 6 | season1 elements, from the spike |
| `Client/src/engine/Gui/GuiModel.{h,cpp}` | 7 | binding API without RmlUi types; action queue |
| `Client/src/engine/Gui/SkinFiles.{h,cpp}` | 7 | folder and embedded files; per-window fallback |
| `cmake/EmbedSkins.cmake` | 7 | the skins as a generated C++ table |
| `Client/src/engine/Gui/GuiDevTools.{h,cpp}`, `Client/src/app/App/CommandLine*` | 8 | reload, debugger, `--skin` |
| `Client/src/app/App/ConfigWriter.{h,cpp}` | 9 | rewrites only changed keys of `config.ini` |
| `Client/src/game/Gui/OptionsPanel.{h,cpp}` | 10 | view model, intents, contract |
| `Client/assets/Interface/skins/season1/opciones.{rml,rcss}`, `contracts.md` | 11 | the approved look |
| `Client/src/game/Scenes/*`, `game/Hud/Dialogs/GameDialogSteps.cpp`, `game/FrontEnd/OptionsWindow.*` | 12 | wiring; old windows retired |
| `Client/tests/gui/` (new folder, `add_subdirectory(gui)`) | 1–8, 10 | headless tests of `engine/Gui` and `game/Gui` |

---

## Step 1: RmlUi in main

### Task 1: The dependency, the module and ADR 0036

**Files:**
- Modify: `vcpkg.json` (add `"rmlui"`), `Client/CMakeLists.txt` (`find_package(RmlUi CONFIG REQUIRED)`; link
  `RmlUi::RmlUi` PRIVATE to `Engine` after `mu_add_library(Engine ...)`), `Client/modules.tsv`, `Client/README.md`,
  `Client/tests/CMakeLists.txt` (`add_subdirectory(gui)`)
- Create: `Client/src/engine/Gui/GuiVersion.{h,cpp}`, `Client/tests/gui/CMakeLists.txt`,
  `Client/tests/gui/test_gui_version.cpp`, `docs/adr/0036-rmlui.md`

**Interfaces:**
- Produces: `namespace Client::Gui { [[nodiscard]] ENGINE_API std::string RmlUiVersion(); }`

- [ ] **Step 1: Write the failing test** `RmlUiIsTheBaselinesVersion`: `EXPECT_TRUE(Gui::RmlUiVersion().starts_with("6.3"));`
- [ ] **Step 2: Run it:** `cmake --build --preset linux-debug --target test_gui_version` fails (no header).
- [ ] **Step 3: Implement** `RmlUiVersion()` with `Rml::GetVersion()`; add the module row
  `engine/Gui	engine	5	engine/Gui/**	*layer<5	RmlUi: the skins' documents, their drawing and input; private to Engine (ADR 0036)`.
- [ ] **Step 4: Run** the test and `python3 -I Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv`: PASS, 0 violations.
- [ ] **Step 5: Measure for the ADR:** clean build time of `Engine` and size of `libEngine.so` / `Engine.dll` before and
  after (Linux local, Windows from CI's artifact list). ADR 0036 records: RmlUi 6.3 MIT, why (the spec's § Approaches),
  one owner (`Engine`), FreeType shared with `Render/Text` through the same vcpkg port, the measurements, the frame
  cost as "measured in Task 5", and that the spike's renderer and recorder are not merged. README: one line under the
  FreeType license line naming RmlUi and its MIT license.
- [ ] **Step 6: Commit** `build(client): RmlUi 6.3 in the Engine library (ADR 0036)`; push; PR to `main`.

## Step 2: The base

### Task 2: The draw list and the frame's hook

**Files:**
- Create: `Client/src/engine/Render/GuiDrawList.{h,cpp}`, `Client/tests/render/test_gui_draw_list.cpp`
- Modify: `Client/src/engine/Render/TextureSlot.h`, `Client/src/engine/Render/Frame/SceneCanvas.h`,
  `Render/Gl/GlFrameTarget.cpp`, `Render/Gpu/GpuFrameTarget.cpp` (a `FlushGui` that clears the commands for now)

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::Render {
  struct GuiVertex { glm::vec2 position; std::uint32_t premultipliedRgba = 0; glm::vec2 uv; };
  struct GuiScissor { std::int32_t x = 0, y = 0, width = 0, height = 0; friend bool operator==(...) = default; };
  enum class GuiMeshId : std::uint32_t {};
  struct GuiDrawCommand { GuiMeshId mesh{}; glm::vec2 translation{}; std::optional<TextureSlot> texture;
                          std::optional<GuiScissor> scissor; };
  class ENGINE_API GuiDrawList {
  public:
      [[nodiscard]] GuiMeshId AddMesh(std::vector<GuiVertex> vertices, std::vector<std::uint32_t> indices);
      void ReleaseMesh(GuiMeshId mesh);
      void Draw(const GuiDrawCommand& command);
      [[nodiscard]] std::span<const GuiVertex> Vertices(GuiMeshId mesh) const;
      [[nodiscard]] std::span<const std::uint32_t> Indices(GuiMeshId mesh) const;
      [[nodiscard]] std::span<const GuiDrawCommand> Commands() const;
      void ClearCommands();
  };
  inline constexpr std::size_t GuiImageTextureSlotCount = 1024;   // after the alliance marks
  inline constexpr std::size_t GuiTextTextureSlotCount = 256;     // mu-text's cache
  // FirstGuiImageTextureSlot, FirstGuiTextTextureSlot; TextureSlotCount grows by both.
  }
  // SceneCanvas: Render::GuiDrawList& gui; std::function<void()> flushGui;
  ```
  Meshes live until released (RmlUi's compiled geometry); commands live until the next flush.

- [ ] **Step 1: Failing tests** in `test_gui_draw_list.cpp`: `AMeshKeepsItsVerticesUntilReleased`,
  `IdsOfReleasedMeshesAreNotReused` (add A, release A, add B: `B != A`), `CommandsKeepTheirOrderUntilCleared`,
  `TheGuiSlotsFollowTheAllianceMarks` (`FirstGuiImageTextureSlot.value == FirstGuildUnionMarkTextureSlot.value + 6`,
  `TextureSlotCount` includes 1280 more).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_gui_draw_list`: FAIL (no header).
- [ ] **Step 3: Implement** the list (meshes in a map keyed by a counter that never repeats) and the slot ranges; add
  `gui`/`flushGui` to `SceneCanvas` and to both frame targets (each owns one `GuiDrawList`; `FlushGui` clears for now).
- [ ] **Step 4: Run** the new test and the `render`, `render_gl`, `render_gpu` and `scenes` suites: PASS (no frame
  changes).
- [ ] **Step 5: Commit** `feat(render): the GUI draw list and its point in the frame`.

### Task 3: OpenGL draws the list

**Files:**
- Create: `Client/src/engine/Render/Gl/GlGuiRenderer.{h,cpp}`, `Client/tests/render_gl/test_gl_gui_renderer.cpp`
- Modify: `Render/Gl/GlFrameTarget.cpp` (`FlushGui` draws, then clears), `Render/Gl/Shaders.h` (one GUI program)

**Interfaces:**
- Consumes: Task 2's `GuiDrawList`, `TextureTable`.
- Produces: `class OPENGL_API GlGuiRenderer { static Core::Expected<GlGuiRenderer, std::string> Create(const Platform::Sdl::GlFunctions&); void Draw(const GuiDrawList&, const TextureTable&, Core::PixelSize screen); };`
  Premultiplied blend (`GL_ONE, GL_ONE_MINUS_SRC_ALPHA`), no depth, pixel coordinates from the top left, scissor in
  pixels from the top left (converted to GL's bottom left), untextured commands sample white.

- [ ] **Step 1: Failing tests** (GL context as the other `render_gl` tests): `AnUntexturedTriangleFillsItsPixels`
  (red premultiplied triangle covering (10,10)-(30,30): pixel (12,28) is `ff0000ff`, (40,40) stays the clear color),
  `TranslationMovesTheMesh`, `TheScissorCutsAtItsTopLeftEdge` (scissor (0,0,20,20): pixel (25,15) not drawn),
  `HalfAlphaBlendsPremultiplied` (`80000080` over white gives `ff7f7f` ±1).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_gl_gui_renderer` (Xvfb as CI does): FAIL.
- [ ] **Step 3: Implement** `GlGuiRenderer` (stream each command's mesh into one dynamic buffer, as `GlSpriteRenderer`).
- [ ] **Step 4: Run** the test and `render_gl`: PASS.
- [ ] **Step 5: Commit** `feat(gl): draw the GUI draw list`.

### Task 4: SDL GPU draws the list, the same pixels

**Files:**
- Create: `Render/Gpu/GpuGuiRenderer.{h,cpp}`, `Render/Gpu/Shaders/Gui.vert.hlsl`, `Gui.frag.hlsl`,
  `Client/tests/render_gpu/test_gpu_gui_renderer.cpp`, a case in `Client/tests/render_parity/`
- Modify: `Render/Gpu/GpuPipelines.{h,cpp}` (`Gui()` pipeline: premultiplied, no depth),
  `Render/Gpu/GpuShaderBlobs.h` (regenerated with `Client/tools/shaders/compile_gpu_shaders.py`),
  `Render/Gpu/GpuFrameTarget.cpp` (`FlushGui`)

**Interfaces:**
- Produces: `class GpuGuiRenderer { void Record(GpuPassRecorder&, const GuiDrawList&, const GpuTextureTable&, Core::PixelSize screen); };`
  (names of the recorder and table as they are in `Render/Gpu`; same conventions as Task 3).

- [ ] **Step 1: Failing tests:** Task 3's four cases against the GPU backend, and a parity case
  `GuiDrawListGivesTheSamePixelsOnBothBackends` (a list with a textured quad, a scissor and a half-alpha triangle;
  0 differing pixels, the parity suite's rule).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R "gpu_gui|render_parity"` (lavapipe): FAIL.
- [ ] **Step 3: Implement** the shaders (position in pixels to clip space with the screen size, premultiplied color ×
  texture), the pipeline and `FlushGui`. Regenerate the blobs.
- [ ] **Step 4: Run** the tests, `render_gpu` and `render_parity`: PASS.
- [ ] **Step 5: Commit** `feat(gpu): draw the GUI draw list, same pixels as OpenGL`.

### Task 5: The RmlUi host

**Files:**
- Create: `engine/Gui/GuiRenderInterface.*`, `GuiSystemInterface.*`, `GuiTextures.*`, `GuiHost.*`,
  `engine/Gui/SkinFiles.{h,cpp}` (the interface and the folder source), `Client/tests/gui/test_gui_host.cpp`,
  `Client/tests/gui/data/plain.rml` (a 100 × 50 `div` with a background color and a 20 × 20 child button `id="ok"`)

**Interfaces:**
- Consumes: `GuiDrawList`, `Render::ITextureStore`, `Render::CanvasTransform`, `Core::IClock`, `Core::Log`.
- Produces:
  ```cpp
  namespace Client::Gui {
  class ISkinFiles { public: virtual ~ISkinFiles() = default;
      [[nodiscard]] virtual std::optional<std::string> Read(std::string_view path) const = 0;
      [[nodiscard]] virtual std::optional<std::int64_t> Stamp(std::string_view path) const = 0; };
  class ENGINE_API FolderSkinFiles final : public ISkinFiles { explicit FolderSkinFiles(std::filesystem::path root); };
  struct GuiServices { Render::ITextureStore& textures; const Core::IClock& clock; Core::Log& log;
                       std::filesystem::path dataRoot; const ISkinFiles& skins; std::string skin = "season1"; };
  enum class WindowId : std::uint32_t {};
  class ENGINE_API GuiHost {
  public:
      [[nodiscard]] static Core::Expected<std::unique_ptr<GuiHost>, std::string> Create(GuiServices, Core::PixelSize screen);
      // A document by its path in the skin files, with no model (tests and the debugger's own).
      [[nodiscard]] Core::Expected<WindowId, std::string> OpenDocument(std::string_view path);
      void Close(WindowId window);
      void Resize(Core::PixelSize screen);
      void Update();
      void Render(WindowId window, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
      [[nodiscard]] bool MouseMove(glm::vec2 pixel);
      [[nodiscard]] bool MouseButton(int button, bool down);    // true: a document took it
      [[nodiscard]] bool Wheel(float delta);
      [[nodiscard]] bool Key(Input::Key key, bool down, Input::Modifiers modifiers);
  };
  }
  ```
  One RmlUi context per open window (each draws at its own point of the frame; input goes to the contexts in reverse
  drawing order). The context's density ratio is the canvas magnification. `GuiTextures::Load("Data/Interface/x.jpg")`
  decodes with `Data::Textures` (OZJ/OZT by `TextureLoaderOf`) into the next free GUI image slot and reports the
  texture's own size; font pages from `GenerateTexture` go to GUI image slots too.

- [ ] **Step 1: Failing tests:** `ADocumentRendersItsBoxesIntoTheList` (open `plain.rml`, render at a 640 × 480
  canvas: the list has commands whose meshes cover (0,0)-(100,50)); `ResizeMovesTheDocumentToTheNewCanvas` (render at
  1920 × 1080 Center: meshes scaled by 2.25, offset 240); `AClickOnTheButtonIsTaken` and
  `AClickOutsideEveryDocumentIsNotTaken`; `ArtComesFromTheDataFolder` (a document with
  `decorator: image(Data/Interface/op1_stone.jpg)` using a test data folder: one `ITextureStore::Load` in the GUI
  range); `ClosingAWindowReleasesItsTextures`.
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_gui_host`: FAIL.
- [ ] **Step 3: Implement** the three interfaces and the host. Check the RmlUi 6.3 signatures with Context7
  (`CompileGeometry(Span<const Vertex>, Span<const int>)`, `RenderGeometry(handle, Vector2f, TextureHandle)`,
  `EnableScissorRegion`, `SetScissorRegion(Rectanglei)`, `LoadTexture(Vector2i&, const String&)`,
  `GenerateTexture(Span<const byte>, Vector2i)`).
- [ ] **Step 4: Run** the tests; measure `Update()+Render()` of `plain.rml` with `--stats` style timing for ADR 0036's
  frame cost line (edit the ADR in this commit).
- [ ] **Step 5: Commit** `feat(gui): the RmlUi host writes the GUI draw list`.

### Task 6: The season1 elements

**Files:**
- Create: `engine/Gui/Season1/MuImage.*`, `MuText.*`, `MuRect.*`, `Season1Elements.{h,cpp}` (registers the three tags
  with `Rml::Factory`), `Client/tests/gui/test_season1_elements.cpp`
- Source: the spike's `app/Spike/MuImage.*` and `MuText.*` at `7645886`, minus the recorder, the spike's slots and the
  environment variables; `canvas="..."` attributes keep their meaning.

**Interfaces:**
- Consumes: `Render::SpriteBatch` (to build the ported vertices), `Render::Text::TextCache` in the GUI text slots.
- Produces: tags `<mu-img src rect uv shape canvas tint>`, `<mu-text text font text-color background mode tint>`,
  `<mu-rect color mode>` with the spike's documented attributes; `void RegisterSeason1Elements();`

- [ ] **Step 1: Failing tests** (vertices, no screen): `MuImageGivesTheSpriteBatchQuad` for `rect`, `uv`, mirrored,
  `shape="pixels"`, `rotated 30`, and `ui-image` at 1024 × 768 and 1920 × 1080 (positions and UVs equal to
  `SpriteBatch::Quad`/`Image`/`RotatedQuad` for the same inputs, exact floats); `MuTextPlacesTheTextLikeTextPieces`
  (normal and bold at 1920 × 1080); `MuRectIsTheUntexturedQuad`.
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_season1_elements`: FAIL.
- [ ] **Step 3: Move** the elements and adapt them to `GuiHost` (no spike globals: the canvas comes from the render
  call, the text cache from `GuiServices`).
- [ ] **Step 4: Run** the tests: PASS.
- [ ] **Step 5: Commit** `feat(gui): season1's elements, the original's arithmetic in documents`.

### Task 7: Models, skins and the embedded files

**Files:**
- Create: `engine/Gui/GuiModel.*`, `cmake/EmbedSkins.cmake` (`mu_embed_skins(<target> <root> <skin>...)`: one
  generated `.cpp` with the files of `<root>/season1` and each named skin), `Client/tests/gui/test_gui_model.cpp`,
  `Client/tests/gui/test_skin_files.cpp`, test skins `Client/tests/gui/data/skins/season1/prueba.rml` (a button bound
  to `aceptar` and a text bound to `vida`) and `data/skins/rota/prueba.rml` (a syntax error)
- Modify: `Client/CMakeLists.txt` (`MU_SKIN_FOLDER` option, default ON in the local presets and OFF in the release
  package job; with it OFF, Main calls `mu_embed_skins(Main Client/assets/Interface/skins ${MU_SKIN})`, cache
  variable `MU_SKIN` default `season1`); `test_skin_files` embeds the test skins the same way

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::Gui {
  using GuiValue = std::variant<bool, int, float, std::string>;
  struct GuiAction { std::string name; std::vector<GuiValue> arguments; };
  class ENGINE_API GuiModel {
  public:
      explicit GuiModel(std::string name);
      void Bind(std::string field, bool* value);  // also int*, float*, std::string*, std::vector<std::string>*
      void Action(std::string name);               // a data-event the document may call
      void Changed(std::string_view field);        // DirtyVariable on the bound model
      [[nodiscard]] std::vector<GuiAction> TakeActions();   // the clicks since the last call, in order
      [[nodiscard]] std::vector<std::string> Fields() const;
      [[nodiscard]] std::vector<std::string> Actions() const;
  };
  struct EmbeddedFile { std::string_view path; std::span<const std::byte> bytes; };
  class ENGINE_API EmbeddedSkinFiles final : public ISkinFiles { explicit EmbeddedSkinFiles(std::span<const EmbeddedFile>); };
  // "skins/<skin>/<window>.rml" when that skin has it, else "skins/season1/<window>.rml".
  [[nodiscard]] ENGINE_API std::string DocumentPath(const ISkinFiles&, std::string_view skin, std::string_view window);
  // GuiHost gains: binds the model, then loads DocumentPath(skins, services.skin, window); on an RmlUi load error it
  // logs the file and the error and opens season1's.
  [[nodiscard]] Core::Expected<WindowId, std::string> GuiHost::Open(std::string_view window, GuiModel& model);
  }
  ```

- [ ] **Step 1: Failing tests:** `AClickOnABoundActionIsQueuedNotRun` (click `prueba.rml`'s button: `TakeActions()`
  returns `{"aceptar", {}}` once, then empty); `ChangedFieldsReachTheDocument` (bind `int vida`, change it,
  `Changed("vida")`, render: the text shows the new value); `ASkinWithoutTheWindowFallsBackToSeason1`;
  `ABrokenDocumentFallsBackToSeason1` (a skin whose `prueba.rml` has a syntax error: season1's opens, one log line
  names the file); `EmbeddedFilesReadLikeTheFolder` (the generated table and the folder give the same bytes for every
  test file); `AnUnknownFieldIsAContractError` (a test skin `ajena` whose `prueba.rml` reads `{{nada}}`: the window
  opens season1's and the log names `nada`; RmlUi's warnings reach the log through `GuiSystemInterface::LogMessage`).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R "test_gui_model|test_skin_files"`: FAIL.
- [ ] **Step 3: Implement** `GuiModel` over `Rml::DataModelConstructor` (`CreateDataModel`, `Bind`,
  `BindEventCallback`, `DirtyVariable`; check with Context7), the two file sources, the `Rml::FileInterface` over
  `ISkinFiles`, and `EmbedSkins.cmake` (one `constexpr std::array<std::byte, N>` per file and a table of
  `EmbeddedFile`).
- [ ] **Step 4: Run** the tests, plus a configure with `-DMU_SKIN_FOLDER=OFF` and the `gui` suite: PASS.
- [ ] **Step 5: Commit** `feat(gui): models without RmlUi types, skins from a folder or inside the executable`.

### Task 8: Development tools

**Files:**
- Create: `engine/Gui/GuiDevTools.{h,cpp}`, `Client/tests/gui/test_gui_dev_tools.cpp`
- Modify: `app/App/CommandLine*` and `CommandLineValues.h` (`--skin <name>`, only with `MU_SKIN_FOLDER`),
  `app/App/Startup.cpp` (the host's services), the scenes' key handling: Ctrl+R and F12 (nobody reads F7 to F12,
  `engine/Input/Key.h`) go to the dev tools before the game's keys (`GameUi.cpp` reads R alone)

**Interfaces:**
- Produces: `class ENGINE_API GuiDevTools { explicit GuiDevTools(GuiHost&, const ISkinFiles&); void Poll(); void ReloadAll(); void ToggleDebugger(); };`
  `Poll()` runs once a second and compares `Stamp()` of each open window's files: a changed `.rcss` reloads the style
  sheet and keeps state, a changed `.rml` reopens the window with the same model, changed art reloads the texture.

- [ ] **Step 1: Failing tests** (folder in a temp dir, fake clock): `SavingTheStyleKeepsTheWindowsState`,
  `SavingTheDocumentReopensIt`, `CtrlRReloadsEveryOpenWindow`, `TheSkinFlagNamesTheFolder` (`--skin mi-piel` gives
  `skin == "mi-piel"`; with `MU_SKIN_FOLDER=OFF` the flag is a command line error).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R "test_gui_dev_tools|test_command_line"`: FAIL.
- [ ] **Step 3: Implement** with `ElementDocument::ReloadStyleSheet`, `Factory::ClearStyleSheetCache` and
  `ClearTemplateCache`, `Rml::Debugger::Initialise`/`SetVisible` (Context7 first).
- [ ] **Step 4: Run** the tests: PASS.
- [ ] **Step 5: Commit** `feat(gui): reload on save and Ctrl+R, the debugger and --skin in development builds`.

## Step 3: The options panel

### Task 9: Saving to config.ini

**Files:**
- Create: `app/App/ConfigWriter.{h,cpp}`, `Client/tests/app/test_config_writer.cpp`

**Interfaces:**
- Produces: `struct ConfigChange { std::string section, key, value; };`
  `[[nodiscard]] Core::Expected<void, std::string> WriteConfigChanges(const std::filesystem::path& file, std::span<const ConfigChange> changes);`
  Replaces the value of an existing key (case-insensitive section and key, as `Config.cpp` reads them), appends a
  missing key at the end of its section, appends a missing section at the end; keeps every other byte, the line
  endings and the comments; writes to a temporary file and renames it.

- [ ] **Step 1: Failing tests:** `ChangesOnlyTheNamedKey` (a file with comments, blank lines and an unknown key: the
  output differs only in `[Video] VSync`); `KeepsCrLfLineEndings`; `AddsAMissingKeyToItsSection`;
  `AddsAMissingSection`; `TheResultReadsBackWithTheSameValues` (through `Config.cpp`'s reader);
  `AFileThatCannotBeWrittenIsAnErrorAndStaysAsItWas`.
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_config_writer`: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run:** PASS.
- [ ] **Step 5: Commit** `feat(app): save changed settings to config.ini, keeping the rest of the file`.

### Task 10: The panel's model and intents

**Files:**
- Create: `game/Gui/OptionsPanel.{h,cpp}`, `Client/tests/gui/test_options_panel.cpp`
- Modify: `Client/modules.tsv` (`game/Gui	game	10		*layer<10	view models and intents bound to skin documents (game side of engine/Gui)`)

**Interfaces:**
- Consumes: `Gui::GuiModel`, `FrontEnd::OptionsSettings` and `ApplyOption`, the game's settings (`[Video]` values,
  `InterfaceScale`, `RenderScale`, `Sharpness`, `BarDragons`, `[Audio] SoundOnOff`/`MusicOnOff`). `app/` turns each
  `SettingChange` into Task 9's `ConfigChange` (the game cannot see `app/`).
- Produces:
  ```cpp
  namespace Client::GameGui {
  enum class OptionsTab : std::uint8_t { Pantalla, Graficos, Sonido, Juego };
  struct OptionsView {   // the model's fields, bound by name (contracts.md)
      int tab = 0; int resolution = 0; std::vector<std::string> resolutions; int displayMode = 0; int interfaceSize = 100;
      int interfaceSizeTop = 115; bool vsync = true; int fpsLimit = 0; int renderScale = 100; int sharpness = 0;
      int itemGlow = 4; int volume = 5; bool sounds = true; bool music = true; bool noticeSound = false;
      bool autoAttack = true; bool helpBar = true; int barDragons = 0; };
  struct SettingChange { std::string section, key, value; };
  struct OptionsOutcome { std::vector<SettingChange> saved; bool restartNeeded = false; bool closed = false; };
  class OptionsPanel {
  public:
      OptionsPanel(Gui::GuiModel& model, const OptionsView& start);
      [[nodiscard]] OptionsOutcome Step();   // drains the model's actions at the old dialog's step point
  };
  }
  ```
  Actions: `tab(n)`, `set(field, value)`, `close()`. Live changes go through the same functions the old windows call
  (`ApplyOption`, the volume's `0x632d80` path, the dragons' setting); resolution, display mode and interface size are
  saved and flagged `restartNeeded`. `interfaceSizeTop` is the first 5 % step where `2 × p` reaches the fit for the
  current screen (115 at 1920 × 1080).

- [ ] **Step 1: Failing tests:** `TheViewStartsFromTheCurrentSettings`; `ChangingTheVolumeAppliesAtOnceAndSaves`
  (`set("volume", 7)`: the audio volume is 7 and `saved` holds `[Audio]`'s key); `ChangingTheResolutionOnlySaves`
  (`restartNeeded` true, nothing applied); `InterfaceSizeStepsByFiveFrom75To150` (148 becomes 150, 70 becomes 75);
  `TheSizeTopAt1080pIs115`; `CloseIsReportedOnce`; `ContractsFileListsTheModel` (generates `contracts.md` text from
  `Fields()`/`Actions()` and compares it with `Client/assets/Interface/contracts.md`).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_options_panel`: FAIL.
- [ ] **Step 3: Implement**; add `contracts.md` with the generated text.
- [ ] **Step 4: Run** the test and `check_layers.py`: PASS.
- [ ] **Step 5: Commit** `feat(gui): the options panel's model and intents`.

### Task 11: The season1 document

**Files:**
- Create: `Client/assets/Interface/skins/season1/opciones.rml`, `opciones.rcss`,
  `Client/tests/gui/test_season1_options.cpp`

**Interfaces:**
- Consumes: Task 6's tags, Task 10's fields and actions.
- Produces: the window `opciones`: the mockup's layout (`modernizacion/opciones/maqueta_tamano.py` in the project
  files is the geometry: window 360 × 265 texels, tabs 72 × 22 at y 36 with gap 4, rows from y 74 every 27, labels at
  x 26, controls right-aligned at x 334, dropdowns 132 × 17, the size slider 88 wide with its gold mark and hint line,
  Cerrar 92 × 24 at y H − 41), drawn with `mu-img` on the Hud canvas at 5/6 reference units per texel, its top at
  84.4 reference units, centered across.

- [ ] **Step 1: Failing tests:** `ThePanelIs600By442At1080p` (the document's root box at 1920 × 1080, 100 %:
  600 × 442 at (660, 289)); `EachTabShowsItsRows` (Pantalla: 5 rows in the spec's order; Gráficos 3; Sonido 4;
  Juego 3); `TheHintShowsOnlyPastTheTop` (`interfaceSize` 150 shows it, 100 hides it);
  `EverySeason1DocumentLoadsWithItsModel` (the skins test of the spec: each `.rml` of every skin folder opens with its
  window's model and logs no RmlUi warning; grows with each window).
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_season1_options`: FAIL.
- [ ] **Step 3: Write** the document and style sheet.
- [ ] **Step 4: Run:** PASS. Capture at 1920 × 1080 at 75, 100 and 150 % in the game and at login (the capture recipe
  of `/tmp/optsize/cap.sh` in the project notes) and compare with the mockups `mas-grande/1-3`; send him the pictures.
  With the panel open in a development build, change a color in `opciones.rcss` and save: it changes within a second
  and the open tab stays.
- [ ] **Step 5: Commit** `feat(skins): season1's options panel`.

### Task 12: The panel replaces both options windows

**Files:**
- Modify: `game/Scenes/LoginScene.cpp`, `CharacterSelectScene.cpp` (the options button opens `opciones`),
  `game/Hud/Dialogs/GameDialogSteps.cpp` (`OptionsButton` opens the panel; `StepTheOptions` and the dialog's drawing
  go; `SaveTheOptions` stays and is called where it is called today), the game scene's frame (renders the panel's
  window at the dialog's point), `game/FrontEnd/OptionsWindow.*` (deleted with its tests, keeping `OptionsSettings`
  and `ApplyOption` if Task 10 uses them: move them to `game/Gui`)
- Test: `Client/tests/scenes/test_options_panel_scenes.cpp`

**Interfaces:**
- Consumes: Tasks 5, 7, 10, 11.

- [ ] **Step 1: Failing tests:** `TheLoginOptionsButtonOpensThePanel`; `TheEscMenuOptionsButtonOpensThePanel`;
  `TheOptionPacketGoesWhenTheOldDialogSentIt` (scripted: open Esc, Opciones, change auto attack, close, leave to the
  selection: the sent bytes of `C1 F3 30` and their order equal the ones recorded with today's dialog);
  `ClicksOutsideThePanelReachTheWorld`; `ASavedResolutionIsInTheConfigAfterClosing`.
- [ ] **Step 2: Run** `ctest --preset linux-debug -R test_options_panel_scenes`: FAIL.
- [ ] **Step 3: Implement** the wiring; delete the old windows' drawing and steps.
- [ ] **Step 4: Run** the full suite (`ctest --preset linux-debug`), `check_layers.py`, `check_canvas_sites.py`
  (remove the retired functions' rows), clang-format and include-cleaner: all PASS.
- [ ] **Step 5: Commit** `feat(client): the options panel replaces the login's and the game's options windows`.

---

## Self-review notes

- Spec coverage: § 1 data (Tasks 7, 10), § 2 modules (1, 2, 5, 7, 10), § 3 skins (6, 7, 11), § 4 input (5, 12), § 5
  editing (8), § 6 embedded (7), § 7 panel (9–12), § Testing (vertices 6, skins 7, backends 3–4, panel 10–12). The bar,
  the guide and the families (steps 4 to 6) are later plans.
- Captures and parity scenes for ported families start with step 4; the panel has no ported version (spec § Testing).
