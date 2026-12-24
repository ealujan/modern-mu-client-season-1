# The login, the selection and the loading screens in season1 (interface step 6, family 9) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The front end's 2D (the login's windows, its bar, the credits, the Esc menu, the notices, the bottom texts,
the selection's bar, the create window, the balloons over the characters and both loading screens) is drawn by season1
documents filled from views, pixel-identical to today. The windows' clicks find their places in those documents, the
create preview's 3D stands in its document's box, and the ported drawing is deleted.

**Architecture:** Each front-end window keeps its step, its buttons and its text fields. It fills a plain view at its
draw point (`FrontEnd::LoginView`, `SelectionBarView`...), with the reads and writes its drawing does today, in their
order. `game/Gui`'s `FrontEndWindow<View>` binds a view to one document on a model of its own. The new UI lays its
windows out in the pixels of a grown canvas (ADR 0031 decisions 7 and 8), so the front end's documents are written in
those pixels (`Gui::GuiUnits::AreaPixels`). Their zones come back as the windows' rectangles (`Ui::WindowZones`), and
the windows' own mouse tests run on them. The scenes draw each document at its window's turn in `NewUi::DrawOrder`,
flushing the sprites and the GUI around it, as the options panel already does at the login.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of work
step 6, § Testing). The roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md` (family 9, lane B). This
plan stacks on `2026-12-14-family-inventory.md` and reuses its shared machinery by name: S1 (`GuiHost::ZoneBox`), S2
(`GameGui::DocumentLayers`, `ViewFields`), S3 (`GuiParity`, `RecordedCase`, `HandOffOf`, `RecordingGuiData`), S4
(`GuiScenes`: `ScenePress`, `FrameLine`, `ReplayAgainst`). It also consumes S6 (`mu-edit`, its own PR before lanes B and
C). It starts when the inventory's Task 4 and S6 are merged. The copy's front end (`7645886`, layers 72 to 77 of
`RmlSpike.cpp`, `front-end.rml`, `Ui::WindowDrawing::FrontEndSpikeScope`, `capture_identical.sh` with `TYPED`, `AFTER`
and `PHASE=selection`) is read for technique, never merged. It was a recording of pieces; these are real documents.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **The front end's documents are written in the new UI's pixels.** The login's and the selection's windows lie on
   `Grown(Canvas::Scene)`, the credits on `Grown(Canvas::Center)` and the balloons on `Grown(Canvas::Projected)`. Their
   code lays them out in that canvas's area pixels, not in the 640 × 480 reference. So their documents open with
   `GuiUnits::AreaPixels`: 1 dp is one area pixel, drawn × the canvas's magnification. A skin's own elements, its
   zones and RmlUi's debugger then all agree on where a button is. The original's places come from C divisions and x87
   products the documents cannot repeat (`(W − 329) / 2`, `−ftol(H · −0.945f) − 54`). The game therefore gives each
   window its anchor by the original's rule, and season1 places its pieces at fixed offsets from it. A skin may ignore
   the anchor. The copy's `clip-pixels`, `columns` and `clip-left` are not needed: the front end's only clipped texts
   are the EDITs (S6's `mu-edit`) and the centred boxes (`box` in pixels).
2. **The game keeps the text input.** The documents take no input (`pointer-events: none` on their bodies) and no keys.
   The login's EDITs keep `LoginWindow::TypeInOrder`: arrival order, Tab and its sound, Enter and Esc, Ctrl+V/C/X, the
   IME's composition, the code page and the byte limits. `mu-edit` (S6) only draws them from the game's state. The
   password reaches the view, the model and the document only as its asterisks (`TextField::Shown`), so it never
   enters RmlUi's tree, its debugger or a log. The create window's name and the delete code are drawn as texts, as
   today. RmlUi's text controls would change the caret, the selection, the IME and the bytes the server sees.
3. **Zones fill the windows' own rectangles.** Each window gets `SetZones(Ui::WindowZones)`. Its `Place` and `Bounds`
   take each rectangle from its document's zone of that name, or from the original's layout when the document lacks
   or hides it. `Ui::Button`, `Rect::Contains`, `NewUi`'s focus and `HasTheMouse` stay as they are, on those
   rectangles. The zones are the last layout, as the bar's (bar call 6): a window opened in a step finds the
   original's boxes until its first draw. The selection's characters are still picked by the 3D ray. Only the bar's
   zone `bar` stops the pick, as its `Bounds` does today.
4. **One document per window, drawn at its turn.** There are thirteen documents, not the six the overview named:
   `entrada`, `servidores`, `barra-entrada`, `creditos`, `menu` (the Esc window), `aviso`, `entrada-textos`,
   `seleccion`, `crear-fondo`, `crear`, `globos-seleccion`, `cargando` and `cargando-mundo`. Each window is drawn at its
   place in `NewUi::DrawOrder`, so a notice stays over the login and the credits over everything. The create window is
   two documents with the preview's 3D pass between them, as today. The selection opens its own `menu` and `aviso`.
5. **Buttons are `mu-button`, and their state is a kind.** Every front-end button is a `Ui::Button` (three or four
   stacked frames and a centred label). `mu-button` repeats its image and its label. The view gives the frame and the
   state (`normal`, `presionado`, `encima`, `marcado`...), and the skin gives the label's colours by state. One
   exception goes as a colour: the colour group 20's texts inherit from the last label drawn (Q-C83). It is a leftover
   of the original's drawing state, not a choice of the game, so season1 uses it and a skin may ignore it.
6. **What the game measures or projects goes as data** (overview call 6). This covers the bottom texts' places, the
   create name's caret column, the balloons' boxes (drawn where the last draw left them, then moved) and their new
   places, the credits' name columns, the server list's frame pieces, rows and load widths, and the loading bar's
   width. The create preview's viewport comes from `crear.rml`'s zone `vista`, and its camera stays the game's. The
   login's world, the selection's characters and the sides MuRet finishes stay 3D, placed by the game.
7. **Eight tasks: two shared PRs, then three screen groups of two PRs each** (spec: one split, one documents PR).
   - Task 1 adds the units and the elements.
   - Task 2 records everything before any change: the notice and the Esc menu are shared, so the selection's data
     must predate the login's split.
   - The login group comes first (Tasks 3 and 4) and carries the notice and the menu. Then the selection (5 and 6),
     then the loading screens (7 and 8).
   - Not moved here: the message area (the chat family's) and the cursor (family 10).
   - `LoginToLorencia`'s `draw` column is written again in Tasks 4 and 6. Its `sent`, `rand` and `state` columns do
     not change (inventory call 10).
8. **Pictures first.** Before Task 3 the controller sends Emanuel the family's picture (dark, 1920 × 1080, Spanish
   labels): «Entrada», «Servidores», «Barra de la entrada», «Créditos», «Menú (Esc)», «Aviso», «Textos de abajo»,
   «Selección», «Crear personaje», «Globos», «Cargando», «Cargando el mundo», and «Personajes en 3D: siguen en 3D, la
   piel dice dónde va la vista previa». It carries one line: «Se ve igual; después se puede cambiar desde la piel.».
   After Tasks 4, 6 and 8 he gets the «Antes», «Después» and «Diferencia» sheets at 1024 × 768 and 1920 × 1080.

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window". "What the server sees does not change: packets,
  their bytes and their timing."
- "The model is filled at the point of the frame where the window is drawn today." Each fill keeps, in its order, the
  writes today's drawing makes that are not drawing:
  - the login's `hud.dcFont` and `hud.textColors`, after the EDITs read the DC's font;
  - each EDIT's draw count (the caret's blink);
  - the credits' close button moved to `LayoutCredits` in their draw;
  - each balloon's image moved after its box is drawn;
  - the label colour Q-C83 carries.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- The canvases stay ADR 0031's: the windows on `Grown(Scene)`, the credits on `Grown(Center)`, the balloons on
  `Grown(Projected)`, the bottom texts on Center and the version on Left, the loading screens' 800 × 600 design on
  Center, the darkening over the whole screen (Stretch).
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations (`Ui` 8, `FrontEnd` 9, `Gui` 10, `Scenes` 11).
- "The intent runs at the point of the game's step where the click fires today, so packets and their order are the
  same." The front end's documents take no input.
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it."
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`) and its test fails when it differs.
- MuMain has no license: its behavior only, never its code or RCSS. Look up RmlUi APIs with Context7 before using one
  the repository does not use yet.
- CI's Debug build is `-Werror`: run `/tmp/gui-kit/werror-full.py` and `clang-tidy-18 -p /tmp/build-main -quiet
  -checks='-*,misc-include-cleaner'` on every changed `.cpp` and `.h` (tests' headers too), `/tmp/gui-kit/checks.sh`
  (functions of at most 60 lines) and `clang-format-18 -i`. `git diff --cached | grep -c local-stub` prints 0.
- One PR per task, each based on the previous task's branch; commits end with the session's two trailer lines.

## Review Focus

1. **The password goes nowhere but the login packet.** Typed, pasted or cancelled, it shows as asterisks. No view
   field, model variable, element attribute, log line or `contracts.md` holds it: Task 3's
   `ThePasswordReachesTheViewAsAsterisksOnly` and Task 4's `ThePasswordNeverReachesTheDocument`.
2. **A press one pixel inside or outside a button's or a field's edge**, at 1024 × 768 and 1920 × 1080 (a grown
   canvas, × 1.40625), after a resize, at an interface size of 150 % and after the options' Aceptar changes the screen
   at the login, does what the ported rectangle did. This is covered by the edge presses of Tasks 4 and 6's
   `ThePressesDoWhatTheyDid`, by `TheDocumentsZonesAreTheOriginalBoxes` and by Task 4's
   `AScreenChangedAtTheLoginKeepsTheWindowsInPlace`.
3. **A window opened with no draw before the next step** (the held frame of a connect, a notice opened by a reply)
   takes its first press at the original's box: Task 4's `AWindowOpenedWithoutADrawUsesItsOriginalBox`.
4. **The ported piece after a front-end document** gets the `SpriteBatch` colour, blend, alpha test and texture the
   deleted code left. That piece is the message area after the login's texts, the cursor after the windows, or the
   preview's 3D after the create window's base: `TheNextPortedPieceGetsTheSameState` in Tasks 4, 6 and 8.
5. **Accented and long texts**: titles, group names, credits and an account in Windows-1252, a guild rank that spills
   into the class line (Q-C1503) and a description cut at 83 bytes reach the screen in the same letters. Tasks 3 and
   5's `TextsComeComposedInUtf8` and Task 5's `AGuildRankSpillsAsToday` cover them.

## Files

| Where | What |
| --- | --- |
| `engine/Gui/GuiHost.*`, `GuiContext.*`, `GuiZones.cpp` | `GuiUnits`, windows laid out in area pixels |
| `engine/Render/ButtonQuads.*` (new), `game/Ui/Button.*` | `Ui::Button`'s image and label arithmetic moved down; `ButtonView` |
| `engine/Gui/Season1/MuButton.*` (new), `MuImage.*`, `MuText.*`, `Season1Elements.cpp` | `mu-button`, the new UI's images and texts |
| `game/Gui/DocumentLayers.*` | units at `Open` |
| `game/Ui/WindowZones.*` (new), `MenuBar.*`, `NoticeWindow.*`, `Widget.*` | the zones port; two windows' views |
| `game/FrontEnd/LoginViews.h`, `SelectionViews.h`, `LoginDrawing.*`, `SelectionDrawing.*` (new; the drawings deleted in Tasks 4 and 6) | views; temporary ported drawing from them |
| `game/FrontEnd/LoginWindow.*`, `ServerListWindow.*`, `CreditsWindow.*`, `EscapeWindow.*`, `SelectionBar.*`, `CreateCharacterWindow.*`, `CharacterBalloons.*`, `CreatePreview.*` | fills, zones, `Draw` deleted |
| `game/Gui/FrontEndWindow.h`, `FrontEndFields.*`, `LoginWindows.*`, `SelectionWindows.*` (new), `Contracts.cpp` | the bindings |
| `game/Scenes/LoginSceneGui.cpp`, `CharacterSelectSceneGui.cpp` (new), `LoginScene.*`, `CharacterSelectScene.*`, `LoadingScene.*`, `WorldLoadingScene.*` | opening the documents, drawing them at their points |
| `Client/assets/Interface/skins/season1/*.rml` (thirteen), `entrada.rcss`, `seleccion.rcss`, `cargando.rcss` (new) | season1's documents |
| `Client/tests/support/FrontEndScenes.*`, `Client/tests/data/front-end/` (new) | the recorder's front-end scenes and the data that outlives the ported drawing |
| `Client/tests/gui/test_season1_{login,selection,loading}.cpp`, `Client/tests/scenes/test_{front_end_scenes,login_views,selection_views,loading_views}.cpp` (new) | the tests |

---

### Task 1: The front end's units, `mu-button`, and the new UI's images and texts

**Files:**
- Modify: `Client/src/engine/Gui/GuiHost.h`, `.cpp`, `GuiContext.h`, `.cpp`, `GuiZones.cpp`
- Create: `Client/src/engine/Render/ButtonQuads.h`, `.cpp`; modify `Client/src/game/Ui/Button.cpp` to call them
- Create: `Client/src/engine/Gui/Season1/MuButton.h`, `.cpp`; modify `Season1Elements.cpp`, `MuImage.*`, `MuText.*`
- Modify: `Client/src/game/Gui/DocumentLayers.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/season1/pixeles.rml`, `boton.rml`, `textos-pixeles.rml`
- Test: `Client/tests/gui/test_gui_host.cpp`, `test_season1_elements.cpp`, `test_document_layers.cpp`; the `Ui::Button`
  tests (`grep -rl 'Ui::Button' Client/tests/ui`) and every `gui` test unchanged and green

**Interfaces:**
- Consumes: S1's `ZoneBox`, S2's `DocumentLayers`.
- Produces:

```cpp
namespace Client::Gui
{
// What one dp of a window's document is. Reference: one 640 × 480 reference unit of its canvas (the HUD's windows, the
// options panel). AreaPixels: one pixel of its canvas's area, drawn × the canvas's magnification (the new UI's windows,
// ADR 0031 decisions 7 and 8). InZone and ZoneBox answer in the window's units.
enum class GuiUnits : std::uint8_t { Reference, AreaPixels };
} // namespace Client::Gui

namespace Client::Render
{
// 0x63c330 and 0x647560: frame `frame` of a width × height button at (x, y) pixels, its top texel row frame × height.
[[nodiscard]] ENGINE_API UiImage ButtonImage(std::optional<TextureSlot> slot, int x, int y, int width, int height,
                                             int frame, float textureWidth, float textureHeight);
// 0x63c7e1..0x63c80d: the label's design y, ((h − cy) · 0.5 + y) / ry + 0.5, or + 1.5 pressed, on the 53-bit x87,
// truncated.
[[nodiscard]] ENGINE_API int ButtonLabelTop(int y, int height, int textHeight, bool pressed, Core::PixelSize screen);
} // namespace Client::Render
```

  - `GuiHost::Open(std::string_view window, GuiModel& model, GuiUnits units = GuiUnits::Reference)`,
    `[[nodiscard]] GuiUnits GuiContext::Units() const`, and `DocumentLayers::Open(…, Gui::GuiUnits units =
    Gui::GuiUnits::Reference)`. An AreaPixels window's density-independent ratio is its canvas's magnification, at
    `Place`, `Render` and `Resize` alike.
  - In an AreaPixels window:
    - `mu-img` without `shape` is the new UI's image (`SpriteBatch::Image`), and `shape="ui-image"` takes keywords
      instead of its nine numbers:
      - `scale <fx> <fy>`, `resized-width`, `resized-height` and `uv-height <h>`;
      - `screen`: the whole screen of its canvas, with `canvas="stretch"`, as `Ui::DarkenTheWholeScreen`.
      - Its texture sides are the art's buffer as RmlUi is told them. Without `src` it is its tint's colour (the black
        boxes). The nine-number form stays.
    - `mu-text`'s left and top are area pixels, taken to the design by `Render::Text::DesignX` and `DesignY` on the
      canvas's area, as the windows' code does. `place="design"` reads them as the 640 × 480 design (the selection's
      blocked-account lines, group 20's texts). `box="<n>"` counts area pixels (`DrawColumns` with `CenterInBox`: cut
      on both sides when wider).
  - `<mu-button src frame state label colors>` is `Ui::Button::Image` and `DrawLabel` at its box:
    - `frame` is the frame drawn.
    - The label is OtherFace12, centred in the box's width, at `ButtonLabelTop`. It is pressed when `state` is
      `presionado` or `marcado-presionado`.
    - `colors` gives eight dwords in `Ui::ButtonColors`' order (`normal`, `presionado`, `encima`, `marcado`,
      `marcado-presionado`, `marcado-encima`, `desactivado`, `marcado-desactivado`), and `state` picks one.
    - An empty label draws no text.

- [ ] **Step 1: Write the failing tests.**
  - `test_gui_host.cpp`:
    - `AnAreaPixelWindowLaysOutInItsCanvasPixels`: in `pixeles.rml` on `Grown(Scene)` at 1920 × 1080, a zone at 347,
      348, 329 × 245 dp gives `ZoneBox` {347, 348, 676, 593}. Its RmlUi box is 1.40625 times as wide in screen pixels.
    - `AnAreaPixelZoneAnswersItsAreaPixel`: `InZone` is true at area pixel 347 and false at 346, at 1024 × 768 and
      1920 × 1080.
    - `AreaPixelUnitsFollowAResize`: the same box after `Resize` to 1600 × 900 and at an interface size of 150 %.
  - `test_season1_elements.cpp`:
    - `TheNewUiImageDrawsAsSpriteBatchImage`: `<mu-img src="Data/Interface/login_back.tga">` at 347, 348, 329 × 245
      gives the vertices of `SpriteBatch::Image` with that `UiImage` and its buffer, on the grown canvas at both sizes.
    - `AResizedWidthKeepsItsRightU`: a 160-wide load bar drawn 96 wide.
    - `TheScreenShapeDarkensTheWholeScreen`: equals `Ui::DarkenTheWholeScreen(sprites, 0.5f)`.
    - `AButtonDrawsAsUiButton`: `boton.rml` equals a `Ui::Button`'s `Image` and `DrawLabel` quads for frames 0 to 3, a
      pressed label, a disabled colour and a label wider than its button.
    - `AnAreaPixelTextGoesThroughTheDesign`: at 1024 × 768 a text at area pixel 240 lands where `text.Draw(DesignX(240),
      …)` does (design 149, back at 238).
    - `ADesignPlacedTextKeepsItsPlace`.
    - `APixelBoxCentresAndCuts`: the balloons' 118-pixel box with a short and a too-long name.
  - `test_document_layers.cpp`: `LayersOpenInTheirUnits`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.** Move `Ui::Button::Image`'s and `DrawLabel`'s arithmetic into `ButtonQuads`, and have
  `Ui::Button` call it. Then add the units, the keywords, the text placements and `mu-button`.
- [ ] **Step 4: Run the new tests, the `gui` suite and the `ui` suite.** All pass, the bar's and the options panel's
  data unchanged.
- [ ] **Step 5: Checks and commit.** `feat(client): the front end's units, mu-button and the new UI's images (front end
  Task 1)`.

### Task 2: Record the front end before anything changes

**Files:**
- Create: `Client/tests/support/FrontEndScenes.h`, `.cpp`; modify `Client/tests/support/CMakeLists.txt`
- Create: `Client/tests/data/front-end/quads.txt`, `handoff.txt`, `login-presses.txt`, `selection-presses.txt`,
  `preview.txt`
- Create: `Client/tests/scenes/test_front_end_scenes.cpp`; modify `Client/tests/scenes/CMakeLists.txt`
- Modify: `Client/tests/scenes/test_login_scene_session.cpp` (its `FakeSocket` that plays both servers moves to the
  support as `FrontEndServers`; its tests unchanged)

**Interfaces:**
- Consumes: S3's `RecordedCase`, `WriteRecordedCases`, `HandOffOf`, `RecordingGuiData`; S4's `FrameLine`, `ReadLines`,
  `WriteLines`, `ReplayAgainst`.
- Produces, in `Client::Tests`:
  - `enum class FrontEndScreen : std::uint8_t { Login, Selection, Loading, WorldLoading };`
  - `FrontEndScene(FrontEndScreen screen, Core::PixelSize size)`: the scene as Main makes it, on `FrontEndServers`
    with the host and the season1 skin, one step and one draw a frame.
  - `struct FrontEndPress { Gesture gesture; Ui::Point areaPixel; Input::Key key{}; std::string typed; std::string
    note; };` with S4's gestures plus `Type`. An area pixel of `Grown(Scene)` becomes the screen pixel it maps to.
  - `std::string FrontEndProbe(const FrontEndScene&)`, added to S4's frame line:
    - the new UI's order and focus, and each window open or closed;
    - the login's focus, and the account's and password's lengths (never their bytes);
    - the chosen group, the notice and the Esc countdown;
    - the credits' rows and illustration;
    - the chosen and the hovered slot, the create class and the name's length;
    - the waiting flags and the selection bar's enabled buttons.

- [ ] **Step 1: Write the scripts, the states and the probe.**
  - `login-presses.txt` at 1920 × 1080:
    - the list arrives; a hover and a press on each group, then a server (F4 03), and a full one (notice 0x63, OK);
    - the account window (F1 00): a click on each field, typing, Tab, the password, Enter (the login packet);
    - a rejected login's notice, OK, the reopened field; Cancel back to the list;
    - Menu, the Esc window, its options (the panel opens), its close; Credit, the credits (F4 06), their close
      (F4 06); Esc and close;
    - a press one area pixel inside and one outside each button's and field's edge.
  - `selection-presses.txt`:
    - the list (F3 00); a click on a character and on the bar over a character; a double click (F3 03 after a fresh
      list);
    - create: each class, a typed name, OK (F3 01) and its reply;
    - delete: the chosen one, its notice with the code typed, OK (F3 02) and its reply;
    - Esc, then another server (C3 F1 02 02 and its two `rand()`);
    - the edge presses of each bar and class button.
  - States for `quads.txt` and `handoff.txt`, at 1024 × 768 and 1920 × 1080, each front-end stage's quads before its
    flush and the batch after it:
    - Login:
      - no group chosen; groups of 1, 3 and 12 servers; group 20; a hovered group and a pressed server;
      - the bar; the account window empty, typed, with each focus, both caret phases, all selected, and scrolled by a
        long account;
      - each notice kind; the Esc window at the login;
      - the credits at their opening, mid-fade and with 1 to 4 names;
      - the bottom texts with and without Text.bmd.
    - Selection:
      - before the list (the notice alone);
      - the bar with none chosen, one chosen, a blocked account and a server notice;
      - the create window for each class, with a name, and with its notice over it;
      - the Esc window at the selection (10 lines); the code notice with three digits;
      - the balloons on their first frame, with five characters, with the extra lines and with a spilling guild rank.
    - Loading at progress 0, 5 and 10, and the world loading.
  - `preview.txt`: the create preview's viewport for each class at both sizes.
- [ ] **Step 2: Record**, with the code at this branch's base and `MU_RECORD_GUI_DATA=1`.
- [ ] **Step 3: Write the tests.** `TheLoginPressesReplay`, `TheSelectionPressesReplay` and `TheRecordedQuadsAreTodays`
  replay against today's code and pass. A recording run fails (S3).
- [ ] **Step 4: Run `test_front_end_scenes` and the `scenes` suite.** All pass.
- [ ] **Step 5: Checks and commit.** `test(client): record the front end's quads and presses before it moves (front
  end Task 2)`.

### Task 3: The login's windows fill views and take their places from zones (no visible change)

**Files:**
- Create: `Client/src/game/Ui/WindowZones.h`, `.cpp`, `Client/src/game/FrontEnd/LoginViews.h`,
  `Client/src/game/FrontEnd/LoginDrawing.h`, `.cpp`
- Modify: `Client/src/game/Ui/Button.h`, `.cpp`, `MenuBar.h`, `.cpp`, `NoticeWindow.h`, `.cpp`
- Modify: `Client/src/game/FrontEnd/LoginWindow.*`, `ServerListWindow.*`, `CreditsWindow.*`, `EscapeWindow.*`
- Modify: `Client/src/game/Scenes/LoginScene.h`, `.cpp` (`DrawTheTexts`, `DrawTheWindows`), `CharacterSelectScene.cpp`
  (the notice and the Esc window through `LoginDrawing`)
- Test: `Client/tests/scenes/test_login_views.cpp` (new), `test_front_end_scenes.cpp`. These stay unchanged and green:
  `Client/tests/ui/test_login_window.cpp`, `test_server_list_window.cpp`, `test_menu_bar.cpp`, `test_notice_window.cpp`,
  `test_escape_window.cpp`, `test_credits_window.cpp`, `test_login_scene_session.cpp` and the characterization goldens.

**Interfaces:**
- Consumes: Task 2's data. From S6: `Ui::EditView`, and the EDIT's fill `Ui::OldDraw::EditViewOf(Ui::OldEdit&, bool
  focused, Render::Text::FontKind dcFont, bool arrowHeld)`, the part of `DrawTheOldEdit` that reads and writes the
  EDIT's state (its draw count included). S6's ported draw of an `EditView` is consumed too. If S6's PR names them
  otherwise, its names win.
- Produces:

```cpp
namespace Client::Ui
{
// Where a window's document put a zone, in the pixels of the canvas the window lies on; none for one it lacks or
// hides, and then the window keeps the original's rectangle.
using WindowZones = std::function<std::optional<Rect>(std::string_view zone, int index)>;
[[nodiscard]] GAME_API Rect ZoneOr(const WindowZones& zones, std::string_view zone, int index, Rect original);

enum class ButtonState : std::uint8_t // ButtonColors' order; the documents' words are Task 1's
{ Normal, Pressed, Hover, Checked, CheckedPressed, CheckedHover, Disabled, CheckedDisabled };
struct ButtonView { int frame = 0; ButtonState state{}; std::string label; }; // Button::View() const
struct MenuBarView { std::int32_t left = 0, top = 0, width = 0; ButtonView menu, credit; }; // LayoutMenuBar's bar
enum class NoticeKind : std::uint8_t; // NoticeWindow's, made public: NoButton, Ok, OkCancel, Code
struct NoticeView
{
    std::int32_t left = 0, top = 0; NoticeKind kind{};   // LayoutNotice's box
    std::vector<std::string> lines;                     // one or two rows, the 0x5e's name placed
    std::string code;                                   // TextField::Shown: asterisks
    ButtonView ok, cancel;
};
} // namespace Client::Ui

namespace Client::FrontEnd
{
struct LoginView
{
    std::int32_t left = 0, top = 0;          // LayoutLogin's corner: the anchor (call 1)
    Ui::EditView account, password;          // the password's text is its asterisks
    Ui::ButtonView ok, cancel;
    std::string accountLabel, passwordLabel, title; // 450, 451 and LoginTitle
};
struct ServerButtonView { Ui::ButtonView button; std::int32_t row = 0; std::int32_t loadWidth = 0; };
struct ServerFramePiece { std::int32_t left = 0, top = 0, width = 0, height = 0, u = 0, v = 0; }; // server_deco_all
struct ServerListView
{
    std::int32_t left = 0, top = 0, descriptionHeight = 0; // LayoutServerList's corner; DescriptionHeight
    bool descriptionShown = false; std::vector<std::string> description;
    std::vector<Ui::ButtonView> groups; std::vector<ServerButtonView> servers; std::vector<ServerFramePiece> frame;
    std::vector<std::string> groupTwenty; Render::PackedColor groupTwentyColor{}; // Q-C83 (call 5)
};
struct CreditsName { std::int32_t left = 0, width = 0; std::string text; };     // design column, pixel box
struct CreditsView
{
    float scaleX = 1.0f, scaleY = 1.0f;                  // exact (BindExact)
    std::int32_t decoLeft = 0, decoTop = 0; std::uint8_t illustrationAlpha = 0;
    std::string title, role; std::vector<CreditsName> names;
    std::array<std::uint8_t, 3> barAlphas{}; Ui::ButtonView close;
};
struct EscapeView { std::int32_t left = 0, top = 0, height = 0; std::array<Ui::ButtonView, 4> buttons; bool anotherServer = false; };
struct LoginTextsView { std::string left, right, version; std::int32_t leftX = 0, textsTop = 0, versionTop = 0; };
} // namespace Client::FrontEnd
```

  - The fills, at today's draw points and with today's reads and writes in order:
    - `LoginView LoginWindow::View(Render::Text::FontKind& dcFont, Render::Text::TextColors& textColors, bool
      arrowHeld, Core::PixelSize screen)`
    - `ServerListView ServerListWindow::View(Core::PixelSize screen) const`
    - `CreditsView CreditsWindow::View(Core::PixelSize screen)`: it moves the close button, as their draw does.
    - `EscapeView EscapeWindow::View(Core::PixelSize screen) const`
    - `MenuBarView MenuBar::View(Core::PixelSize screen) const`
    - `NoticeView NoticeWindow::View(Core::PixelSize screen) const`
    - `LoginTextsView LoginScene::TextsView(Render::Frame::ITextDrawer& text, Core::PixelSize screen) const`, measured
      as `DrawTexts` measures.
  - Each window gains `void SetZones(Ui::WindowZones zones);`. Its `Place` and `Bounds` read these zones, in its area's
    pixels:

| Window | Zones (index) |
| --- | --- |
| `LoginWindow` | `window`, `account`, `password`, `ok`, `cancel` (each EDIT at its field plus 6, as `PlaceTheEdit`) |
| `ServerListWindow` | `window`, `group` (0 to 20), `server` (0 to 19), `description` |
| `MenuBar` | `bar`, `menu`, `credit` |
| `CreditsWindow` | `close` |
| `EscapeWindow` | `frame`, `button` (0 quit, 1 another server, 2 options, 3 close) |
| `NoticeWindow` | `box`, `ok`, `cancel`, `code` |

  - `LoginDrawing.h` (`GAME_API`, deleted in Task 4) holds today's quads from each view: `DrawLoginWindow`,
    `DrawServerList`, `DrawMenuBar`, `DrawCredits`, `DrawEscapeWindow`, `DrawNotice` and `DrawLoginTexts`, each
    `(const View&, Render::SpriteBatch&, Render::Frame::ITextDrawer&, Core::PixelSize)`. The windows' `Draw` goes, and
    the scenes fill and call these.

- [ ] **Step 1: Write the failing tests** (`test_login_views.cpp`, driving the scene as `test_login_scene_session.cpp`
  does).
  - `TheViewsHoldWhatTheWindowsDraw`: in the recorded states, the anchors, the buttons' frames and states, the labels,
    the description lines, the servers' rows and load widths, the credits' names and alphas and the Esc buttons hold
    today's values.
  - `TheSplitDrawsTheSameLogin`: for every login state of `quads.txt` at both sizes, `LoginDrawing`'s quads and the
    batch after them equal the recording, with the same `rand()` count.
  - `ThePasswordReachesTheViewAsAsterisksOnly`: after typing "secreto" in the password, `password`'s text is "*******",
    and no string field of any view holds "secreto".
  - `TextsComeComposedInUtf8`: Text.bmd's 450 and 451, a title, a group name and a credits name with "ñ" and "á" in
    Windows-1252 arrive in UTF-8.
  - `TheLastLabelsColourReachesGroupTwenty`: with group 20 chosen and the last server button hovered,
    `groupTwentyColor` is that button's hover colour.
  - `TheFillsKeepTheirWrites`: after the login's fill, `hud.dcFont` and `hud.textColors` are the labels' and the
    focused EDIT's draw count went up by one. After the credits' fill, their close button stands at
    `LayoutCredits(screen).close`.
  - `AZoneMovesItsRectangle`: a `WindowZones` with `ok` 40 pixels right: a press there submits and one at the old place
    does not. `Bounds` follows `window`.
  - `AMissingZoneKeepsTheOriginalBox`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the views, the fills (each within 60 lines), `WindowZones`, `SetZones`, and `LoginDrawing`
  by moving each window's `Draw` body onto its view. Nothing sets the zones yet.
- [ ] **Step 4: Run the new tests, `test_front_end_scenes`, then the `ui`, `scenes`, `protocol` and `characterization`
  suites.** All pass with Task 2's data and unchanged goldens.
- [ ] **Step 5: Checks and commit.** `refactor(client): the login's windows fill views and read their zones (front end
  Task 3)`.

### Task 4: season1's login documents; the ported drawing goes

**Files:**
- Create: `Client/assets/Interface/skins/season1/entrada.rml`, `servidores.rml`, `barra-entrada.rml`, `creditos.rml`,
  `menu.rml`, `aviso.rml`, `entrada-textos.rml`, `entrada.rcss`
- Create: `Client/src/game/Gui/FrontEndWindow.h`, `FrontEndFields.h`, `.cpp`, `LoginWindows.h`, `.cpp`
- Modify: `Client/src/game/Gui/Contracts.cpp`, `Client/assets/Interface/contracts.md`
- Create: `Client/src/game/Scenes/LoginSceneGui.cpp`; modify `LoginScene.h`, `.cpp`
- Delete: `Client/src/game/FrontEnd/LoginDrawing.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/movida/entrada.rml` (OK 40 area pixels right)
- Modify: the tests that read these windows' quads from the batch: `Client/tests/ui/test_login_window.cpp`,
  `test_server_list_window.cpp`, `test_menu_bar.cpp`, `test_notice_window.cpp`, `test_escape_window.cpp`,
  `test_credits_window.cpp`, `Client/tests/scenes/test_login_scene.cpp`, `test_login_scene_session.cpp`. Their quad
  assertions read Task 2's data or the documents' draw list; their behavior assertions do not change.
- Modify: `Client/tests/characterization/golden/LoginToLorencia.tsv` (`draw` only),
  `Client/assets/Interface/skins/season1/README.md`, `docs/adr/0036-rmlui.md`
- Test: `Client/tests/gui/test_season1_login.cpp` (new), `test_front_end_scenes.cpp`,
  `Client/tests/render_parity/test_frame_parity.cpp`, `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Tasks 1 to 3.
- Produces:

```cpp
namespace Client::GameGui
{
// One front-end window: its document (the skin's, or season1's) on a model of its own that holds a View
// (FrontEndFields' EachField), filled at its draw point. The model outlives the window.
template <typename View>
class FrontEndWindow
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<FrontEndWindow>, std::string>
    Open(Gui::GuiHost& host, std::string_view document, std::string_view model, Gui::GuiUnits units);
    void Show(const View& view, const Render::CanvasTransform& canvas); // Changed fields, Place, Update(window)
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // ZoneBox as the last layout left it, its sides truncated to whole pixels.
    [[nodiscard]] Ui::WindowZones Zones() const;
};

struct LoginWindows // all open or none: the first failure is the error
{
    [[nodiscard]] static Core::Expected<std::unique_ptr<LoginWindows>, std::string> Open(Gui::GuiHost& host);
    std::unique_ptr<FrontEndWindow<FrontEnd::LoginView>> login;      // entrada, "login"
    std::unique_ptr<FrontEndWindow<FrontEnd::ServerListView>> servers; // servidores, "servers"
    std::unique_ptr<FrontEndWindow<Ui::MenuBarView>> bar;            // barra-entrada, "loginBar"
    std::unique_ptr<FrontEndWindow<FrontEnd::CreditsView>> credits;  // creditos, "credits"
    std::unique_ptr<FrontEndWindow<FrontEnd::EscapeView>> menu;      // menu, "menu"
    std::unique_ptr<FrontEndWindow<Ui::NoticeView>> notice;          // aviso, "notice"
    std::unique_ptr<FrontEndWindow<FrontEnd::LoginTextsView>> texts; // entrada-textos, "loginTexts", Reference units
};
} // namespace Client::GameGui
```

  - The fields bind under their names, a member's member joined in camel case (`ok.state` is `okState`). Lists are
    record lists (`item.row`, `item.loadWidth`...). States and notice kinds are Spanish words (`aceptar-cancelar`,
    `codigo`). `scaleX` and `scaleY` are exact.
  - season1 places each window from its anchor with today's offsets, as `Layout*` does. Its zones are wrappers that
    are always shown, with the art inside them (inventory call 4). The texts take `mode="additive"`, the blend the
    login's stage 6 inherits.
  - `LoginSceneGui.cpp`:
    - With `context.gui`, it opens `LoginWindows` at `Enter`, gives each window its `Zones()`, and closes them at
      `Leave`. Without a host nothing is drawn, and the windows keep the original's boxes.
    - `DrawTheTexts` fills, shows and draws `entrada-textos` on Center.
    - `DrawTheWindows` does the same for each window in `m_ui.DrawOrder()`: fill, `Show`, `flushSprites`, `Draw`,
      `flushGui`. Each window is on `WindowCanvas()`, the credits on `CreditsCanvas()`. It leaves the batch as the
      deleted code left it.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_login.cpp`:
    - `EachLoginDocumentDrawsAsThePortedWindow`: for every login case of `quads.txt` at both sizes, each document's
      `GuiDrawList` vertices (positions, uvs, colours, art file, blend) equal the recording.
    - `TheDocumentsZonesAreTheOriginalBoxes`: in each recorded state, `Zones()` give the rectangles of `LayoutLogin`,
      `LayoutServerList` (1, 3 and 12 servers), `LayoutMenuBar`, `LayoutCredits`, `LayoutEscapeWindow` (6 and 10
      lines) and `NoticeControls`. This holds at 1024 × 768 and 1920 × 1080, after `Resize` to 1600 × 900, and at an
      interface size of 150 %.
    - `ASkinWithoutAZoneKeepsTheOriginalBox`.
    - `ThePasswordNeverReachesTheDocument`: after typing it, no variable of the model "login" and no attribute of
      `entrada.rml`'s elements holds it.
  - `test_front_end_scenes.cpp`, with the documents:
    - `ThePressesDoWhatTheyDid`: `login-presses.txt`, edge presses included.
    - `AMovedButtonMovesItsClick`: with the skin `movida`, OK is drawn 40 area pixels right. A press there submits;
      one at the old place does nothing.
    - `TheNextPortedPieceGetsTheSameState`: after the texts stage and the windows stage, the batch equals
      `handoff.txt`.
    - `TheWindowsAreDrawnInTheirOrder`: with a notice over the account window, the GUI list's windows come in
      `NewUi::DrawOrder`, under the options panel.
    - `AScreenChangedAtTheLoginKeepsTheWindowsInPlace`: after the options' Aceptar from 1024 × 768 to 1920 × 1080, the
      next frame's quads and zones are the 1920 × 1080 recording's.
    - `AWindowOpenedWithoutADrawUsesItsOriginalBox`: the account window opened during a held GameServer connect takes
      a click on its field before any draw and focuses it, as today.
  - `test_frame_parity.cpp`: `TheLoginMatchesAcrossBackends`. A login frame with the list, the account window and a
    notice on OpenGL and SDL GPU stays within the file's GUI tolerance.
  - The contracts test: the sections `login`, `servers`, `loginBar`, `credits`, `menu`, `notice`, `loginTexts`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents, `FrontEndWindow`, `FrontEndFields` and `LoginWindows`.** Take the technique from the
  copy's `front-end.rml` and `MuImage`'s `ui-image`, but with views' fields, kinds and zones instead of recorded
  pieces.
- [ ] **Step 4: Wire the scene, delete `LoginDrawing`**, and move the listed tests' quad checks onto the data.
- [ ] **Step 5: Run the new tests and the `gui`, `ui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass. In the goldens only `draw` differs (call 7).
- [ ] **Step 6: Capture and measure.**
  - Captures: with the copy's capture scripts (`TYPED`, `AFTER`) and the world in black, capture Task 3's head and
    this head at 1024 × 768 and 1920 × 1080. Capture the list with a group, the account window typed, the menu, the
    credits and a notice. Every pair differs by 0 pixels.
  - The audit mode shows only the message area and the cursor ported.
  - The real client against the fake server: log in, cancel, the credits, Esc.
  - `--stats` on OpenGL and SDL GPU (lavapipe), before and after, goes in the PR body.
- [ ] **Step 7: Docs, checks and commit.**
  - The README gets the seven documents, their zones, the units and the kinds.
  - ADR 0036 gets one line: the front end in area pixels.
  - `feat(client): season1's documents draw the login (front end Task 4)`.

### Task 5: The selection's windows fill views and take their places from zones (no visible change)

**Files:**
- Create: `Client/src/game/FrontEnd/SelectionViews.h`, `SelectionDrawing.h`, `.cpp`
- Modify: `Client/src/game/FrontEnd/SelectionBar.*`, `CreateCharacterWindow.*`, `CharacterBalloons.*`, `CreatePreview.*`
- Modify: `Client/src/game/Scenes/CharacterSelectScene.h`, `.cpp` (`DrawTheWindows`, `DrawTheBalloons`,
  `DrawTheCreateWindow`, `WaitForTheList`)
- Test: `Client/tests/scenes/test_selection_views.cpp` (new), `test_front_end_scenes.cpp`. These stay unchanged and
  green: `Client/tests/ui/test_selection_bar.cpp`, `test_create_character_window.cpp`, `test_character_balloons.cpp`,
  `Client/tests/scenes/test_character_select_scene.cpp`, `test_create_preview.cpp`.

**Interfaces:**
- Consumes: Task 3's `ButtonView`, `WindowZones`, `NoticeView`, `EscapeView` and `LoginDrawing`'s notice and Esc
  drawing.
- Produces:

```cpp
namespace Client::FrontEnd
{
struct SelectionBarView
{
    std::int32_t left = 0, top = 0, width = 0;              // LayoutSelectionBar's bar: the anchor
    Ui::ButtonView create, menu, connect, remove;
    std::string serverNotice, rightText;                    // +0x511 and 1710
    bool blocked = false; std::array<std::string, 2> blockedLines; // 436 and 437, placed in the design
};
struct CreateAttribute { std::string value, label; };
struct CreateView
{
    std::int32_t left = 0, top = 0, attributesHeight = 0;   // LayoutCreateWindow's box; 80, or 96 for the Dark Lord
    std::array<Ui::ButtonView, CreatableClassCount> classes; Ui::ButtonView ok, cancel;
    std::vector<CreateAttribute> attributes; std::vector<std::string> description;
    std::string name; std::int32_t nameColumns = 0;         // DesignX of the name's measured width: the caret
};
enum class BalloonNameKind : std::uint8_t { Ctl01, Ctl12, Ctl04, Ctl08Or20, Plain }; // 0x63cc60's tests, in order
struct BalloonView
{
    bool shown = false;
    std::int32_t boxLeft = 0, boxTop = 0;                   // where the last draw left the box (0, 0 at first)
    std::int32_t left = 0, top = 0;                         // the new place, from the projection
    std::string name; BalloonNameKind nameKind{}; std::string guild, classAndLevel;
    bool extraLines = false; std::array<std::string, 3> extra; // 1241 to 1243 with CtlCode & 0x80
};
struct BalloonsView { std::array<BalloonView, BalloonCount> balloons; };
} // namespace Client::FrontEnd
```

  - The fills:
    - `SelectionBarView SelectionBar::View(std::string_view serverNotice, Core::PixelSize screen) const`
    - `CreateView CreateCharacterWindow::View(Render::Frame::ITextDrawer& text, Core::PixelSize screen) const`
    - `Core::Expected<BalloonsView, std::string> CharacterBalloons::View(std::span<const std::optional<BalloonHead>,
      BalloonCount> heads, Core::PixelSize screen)`: it moves each image as its draw does, and fails where the draw
      fails.
  - Their zones:
    - `SelectionBar`: `bar` (its `Bounds`, which stops the pick), `create`, `menu`, `connect`, `delete`.
    - `CreateCharacterWindow`: `class` (0 to 4), `ok`, `cancel`, `vista`.
  - `PreviewViewport(const Ui::Rect& view, Core::PixelSize screen)` takes the preview's box: its corner and its size,
    410 × 335 from `LayoutCreateWindow`'s corner by default. The scene passes `ZoneOr(…, "vista", …)`.
  - `SelectionDrawing.h` (deleted in Task 6): `DrawSelectionBar`, `DrawCreateBase`, `DrawCreateWindow`,
    `DrawBalloons`, today's quads from the views.
- [ ] **Step 1: Write the failing tests** (`test_selection_views.cpp`).
  - `TheViewsHoldWhatTheWindowsDraw`: in the recorded states.
  - `TheSplitDrawsTheSameSelection`: every selection state of `quads.txt` at both sizes, its batch and its `rand()`
    count.
  - `TextsComeComposedInUtf8`: a name and a guild rank in Windows-1252.
  - `AGuildRankSpillsAsToday`: a guild rank longer than 16 bytes shows the spilled class line as today (Q-C1503).
  - `TheBalloonsBoxIsWhereTheLastDrawLeftIt`: on the first frame the box is at 0, 0 and the texts at the projected
    place; on the next, both are at the new place.
  - `TheDefaultPreviewIsTheOriginals`: for each class, the viewport equals `preview.txt`.
  - `TheCaretFollowsTheName`: `nameColumns` for an empty name, "a" and a 10-letter name.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the views, the fills, the zones and `SelectionDrawing`. Nothing sets the zones yet.
- [ ] **Step 4: Run the new tests, `test_front_end_scenes` and the `ui`, `scenes` and `characterization` suites.**
  All pass with Task 2's data.
- [ ] **Step 5: Checks and commit.** `refactor(client): the selection's windows fill views and read their zones (front
  end Task 5)`.

### Task 6: season1's selection documents; the ported drawing goes

**Files:**
- Create: `Client/assets/Interface/skins/season1/seleccion.rml`, `crear-fondo.rml`, `crear.rml`,
  `globos-seleccion.rml`, `seleccion.rcss`
- Create: `Client/src/game/Gui/SelectionWindows.h`, `.cpp`; modify `FrontEndFields.*`, `Contracts.cpp`,
  `contracts.md`
- Create: `Client/src/game/Scenes/CharacterSelectSceneGui.cpp`; modify `CharacterSelectScene.h`, `.cpp`
- Delete: `Client/src/game/FrontEnd/SelectionDrawing.h`, `.cpp`, and what the deletion leaves unused in
  `game/Ui/Widget.*` (`DarkenTheWholeScreen`, `PixelImage`, if nothing else calls them)
- Create: `Client/tests/gui/data/skins/movida/crear.rml` (the preview 30 area pixels right)
- Modify: `Client/tests/ui/test_selection_bar.cpp`, `test_create_character_window.cpp`, `test_character_balloons.cpp`,
  `Client/tests/scenes/test_character_select_scene.cpp` (quad checks onto the data),
  `LoginToLorencia.tsv` (`draw` only), the README, ADR 0036
- Test: `Client/tests/gui/test_season1_selection.cpp` (new), `test_front_end_scenes.cpp`, `test_frame_parity.cpp`,
  `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Tasks 1 to 5.
- Produces:
  - `GameGui::SelectionWindows`: `bar` (seleccion, "selection"), `createBase` (crear-fondo, "createBase"), `create`
    (crear, "create"), `balloons` (globos-seleccion, "balloons"), `menu` and `notice` as `LoginWindows`' (call 4). All
    are AreaPixels. The balloons lie on `Grown(Projected)`, the rest on `WindowCanvas()`.
  - The scene's draw:
    - `DrawTheWindows` draws `balloons` first, then each window in `DrawOrder`.
    - The create window draws `createBase`, flushes the GUI, runs the preview's 3D pass in the viewport of its zone
      `vista`, flushes the models, then draws `create`.
    - `WaitForTheList` draws `notice` alone.
- [ ] **Step 1: Write the failing tests.**
  - `test_season1_selection.cpp`:
    - `EachSelectionDocumentDrawsAsThePortedWindow`: every selection case at both sizes.
    - `TheDocumentsZonesAreTheOriginalBoxes`: `LayoutSelectionBar` and `LayoutCreateWindow` (Dark Lord included), and
      `vista` at the box's corner, 410 × 335. It holds at both sizes, after `Resize` and at 150 %.
  - `test_front_end_scenes.cpp`:
    - `ThePressesDoWhatTheyDid`: `selection-presses.txt`, edge presses included.
    - `ThePickStopsAtTheBarsZone`: a press one area pixel inside the bar's zone over a character picks nothing; one
      pixel above picks it.
    - `AMovedPreviewMovesItsThreeD`: with the skin `movida`, the preview's viewport moves 30 area pixels right (× the
      magnification on screen) and the window's art with it.
    - `TheNextPortedPieceGetsTheSameState`: after the base (before the preview's pass), after the windows, and before
      the cursor.
    - `TheNoticeBeforeTheListDraws`: the notice alone before F3 00, as recorded.
  - `test_frame_parity.cpp`: `TheSelectionMatchesAcrossBackends`, with the bar, the balloons and the create window.
  - The contracts test: the sections `selection`, `createBase`, `create`, `balloons`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents and `SelectionWindows`; wire the scene; delete `SelectionDrawing`**, and move the
  listed tests' quad checks onto the data.
- [ ] **Step 4: Run the new tests and the `gui`, `ui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass; in the goldens only `draw` differs.
- [ ] **Step 5: Capture and measure** as Task 4, with `PHASE=selection`: the screen with a balloon, the create window
  of each class, its notice, the menu. Every pair differs by 0 pixels; only the preview's 3D animation may differ
  between runs, as in the copy. Then the audit mode, the real client (create, delete, enter, another server) and
  `--stats`.
- [ ] **Step 6: Docs, checks and commit.** The README gets the four documents and `vista`. Commit
  `feat(client): season1's documents draw the selection (front end Task 6)`.

### Task 7: The loading screens fill views (no visible change)

**Files:**
- Modify: `Client/src/game/Scenes/LoadingScene.h`, `.cpp`, `WorldLoadingScene.h`, `.cpp`
- Create: `Client/src/game/Scenes/LoadingViews.h`, `LoadingDrawing.h`, `.cpp` (the drawing deleted in Task 8)
- Test: `Client/tests/scenes/test_loading_views.cpp` (new); `test_loading_scene.cpp`, `test_world_loading_scene.cpp`
  unchanged and green

**Interfaces:**
- Produces:
  - `struct LoadingView { float scaleX = 1.0f, scaleY = 1.0f; std::int32_t barWidth = 0; };`, where `barWidth` is
    656 · actual / 10 in unsigned arithmetic, as `Render` computes it.
  - `struct WorldLoadingView { float scaleX = 1.0f, scaleY = 1.0f; };`.
  - Both scales are `Render::DesignScale(side, 800 or 600)`, exact.
  - `LoadingView LoadingScene::View(Core::PixelSize screen) const` and `WorldLoadingView WorldLoadingScene::View(…)
    const`. `LoadingDrawing` draws today's images from them.
- [ ] **Step 1: Write the failing tests.**
  - `TheSplitDrawsTheSameLoading`: progress 0, 5 and 10 and the world loading at both sizes equal `quads.txt`.
  - `TheBarWidthFollowsTheAdvance`: 0, 65, 328 and 656.
- [ ] **Step 2: Run them and watch them fail.** **Step 3: Implement.** **Step 4: Run them and the `scenes` suite.**
- [ ] **Step 5: Checks and commit.** `refactor(client): the loading screens fill views (front end Task 7)`.

### Task 8: season1's loading documents; the ported drawing goes

**Files:**
- Create: `Client/assets/Interface/skins/season1/cargando.rml`, `cargando-mundo.rml`, `cargando.rcss`
- Modify: `FrontEndFields.*`, `Contracts.cpp`, `contracts.md`, `LoadingScene.*`, `WorldLoadingScene.*`
- Delete: `Client/src/game/Scenes/LoadingDrawing.h`, `.cpp`
- Modify: `test_loading_scene.cpp`, `test_world_loading_scene.cpp` (quad checks onto the data), the README, ADR 0036
- Test: `Client/tests/gui/test_season1_loading.cpp` (new), `test_frame_parity.cpp`, `test_skin_files.cpp`, the
  contracts test

**Interfaces:**
- Produces: the scenes open `FrontEndWindow<LoadingView>` (cargando, "loading") and `FrontEndWindow<WorldLoadingView>`
  (cargando-mundo, "worldLoading") at `Enter` and close them at `Leave`. Both are in Reference units on Center, and
  season1's images are the `ui-image` shape in the 800 × 600 design (`scale` from the view). `Render` shows and draws
  them between two flushes. The host exists before the loading scene enters (`Main/SceneRuns.cpp` creates it before
  the client starts).
- [ ] **Step 1: Write the failing tests.**
  - `EachLoadingDocumentDrawsAsThePortedScreen`: every loading case at both sizes.
  - `TheNextPortedPieceGetsTheSameState`: the batch after the loading's draw.
  - `TheLoadingMatchesAcrossBackends`.
  - The contracts' `loading` and `worldLoading`.
- [ ] **Step 2: Run them and watch them fail.** **Step 3: Write the documents and wire the scenes; delete
  `LoadingDrawing`.** **Step 4: Run the new tests and the `gui`, `scenes`, `render_parity` and `characterization`
  suites.**
- [ ] **Step 5: Capture** the loading at progress 5 and the world loading at both sizes: 0 pixels. The audit mode shows
  nothing ported.
- [ ] **Step 6: Docs, checks and commit.**
  - The README gets the two documents. ADR 0036 gets one line: family 9 done.
  - `feat(client): season1's documents draw the loading screens (front end Task 8)`.

---

After this plan the front end has no ported drawing but the message area (the chat family's) and the cursor (family
10). Lane B ends; lanes A and C go on (overview § Parallel lanes).
