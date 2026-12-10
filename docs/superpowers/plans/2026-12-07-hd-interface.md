# Modern HD interface implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** one interface: the RmlUi one replaces the ported 2D piece by piece, each piece as a document in MU's look,
whole when it lands (its documents, its HD art, its behavior), sharp from 1080p to 4K, with each family's ported
drawing deleted in the PR that moves it; then the interactive map (PR 728's design) shown through it.

**Architecture:** no interface setting. M1 builds an RmlUi context with no document on it (`engine/Gui`: its output as
a CPU-side batch, tested headless like `SpriteBatch`), drawn by `Render/Gl/GlGuiRenderer` over the world. `game/Gui`
binds each piece's view model and intents to its document; `modern-pieces.tsv` says per piece who draws it, so a piece
whose family has not moved is still drawn by the ported code while the work goes on. The documents' images come from an
HD pack (`Client/assets/DataHd/`, 2, 3 or 4 times each original, reported to RmlUi at the original's size, per-file
fallback); their text from RmlUi's FreeType font engine with open faces.

**Tech Stack:** C++20, CMake, vcpkg (`rmlui[freetype]` in M1, `libspng` in M2), FreeType (already present),
GoogleTest, Python 3 for the art pipeline and the checks.

**Spec:** [`2026-12-07-hd-interface-design.md`](../specs/2026-12-07-hd-interface-design.md). Read § What exists
today, § What "the original's touch" is and § The design before any task.

## Global Constraints

- The wide screens stack (#715, #716, #718, #719) is merged (main `96c58c5`): `Render::ScreenLayout`,
  `Render::Canvas`, `canvas-sites.tsv` and its `[Video]` keys are there to use.
- No `[Video] Interface`, no `--interface`, no `Render::InterfaceKind`, no switch while playing (ADR 0032 § 4, dated
  2026-12-09). `[Video] UiScale` 50 to 100 (percent), default 100; `--ui-scale`; it applies to the documents.
- Density ratio of the RmlUi context: `max(1, min(W / 640, H / 480) · UiScale / 100)`. One `dp` is one reference unit
  at 100 %.
- M1 changes no frame: every golden stays green with the host built and no document on it. From M2 on, each family's
  PR makes its documents what every player sees and deletes that family's ported drawing in the same PR; the one-bit
  text path (`Render/Text/FreeTypeRasterizer` as the ported 2D uses it) goes with the last ported piece. Pieces whose
  row in `modern-pieces.tsv` is `ported` are drawn as today.
- A family PR re-blesses, on purpose, the goldens of the scenes its pieces draw in, and its PR text describes the diff:
  the draw frames change; the packets sent, `rand()` and the state do not. A golden whose sent, rand or state stream
  changes is a bug, not a re-bless.
- Modern, with the server's contract intact (ADR 0032 § 8): the packets and the timings the server checks do not
  change; the look is free. The parity suite gates each move: the same click sends the same packet, with expectations
  recorded from the ported piece (the base of the PR).
- HD files: PNG, exactly 2, 3 or 4 times the original on both axes; anything else is refused with a log line and the
  original is used. Missing files fall back per file. `Client/assets/DataHd/` mirrors `Data/`; `[Video] HdData`
  overrides it. `LoadTexture` reports the original's size in every case. Only the documents read the pack.
- Models on the allow-list only (`RealESRGAN_x4plus`, BSD-3-Clause; `4x-PBRify-UpscalerV4`, CC0-1.0); never
  UltraSharp, Remacri, HDCube or other non-commercial or unclear licenses. Record model, version and file hash per
  file. Painted words become text in the document where the art allows it; letters that stay in the art are set again
  from a font, never shipped as upscaled.
- Each milestone brings the HD files its documents use; a document never names an image whose row is not `done`.
- The ported drawing's protection-table accesses and `rand()` draws keep their order in the documents: a piece's view
  is read by the same code, at the same point of the frame, as its ported drawing reads it, and a document's event
  runs its intent inside the piece's step. The parity suite compares packet bytes and the CRT `rand()` state.
- Faces with open licenses only, in `Client/assets/Fonts/` with their license files. Body text 8 to 10.7 `dp`.
- RmlUi only through vcpkg, behind `engine/Gui` and `game/Gui`; no other module includes it. No vendored code.
- English; few comments; keep `0x` citations; no magic numbers in touched code; lint before every push (memory
  `lint-before-push`); milestone PRs, stacked when they share files; pushing a branch other than the thread's needs his
  tap; never merge to main without his consent.
- Each milestone that changes what he sees ends with side-by-side pictures (before, the PR's base, next to after, the
  PR; 1,920 × 1,080 and 2,560 × 1,440) in the thread, before its merge is asked.

## Review Focus

1. **A partial or hand-edited pack:** a document whose HD file is missing, the wrong size or corrupt draws the
   original at the same place and size; the client never stops. Tests: `HdTexture.MissingFileReportsTheOriginalSize`,
   `HdTexture.RefusesANonMultiple`, `HdTexture.RefusesACorruptFile` (Task 6).
2. **A click on a document never also reaches the ported piece or the world under it, and the empty parts of a
   document let the world through.** Tests: `GuiHost.ConsumedClickDoesNotReachTheWorld`,
   `GuiHost.EmptyDocumentAreasPassTheMouse` (Task 4).
3. **The original's additive and black-keyed art in a premultiplied program:** a glow over the world adds light and
   never draws a dark square. Tests: `BatchRenderInterface.AdditiveSourceUploadsAlphaZero`,
   `BatchRenderInterface.BlackKeyedFallbackClampsToTransparent` (Task 6).
4. **Names and texts with Windows-1252 letters** (á, ñ, ü in a character or guild name; a byte RmlUi would reject as
   UTF-8) reach the documents readable and never break a frame. Test: `GuiText.Windows1252BecomesUtf8` and
   `GuiText.UndefinedBytesBecomeTheReplacement` (Task 5).
5. **Resizing or changing the UI scale while playing** (a window open, an item picked up, the window made larger):
   no lost item, no stale context, the ratio recomputed. Tests: `GuiHost.ResizeRecomputesTheRatio` (Task 4),
   `GuiHost.UiScaleChangeRecomputesTheRatio`, `GuiHost.UiScaleChangeKeepsTheCursorItem` (Task 17).
6. **A re-blessed golden that hides a behavior change:** a family PR changes draw frames only. Tests: the family's
   parity scenarios against the ported piece's recorded expectations, and `<Piece>View.ReadKeepsTheAccessesAndDraws`
   (Task 10).

---

## Spike (branch `spike/rmlui`, never merged)

### Task 1: RmlUi on the three CI jobs and the bar as a document

- [ ] **Step 1:** Query Context7 for RmlUi 6.3 (`Rml::RenderInterface`, `Context::SetDensityIndependentPixelRatio`,
  `ninepatch`, `@spritesheet`, `<progress>`, `font-effect`), and read the vcpkg port in the pinned baseline. Add
  `rmlui` with the `freetype` feature on the spike branch (pushing it needs his tap).
- [ ] **Step 2:** A throwaway `RenderInterface` that records into a vector, a document with the bar (three strips as
  images, the two orbs as `<progress direction="top">`), two of its files upscaled 4× through a throwaway run of the
  pipeline's model, drawn over the game scene through the upstream GL3 renderer.
- [ ] **Step 3:** Measure and write down for the M1 ADR: build time and binary size added on Linux, Windows Debug and
  the Release monolithic job; warnings from RmlUi's headers under `/W4` and `-Wconversion` (as system headers); the
  2D's CPU cost per frame in Lorencia with the document against the ported bar; the picture at 1080p next to
  the ported bar.
- [ ] **Step 4:** Show him the picture and the numbers. M1 starts only with his yes; if RmlUi fails here, the
  fallback is MyGUI (spec § The library), asked on a card.

## M1: the host with nothing on it (PR `feat/modern-ui-host`)

### Task 2: `[Video] UiScale` and its command-line option

**Files:**
- Modify: `Client/src/app/App/Config.h`, `Config.cpp`, `CommandLine.h`, `CommandLine.cpp`, `CommandLineValues.h`,
  `CommandLineValues.cpp`, `GameClient.h`
- Test: `Client/tests/app/test_config.cpp`, `test_command_line.cpp`

**Interfaces:**
- Produces: `Config::uiScalePercent` (int, 100).

- [ ] **Step 1: Write the failing tests:** `ConfigTest.UiScaleDefaultsToOneHundred`,
  `ConfigTest.UiScaleIsFiftyToOneHundred` (49 and 101 refused), `CommandLineTest.UiScaleOverridesTheConfig`.
- [ ] **Step 2: Run them and see them fail** (`ctest -R "ConfigTest|CommandLineTest"`).
- [ ] **Step 3: Implement** the parsing beside `ParseBarDragons` and the option beside `--display-mode`.
- [ ] **Step 4: Run them and see them pass.**
- [ ] **Step 5: Commit** `feat(ui): add the ui scale setting`.

### Task 3: `engine/Gui`: RmlUi's output as a CPU-side batch

**Files:**
- Create: `Client/src/engine/Gui/GuiBatch.h`, `.cpp`, `BatchRenderInterface.h`, `.cpp`, `GuiSystem.h`, `.cpp`
  (system and file interfaces), `docs/adr/00NN-rmlui-for-the-modern-interface.md` (next free number, with the spike's
  numbers, route C and the alternatives table's ranking)
- Modify: `vcpkg.json` (`rmlui` with `freetype`), `Client/CMakeLists.txt` (RmlUi's include directories as system
  ones), `Client/modules.tsv`, `Client/docs/research/coverage/module-map.tsv`,
  `Client/tools/architecture/check_layers.py` (only `engine/Gui` and `game/Gui` may include `RmlUi/`),
  `docs/CODING_RULES.md` (§ 5's table and the engine's outside libraries), `docs/adr/README.md`
- Test: `Client/tests/gui/test_gui_batch.cpp`, `test_batch_render_interface.cpp`, `test_gui_system.cpp`

**Interfaces:**
- Produces: `struct GuiVertex { glm::vec2 position; std::array<std::uint8_t, 4> premultipliedColor; glm::vec2 uv; };`
  `struct GuiMesh { std::vector<GuiVertex> vertices; std::vector<std::uint32_t> indices; };`
  `struct GuiCommand { std::uint32_t mesh; glm::vec2 translation; std::optional<GuiTextureId> texture;
  std::optional<glm::ivec4> scissor; };` `class GuiBatch` (`Begin(Core::PixelSize)`, `Meshes()`, `Commands()`,
  `Textures()`); `class IGuiTextureSource` (`Core::Expected<GuiImage, GuiImageError> Load(std::string_view source)`,
  where `struct GuiImage { Texture pixels; Core::PixelSize logicalSize; }`); `class BatchRenderInterface final :
  public Rml::RenderInterface` (the eight required functions; `LoadTexture` asks the `IGuiTextureSource` and returns
  `logicalSize`; `GenerateTexture` keeps font pages); `class GuiSystem` (time from `Core::IClock`, the log).

- [ ] **Step 1: Write the failing tests:** `BatchRenderInterface.CompiledGeometryIsKeptUntilReleased`,
  `BatchRenderInterface.RenderAppendsACommandWithTheScissor`, `BatchRenderInterface.LoadTextureReportsTheLogicalSize`
  (a fake source returns 64 × 32 pixels with a logical 16 × 8: RmlUi gets 16 × 8),
  `BatchRenderInterface.ColorsArePremultiplied`, `BatchRenderInterface.FontPagesAreKept`,
  `GuiSystem.TimeComesFromTheFakeClock`.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement;** RmlUi linked as a shared library with one state; the original's texture loaders serve
  `IGuiTextureSource` with `logicalSize` equal to the image's size until Task 6.
- [ ] **Step 4: Run them and see them pass;** full ctest; lint; the Windows and monolithic jobs green.
- [ ] **Step 5: Commit** `feat(gui): rmlui's output as a cpu-side batch`.

### Task 4: the host, the GL renderer and the input order

**Files:**
- Create: `Client/src/engine/Gui/GuiHost.h`, `.cpp`, `GuiInput.h`, `.cpp` (platform events to RmlUi's),
  `DensityRatio.h`, `.cpp`; `Client/src/engine/Render/Gl/GlGuiRenderer.h`, `.cpp`;
  `Client/assets/Interface/themes/mu/base.rcss` (`body { pointer-events: none; }` and nothing else yet)
- Modify: `Client/src/app/App/GameLoop.cpp` (the gui batch after the sprite batch), the input routing in `GameScene`
  and the front end's scenes (host, then ported pieces, then world), `SceneStartup.cpp` (build the host, with no
  document)
- Test: `Client/tests/gui/test_gui_host.cpp`, `test_density_ratio.cpp`,
  `Client/tests/render_gl/test_gl_gui_renderer.cpp`, `Client/tests/app/test_scene_startup.cpp`

**Interfaces:**
- Consumes: `GuiBatch`, `BatchRenderInterface`, `GuiSystem` (Task 3); `Config::uiScalePercent` (Task 2).
- Produces: `float DensityRatio(Core::PixelSize screen, int uiScalePercent)`; `class GuiHost` with
  `Resize(Core::PixelSize, float densityRatio)`, `bool Feed(const Input::Event&)` (true: the interface took it),
  `void Update()`, `const GuiBatch& Render()`, `Rml::ElementDocument* Load(std::string_view path)`.

- [ ] **Step 1: Write the failing tests:** `DensityRatio.IsScaleTimesUiScale` (1,920 × 1,080 at 100 %: 2.25; at 50 %:
  1.125), `DensityRatio.NeverUnderOne` (1,280 × 720 at 50 %: 1), `GuiHost.ResizeRecomputesTheRatio`,
  `GuiHost.ConsumedClickDoesNotReachTheWorld`, `GuiHost.EmptyDocumentAreasPassTheMouse`,
  `GuiHost.TextInputReachesAFocusedField`, `SceneStartupTest.BuildsTheHostWithNoDocument`,
  `GlGuiRenderer.DrawsPremultipliedQuads` (render_gl suite), `GuiHost.NoDocumentLeavesTheFrameUnchanged`.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement;** `GlGuiRenderer` with one program (`ONE, ONE_MINUS_SRC_ALPHA`), scissor per command, GL
  state restored after; mipmaps and trilinear filtering for textures whose pixels exceed their logical size.
- [ ] **Step 4: Run them and see them pass;** full ctest; lint.
- [ ] **Step 5: Commit** `feat(gui): host rmlui over the game`.

### Task 5: the pieces table, `game/Gui` and the parity harness

**Files:**
- Create: `Client/tools/architecture/modern-pieces.tsv`, `check_modern_pieces.py`, `test_check_modern_pieces.py`;
  `Client/src/game/Gui/GuiPieces.h`, `.cpp` (who draws each piece), `GuiText.h`, `.cpp` (game text to UTF-8);
  `Client/tests/parity/ParityDriver.h`, `.cpp`, `ParityScenarios.h`, `.cpp`, `test_parity.cpp`,
  `Client/tests/parity/expected/<Scenario>.txt` (one checked-in record per scenario),
  `Client/tests/gui/test_gui_text.cpp`, `test_gui_pieces.cpp`
- Modify: `Client/modules.tsv`, `module-map.tsv`, `.github/workflows/ci.yml` (the check in the Python checks job)

**Interfaces:**
- Produces: `modern-pieces.tsv` columns `piece`, `sites` (rows of `canvas-sites.tsv`), `drawn_by` (`ported` or a
  document path), `milestone`; `bool IsDocumentPiece(PieceId)`; `std::string GuiText(std::string_view windows1252)`
  (through `Core::DecodeWindows1252`); `class ParityDriver` with `Do(ParityAction)` (each side maps an action to its
  input: reference coordinates for a ported piece, an element id for a document), the packets' bytes, a state digest and
  the CRT `rand()` state; a record mode that runs a scenario on the ported pieces and writes those three into
  `expected/<Scenario>.txt`, which `TEST(Parity, <Scenario>)` compares with the run of the family's current side. The
  records stay when a family's ported drawing and its input mapping are deleted, so the suite still gates the documents
  and later PRs;
  `struct ParityScenario { std::string_view name; void (*run)(ParityDriver&); };`

- [ ] **Step 1: Write the failing tests:** `GuiText.Windows1252BecomesUtf8` (`"Ni\xF1o"` → `"Niño"`),
  `GuiText.UndefinedBytesBecomeTheReplacement` (`0x81`), `GuiPieces.EveryPieceIsPortedAtFirst`,
  `GuiPieces.WithEveryPiecePortedTheFrameIsUnchanged` (a frame of the game scene and of the login, against the
  goldens of the base), the scenarios of the spec § 5 as `TEST(Parity, <Scenario>)`, compared with
  the files of `expected/` that the record mode wrote from the ported pieces (each family's documents must match them),
  and `check_modern_pieces.py` failing on a `canvas-sites.tsv` row outside every piece.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement** the driver over the existing session test fixtures; every piece `ported`.
- [ ] **Step 4: Run them and see them pass;** full ctest; lint; the architecture suite.
- [ ] **Step 5: Commit** `test(gui): the parity harness and its recorded scenarios`. PR M1.

## M2: the HD pack and the bar (PR `feat/modern-ui-bar`, stacked on M1)

### Task 6: the HD file rule, the logical size and the blends

**Files:**
- Create: `Client/src/engine/Data/Textures/PngImage.h`, `.cpp`, `HdTexture.h`, `.cpp`;
  `Client/src/engine/Gui/GuiImages.h`, `.cpp` (the `IGuiTextureSource` of the client)
- Modify: `vcpkg.json` (`libspng`), `Client/CMakeLists.txt` (private to `Engine`), `Config.h`, `Config.cpp`
  (`[Video] HdData`), `docs/CODING_RULES.md` (the engine's outside libraries)
- Test: `Client/tests/data/test_hd_texture.cpp`, `Client/tests/gui/test_gui_images.cpp`, small PNGs under
  `Client/tests/data/hd/`

**Interfaces:**
- Consumes: `IGuiTextureSource`, `GuiImage` (Task 3).
- Produces: `Core::Expected<Texture, DataError> ReadPng(std::span<const std::uint8_t> bytes)`;
  `enum class HdRefusal : std::uint8_t { NotAMultiple, FactorOutOfRange, Unreadable };`
  `Core::Expected<std::optional<Texture>, HdRefusal> FindHdReplacement(const std::filesystem::path& hdRoot,
  std::string_view originalFile, Core::PixelSize original)`; `enum class GuiBlend : std::uint8_t { Alpha, Additive,
  BlackKey };` parsed from the source's suffix (`#additive`, `#black-key`); `class GuiImages final : public
  IGuiTextureSource` (HD file or original, premultiplied, the blend applied, `logicalSize` = the original's).

- [ ] **Step 1: Check the dependency.** Query Context7 and the pinned baseline for `libspng` (version, license,
  features). If the baseline lacks it, stop and ask him (moving the baseline is its own PR). Write what was checked in
  the PR body (CODING_RULES § 10).
- [ ] **Step 2: Write the failing tests:** `HdTexture.AcceptsTwoThreeAndFour` (a 4 × 2 original and 8 × 4, 12 × 6,
  16 × 8 files), `HdTexture.RefusesANonMultiple` (9 × 4), `HdTexture.RefusesFactorFive`,
  `HdTexture.RefusesACorruptFile`, `HdTexture.MissingFileReportsTheOriginalSize`,
  `GuiImages.HdFileKeepsTheOriginalLogicalSize`,
  `BatchRenderInterface.AdditiveSourceUploadsAlphaZero` (color kept, alpha 0 after premultiplying),
  `BatchRenderInterface.BlackKeyedFallbackClampsToTransparent` (near-black texels of the original become 0, 0, 0, 0),
  `GuiImages.PortedTexturesNeverReadDataHd`.
- [ ] **Step 3: Run them and see them fail.**
- [ ] **Step 4: Implement** `ReadPng` with libspng (RGBA8, straight alpha), `FindHdReplacement` (path = `hdRoot /
  <the original's relative path with .png>`, found ignoring case like `ResolveDataPath`), and `GuiImages`.
- [ ] **Step 5: Run them and see them pass;** full ctest; lint (the include cleaner on every touched file).
- [ ] **Step 6: Commit** `feat(gui): hd images at the original's logical size`.

### Task 7: the art table, its check and the pipeline

**Files:**
- Create: `Client/tools/hd-interface/README.md`, `requirements.txt`, `interface-art.tsv`, `classify.py`, `prepare.py`,
  `upscale.py`, `finish.py`, `contact_sheet.py`, `side_by_side.md` (how to take a milestone's pictures), `models.tsv`
  (allow-list with license and SHA-256), `tests/test_prepare.py`, `tests/test_finish.py`;
  `Client/tools/architecture/check_hd_interface.py`, `test_check_hd_interface.py`
- Modify: `.github/workflows/ci.yml` (the check, in the Python checks job only; no compile)

**Interfaces:**
- Produces: `interface-art.tsv` columns `file`, `kind` (`picture-tile`, `frame`, `strip`, `atlas`, `banner`,
  `button-sheet`, `icon`, `cursor`, `glyph-sheet`), `cell`, `draw` (`alpha`, `opaque`, `additive`, `black-keyed`),
  `letters` (`none`, `text`: the document sets them, `redrawn`: set again in the art), `group`, `factor` (2 or 4),
  `milestone`, `model`, `steps`, `state` (`todo`, `review`, `done`). `check_hd_interface.py` exits 1 on: an original
  under `Data/Interface`, `Data/Logo` or the loading pictures without a row; a `done` row without its file; a file
  that breaks the size rule; a model not in `models.tsv`; a document under `Client/assets/Interface/` naming an image
  whose row is not `done`.

- [ ] **Step 1: Write the failing tests** of the pure steps: `test_stitch_and_split_round_trip` (the `lo_back_01`
  512 × 478 + `lo_back_02` 288 × 478 pair back to the same pixels), `test_padding_wraps_on_tiling_axes`,
  `test_bleed_fills_color_under_alpha_zero`, `test_black_keyed_clamps_near_black_to_black`, `test_size_rule` (2, 3, 4
  accepted; 5 and non-multiples refused), and the check's tests (missing row, `done` without file, bad size, unknown
  model, a document naming a `todo` image).
- [ ] **Step 2: Run them and see them fail** (`python3 -m unittest discover -s Client/tools/hd-interface/tests` and
  the architecture suite).
- [ ] **Step 3: Implement.** `classify.py` writes the first table from the decoded files (sizes, alpha histogram,
  file name families, the milestone from § 7 of the spec) and is then edited by hand; `prepare.py` stitches, cuts
  atlases by `cell`, pads, splits alpha and bleeds color, blanks the letter areas listed in the README; `upscale.py`
  runs a model from `models.tsv` (ncnn or PyTorch; not imported by the tests); `finish.py` restores alpha by kind,
  clamps black-keyed blacks, reassembles, writes `Client/assets/DataHd/...` and the row's `model` and `steps`.
  Decoding reuses `mutools`' `.ozj` and `.ozt` readers.
- [ ] **Step 4: Run them and see them pass;** `check_hd_interface.py` on the repo passes with every row `todo`.
- [ ] **Step 5: Commit** `feat(tools): add the hd interface art pipeline and its check`.

### Task 8: the theme, the fonts and the bar

**Files:**
- Create: `Client/assets/Fonts/` (the candidate faces and their `OFL.txt`),
  `Client/assets/Interface/themes/mu/tokens.rcss`, `window.rml` (the chrome template),
  `Client/assets/Interface/documents/bar.rml`, `bar.rcss`;
  `Client/src/game/Hud/BarView.h` (view model), `Client/src/game/Gui/BarBinding.h`, `.cpp`; the `DataHd` files of the
  rows whose `milestone` is M2 (`Menu01`, `Menu02`, `Menu03`, `Menu03_new`, `Menu03_new_AG`, `Menu04`, `Menu_Red`,
  `Menu_Blue`, `Menu_Green`, the bar's buttons)
- Modify: `Client/src/game/Hud/GameHud.cpp` (the bar's children of `DrawTheHud`: the orbs, the AG, the experience
  0x5abe3b, the quick slots 0x5ac209, the skill delay 0x5531d0, split into `ReadBarView` and `DrawTheBar` in a
  refactor commit first), `modern-pieces.tsv` (the bar's rows), `interface-art.tsv`
- Test: `Client/tests/gui/test_bar_document.cpp`, `BarView.ReadKeepsTheAccessesAndDraws` in the HUD's tests, the bar's
  parity scenarios

**Interfaces:**
- Consumes: `GuiHost` (Task 4), `GuiPieces`, `GuiText`, `ParityDriver` (Task 5), `GuiImages` (Task 6).
- Produces: `struct BarView { int life, lifeMax, mana, manaMax, ag, agMax; std::int64_t experience, nextLevel;
  std::array<int, 4> potionCounts; int skillIndex; }` filled by `game/Hud`; `BarBinding` (data model `bar`,
  events to the bar's intents).

- [ ] **Step 0: Split read from draw** as Task 10's steps 1 and 2 say (record, split, the frame unchanged; commit
  `refactor(hud): read the bar view apart from its drawing`).
- [ ] **Step 1: Make the art** through the pipeline: 4×, the hotkey letters set again, the dotted gold rail redrawn as
  a clean repeat, the stone grain restored where the model invented hatching. Rows to `review`.
- [ ] **Step 2: Write the failing tests:** `BarDocument.MatchesItsGolden` (the `GuiBatch` for a fixed `BarView` from
  a real capture: positions in `dp`, texture names, scissors, colors; fake clock), `BarDocument.OrbsFillFromTheBottom`
  (life 25 of 100: the fill's scissor covers the bottom quarter), `BarDocument.KeepsTheOriginalPlaces` (the orbs,
  potions and skill at the original's reference coordinates), `Parity.UsePotion`, `Parity.ChangeSkill`
  (their records in `Client/tests/parity/expected/` are written from the ported bar in this step, before Step 4
  deletes `DrawTheBar`).
- [ ] **Step 3: Run them and see them fail.**
- [ ] **Step 4: Implement** the theme's tokens (colors sampled from the HD art and `KitColors.h`), the window
  template, the document (orbs as `<progress direction="top">` eased over 100 ms) and the binding; the bar's rows
  `drawn_by` its document, and the ported bar's drawing (`DrawTheBar` and what only it used) is deleted, with the
  ported side's input mapping for the bar (its parity records stay).
- [ ] **Step 5: Run them and see them pass;** `check_hd_interface.py`, `check_modern_pieces.py`; full ctest; lint;
  re-bless, on purpose, the goldens of the scenes the bar draws in and describe the diff in the PR text (the draw
  frames change; sent packets, `rand()` and state do not).
- [ ] **Step 6: Pictures and his look:** the bar at 1080p, 1440p and 4K, before (the PR's base) next to after, with 2×
  zooms of the orbs, once with the Alegreya pair and once with Arimo; his choice of type (spec, open decision 2)
  recorded in the ADR; rows to `done` after his yes.
- [ ] **Step 7: Commit** `feat(gui): the bar as a document, with its hd art`.

### Task 9: the base tooltip and the settings screen

**Files:**
- Create: `Client/assets/Interface/documents/tooltip.rml`, `.rcss`, `settings.rml`, `.rcss`;
  `Client/src/game/Gui/TooltipBinding.h`, `.cpp`, `SettingsBinding.h`, `.cpp`; the `DataHd` files of the options
  window's rows
- Modify: `modern-pieces.tsv` (the tooltip and the options window 0x93), `Client/src/game/Tooltips/` (a
  `TooltipView` of colored lines), `Client/src/game/Hud/Dialogs/` (the options' intents, if mixed with drawing)
- Test: `Client/tests/gui/test_tooltip_document.cpp`, `test_settings_document.cpp`, the options' parity scenarios

- [ ] **Step 1: Write the failing tests:** `TooltipDocument.KeepsInsideTheScreen` (a tooltip near the right edge
  moves left), `TooltipDocument.SizesToItsLongestLine`, `TooltipDocument.LineColorsComeFromKitColors`,
  `SettingsDocument.HasThe0x93RowsAndTheDragons` (the rows of 0x93 plus the dragons' row),
  `Parity.ToggleEachOption`, `Parity.ChangeTheVolume` (their records are written from the ported options window before
  Step 3 deletes it).
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement;** the settings screen replaces the options window 0x93, whose ported drawing, step and
  input mapping are deleted (its parity records stay); same rows and values. The base tooltip's ported drawing is
  deleted except what the item and pet tooltips (`ItemTooltips`, `PetTooltip`) still use from
  `Tooltips/TooltipWriter` and `TooltipLines.h`, which goes with Task 11.
- [ ] **Step 4: Re-bless,** on purpose, the goldens of the scenes the tooltip and the options window draw in, and
  describe the diff in the PR text (the draw frames change; sent packets, `rand()` and state do not).
- [ ] **Step 5: Run them and see them pass;** pictures; **Commit** `feat(gui): tooltips and settings as documents`.
  PR M2 (measure the repository growth and write it in the PR).

## M3 to M8: the pieces with their HD art (one PR per step, stacked when they share files)

Each step moves one family of pieces, in four commits that can be reviewed apart:

1. **Split read from draw** (refactor, `refactor(<module>)`, no change in the frame). For every ported draw
   function of the family, `Read<Piece>View(...) -> <Piece>View` does every read the drawing does today, with its
   protection-table accesses and `rand()` draws in the same order, and `Draw<Piece>(const <Piece>View&, ...)` only
   draws. The step's hit tests split the same way: `<Piece>Hit` says where the mouse is, the intent function does what
   the click does. The ported piece calls both halves; its goldens, its session tests and its `rand()` stream tests
   stay green, unchanged.
2. **The documents and their art** (Task 10): the same `Read<Piece>View` is called at the same point of the frame
   (the HUD's child, the panel's draw), the view goes to the binding, and each queued document event is delivered to
   the piece's step, which runs the intent where its hit test would have fired. The art of the step's rows of
   `interface-art.tsv` is in this commit, its rows at `review`.
3. **The deletion:** the family's ported drawing goes (its `Draw<Piece>` and what only it used, with the ported side's
   input mapping), and the goldens of the scenes it drew in are re-blessed, on purpose, with the diff described in the
   PR text.
4. **His look:** after his yes on the pictures, the step's rows of `interface-art.tsv` go to `done`.

The art lists below are the first assignment, from the texture sets the code loads (`game/Assets/TextureSets.h`);
`classify.py` writes them into the table and the review of each step corrects them.

### Task 10 (template for each step): move a family to documents with its art

**Files:**
- Create: `Client/assets/Interface/documents/<piece>.rml`, `.rcss`; `Client/src/game/Gui/<Piece>Binding.h`, `.cpp`;
  `Client/src/game/<Module>/<Piece>View.h` (the view model); the `DataHd` files of the step's rows
- Modify: the ported draw and step files of the family (commit 1), `modern-pieces.tsv` (`drawn_by`),
  `interface-art.tsv`
- Test: `Client/tests/gui/test_<piece>_document.cpp`; the family's ported test files gain
  `<Piece>View.ReadKeepsTheAccessesAndDraws` (the protection-table accesses and the `rand()` state after one frame
  equal to the unsplit drawing's, recorded before the split); the step's parity scenarios in
  `Client/tests/parity/test_parity.cpp`

- [ ] **Step 1: Record** the accesses and the `rand()` state after one frame of each piece with the unsplit drawing;
  write the `ReadKeepsTheAccessesAndDraws` tests against those values.
- [ ] **Step 2: Split** read from draw; run the family's tests and the full ctest; **Commit** `refactor(<module>): read
  the <piece> view apart from its drawing`.
- [ ] **Step 3: Make the art** of the step's rows through the pipeline; painted words become text in the document
  (`letters` = `text`); contact sheet; rows to `review`.
- [ ] **Step 4: Write the failing document tests** (the `GuiBatch` for a fixed view model from a real capture,
  against a golden, fake clock) and the step's parity scenarios; first record the family's files in
  `Client/tests/parity/expected/` from the ported piece (the record mode), before any document exists.
- [ ] **Step 5: Run them and see the document tests fail** (the parity scenarios still pass on the ported piece).
- [ ] **Step 6:** Write the documents with the theme's template and tokens; every element at its reference
  coordinates in `dp`; frames as `ninepatch` from the pack; the family's rows `drawn_by` their documents.
- [ ] **Step 7: Run them and see them pass;** `check_modern_pieces.py` (the art check waits for Step 9, since it
  refuses rows at `review`); full ctest; lint; **Commit** the documents and their art, `feat(gui): <family> as
  documents, with their hd art` (rows at `review`).
- [ ] **Step 8: Delete** the family's ported drawing and its leftovers, with the ported side's input mapping for the
  family (the records of Step 4 stay); re-bless the goldens of the scenes it drew in and write the diff in the PR text
  (draw frames change; sent packets, `rand()` and state do not; any other change is a bug); full ctest; lint;
  **Commit** `refactor(<module>): delete the ported <family> drawing`, with the re-blessed goldens.
- [ ] **Step 9: Pictures and his look,** before (the PR's base) and after, in the thread. After his yes, the step's
  rows to `done`; the two checks; full ctest; lint; **Commit** `chore(art): the <family> art reviewed`. Push; PR.

### Task 11 (M3, PR `feat/modern-ui-items`): the item windows

| Piece | Opened by | Ported code (drawing; step) | View | Intents |
| --- | --- | --- | --- | --- |
| Inventory and equipment | `InventoryPanel` (I, V) | `Hud/GameInventoryHud`; `Items/InventoryMoves`, `Items/GridItemUse` | `InventoryView` (cells, equipment slots, money, set label) | move (`Items::Out::SendItemMove`, the 24), drop, use, pick up |
| Trade | `TradePanel` | `Hud/GameInventoryHud` (the other's name and arrow, 0x5f4430); `Social/GameSocialSteps` | `TradeView` | money, OK, cancel (`Social/SocialRequests`) |
| Warehouse, NPC shop, chaos machine | `WarehousePanel`, `NpcShopPanel`, `ChaosBoxPanel` | `Npc/NpcWindowDrawing`, `ChaosMix/ChaosBoxDrawing`; `Npc/NpcWindowSteps` | `NpcWindowView` | buy, sell, repair, mix, money in and out, the keypad lock |
| Personal shop, own and another's | `PersonalShopPanel`, `OtherShopPanel` | `DrawThePersonalShopWindow`; `PersonalShop/PersonalShopWindow` | `PersonalShopView` | open, apply, close, price, buy |
| Jewel bundles | the dialogs `JewelMenu` to `JewelResult` | `ChaosMix/JewelBundleList`; `ChaosMix/JewelMix` | `JewelBundleView` | bundle, unbundle |
| Item tooltips | the hover | `Tooltips/ItemTooltips`, `Tooltips/PetTooltip` | `TooltipView` (Task 9) | none |

**Adds:** `<item-grid>`, an element that only reports its rectangle; the host emits one "grid items pass" command
after the documents' backgrounds, and `DrawTheGridItems` (0x5f7610), `DrawTheGridNumbers` (0x5f7840) and
`DrawTheCursorItem` (0x5f7b10) run there once a frame, in their order, under a canvas built from each grid's
rectangle. Pick and place with the cursor item and the cells' tints, as the original.

**Art:** `Item_Back01`, `Item_Back02`, `Item_box`, `InventoryBox2`, the equipment slots (`Item_Boots`, `Item_Cap`,
`Item_Fairy`, `Item_Gloves`, `Item_Lower`, `Item_NeckLace`, `Item_Ring`, `Item_Upper`, `Item_Weapon01`,
`Item_Weapon02`, `Item_Wing`), `Item_Money`, `Money_01`, `Money_02`, `Trading_line`, `accept_box01`, `accept_box02`,
`mix_button1`, `mix_button2`, `buy_01`, `buy_02`, `sell_01`, `sell_02`, `repair_01`, `repair_02`, `exit_01`, `exit_02`,
`lock_01` to `lock_04`, `bar`, `back1` to `back3`, `btn_pshop`, `btn_pshop2`, `text_button`, `setitem`,
`win_scrollbar`.

**Tests:** `GridItemsPass.OncePerFrame`, `GridItemsPass.SameRandStateAsThePortedDrawing` (shop open),
`InventoryDocument.MatchesItsGolden`, `InventoryDocument.GridAtTheOriginalOrigin`,
`NpcShopDocument.MatchesItsGolden`, `PersonalShopDocument.ClosedShopGreysTheCloseButton`; parity:
`MoveAnItem`, `EquipAndUnequip`, `DropAnItem`, `UseAPotionFromTheGrid`, `BuyFromAnNpc`, `SellToAnNpc`,
`RepairAnItem`, `TradeAnItemAndZen`, `StoreAndTakeFromTheWarehouse`, `LockTheWarehouse`,
`MixInTheChaosMachine`, `OpenAPersonalShop`, `BuyFromAPersonalShop`, `UnbundleJewels`.

### Task 12 (M4, PR `feat/modern-ui-hero`): the hero's windows

| Piece | Opened by | Ported code (drawing; step) | View | Intents |
| --- | --- | --- | --- | --- |
| Character sheet | `CharacterPanel` (C) | `Hud/GameCharacterHud` (12 to 18 protection-table accesses a frame); `Hud/HudPanels` | `CharacterView` | add a point (`Protocol::Player::WriteLevelUpPoint`, F3 06) |
| Quests | `QuestPanel` (T) | `Quests/QuestWindowDrawing`; `Quests/QuestWindowStep` | `QuestView` | `Quests::Out::SendSetQuest`, `RequestQuestList` |
| Pet | `PetPanel` | `Pets/GamePetWindow` (level, life, the raven's HUD) | `PetView` | the pet's orders |
| Commands | `CommandsPanel` (D) | `Hud/GameCommandsWindow` (`StepTheCommandsWindow`, `DrawTheCommandsWindow`) | `CommandsView` (the twelve, 0 never drawn) | the command's chat outcome |
| /move | `MovePanel` (M) | `Hud/GameMoveWindow` (`StepTheMoveWindow`) | `MoveView` (destinations, level, zen) | the server's /move |
| Pet trainer | `TrainerPanel` | `PetTrainer/` | `TrainerView` | its requests |
| The skill choice over the bar | the bar's skill slot | `Hud/GameHud` | `SkillChoiceView` | change the skill |

**Adds:** lists, the stat buttons, atlases with gutters (`BatchRenderInterface.AtlasCellsDoNotBleed`: each cell
sampled at mip level 2, half a texel inside, stays in its cell).

**Art:** `Skill`, `skill2`, `command`, `cmdType`, `b_command01`, `b_command02`, `win_check`, `Level_box`, `level01`,
`Quest1`, `Quest2`, `pet1`, `pet2`, `win_button`.

**Tests:** `CharacterView.ReadKeepsTheAccessesAndDraws`, `CharacterDocument.MatchesItsGolden`,
`CommandsDocument.CommandZeroIsNotDrawn`, `MoveDocument.GreysTheMapsAboveTheLevel`; parity: `AddAStatPoint`,
`AcceptAQuest`, `UseACommand`, `MoveToAMap`, `ChangeTheSkill`, `OrderThePet`.

### Task 13 (M5, PR `feat/modern-ui-social`): talk and people

| Piece | Opened by | Ported code (drawing; step) | View | Intents |
| --- | --- | --- | --- | --- |
| Chat log and input | always | `Ui/ChatLog`, `Ui/ChatLogWindow`, `Chat/ChatLogDraw`, `Ui/ChatInput`, `Ui/TextField` | `ChatView` (rows and colors, the filter, the input and its caret) | send a line, whisper, filter |
| Messages and notices | always | `Ui/MessageArea`, `Ui/Notices`, `Ui/NoticeWindow` | `MessagesView` | none |
| Party | `PartyPanel` (P) | `Party/GamePartyWindow` (`StepThePartyWindow`, `DrawThePartyLife`) | `PartyView` | leave, expel |
| Guild | `GuildPanel` (G), `SecondGuildPanel` | `Guild/GuildWindow`, `GuildWindowTabs`, `SecondGuildWindow`, `GuildDrawing` | `GuildView` | `IGameUiRequests::SendGuildPacket` |
| Friends and letters | `FriendsPanel` | `Ui/FriendWindows`, `Ui/LetterWindows`, `Messenger/` | `FriendsView`, `LetterView` | `IGameUiRequests::SendFriendPacket` |
| Duel score | the duel's state | `Social/GameSocialDrawing` (0x5a6cd6) | `DuelView` | none |
| Dialogs | the kinds of `GameDialogSteps` (OK, yes and no, confirm, warning, the escape menu 0x6e, the disconnect 0x70) | `Hud/Dialogs/GameDialogDrawing`; `GameDialogSteps` | `DialogView` | each answer |

**Adds:** text fields: RmlUi's UTF-8 goes back to the game as Windows-1252 through `Core::EncodeWindows1252Xp` (the
original's fallback `?`), with the original's length limits in bytes; IME through SDL3's text events; scrolling.

**Art:** the chat frame and buttons (`nis_back`, `nis_bar`, `nis_btnalpha`, `nis_btnarrow`, `nis_btnchat`,
`nis_btnend`, `nis_btnmax`, `nis_btnmin`, `nis_btnsize`, `nis_hframe`, `nis_rsframe`, `nis_vframe`), the dialogs
(`Message_box`, `Message_box1`, `Message_box2`, `message_back`, `message_close_b_all`, `message_ok_b_all`, `m_b_ok1`
to `m_b_ok3`, `m_b_yes1` to `m_b_yes3`, `m_b_no1` to `m_b_no3`, `dialogue1`, `dialogue2`, `dialogue2_1`), the old
windows (`win_titlebar`, `win_size`, `win_resize`, `win_mail`, `win_letter`, `win_mark`, `win_question`, `win_man`,
`win_push`, `webzenmail`), `DuelWindow`, `guild`, `StatusIcon`.

**Tests:** `GuiText.Utf8InputBecomesWindows1252` (`ñ` to 0xF1, `€` to 0x80, a CJK letter to `?`),
`ChatDocument.KeepsTheOriginalByteLimit`, `ChatDocument.MatchesItsGolden`, `DialogDocument.EscapeMenuMatchesItsGolden`;
parity: `SendAChatLine`, `Whisper`, `InviteToAPartyAndAnswer`, `LeaveTheParty`, `CreateAGuild`, `AddAFriend`,
`SendALetter`, each dialog kind's answers.

### Task 14 (M6, PR `feat/modern-ui-events`): events, siege and NPC talk

| Piece | Opened by | Ported code (drawing; step) | View | Intents |
| --- | --- | --- | --- | --- |
| Blood Castle, Devil Square, Chaos Castle | `EventNpcPanel`, `SecondEventNpcPanel`, the dialog 0x9a | `Events/EventNpcWindows`, `Events/EventChipWindow` | `EventView` | enter, leave (`Events::Out::SendEventWindowLeave`), the Chaos Castle reposition |
| Crywolf | the map | `Events/Crywolf/CrywolfInterfaceDrawing` (HUD children 21 and 26) | `CrywolfView` (state, altars, boss, rank, results, contract) | the contract |
| Castle Siege | `CastleSiegePanel`, `CastleSiegeListPanel`, `SecondCastleSiegePanel`, `SiegeWeaponPanel`, `SecondSiegeWeaponPanel`, `SiegeGatePanel` | `CastleSiege/` (registration, guild list, senior, hunt, the battle panel, weapons and gates) | one view per window | its requests |
| NPC talk | the talk | `Npc/NpcTalk`; `Protocol/Npc/DialogAnswers` | `NpcTalkView` | `Npc::Out::SendTalk`, each answer |

**Art:** the 45 Crywolf textures of `CrywolfTextureSet`, the siege's (`gate_button1`, `gate_button2`, `suho_button1`,
`suho_button2`, `doorCL`, `doorOP`, `i_attack`, `i_defense`, `i_wait`, `BattleSkill`), the ranks (`icon_Rank_*`,
`icon_success`, `icon_failure`), `hourglass`.

**Tests:** `CrywolfView.ReadKeepsTheAccessesAndDraws`, `SiegePanelDocument.StaysOnTheRight`; parity:
`EnterBloodCastle`, `EnterDevilSquare`, `EnterChaosCastle`, `RegisterForTheSiege`, `AnswerAnNpc`,
`SignTheCrywolfContract`.

### Task 15 (M7, PR `feat/modern-ui-front-end`): the front end

| Piece | Ported code | View | Intents |
| --- | --- | --- | --- |
| Login | `FrontEnd/LoginWindow`, `Scenes/LoginScene` | `LoginView` | `FrontEnd::Out::SubmitCredentials` |
| Server list | `FrontEnd/ServerListWindow` | `ServerListView` | `ChooseServer` |
| Selection and creation | `FrontEnd/SelectionBar`, `FrontEnd/CreateCharacterWindow`, `Scenes/CharacterSelectScene` | `SelectionView`, `CreationView` | `ChooseCharacter`, `CreateCharacter`, `DeleteCharacter`, `EnterWorld` |
| The front end's options and escape | `FrontEnd/OptionsWindow`, `FrontEnd/EscapeWindow` | the settings screen (Task 9) | as Task 9 |
| Loading and credits | `Scenes/LoadingScene`, `Scenes/WorldLoadingScene`, `FrontEnd/CreditsWindow` | `LoadingView`, `CreditsView` | none |

**Adds:** documents over the front end's 3D scenes; the backgrounds stay the ported `Scene` canvas pass, the
documents draw only the windows and texts. The character balloons wait for M8 with the other labels.

**Art:** the 24 pictures at 2× from their stitched tiles (`lo_back_01`, `lo_back_02`, `LSBg01` to `LSBg04`, `im1_1`
to `im8_2`, `login_back`), the front end's frames and buttons (`login_me`, `lo_lo`, `lo_mu_logo`, `lo_webzen_logo`,
`lo_121518`, `server_b2_all`, `server_b2_loding`, `server_credit_b_all`, `server_deco_all`, `server_ex01` to
`server_ex03`, `server_menu_b_all`, `cha_bt`, `cha_id`, `cr_gr`, `cr_gr2`, `cr_mu_lo`, `b_connect`, `b_create`,
`b_delete`, `b_group02`, `deco`, `delete_secret_number`, `movie_b_all`, `loding_cancel_b_all`, `op1_*`, `op2_*`,
`Progress`, `Progress_Back`).

**Tests:** `LoginDocument.MatchesItsGolden`, `LoginDocument.PasswordIsMasked`, `CreationDocument.RefusesAShortName`
(the same `Ui/NameChecks` as the ported window); parity: `LogIn`, `PickAServer`, `CreateACharacter`,
`DeleteACharacter`, `EnterTheWorld`.

### Task 16 (M8, PR `feat/modern-ui-labels`): the world's labels, the banner and the cursor

| Piece | Ported code | View |
| --- | --- | --- |
| Names and health bars | `Hud/WorldTexts`, `Hud/HealthBars` (HUD child 5) | `LabelsView` (screen point, text, color, life) |
| Balloons and shop headers | `Chat/ChatBubbleDraw` (HUD child 12), `FrontEnd/CharacterBalloons` | `BalloonsView` |
| Shop signs | `PersonalShop/ShopSigns` (HUD child 13) | `ShopSignsView` |
| Damage numbers | the damage pass (`DamageTextureSet`, `FontTest`) | `DamageView` |
| The map name banner | `Hud/MapBanner` (HUD child 19) | `MapBannerView` (map, fade) |
| The banner over the bar | `Ui/SlideBanner` (HUD child 15) | `SlideView` |
| The cursor | `Ui/GameCursor` (`DrawTheGameCursor`, 0x5ac2d0) | `CursorView` (kind, frame) |

**Adds:** labels placed each frame from the points the ported code projects (the `Projected` canvas), pooled so a
crowded town does not build a document per name; the map banner as one blank banner and the name set in the theme's
italic; the cursor as an element that follows the mouse, drawn last. Every row of `modern-pieces.tsv` is now a
document: `GuiPieces.NoPieceIsPorted`. The one-bit text path (`FreeTypeRasterizer` as the ported 2D uses it) is deleted
with this last piece, and so are the keys that served it: `[Video] FontFile` and `BoldFontFile` become removed keys
with their own config error (ADR 0032 § 1).

**Art:** the blank banner (from one of the 19 map banners, its lettering erased: `aida`, `atlans`, `devias`,
`dungeun`, `Icarus`, `kalima`, `kantru`, `kundun`, `lorencia`, `losttower`, `noria`, `stadium`, `tarcan`,
`bloodcastle`, `chaoscastle`, `devilsquare`, `crywolffortress`, `senatusmap`, `ordeal`), the cursors (`Cursor`,
`CursorAttack`, `CursorAttack2`, `CursorDontMove`, `CursorEye`, `CursorGet`, `CursorLeanAgainst`, `CursorPush`,
`CursorRepair`, `CursorSitDown`, `CursorTalk`, `Cursorid`, `Cursorid_wnd`), `FontTest` if the damage numbers stay
art.

**Tests:** `LabelsDocument.ReusesItsElements` (a second frame with the same 100 names creates no element; the CPU
cost of a town of 100 names is measured in the PR), `MapBannerDocument.NameIsText`,
`CursorDocument.TalkCursorAnimatesWithTheClock`, `ConfigTest.FontFileIsARemovedKey` (also `BoldFontFile`); parity:
`OpenAPersonalShopFromItsSign`.

## M9: the UI scale row and the end of the ported 2D (PR `feat/modern-ui-finish`)

### Task 17: the UI scale row, the leftovers and the measure

**Files:**
- Create: `Client/src/app/App/ConfigWriter.h`, `.cpp` (writes the `[Video]` keys the settings screen changes, keeping
  the rest of the file)
- Modify: `settings.rml` and `SettingsBinding` (rows: UI scale, if Task 9's screen does not already have it,
  resolution, display mode; resolution and display mode apply at the next start), `GuiHost` (the ratio is recomputed
  when the scale changes, as on a resize), and whatever of the ported 2D the audit of `canvas-sites.tsv` finds that
  no piece uses any more
- Test: `Client/tests/app/test_config_writer.cpp`, `Client/tests/gui/test_settings_document.cpp`,
  `test_gui_host.cpp`

**Interfaces:**
- Produces: `Core::Expected<void, ConfigError> WriteVideoKeys(const std::filesystem::path&, const VideoKeys&)`.

- [ ] **Step 1: Write the failing tests:** `GuiHost.UiScaleChangeRecomputesTheRatio`,
  `GuiHost.UiScaleChangeKeepsTheCursorItem` (an item picked up stays on the cursor and in its slot's state after a
  scale change), `SettingsDocument.UiScaleRowWritesTheKey`, `ConfigWriter.KeepsUnknownKeysAndComments`,
  `ConfigWriter.WritesOnlyTheChangedVideoKeys`.
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement;** the scale applies between frames, never inside a draw; delete the ported 2D's leftovers.
- [ ] **Step 4: Run them and see them pass;** full ctest; lint.
- [ ] **Step 5: Measure** the 2D's CPU cost per frame in Lorencia with every window of M3 open, on the commit before M2
  (the ported 2D) against M9 (the documents), at 1080p and 4K; write it in the PR (budget: 16.6 ms frames of the
  60 FPS pace, world cost unchanged).
- [ ] **Step 6:** Pictures of a full session before M2 and after M9; **Commit** `feat(ui): the ui scale row and the end
  of the ported 2D`. PR M9.

## M10: the interactive map as documents (PR `feat/modern-ui-map`, after M9)

### Task 18: the map's widget as documents

The map's own plan (`2026-12-07-interactive-map.md`, PR 728) is the source for everything the map does: its tasks
for the top-down pass, the walkable field, the renderer and bake, the picture cache, the route planner and follower,
the NPC data file, party members, markers, the atlas and travel run as written there, before or with this task. This
task replaces only how the widget is drawn and where it is turned on (spec § 8).

**Files:**
- Create: `Client/assets/Interface/documents/minimap.rml`, `map-window.rml`, `map-full.rml` and their `.rcss`;
  `Client/src/engine/Gui/MapViewElement.h`, `.cpp` (`<map-view>`: reports its rectangle, no drawing of its own);
  `Client/src/game/Gui/MapBinding.h`, `.cpp`
- Modify: `settings.rml` and `SettingsBinding` (the map's row), `GuiHost` (the "map pass" command),
  `modern-pieces.tsv` (three rows). The map plan's `MapWidget` is not changed: it owns the widget's place and size
  (docking, clamping on a resolution change, the ease between modes) and writes them into the view model
- Test: `Client/tests/gui/test_map_documents.cpp`, the map plan's `test_map_widget*.cpp` (rectangles fed from a
  fake document)

**Interfaces:**
- Consumes: the map plan's `MapSettings`, `MapMode`, `HitZone`, `StepTheWidget`, `MapClick`, its widget geometry and
  its renderer; `GuiHost` (Task 4), `SettingsBinding` (Task 9).
- Produces: `struct MapViewRect { glm::ivec4 pixels; WorldMap::MapMode mode; };` (x, y, width, height) reported
  each frame by `<map-view>`; the host's `GuiCommand` kind `MapPass` carrying it.

- [ ] **Step 1: Write the failing tests:** `MapDocuments.MinimapMatchesItsGolden`,
  `MapDocuments.WindowMatchesItsGolden`, `MapView.EmitsOneMapPassInItsRectangle`,
  `MapView.ClickInsideReachesStepTheWidget` (a click on the picture becomes a `MapClick` at the right cell; on the
  frame it does not), `MapOption.OffByDefault` (`[Map] Enabled` unset: no widget is stepped or drawn),
  `MapOption.RowInTheSettingsScreen`, `MapDocuments.FollowTheWidgetsGeometry` (a place and size written by
  `MapWidget` move the window's document), `MapDocuments.HandleDragBecomesAnIntent` (a `<handle>` drag reaches
  `MapWidget`, which clamps it).
- [ ] **Step 2: Run them and see them fail.**
- [ ] **Step 3: Implement;** the documents bind to the place and size `MapWidget` writes into the view model; a drag
  or resize on RmlUi's `<handle>` comes back as an intent to `MapWidget`, which clamps it and saves it in its state
  file as that plan says; the keys (Tab, Shift+Tab, `[`, `]`) as the map plan's Task 5.
- [ ] **Step 4: Run them and see them pass;** the map plan's walk tests stay green (the walk packets do not depend on
  who draws the widget); full ctest; lint.
- [ ] **Step 5: Pictures** of the minimap, the window and the full map in Lorencia at 1080p and 1440p; **Commit**
  `feat(gui): the interactive map as documents`. PR M10.

## Self-review notes

- Spec coverage: § 1 (Tasks 2, 4, 17), § 2 (Tasks 3, 4, 5), § 3 (Tasks 8 and 9 for the faces and effects, Task 5 and
  Task 13 for the text encoding both ways), § 4 (Tasks 6, 7 and each step's art), § 5 (Tasks 5, 10 and the split
  commits of Tasks 8 and 11 to 16), § 6 (Task 8's theme, Task 10), § 7 (Tasks 11 to 16), Testing (each task, the
  parity suite, the pictures, Task 17's measure), § 8 (Task 18, with the map's own plan), Risks (the spike, the
  review states, the per-file fallback).
- Not planned on purpose: the CPU resample of § 4 (only if his look at 1080p asks for it), Git LFS (open decision 3),
  the 32-row clip of the ported text (worth a fix only if M8 is far off, since that path is deleted there), an interface
  setting or a switch while playing (ADR 0032 § 4: each family's documents replace its ported drawing when its PR
  merges).
- The art lists of Tasks 11 to 16 are a first assignment; `classify.py` and each step's review fix the table.
