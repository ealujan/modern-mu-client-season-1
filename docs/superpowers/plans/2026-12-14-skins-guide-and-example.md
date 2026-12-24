# The guide and the example skin (interface step 5) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Emanuel can change a window by editing a skin's `.rml`, `.rcss` and art, following a short Spanish guide, and
the example skin `ejemplo` shows a second look of the bottom bar, approved first as pictures, whose clicks and helps work
through the bar's zones while season1 stays as it is.

**Architecture:** `engine/Gui` learns two things the example needs. A window of the game drawn by several documents at
several points of the frame (the bar's four layers) opens as one set from one skin, and a set that passes every press to
the game refuses a document that would take the mouse. A skin also brings its own art (PNG, decoded by stb_image inside
`Engine`) and its own letters (`@font-face` beside its style sheet). `game/Gui`'s `BarWindows` opens the bar as such a
set. The example skin is two bar documents, a style sheet, its PNGs and a font, bound to the bar's model as step 4 left
it. The guide lives beside `contracts.md`.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), stb_image (vcpkg `stb`, header only, PNG only), GoogleTest,
CMake and Ninja; HTML, SVG and Playwright for the pictures.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ 3 Skins, § 5 How he edits a skin,
§ 6 Players do not touch it, § Order of work step 5, § Testing). Step 4 is
`docs/superpowers/plans/2026-12-14-season1-bar.md`; its call 1 leaves to this plan how a new skin replaces the bar's
four documents, and its last line whether a skin's bar may take input with `:hover`. Base: step 4's last task's branch.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **The bar is one set of four documents in every skin.** The names stay (`barra-fondo.rml`, `barra-medidores.rml`,
   `barra.rml`, `barra-frente.rml`). A skin that brings any of them brings the bar: the ones it lacks draw nothing. If
   one of its documents fails, all four come from season1, never half one skin and half the other. Rejected: one
   `barra.rml` for a new skin (the chat input, the 3D potions and the friends' icons are drawn between the layers, so
   one document at one point is over all of them or under all of them); a fallback per document as for other windows (a
   skin that changes only `barra.rml` would get season1's back, meters and front mixed with it). A document of an
   earlier layer shows the fields filled after its point with last frame's values, so the guide puts what changes in
   `barra-frente.rml`.
2. **No `:hover` in the bar.** Its documents still take no input, now checked: in a set that passes every press, a
   document with an element whose computed `pointer-events` is not `none` is a contract error and the set falls back.
   A document that takes the mouse keeps the press from the game, and `:hover` needs the mouse. A skin shows a hovered
   button with its help field (`data-class-encima="partyHelpShown"`).
3. **The example `ejemplo` redesigns the bar only**, in two documents: `barra-fondo.rml` (under the potions) and
   `barra-frente.rml` (over them, after every fill of the frame). The options panel and the screen question come from
   season1, which shows the fallback. It uses the bar's model and zones as step 4 left them: `contracts.md` does not
   change. It draws with RmlUi's common elements, its own PNGs and letters; the one season1 element it uses is `mu-img
   cell=` for the skill icons, which are the game's atlases.
4. **What stays at season1's places in the example:** the quick slots (the game draws the 3D potions there), the
   friends button (its help and the friends' and letters' icons are still ported) with the guild button beside it, the
   skill button and the skill list's cells (the game places their tooltips), and the band from y 432 to 480 (a press
   above it walks). The rest moves: life and mana become bars, the experience a line, the AG a bar, the other buttons a
   row of icons.
5. **A skin's own art is PNG, decoded by stb_image** (vcpkg `stb`), PNG only, compiled static in one file of `Engine`:
   no new binary and no second zlib beside Crashpad's. It is premultiplied and sampled Linear and clamped. ADR 0038.
6. **Letters with `@font-face` beside the style sheet.** `src: "letra.ttf"` names a file of the skin's folder, as
   RmlUi's documentation says. RmlUi 6.3 passes `src` to the file interface as written (`ParseFontFaceBlock`), so the
   file interface reads a path without a folder from the folder of the document being loaded or restyled. A copied skin
   then needs no edit. The example's letters are LatoLatin Regular and Bold (SIL OFL 1.1), the faces RmlUi 6.3's
   samples ship (`Samples/assets`, with their `LICENSE.txt`).
7. **The guide is `Client/assets/Interface/README.md`**, in Spanish, beside `contracts.md` and `skins/`: GitHub and
   an editor show it when the folder opens, and the build embeds no `.md`.
8. **The skins test opens every window as the game opens it** (the bar as one set), from the folder and from an
   executable that carries the example, and fails on a document no window opens and on a file read outside the skin's
   folder, season1's and `Data/`.

## Global Constraints

- season1 does not change: "A failure even if it runs: a season1 window one pixel off the ported one". Step 4's tests
  stay green and its captures stay at 0 pixels of difference.
- "One behavior: whichever skin draws a window, the same click sends the same packet at the same point of the step."
- "A skin may bring **only some windows**; the others come from season1." "A document with an error goes to the log
  and the window falls back to season1, so the game never breaks."
- "A new skin may use RmlUi's common elements: images, boxes, smooth letters of any size, transitions." "A new skin
  brings its PNGs in its folder."
- "a new skin's `dp` is the same canvas magnification. So the interface size preference applies to every skin, season1
  included."
- "The shipped build carries its skins **inside the executable**"; "No interface file in the install; no reload, no
  debugger, no option to read another folder." `MU_SKIN` stays `season1` by default: the example is a demonstration and
  the game ships one interface.
- RmlUi and stb_image are private to `Engine`: only `engine/Gui` includes RmlUi, only
  `engine/Data/Textures/PngImage.cpp` includes `stb_image.h`. `python3 -I Client/tools/architecture/check_layers.py
  --src Client/src --modules Client/modules.tsv --map Client/docs/research/coverage/module-map.tsv` reports 0
  violations.
- MuMain has no license: its behavior only, never its code, RCSS or art; the example's art is drawn for it. Look up RmlUi
  and stb_image with Context7.
- Text for Emanuel (the guide, the pictures' labels, the example's README) is Spanish, short and simple, with the repo's
  `vos`; code, comments, plans and commit messages are English.
- CI's Debug build is `-Werror`: run `/tmp/gui-kit/werror-full.py` and `clang-tidy-18 -p /tmp/build-main -quiet
  -checks='-*,misc-include-cleaner'` on every changed `.cpp` and `.h` (tests' headers too), `/tmp/gui-kit/checks.sh`
  (functions of at most 60 lines) and `clang-format-18 -i`. `git diff --cached | grep -c local-stub` prints 0.
- One PR per task (Task 1 has none), each on the previous task's branch; commits end with the session's two trailer
  lines.

## Review Focus

1. **A document broken while he plays** (he saves `barra-frente.rml` with a missing `>`): the whole bar is season1's
   within a second, the log names the file and the reason, and the save that mends it brings his bar back. Task 2's
   `ABrokenMemberTakesTheWholeSetToSeason1` and `MendingAMemberBringsTheSetBack`.
2. **A bar document that would take the mouse** (`pointer-events: auto`, which `:hover` needs, in the `.rml` or added
   to the `.rcss` while running): presses still reach the game and the log says why the set fell back. Task 2's
   `AMemberThatTakesTheMouseIsRefused` and `AStyleThatLetsTheMouseInTakesTheSetToSeason1`.
3. **His copy of the example built for players** (`ejemplo` copied to `mia`, `MU_SKIN=mia`): nothing it reads lies
   outside its folder, season1's and `Data/`, so its art and letters are inside the executable. Task 4's
   `ASkinReadsOnlyItsFolderSeason1AndData` and the skins test's run from the executable.
4. **The bar's edge values in the example** (life maximum 0, so `lifeMissing` is NaN; AG 0; counts of 255; a 25-skill
   list with the raven; every help in turn): no RmlUi warning, and nothing drawn outside the band but the list and the
   helps. Task 4's `TheExampleTakesEdgeValuesWithoutWarnings`.
5. **The interface size or the screen changed while playing** (75 and 150 %, 1600 × 900 after Aceptar): the example's
   zones follow the canvas the same frame and its letters are rasterized again at the new size, not stretched. Task 4's
   `ExampleZonesFollowAResize` and Task 3's `ASkinsLettersFollowTheScale`.

## Files

| Where | What |
| --- | --- |
| `engine/Gui/GuiHost.*`, `GuiFileInterface.*`, `GuiTextures.*` | sets, input that passes, a skin's PNGs and the font path beside the sheet |
| `engine/Data/Textures/PngImage.*` (new) | `DecodePng` over stb_image |
| `vcpkg.json`, `Client/CMakeLists.txt`, `docs/adr/0038-skin-art-png.md` (new) | the `stb` port, private to `Engine` |
| `game/Gui/BarWindows.*` | the bar as one set that passes every press |
| `Client/assets/Interface/skins/ejemplo/` (new) | `barra-fondo.rml`, `barra-frente.rml`, `barra.rcss`, PNGs, `letra.ttf`, `letra-negrita.ttf`, `LICENSE.txt`, `README.md` |
| `Client/assets/Interface/README.md` (new) | the guide "Cómo cambiar una ventana" |
| `Client/tests/gui/test_skins.cpp` (new, from `test_season1_options.cpp`), `test_example_bar.cpp` (new), `test_skin_files.cpp`, `test_gui_dev_tools.cpp`, `test_gui_textures.cpp`, `test_gui_host.cpp`, `test_season1_bar.cpp` | the tests |
| `Client/tests/data/test_png_image.cpp`, `Client/tests/data/png/` (new) | the decoder's tests and files |
| `Client/tests/gui/data/skins/{season1,parcial,rota,toma,propia}/` | test skins for sets, art and letters |
| `Client/tests/support/ExampleBarZones.*` (new), `BarDocuments.h`, `BarScenes.h` | the example's places as test data, a skin for the bar's scenes |

---

### Task 1: Pictures first: the example skin's mockups

**Files:** none in the repository. The mockup's HTML, its SVG icons and the PNGs go to `/tmp/gui-kit/ejemplo-maqueta/`
for Task 4 and for the controller.

**Interfaces:**
- Consumes: `Client/assets/Interface/contracts.md` (the bar's fields and zones), season1's `barra*.rml`, Task 4's table
  of places (the proposal these pictures draw).
- Produces: five PNGs for Emanuel and, if he moves a place, Task 4's table changed to match (a commit to this plan).
  **Gate:** Task 4 starts after he approves the pictures.

- [ ] **Step 1: Choose the look** with the `frontend-design` skill: a dark panel across the band, MU's gold as the
  accent, LatoLatin for every text, round icons for the buttons. Every place comes from Task 4's table.
- [ ] **Step 2: Draw it as HTML at the screen's pixels.** One reference unit is 2 px at 1920 × 1080 and 100 %
  (the Hud canvas ceiling; 1.5 at 75 %, 2.25 at 150 %) and 1.6 px at 1024 × 768. The letters come from `@font-face` over the LatoLatin files Task 4 ships. The icons are SVG
  drawn for this skin, which Task 4 exports to its PNGs. The backdrop is a game capture of step 4's Task 8 with the
  season1 band covered (a new capture with the copy's scripts if Task 8 has not run).
- [ ] **Step 3: Render the five pictures with Playwright** (node from `/opt/node-tools`, Chrome), on a page of (17, 18,
  20) with short Spanish labels:

| File | What it shows |
| --- | --- |
| `ejemplo-1-pantalla.png` | the whole screen at 1920 × 1080, 100 %, each piece labeled: Vida, Maná, Experiencia, AG, Habilidad, Pociones, Grupo, Personaje, Inventario, Comandos, Clan, Amigos |
| `ejemplo-2-detalle.png` | the band at 2×: Maná's help shown ("Maná: 50 / 100"), the list open with 25 skills (one tinted, one chosen) and the raven's four orders |
| `ejemplo-3-season1-y-ejemplo.png` | season1's bar over the example's, the same state, 1:1, titled "La misma barra, otra piel" |
| `ejemplo-4-tamanos.png` | 75, 100 and 150 % at 1920 × 1080, and 100 % at 1024 × 768 |
| `ejemplo-5-lo-que-no-se-mueve.png` | the band with call 4's places outlined in gold and the line "Quedan en su lugar: el juego todavía dibuja ahí las pociones, los íconos de amigos y los carteles de las habilidades." |

- [ ] **Step 4: Check them.** A debug render with Task 4's zone rectangles over each picture (not sent) shows each
  piece inside its zone. No label or text is cut, and every text is Spanish.
- [ ] **Step 5: Hand the PNGs to the controller** for Emanuel. Wait for his answer before Task 4.

### Task 2: The bar is one set of windows that passes every press

**Files:**
- Modify: `Client/src/engine/Gui/GuiHost.h`, `.cpp` (`GuiDevTools` needs no change: its reopen and its restyle's
  error go through the host)
- Modify: `Client/src/game/Gui/BarWindows.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/season1/capa-1.rml`, `capa-2.rml`, `capa-3.rml`; `parcial/capa-2.rml`;
  `rota/capa-1.rml` (a syntax error), `rota/capa-2.rml`; `toma/capa-2.rml`; a `capas.rcss` in each of the four
- Test: `Client/tests/gui/test_skin_files.cpp`, `test_gui_dev_tools.cpp`, `test_season1_bar.cpp`

**Interfaces:**
- Produces, in `GuiHost.h`:

```cpp
// Whether a window's documents may take the mouse and the keys, or every event passes to the game, which asks their
// zones where it compares the mouse with a rectangle (InZone).
enum class GuiInput : std::uint8_t
{
    Takes,
    Passes,
};

// Windows that draw one window of the game at several points of the frame (the bar's four layers), from one skin:
// the skin's when it brings any of them, each it lacks open and empty (it draws nothing and names no zone); season1's
// when it brings none, or when one of the skin's does not load (logged). In `windows`' order, each on top as Open's.
// With Passes, a document with an element whose computed pointer-events is not none does not load.
[[nodiscard]] Core::Expected<std::vector<WindowId>, std::string> OpenSet(std::span<const std::string_view> windows,
                                                                          GuiModel& model, GuiInput input);
```

  - An empty member is `<rml><body style="pointer-events: none"></body></rml>` from memory, bound to the model.
  - The Passes check runs after a member's first update in `Load` (computed values exist only then) and after
    `ReloadStyle`. A hit is an RmlUi warning naming the element and `pointer-events`: `Load` refuses the document, and
    `ReloadStyle` returns it as its error, so `GuiDevTools` reopens the set.
  - `Reopen(member)` reopens every member of its set by the same rule, under the same ids and canvases.
  - Each member keeps the files its skin's document read, also when the set fell back, so the save that mends it
    reopens the set. A member's `GuiWindowFiles::fellBack` is true when its set is season1's while the skin brings one
    of the set.
  - `Open(window, model)` is unchanged: input Takes, fallback per document.
- `BarWindows::Open(GuiHost&)` opens `BarDocuments` with `OpenSet(…, GuiInput::Passes)`. Its other members do not
  change.
- The test skins: model `capas` with the zone `capa`. Each document has a 10 × 10 dp box and the zone over it.
  season1's three are at (10, 10), (30, 10) and (50, 10). `parcial`'s and `rota`'s `capa-2` are at (30, 40). `toma`'s
  `capa-2` has a div with `pointer-events: auto`.

- [ ] **Step 1: Write the failing tests.**
  - `test_skin_files.cpp`, `SkinSetTest` (opens `capa-1..3` on the 640 × 480 Center canvas):
    - `ASetTheSkinLacksIsSeason1s` (skin `vacia`): each window draws one command, and `InZone("capa")` is true at
      (15, 15), (35, 15) and (55, 15) in its own window. No `fellBack`.
    - `ASkinThatBringsPartOfASetLeavesTheRestEmpty` (`parcial`): `capa-1` and `capa-3` draw no command and no point is
      in their zones. `capa-2` is in its zone at (35, 45) and not at (35, 15). No Warning line.
    - `ABrokenMemberTakesTheWholeSetToSeason1` (`rota`): the three are season1's (`capa-2`'s zone at (35, 15)). One
      Warning names `skins/rota/capa-1.rml`, and `fellBack` is true for the three.
    - `AMemberThatTakesTheMouseIsRefused` (`toma`): season1's set; one Warning names `skins/toma/capa-2.rml` and
      `pointer-events`.
    - `APassingSetTakesNoInput`: over season1's `capa-1` box, `MouseButton` returns false while `InZone` is true.
    - `ReopeningAMemberReopensTheSet`: in a temporary copy of `rota`, `capa-1` mended, then `Reopen` of `capa-3`'s
      id: `capa-1` and `capa-2` are `rota`'s, `capa-3` is empty, and the ids are the same.
  - `test_gui_dev_tools.cpp`:
    - `MendingAMemberBringsTheSetBack`: the broken file mended, then one second, then `Poll`: the skin's set.
    - `AStyleThatLetsTheMouseInTakesTheSetToSeason1`: in a temporary copy of `parcial`, its `capas.rcss` gains
      `div { pointer-events: auto; }`; after `Poll`, season1's set and a log line naming `pointer-events`.
  - `test_season1_bar.cpp`: `ASkinsBarIsOneSet`. A temporary folder holds a copy of the real `skins/season1/` and a
    `skins/parcial/barra-frente.rml` whose zone `skill` is at 0, 0, 10 × 10 dp. `BarWindows::Open` with skin
    `parcial`: `InZone("skill")` is true at (5, 5); `InZone("life")` is false at season1's life place; `Draw(Fondo)`
    writes no command.
- [ ] **Step 2: Run them and watch them fail** (`--gtest_filter` on each name).
- [ ] **Step 3: Implement** `OpenSet`, the set's reopen and the Passes check in `GuiHost`, and switch
  `BarWindows::Open`. Update the comments of `BarWindows.h` ("season1's where it lacks one" becomes the set's rule).
- [ ] **Step 4: Run the new tests, then the `gui` and `scenes` suites.** All pass, step 4's bar tests
  (`EachLayerDrawsAsThePortedBar`, `ZonesAreTheOriginalRectangles`, `ThePressesDoWhatTheyDid`) included.
- [ ] **Step 5: Checks and commit.** `feat(client): the bar opens as one set from one skin (skins Task 2)`.

### Task 3: A skin's own art (PNG) and letters

**Files:**
- Modify: `vcpkg.json` (`"stb"`), `Client/CMakeLists.txt` (`find_path(STB_INCLUDE_DIR stb_image.h PATH_SUFFIXES stb
  REQUIRED)`, `SYSTEM PRIVATE` include on `Engine`; vcpkg puts the header at `include/`, Ubuntu's `libstb-dev` at
  `include/stb/`)
- Create: `Client/src/engine/Data/Textures/PngImage.h`, `.cpp`; `docs/adr/0038-skin-art-png.md`
- Modify: `Client/src/engine/Gui/GuiTextures.h`, `.cpp`, `GuiFileInterface.h`, `.cpp`, `GuiHost.cpp` (services to the
  textures, the document's folder to the file interface, the skin's art in `OpenFiles`)
- Create: `Client/tests/data/test_png_image.cpp`, `Client/tests/data/png/*.png`;
  `Client/tests/gui/data/skins/propia/propia.rml`, `propia.rcss`, `cuadro.png`, `letra.ttf` (LatoLatin-Regular),
  `LICENSE.txt`
- Test: `Client/tests/gui/test_gui_textures.cpp`, `test_gui_host.cpp`, `test_gui_dev_tools.cpp`

**Interfaces:**
- Produces:
  - `[[nodiscard]] ENGINE_API Core::Expected<Texture, std::string> Data::Textures::DecodePng(std::span<const std::byte>
    bytes);`: RGBA, rows from the top, `textureWidth` and `textureHeight` equal to the image's (no power-of-2 buffer:
    it is not the original's art). A side over 4096 is an error, as is any file stb_image does not read
    (`stbi_failure_reason`). `PngImage.cpp` defines `STB_IMAGE_STATIC`, `STBI_ONLY_PNG`, `STBI_NO_STDIO` and
    `STB_IMAGE_IMPLEMENTATION` before the include and asks for 4 channels.
  - `GuiTextures(Render::ITextureStore& store, std::filesystem::path dataRoot, const ISkinFiles& skins, Core::Log&
    log);`. `Load("skins/<skin>/<file>.png")` (any case of `.png`) reads the file through the skin files, decodes it,
    premultiplies it, and samples it Linear and Clamp. Another extension under `skins/` is an Error line and no
    texture. `Stamp` of such a source is the skin files' stamp.
  - `GuiWindowFiles::art` lists the skin's art too, so `GuiDevTools` reloads a saved PNG as it reloads `Data/` art.
  - `void GuiFileInterface::SetDocumentFolder(std::string folder);`: a path without a `/` (`letra.ttf`) is read from
    `folder` (`skins/propia/`); empty for none. The host sets it around each `Load` and `ReloadStyle`.
- The test skin `propia`: `propia.rml` has `<img src="cuadro.png"/>` and `<p>Maná</p>`. `propia.rcss` has
  `@font-face { font-family: "Lato"; src: "letra.ttf"; }` and `p { font-family: Lato; font-size: 12dp; }`.
  `cuadro.png` is 4 × 1: opaque red, green at alpha 128, transparent, opaque white.

- [ ] **Step 1: Make the test PNGs** with a short Python script (stdlib `zlib` and `struct`, run with `-I`). The files
  are committed, not the script. `png/cuatro.png` is `cuadro.png`'s picture. The same picture is also saved as gray,
  gray with alpha, a palette with `tRNS`, 16-bit RGBA and interlaced, plus a truncated file and one whose header says
  8192 × 1.
- [ ] **Step 2: Write the failing tests.**
  - `test_png_image.cpp`:
    - `DecodesAPngAsRgbaFromTheTop`: `cuatro.png` is 4 × 1, `textureWidth` 4, `Rgba`, pixels
      `{255,0,0,255, 0,255,0,128, 0,0,0,0, 255,255,255,255}` (the transparent texel's color as the file has it).
    - `APngOfAnyKindLoadsAsRgba`: each variant decodes to the same pixels, the 16-bit one within 1.
    - `ABrokenPngIsAnError`: the truncated file, a JPEG and no bytes each give an error with text.
    - `ATooLargePngIsAnError`: the 8192 × 1 header.
  - `test_gui_textures.cpp`:
    - `ASkinsPngIsItsOwnArt`: size 4 × 1, the green texel premultiplied to (0, 128, 0, 128), Linear and Clamp in the
      fake store.
    - `ASkinsArtThatIsNotPngIsAnError`: `skins/propia/x.jpg` gives none and an Error line.
    - `TheStampOfASkinsArtIsItsFiles`. The existing `Data/` tests are unchanged.
  - `test_gui_host.cpp`:
    - `ASkinsImageDrawsItsArt`: `OpenDocument("skins/propia/propia.rml")` draws a command with that texture, and
      `OpenFiles().front().art` holds `skins/propia/cuadro.png`.
    - `ASkinsLettersLoadFromBesideItsStyleSheet`: no Warning line; the text's commands use a texture RmlUi generated;
      `skinFiles` holds `skins/propia/letra.ttf`.
    - `ASkinsLettersFollowTheScale`: "Maná"'s drawn height at an interface size of 150 % is 1.5 times its height at
      100 %, within 1 pixel. Each glyph quad's size in pixels equals its uv extent times its page's size, so the
      letters are drawn 1:1, not stretched.
  - `test_gui_dev_tools.cpp`: `SavingASkinsPngReloadsIt`: `cuadro.png` written again, one second, `Poll`: the next
    `Render` loads it again (the fake store counts a second load).
- [ ] **Step 3: Run them and watch them fail.**
- [ ] **Step 4: Implement** the decoder, the textures' skin sources, the document's folder and the art list. Look up
  stb_image's `stbi_load_from_memory` and RmlUi's `@font-face` with Context7.
- [ ] **Step 5: ADR 0038** (the next free number: check `docs/adr/`), "A skin's art is PNG, through stb_image". It
  amends ADR 0028 as 0036 did: one more outside library, header only, owned by `Engine`. Rejected:
  - libpng: a second static zlib beside Crashpad's.
  - lodepng: another port for the same job.
  - JPG and TGA only: JPG has no alpha, and the TGA reader is the original's, capped at 512 with a power-of-2 buffer.

  The CL1 plans rejected stb_image for the original's formats, whose bytes it does not promise. A skin's PNG has no
  original to match. Add the ADR to `docs/adr/README.md`.
- [ ] **Step 6: Run the new tests, then the `data` and `gui` suites.** All pass.
- [ ] **Step 7: Checks and commit.** `feat(client): a skin brings its own PNG art and letters (skins Task 3)`.

### Task 4: The example skin `ejemplo`

Starts after Task 1's gate.

**Files:**
- Create: `Client/assets/Interface/skins/ejemplo/barra-fondo.rml`, `barra-frente.rml`, `barra.rcss`, `grupo.png`,
  `personaje.png`, `inventario.png`, `comandos.png` (and any other art the approved pictures need), `letra.ttf`
  (LatoLatin-Regular), `letra-negrita.ttf` (LatoLatin-Bold), `LICENSE.txt` (RmlUi's samples' font license), `README.md`
  (three Spanish lines: what it is, copy it, the guide)
- Create: `Client/tests/gui/test_skins.cpp` (the skins test, `Season1SkinsAtEachSize`, moved from
  `test_season1_options.cpp`; the helpers both files use move to `Client/tests/gui/support/SkinWindows.h`),
  `Client/tests/gui/test_example_bar.cpp`, `Client/tests/support/ExampleBarZones.h`, `.cpp`
- Modify: `Client/tests/gui/CMakeLists.txt` (`mu_embed_skins(test_skins <the real skins folder> ejemplo)`),
  `Client/tests/support/BarDocuments.h` (a skin, season1 by default), `BarScenes.h` (the same),
  `Client/tests/scenes/test_bar_scenes.cpp`
- Test: the files above

**Interfaces:**
- Consumes: Task 2's `OpenSet` through `BarWindows::Open`; Task 3's PNGs and `@font-face`.
- Produces: `std::vector<OriginalBarZone> Tests::ExampleBarZones(const Hud::BarView& view);`, the example's places
  for the tests, in `OriginalBarZones`' shape. The kept zones are copied from `OriginalBarZones(view)` by name.
- The places (reference units on the Hud canvas; left, top, right, bottom; half-open). This is the proposal Task 1
  draws, changed first if Emanuel moves something:

| Zone | Place in `ejemplo` | What is there |
| --- | --- | --- |
| `experience` | 8, 432, 572, 441 | a line 3 units tall at y 435 |
| `life` | 8, 443, 200, 455 | a bar with "Vida 30 / 100" |
| `mana` | 8, 459, 200, 471 | a bar with "Maná 50 / 100" |
| `quickSlot` (0 to 2) | 208 + 31 × index, 452, +20, 472 | season1's: frames under the game's potions, their counts over them |
| `skill` | 304, 444, 336, 480 | season1's: the skill's icon, its delay from the bottom, its number |
| `ag` | 344, 459, 464, 471 | a bar with "AG 20 / 36"; the position (`cellX`, `cellY`) above it at 344, 443 |
| `party`, `character`, `inventory` | 474 / 500 / 526, 447, +22, 469 | round icons, a gold ring while their window is open |
| `commands`, `commandsHelp` | 552, 447, 574, 469 | a round icon (season1 had it on the left) |
| `friends` | 582, 435, 634, 453 | season1's: a button "Amigos" |
| `guild` | 582, 459, 634, 477 | season1's: a button "Clan" |
| `skillList` (slot), `ravenOrder` (0 to 3) | season1's rules (step 4's table) | its cells restyled |

- `barra-fondo.rml` draws the panel, the slot frames and the buttons' resting art; `barra-frente.rml` everything that
  changes and every zone. Helps sit above their piece, bottom at y 430, inside the screen. The bodies are 640 × 480 dp
  with `pointer-events: none`. Hovered buttons use the help fields (call 2). Every expression with a fraction guards a
  maximum of 0 (`lifeMaximum > 0 ? … : 0`), so NaN never reaches a style.
- The PNGs are exported from Task 1's SVG icons at 4 px a dp (sharp up to 150 % at 1080p).

- [ ] **Step 1: Move the skins test** to `test_skins.cpp` unchanged and run it: green. Commit nothing yet.
- [ ] **Step 2: Write the failing tests.**
  - `test_skins.cpp`:
    - `EveryWindowOfEverySkinOpensAsTheGameOpensIt`, at interface sizes 75, 100 and 150, from the folder and from the
      test's executable (`EmbeddedSkinFiles` of `mu_embed_skins`). For each skin the folder has, `opciones` and `mantener`
      open with `Open` and the bar with `BarWindows::Open`. After `Update` and `Render` on the Hud canvas: no Warning
      or Error line in the log, no window `fellBack`, and every action a document calls is its model's (the check that
      moved).
    - `EveryDocumentIsAWindowsDocument`: every `.rml` of a skin folder is `opciones`, `mantener` or one of
      `BarDocuments`.
    - `ASkinReadsOnlyItsFolderSeason1AndData`: every `skinFiles` entry starts with `skins/<skin>/` or
      `skins/season1/`. Every `art` entry starts with `Data/`, `straight:Data/` or `skins/<skin>/`.
  - `test_example_bar.cpp` (skin `ejemplo`, `Tests::BarDocuments`, the list open with 25 skills and the raven):
    - `TheExampleBringsOnlyTheBar`: Fondo and Frente read `skins/ejemplo/` files, and Medidores and Barra draw no
      command. `opciones` and `mantener` open season1's documents. No Warning line.
    - `ExampleZonesAreTheTablesRectangles`: as step 4's `ZonesAreTheOriginalRectangles`, at 1024 × 768 (every pixel
      from reference y 320 down) and 1920 × 1080 (every pixel within 3 of an edge, every seventh elsewhere).
      `BarWindows::InZone` equals `InOriginalBarZone(ExampleBarZones(view), …)` for every zone of the bar's model.
    - `ExampleZonesFollowAResize`: the same after `GuiHost::Resize` to 1600 × 900 and at an interface size of 150 %.
    - `TheExampleKeepsThePortedPiecesPlaces`: for `quickSlot`, `skill`, `friends`, `guild`, `skillList` and
      `ravenOrder`, `ExampleBarZones` and `OriginalBarZones` hold the same rectangles.
    - `TheExampleDrawsWithItsOwnArtAndLetters`: Fondo's and Frente's commands use `skins/ejemplo/*.png` textures and
      pages RmlUi generated. They use none of season1's bar art (`Menu01_new.jpg`, `Menu02.jpg`, `Menu03_new.jpg`,
      `Menu_Red.jpg`, `Menu_Green.jpg`, `Menu_Blue.jpg`, `Menu04.tga`).
    - `TheExampleTakesEdgeValuesWithoutWarnings`: for life maximum 0 (NaN), AG 0 of 0, counts 255, experience
      fraction 0.999f and every help shown in turn, no Warning or Error line. With the list closed, no raven and no
      help shown, every quad lies in the band (reference y from 432 down).
  - `test_bar_scenes.cpp`, the scripted scene with skin `ejemplo`:
    - `TheExamplesButtonsOpenTheirWindows`: a press at the middle of party, character, inventory, commands, guild and
      friends opens what season1's press of that button opens (`PanelRegistry`), with the packets step 4's
      recording has for that button.
    - `APressWhereSeason1HadAButtonOpensNothing`: a press at (360, 464) opens nothing and starts no walk.
- [ ] **Step 3: Run them and watch them fail** (the folder does not exist yet).
- [ ] **Step 4: Write the skin** from Task 1's approved pictures and table: the documents, the style sheet, the PNGs
  and the fonts (from RmlUi 6.3's `Samples/assets`, also in `/tmp/deps-src/rmlui`).
- [ ] **Step 5: Run the new tests, then the `gui` and `scenes` suites** and `ContractsFileListsTheModels`
  (`contracts.md` unchanged). All pass.
- [ ] **Step 6: Checks and commit.** `feat(client): the example skin redesigns the bar (skins Task 4)`.

### Task 5: The guide "Cómo cambiar una ventana"

**Files:**
- Create: `Client/assets/Interface/README.md` (Spanish)
- Modify: `Client/assets/Interface/skins/season1/README.md` (first line: the guide is `../../README.md`; season1 is
  not edited)

**Interfaces:**
- Consumes: Tasks 2 to 4 as built. Before writing any name, key, option or path, check it in the code:
  - the keys: F12 and Ctrl+R (`GameClient::StepTheSkinKeys`);
  - `--skin` (`OptionNames::Skin`), `MU_SKIN_FOLDER` and `MU_SKIN` (`Client/CMakeLists.txt`);
  - `build.cmd -Package -Define MU_SKIN=<nombre>` (`build.ps1`) and where `build.cmd` leaves `main.exe`;
  - the log file `muret-client.log` and the log line that names the skin (`InterfaceHost.cpp`);
  - the window file names (`OptionsWindow`, `KeepWindow`, `BarDocuments`).

- [ ] **Step 1: Write the guide**, short sentences with `vos`, one example per idea, in this order:
  1. `# Cómo cambiar una ventana`: a skin is a folder; season1 is the original's look and every window's way back,
     and it is not edited.
  2. `## Tu piel`: copy `skins/ejemplo` to `skins/<nombre>` (lowercase, no spaces) and run the development build with
     `--skin <nombre>`, on Windows and on Linux. Say which log line confirms it.
  3. `## Qué archivo es cada ventana`: a table of `opciones.rml`, `mantener.rml` and the bar's four. A file with
     another name is not read, and the skins test says so.
  4. `## Lo que la ventana te da`: `contracts.md`. Show the fields with `{{campo}}`, `data-if`, `data-attr-*`,
     `data-class-*`, `data-style-*`, and `data-for` with `item.<campo>`. Show the actions with `data-event-click` and
     the zones with `mu-zone` and `mu-zone-index`. A name the contract lacks sends the window back to season1, and the
     log says which file and why.
  5. `## La barra`: what the game draws between the four layers, and the set rule (call 1). Then:
     - the band from 432 to 480, and the places that stay (call 4);
     - `body { pointer-events: none; }` and no `:hover` (help fields instead);
     - what changes goes in `barra-frente.rml`.
  6. `## Medidas, letras y dibujos`:
     - a dp is a unit of 640 × 480, and the interface size (75 to 150 %) grows everything;
     - its PNGs beside the `.rml`, and the game's art as `Data/Interface/…`;
     - letters with `@font-face` beside the `.rcss`;
     - RmlUi's common elements, with a link to RmlUi's RML and RCSS reference;
     - season1's elements in a short table: `mu-img`, `mu-rect`, `mu-text`, `mu-number` and `mu-help`, their
       attributes, and `mu-letter-size`. They repeat the original's arithmetic, and a new skin uses them only for the
       game's atlases.
  7. `## Ver los cambios`:
     - on save, within a second: a style keeps the window's state, a `.rml` reopens it, a PNG reloads;
     - Ctrl+R reads everything again, which a new file needs;
     - F12 opens RmlUi's debugger;
     - a new font needs a restart.
  8. `## Si algo se rompe`: season1 shows instead, the bar whole. The log says what failed. Mend and save.
  9. `## Llevarla al juego`: the skins test (`ctest -R test_skins`), then `build.cmd -Package -Define
     MU_SKIN=<nombre>`. That `main.exe` carries season1 and the skin, reads no folder, refuses `--skin`, and has no
     reload or debugger. A new look is a new client version.
- [ ] **Step 2: Follow it as written** in a development build: copy `ejemplo` to `prueba`, run with `--skin prueba`,
  change a color and save, break a document and mend it, press F12 and Ctrl+R. Every step does what the guide says.
  Then delete `prueba`.
- [ ] **Step 3: Commit.** `docs(client): the guide to changing a window (skins Task 5)`.

### Task 6: The example in the game, the player's build and the records

**Files:**
- Modify: `docs/adr/0036-rmlui.md` (one line under its decisions: step 5's sets, input that passes, a skin's art and
  letters (ADR 0038), the example), `Client/README.md` (one line: the guide)
- Pictures (not committed): the comparison sheets, to the controller for Emanuel

- [ ] **Step 1: Capture the example** with the copy's capture scripts against the fake server (`--skin ejemplo`), at
  1024 × 768 and 1920 × 1080, interface sizes 75, 100 and 150 %. Capture the busy state, each help in turn and the list
  open. Make a sheet per Task 1 picture: the mockup beside the game.
- [ ] **Step 2: season1 is unchanged.** The same captures with `--skin season1` against step 4's Task 8 captures: 0
  pixels of difference.
- [ ] **Step 3: Play it in the real client with the example:**
  - each button opens its window, and the right button on a potion uses it;
  - a press on the band between pieces neither walks nor opens anything, and one above the band walks;
  - a color changed and saved in `barra.rcss` shows within a second with the list still open;
  - a broken `barra-frente.rml` brings the whole season1 bar and a log line, and mending it brings the example back;
  - F12 shows the debugger.
- [ ] **Step 4: The player's build.** Configure with `-DMU_SKIN_FOLDER=OFF -DMU_SKIN=ejemplo`, build `Main` and run it
  from a folder without the repository. The example shows, `--skin` is refused, and the log has no skins-folder line.
- [ ] **Step 5: Docs, checks and commit.** `docs(client): the example skin in the game (skins Task 6)`.

---

After step 5: step 6 (the rest by family, two PRs each, pictures before each family) gets its own plan.
