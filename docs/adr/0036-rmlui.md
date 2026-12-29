# 0036. RmlUi in the Engine library

**Status** · Accepted as the first step of [the interface as data and skins](../superpowers/specs/2026-12-12-interface-data-and-skins-design.md)
(2026-12-12). It amends [ADR 0028](0028-shared-library-modules.md): one more outside library with one owner, `Engine`.
The plan's Steps 2 and 3 built on it: the base that draws and the options panel. What they decided is in
[What Steps 2 and 3 added](#what-steps-2-and-3-added).

## Context

- **What the client has.** Every window is C++ that places its own rectangles and tests its own clicks: moving a button
  means changing code, and no window can be skinned. A spike on the branch `claude/project-thread-kbpaki` (a renderer
  and a recorder under `app/Spike`) drew 70 recorded RmlUi documents with the real art, which showed that RmlUi can
  reproduce the ported drawing. None of that code is merged by this ADR.
- **What the spec asks.** The game fills a view model per window and serves its actions; a skin is a folder of `.rml`,
  `.rcss` and art (the spec's § Approaches). What the server sees does not change.
- **Constraints.** One owner per outside library (ADR 0028): no other binary defines RmlUi's symbols and no header of it
  leaves `Engine`. The pinned vcpkg baseline (`9a5dfef5`) has the `rmlui` port at 6.3, MIT.

## Decision

1. **RmlUi 6.3, MIT, from the pinned baseline, default features.** The port's default feature is `freetype`, which
   depends on `freetype` without its default features: the same entry as our `vcpkg.json`'s, so `Render/Text` and RmlUi
   share one FreeType build. Its own dependencies (itlib, robin-hood-hashing) are header only. Rejected, as the spec's
   § Approaches says:
   - **Keep the recorded copy** (make the spike's 70 documents editable): places and clicks stay in C++.
   - **Lua drives the interface:** what the server sees would move into scripts; kept for later, for skin logic only.
   - **Our own JSON format and layout engine:** RmlUi already does layout, styles and events.
2. **One owner: `Engine`.** `Client/CMakeLists.txt` links `RmlUi::RmlUi` PRIVATE to `Engine`, so no library that links
   `Engine` sees RmlUi's headers. Only `src/engine/Gui/` (the module `engine/Gui`, layer 5) includes them; `game/Gui`
   will bind through `engine/Gui`'s own types. CI's step "Who owns each outside library" checks RmlUi's symbols the same
   way it checks FreeType's: on Linux the port is static, so they must be defined by `libEngine.so` alone.
3. **The version is a function of `Engine`.** `Gui::RmlUiVersion()` returns `Rml::GetVersion()`; its test pins the
   baseline's `6.3`, so a baseline bump that changes RmlUi shows up as a failing test, not as a rendering surprise.
4. **Windows.** The `x64-windows` triplet is dynamic, so `rmlui.dll` is a vcpkg DLL like FreeType's and libjpeg-turbo's.
   Nothing explicit is added: vcpkg's applocal step copies it beside the binaries, and `Client/tools/windows/build.ps1`
   packages every DLL that `main.exe` and `crashpad_handler.exe` import, transitively, from `bin\` and the triplet.

## Consequences

- **Gained:** layout, styles, events and data binding for every window, without a UI engine of our own, and a first
  piece (the version) that proves the dependency builds and links on both systems before any window depends on it.
- **Lost:** a dependency that is large next to the rest of `Engine`, a second FreeType user whose glyphs are not
  `Render/Text`'s, and a library whose API we only see through `engine/Gui`. Until Step 4, the GUI's one blend is
  coarser than the ported drawing's (below).

## What Steps 2 and 3 added

- **The draw list and its point in the frame.** `Render::GuiDrawList` (`engine/Render`, layer 4) is the documents'
  output as data: meshes (position, premultiplied RGBA, UV; indexed triangles) that live until RmlUi releases them, and
  commands (mesh, translation, texture, scissor) that live until the next flush. `engine/Gui`'s render interface writes
  it; both backends draw it, `Render/Gl` with `GlGuiRenderer` and `Render/Gpu` with `GpuGuiRenderer`, so the backends
  read the list without seeing `engine/Gui`. `Frame::SceneCanvas` carries the list and a `flushGui` beside
  `flushSprites` and `flushModels`: a scene has the host render a document where its window goes among the 2D and
  flushes it there, so what was drawn before is under the window and what comes after is on top. The options panel is
  drawn so in the game (the stage after the dialogs, before the tooltips and the cursor), at the login and at the
  selection.
- **One blend: premultiplied alpha, without an alpha test (ruling R15).** A `GuiDrawCommand` has no blend mode: both
  backends draw every command with (1, 1 − source alpha), no depth, cut by its scissor. season1's `mode="alpha"` is
  drawn so; `opaque`, `additive` and `alpha-notest` are a warning, once, and drawn as alpha. The ported drawing's alpha
  test discards what has alpha 0.25 or less, so a season1 element can differ from it there. A blend field on the
  command, with both backends' pipelines, comes with Step 4 (the bar), whose captures must match the ported pixels; the
  options panel has no ported version to match.
  Since the bar (2026-12-14) the commands carry the original's five blends (`Render::GuiBlend`), set by season1's
  `mode`.
- **Step 4: the bar (2026-12-14).** The bottom bar is four season1 documents drawn at four points of the frame, filled
  from `Hud::BarView`; its ported drawing is deleted. Against the ported bar with the world in black it is 0 pixels at
  1024 x 768 and at 1920 x 1080, on OpenGL and SDL GPU: `test_bar_pixels` draws the recorded ported quads through
  `SpriteBatch` and the documents through the GUI and compares the pictures (14 states), and the real client's
  captures agree in every state the real client reached, on OpenGL and on SDL GPU (capture round 3: 0 pixels on the bar at both sizes on
  SDL GPU, the differences being run-to-run noise (3D icons, a timed message), with one potion-icon sample not proven
  noise-sized, and 0 pixels on the options panel's four tabs
  on both backends). It took two things the vertex checks could not see: the ported
  2D's blends keep the batch's own floats (colors as floats, positions as x and y up negated, projected with the
  sprites' own matrix: `Render::UsesSpriteSpace`), because a color in bytes or another rounding of the clip position
  moves a digit's column on a texel's edge. **Zones decision:** the bar's documents take no input; the game keeps
  every press and its hover effects, and asks the documents whether the mouse is in a zone (`mu-zone`) where it once
  compared the mouse with a rectangle, so moving a zone in a skin moves its click and the packets stay in today's
  order. Whether a skin's bar may take input with `:hover` is Step 5's.
- **Step 6, the inventory (2026-12-14).** The inventory window and its numbers are two season1 documents drawn at the
  HUD's stages 18 and 28 from `Hud::InventoryView`; its ported drawing is deleted and `test_inventory_pixels` compares
  the recorded quads with the documents at 0 pixels on both backends. The window's corner and the layout of its places
  (the grid, the slots, the buttons) come from the documents' zones, in offsets from the corner the HUD's state holds,
  and `mu-tint` takes floats because a byte cannot hold the ported colours.
- **Front end Task 4, the login (2026-12-15).** The login's windows (`entrada`, `servidores`, `barra-entrada`,
  `creditos`, `menu`, `aviso`) and its bottom texts (`entrada-textos`) are season1 documents written in area pixels
  (`GuiUnits::AreaPixels`, the texts in the reference) and drawn at each window's turn in `NewUi::DrawOrder`; the login's
  ported drawing is deleted, and the notice's and the Esc window's went with the selection's documents (Task 6).
- **Front end Task 6, the selection (2026-12-15).** The selection's bar, the create window with its base and the balloons
  (`seleccion`, `crear-fondo`, `crear`, `globos-seleccion`) are season1 documents in area pixels (the balloons on the
  projected canvas), and its Esc window and notice are the login's `menu` and `aviso`. The create window's zone `vista`
  places the preview's 3D viewport, which the game's camera still fills. The selection's ported drawing is deleted;
  `test_front_end_pixels` compares the recorded art with the documents at 0 pixels on both backends, now for the
  selection too (the scope of that claim is the next bullet).
- **What the front end's "0 pixels" covers (final fix, 2026-12-15).** The art pixel for pixel offscreen: every selection
  state, the loading screens, and eleven login states (the credits twice, the Esc window, three of the list, the bar's
  three button states, the empty account window and a notice, which the selection's notices share) on OpenGL and SDL
  GPU at 1024 x 768 and 1920 x 1080, in `test_front_end_pixels` and `test_loading_pixels`, with the texts removed on
  both sides. The texts vertex by vertex and letter by letter (`ExpectTheSameVerticesAsTheRecordedTexts`), since the
  ported side has only their strings. Real captures: 0 pixels for the windows with no 3D behind them (the account window,
  the credits, the bottom texts and both loading screens); within the control for every window over the 3D (the
  login's list, bar, notice and Esc window, and every selection window). No capture with the world in black was made.
- **`straight:` art samples as the game's texture sets do (final fix, 2026-12-15).** The host is given the game's table
  (`GuiServices::artSampling`, from `Assets/TextureSets.h`): the credits' illustrations are linear and clamped, the Esc
  window's stone repeats unfiltered. Without it art is nearest, so a host that forgets it draws the credits blocky;
  `OpenInterfaceHost` passes it, and a test pins that. The cost if wrong falls on every later family whose art is in a
  texture set.
- **`GuiHost::Close` gives the text caches back with the last window (final fix, 2026-12-15).** When the last window
  closes, `Season1Services::ForgetTheTexts` empties the text slots, so the next window to open takes the first ones as
  in a new host. The goldens' `draw` column moved with it.
- **Front end Task 8, the loading screens: family 9 done (2026-12-15).** The loading (`cargando`) and the world loading
  (`cargando-mundo`) are season1 documents in Reference units on the Center canvas, in the 800 × 600 design with the
  scales of the views; `LoadingDrawing` is deleted, and `test_loading_pixels` compares them with the ported images at 0
  pixels on both backends. The front end had no ported drawing left but the message area (the chat family's, deleted in
  chat Task 7) and the cursor (family 10).
- **Step 6, the guild (social Task 6, 2026-12-15).** The guild's four windows (the war score `guerra.rml`, the guild
  window `gremio.rml`, the guild master's `gremio-crear.rml` and the positions' dialog `gremio-cargos.rml`) are season1
  documents, drawn at the points where the ported drawing was and filled from `Guild::GuildViews`; the ported drawing
  (`GuildViewDrawing`) is deleted, so without the ports nothing is drawn, and `test_guild_pixels` proves it for every recorded
  state (47): the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU at 1024x768 and 1920x1080 for every recorded state; the texts vertex by vertex (`ExpectTheSameVertices`), each pinned by a hash of its pixels (the offscreen pixel test draws both sides' texts from the document's own textures, so the hash is what pins the raster). The templates `s1-boton`, `s1-caja` and
  `s1-barra-lista` are in season1 (`boton-viejo.rml`, `caja-vieja.rml`, `lista-vieja.rml`), and a template's name is
  global: RmlUi keeps one template per name and the later definition silently takes it, so
  `SkinTemplatesTest.TheShippedSkinsDefineEachTemplateOnce` fails on a name defined twice.
- **Step 6, the party, the commands and the duel (social Task 3, 2026-12-15).** The party window and its life text
  (`grupo.rml`, `grupo-vida.rml`, `grupo-lista.rml`), the commands (`comandos.rml`) and the duel's score and request
  (`duelo-marcador.rml`, `duelo.rml`) are season1 documents drawn where the ported drawing was; that drawing is deleted.
  `test_party_pixels` proves it for every recorded state (41): the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU at 1024x768 and 1920x1080 for every recorded state; the texts vertex by vertex (`ExpectTheSameVertices`), each pinned by a hash of its pixels (the offscreen pixel test draws both sides' texts from the document's own textures, so the hash is what pins the raster). The test was shown failing on purpose
  (one UV of `grupo.rml` moved by 0.01: both tests fail, with 22 differing pictures on each backend over the two
  sizes, from 100 000 to 220 000 pixels each), then restored. The life text's colours are the original's DC colours, which travel as data (ruled for Emanuel, T2-6).
- **Step 6, the old windows (social Task 8, 2026-12-15).** The friends window, the add-a-friend box, the message boxes,
  the chats, the letters, the window list and the bar's friends icons are season1 documents (`marco.rml`, `caja.rml`,
  `agregar-amigo.rml`, `amigos.rml`, `charla.rml`, `carta-leer.rml`, `carta-escribir.rml`, `lista-ventanas.rml`,
  `amigos-barra.rml`) over one model `oldWindows`; the ported drawing (`OldWindowViewDrawing` and the friends and letters
  drawings) is deleted. `test_friend_pixels` proves it for every recorded state (the windows and 288 icon cases):
  the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU at 1024x768 and 1920x1080 for every recorded state; the texts vertex by vertex (`ExpectTheSameVertices`), each pinned by a hash of its pixels (the offscreen pixel test draws both sides' texts from the document's own textures, so the hash is what pins the raster). The stage and the tests show a window through one function (`OldWindowDocuments::Present`), which draws
  it over what came before it in the frame. Until step 6 closed it also left the batch as the ported window did, for the
  ported piece that came next. Colours: the window list's background, edges and stripes are kinds in RCSS and its blink a number (`mu-rect`'s
  `alpha`); a text's colour is data, the one the original's DC held for that row (not a closed set), and a skin recolours
  a kind of text with `mu-tint`. There are two scroll-bar templates, `s1-barra-lista` (the guild's, with its box) and
  `s1-barra-vieja` (the old windows', with the blend of each piece as the game worked it out); the README says why.
- **Step 6, the portrait's 2D pieces (2026-12-27).** The empty frame and the help icon of the letters' portrait are
  `carta-retrato.rml`, a tenth layer of `oldWindows`, shown after the 3D portrait and before the help's box. The click on
  the icon follows the document's zone `help`, read as an offset from the portrait's corner. `test_friend_pixels`
  (`LetterPortraitPixelsTest`, data/letter-portrait/) proves 0 px on both backends at 1024x768 and 1920x1080, with
  season1's document and the example skin's.
  The ported icon drew with whatever blend the letter's window had left (opaque on a dim letter, alpha without the test
  on the top one); `carta-retrato.rml` always says `alpha-notest`, and only that state was recorded. Both quads are
  opaque (black at alpha 1 and a jpg), so the picture should be the same: reasoned, not measured.
- **Step 6, the dialogs' menu and notices (dialogs Task 4).** The Esc menu and the notices (the OKs, the yes/no
  questions, the number and money boxes) are season1 documents (`dialogo-menu.rml`, `dialogo-aviso.rml`) over one model
  `dialogs`, drawn where the ported drawing was. `test_dialog_pixels` proves it for every recorded state of the two
  groups: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 x 768 and 1920 x 1080, for
  every recorded state; the texts vertex by vertex (`test_season1_dialogs`). It was shown failing on purpose (the OK
  moved by one dp: both sizes fail, thousands of pixels a state), then restored.
  The clicks come from the documents too (Emanuel, 2026-12-15: a skin may move a dialog's button and the click follows
  it): each button's `mu-zone`s, the game's own box until the document's first draw after each opening, and season1's
  zones are the original's numbers at every size (`test_dialog_zones`). A skin that moves a button moves its light and
  its press; the texts stay where the game puts them.
- **Step 6, the dialogs' boxes and questions (dialogs Task 7).** The message boxes and the questions are
  `dialogo-caja.rml` and `dialogo-pregunta.rml`, over the same model, with the frame in the template `s1-marco-caja`.
  `test_dialog_pixels` proves them: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at
  1024 x 768 and 1920 x 1080, for every recorded state; the texts vertex by vertex (`test_season1_dialogs`). The two mix
  titles the fill stops at are not shown: the fill stops and the game ends. Their four recorded cases
  (`mix-title-0x98-kind-28-cape-2` and `-cape-5` at both sizes) are the original's record, without a reader. The
  dialog's 3D item stands in the zone `objeto` under the same rule as the buttons (`test_dialog_zones`).
- **Step 6, the boxes' and the questions' clicks (dialogs Task 8).** Their buttons, arrows and answers are zones of the
  two documents, the game's own box until the first draw after each opening. season1's zones are the original's boxes,
  the openers' rectangles included, for every recorded state (`test_dialog_zones`); a skin that moves a button moves its
  light and its press (`test_dialog_scenes`, the skin `movida`).
- **Step 6, the chaos box and the jewel mix (dialogs Task 10).** They are `dialogo-mezcla.rml`, over the same model, the
  bundle list with the guild's template `s1-barra-lista`. `test_dialog_pixels` proves them: the art pixel for pixel
  offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 x 768 and 1920 x 1080, for every recorded state; the texts
  vertex by vertex (`test_season1_dialogs`). Its clicks come from its zones (Task 11), the original's boxes until the
  first draw after each opening, and the bundle list's arithmetic runs from where its zone `lista` stands
  (`test_dialog_zones`).
- **Step 6, the panels' dialog and the /move window (dialogs Task 13).** They are `dialogo-paneles.rml` (model
  `panels`) and `mover.rml` (model `move`), models of their own so that the dialogs' openings and zones are not touched.
  `test_dialog_pixels` proves them: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at
  1024 x 768 and 1920 x 1080, for every recorded state; the texts vertex by vertex (`test_season1_dialogs`).
- **Step 6, the panels' dialog's and /move's clicks (dialogs Task 14).** Their buttons (`boton`), rows (`fila`) and close
  row (`cerrar`) are zones of the two documents, the game's own box until the first draw after each opening. season1's
  zones are the original's boxes for every recorded state (`test_dialog_zones`); a skin that moves a button or a row
  moves its light and its press (`test_dialog_zones`: `EveryPlaceOfThePanelsDialogAndMoveIsPressedWhereItsZoneIs` and
  `AMovedPanelsButtonAndMoveRowAreLitWhereTheirZonesAre`; in the game's scene, `test_dialog_scenes`, the skin
  `movida`).
- **Step 6, the dialogs' ported drawing (dialogs Task 15).** It is deleted (`DialogViewDrawing`, the panels' dialog's
  quads, the /move window's and the bundle list's): without their ports nothing of the family is drawn. Its tests stand
  on the views, the documents' vertices and the scenes, and the recordings stay. The family's claim: the art pixel for
  pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the
  texts vertex by vertex. A skin moves a dialog's buttons and their clicks follow (Emanuel, 2026-12-15). The real client
  agrees: 0 px against the `Main` of `da5a25e0` (where the panels' dialog and /move were still ported code, and the other
  dialogs already documents) in 11 states, two of them at 75 % interface size, on OpenGL and SDL GPU, at 1024 × 768 and
  1920 × 1080; two pairs of the first run differed only in the hero's cell (a held click) and were 0 px when repeated.
  The Esc menu's buttons, a party request's yes and no, and a row and the close of /move sent the same packets.
- **The skins in two kinds of build (`MU_SKIN_FOLDER`).**
  - **On, the default: a development build.** `Main` reads the skins from `Client/assets/Interface` at the path fixed
    when CMake configured the build, and has the skin tools: the reload when a file is saved and with Ctrl+R, RmlUi's
    debugger (F12) and `--skin`. Copied to a machine or a folder without that repository, it finds no skin: it warns
    and opens no options panel.
  - **Off: the player's package** (`build.ps1 -Package`). `Main` carries season1 and the skin `MU_SKIN` names inside it
    (`cmake/EmbedSkins.cmake`), read through RmlUi's file interface from memory; it reads no folder and refuses
    `--skin`. Players get these builds.
  - **The tools are linked, not reachable.** `Engine` is the same library in both: `GuiDevTools`, the host's reload and
    debugger and RmlUi's debugger are linked into an off build too. Only the app of an on build makes the tools
    (`if constexpr (App::SkinFolderBuild)` in `Main/InterfaceHost.cpp`), so nothing in an off build reaches them.
- **The first window: the options panel** (the spec's § 7). `game/Gui`'s `OptionsPanel` binds its view onto a
  `GuiModel` named `options`, whose fields and actions `Client/assets/Interface/contracts.md` lists, and season1's
  `opciones.rml` draws it on the Hud canvas. It replaces both old options windows, which are gone: the one of the login
  and the selection (`FrontEnd/OptionsWindow`) and the game's dialog `0x93`. It sends nothing itself, and the option
  packet (`C1 F3 30`) goes when the old dialog sent it. What the client can change while it runs applies at once; the
  rest is saved to `muret-client.ini` when the panel closes and waits for the next start, which a line of the panel
  says. The host gets each event first (`GuiHost::Offer`) and what no window takes reaches the game; at the login the
  account window gets no keys while the panel is open, and Esc closes an open list before the panel. In the game, the
  open panel (and its question after a new screen) holds the game as dialog `0x93` did (`Ui::DialogOpen`,
  2026-12-14): the world takes no click, the cursor is the plain one, the old windows, the panel letters and Q, W and E
  wait, and no panel opens.
- **The panel's letters at the mockup's size (`mu-letter-size`).** A season1 `mu-text` draws the game's letters at the
  original's size unless its style sets `mu-letter-size`, an em in units of the windows' scale. Then it is drawn in the
  game's own font ([Video] FontFile), opened by `Render/Text`'s `FreeTypeRasterizer` at that em, never RmlUi's font
  engine: the whole text is rasterized into one texture of its own size, drawn 1:1 at whole pixels, so the letters stay
  1-bit and crisp, sampled Nearest as the game's text slots are. `opciones.rcss` sets it to the mockup's 21, 22 and 20
  pixels at 1080p and 100 %. The larger letters move three things from the mockup's art: the fields and their lists
  start 8 texels further left (their arrows stay), every slider is 88 texels wide, and the item glow's numbers are
  smaller (7 units) so that "13" sits inside its button's bevel.

## What Step 5 added

- **Sets, input that passes, a skin's own art and letters, and the example.** A window the game draws in several layers
  (the bar) opens as one set from one skin, and a set that passes every press to the game refuses a document that would
  take the mouse. A skin brings its PNGs ([ADR 0038](0038-skin-art-png.md)) and its letters (`@font-face` beside its
  style sheet). `skins/ejemplo` redesigns the bar, the friends' windows and the inventory with them, and
  `Client/assets/Interface/README.md` is the guide to changing a window. Its character window has the stats' "+" and
  the close button in places of its own: their zones take the clicks there. Its quest and pet windows draw their two
  buttons in that window's foot, and the quest's dialog has its close button under the answers, because the game spends
  for them any click over the last one. Its party, commands and guild windows have every button in a place of its own.
- **season1 does not change: what was compared.** The real client's captures, against a `Main` of the base, cover the
  bar's band at rest, the skill, the letter and the friends button with its window open: 100 % at 1024 x 768, and 75,
  100 and 150 % at 1920 x 1080 (54 states, 52 at 0 pixels; the other 2 are the hover on a potion, where two runs of the
  base differ as much in the animated 3D potion). They do not reach the helps or the skill list: for those the proof is
  `test_bar_pixels`, which compares the documents with the recorded ported bar (14 states, each help and the open list
  among them, at both resolutions, on OpenGL and SDL GPU).

## The measured costs

Linux local build, Release, `libEngine.so` before and after this change, with RmlUi shared at `/opt/muret-deps` (the
local one is the shared build of 6.3; CI's static Linux triplet adds roughly the size of `librmlui.so` to `libEngine.so`):

| | Size |
| --- | --- |
| `libEngine.so` before | 865,448 bytes |
| `libEngine.so` after (links `librmlui.so`, one new object) | 865,608 bytes |
| `librmlui.so` (the shared RmlUi 6.3 core) | 3,721,152 bytes |

- vcpkg builds rmlui in about 1 to 1.2 min on x64-linux-shared-sdl (static) and 48 s to 1.1 min on x64-windows
  (rmlui.dll), then restores it from the binary cache in milliseconds (PR #76's first CI run).
- Frame cost of a document: `GuiHost::Update()` plus `GuiHost::Render()` of the test document `plain.rml` (a 100 × 50
  dp panel and a 20 × 20 dp button, two commands) take a median of 0.41 µs a frame when nothing changes (p99 0.56 µs)
  and 1.9 µs when the mouse moves on and off the button every frame; its first frame, which lays it out and builds its
  geometry, 8 to 46 µs. Measured in a test binary run locally (Release, GCC 13, a 2.3 GHz Xeon): the median over
  20,000 frames after 100 of warm-up, on the Center canvas at 640 × 480 and at 1920 × 1080 (the same at both), with a
  fake texture store and the draw list's commands cleared between frames, so it is the host and RmlUi without the
  backend's draw.
- **Step 6, the chat log and the chat input (chat Task 5, 2026-12-23).** `chat.rml` (model `chatLog`) and
  `chat-entrada.rml` (`chatInput`) are season1 documents drawn at the HUD's stages 17 and 22 from `Chat::ChatViews`;
  the ported drawing (`ChatDrawing`) is deleted. The pixel claim: every recorded state, art pixel for pixel offscreen,
  0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by vertex
  (`ExpectTheSameVerticesAsTheRecordedTexts`). The log's boxes and the two EDITs' rectangles come from the documents'
  zones.
- **Step 6, the message area and the centred notices (chat Task 7, 2026-12-23).** `avisos-centro.rml` and
  `mensajes.rml` (model `messages`) are season1 documents drawn in the game, the login and the selection from
  `Ui::MessagesView`; the ported drawing (`MessageDrawing`) is deleted. The pixel claim: every recorded state, art pixel
  for pixel offscreen, 0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by
  vertex (`ExpectTheSameVerticesAsTheRecordedTexts`). The documents have no zones: the game places the rows.
- **Step 6, the status icons, the hero's warnings, the macro time and the slide banner (chat Task 9, 2026-12-23).**
  `estados.rml`, `avisos-heroe.rml`, `macro.rml` (model `heroNotices`) and `marquesina.rml` (`slides`) are season1
  documents drawn at the HUD's stages 6 to 10 and 15; the ported drawing (`HeroNoticesDrawing`, `SlidesDrawing`) is
  deleted. The pixel claim: every recorded state, art pixel for pixel offscreen, 0 px on OpenGL and on SDL GPU
  (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by vertex (`ExpectTheSameVerticesAsTheRecordedTexts`). The
  status help's box is still ported code, so its states compare the icons alone. The hover asks the box of the zone
  `icon` with the game's mouse, with the original's strict sides; before the first layout, the original's rectangle.
- **Step 6, the chat bubbles and the personal shops' signs (chat Task 11, 2026-12-23).** `globos.rml` (model
  `bubbles`) and `carteles.rml` (`shopSigns`) are season1 documents drawn at the HUD's stages 12 and 13; the ported
  drawing (`BubblesDrawing`, `ShopSignsDrawing`) is deleted. The pixel claim: every recorded state, art pixel for pixel
  offscreen, 0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by vertex. The
  crowd (40 bubbles and 8 signs, 1920 × 1080, software renderers) costs more than the ported drawing did, over the
  1.0 ms gate of the task: the recordings are `tests/data/heads/crowd-ported.txt` and `crowd-documents.txt`.
- **Step 6, the tooltips and the help overlays (tooltips Tasks 1 to 10, 2026-12-25).** `ayuda-objeto.rml`,
  `ayuda-habilidad.rml`, `ayuda-conjunto.rml` and `ayudas.rml` draw every box that 0x5af090 drew, and the ported drawing
  is deleted. The pixel claim: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768
  and 1920 × 1080, for every recorded state; the texts vertex by vertex. The real client agrees: 0 px against the base's
  `Main` in 15 states, on both backends and at both sizes. The raven's orders, the siege's skill, the sale's warning and
  the letter portrait's help were not captured: the offscreen tests (`test_skill_tooltip_pixels`,
  `test_item_tooltip_pixels`, `test_help_pixels`) stand for them.
- **Step 6, the numbers over the other grids (shop Task 3, 2026-12-25).** `grillas-numeros.rml` (model `gridNumbers`) is
  a season1 document drawn at the HUD's stage 28, after the inventory's numbers, from `Hud::GridNumbersView`: the
  shop's, the trade's, the vault's, the chaos box's, the personal shops' and the trainer's grids; their ported drawing
  is deleted. The pixel claim: every recorded state, the art pixel for pixel offscreen, 0 px on OpenGL and on SDL GPU
  (lavapipe), at 1024 × 768 and 1920 × 1080; there are no texts, and the digits' vertices are compared one by one
  (`ExpectTheSameVertices`). The document has no zones: the game places each number.
- **Step 6, the NPC shop (shop Task 6, 2026-12-25).** `tienda.rml` (model `shop`) is a season1 document drawn at the
  HUD's stage 18 from `Npc::ShopView`; its ported drawing is deleted. The pixel claim: every recorded state, the art
  pixel for pixel offscreen, 0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex
  by vertex (`ExpectTheSameVertices`). The window's places come from the document's zones: a skin that moves one moves
  its click, its 3D items and its numbers.
- **Step 6, the warehouse and window 0x2000 (shop Task 7, 2026-12-25).** `baul.rml` (model `vault`) and `acuerdo.rml`
  (model `agreement`) are season1 documents drawn at the HUD's stage 18 from `Npc::VaultView` and `Npc::AgreementView`;
  their ported drawing is deleted. The pixel claim: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU
  (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts vertex by vertex. Their places come
  from the documents' zones.
  The real client agrees for this family's three items (2026-12-26): 0 px against the `Main` of main in 13 states of the
  shop, the warehouse, window 0x2000 and the numbers of the trade and the personal shop, on both backends and at both
  sizes, and the same screens after each click. The packets are the same too, but for how many times a held click on
  "repair all" sends its own: once or twice in both, by the frame. The cells' marks, a castle's tax above 0 and the
  numbers of the chaos box and the trainer were not captured: `test_npc_window_pixels` and `test_grid_number_pixels`
  stand for them.
- **Step 6, the cursor and the map banner (over the world Task 7, 2026-12-25).** `cursor.rml` (model `cursor`), in the
  game, the login and the selection, and `cartel-del-mapa.rml` (`mapBanner`), at the HUD's stage 19, are season1
  documents; the ported drawing (`CursorDrawing`, `Ui::DrawGameCursor`, the banner's quad and its slot 0x66a) is
  deleted. The pixel claim: every recorded state, art pixel for pixel offscreen, 0 px on OpenGL and on SDL GPU
  (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by vertex (`ExpectTheSameVerticesAsTheRecordedTexts`;
  these two draw none). Three of the banner's states are recorded at alpha 0.215, under the alpha test, and draw no
  texel on either side (`cartel-primer-paso`, `cartel-otro-mapa` and `cartel-ilegible`): their vertices and their image
  hold them, and the second map's banner is compared again at full opacity (`CursorPixelsSecondMapTest`).
  The real client agrees (2026-12-26): 0 px against main's `Main` in 26 states of the cursor and the banner, in the login,
  the selection and the game, on both backends and at both sizes, also at 75 % interface size, and the same packets after
  each click. The cursor of what is not allowed has no state in the real client (nothing sets it): the offscreen tests hold it.
- **Step 6, the event windows and the castle's registration and hunt (events Tasks 1 to 9, 2026-12-26).**
  `plaza-del-diablo.rml`, `castillo-de-sangre.rml`, `fichas.rml`, `asedio-registro.rml` and `asedio-caza.rml` are
  season1 documents drawn at the HUD's stage 18; their ported drawing is deleted. The pixel claim: the art pixel for
  pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the
  texts vertex by vertex. Their clicks come from the documents' zones. The real client agrees (2026-12-26): 0 px against
  the base's `Main` in 34 states of Devil Square's and Blood Castle's entrances, the chips' window, the castle's
  registration and hunt and the Senior's window (still the ported drawing then), on OpenGL and SDL GPU, at
  1024 × 768 and 1920 × 1080, also at 75 % interface size, and the same screens and packets after the clicks.
- **Step 6, Senior's window of the castle (events Task 10, 2026-12-26).** `asedio-senior.rml` is a season1 document
  drawn at the HUD's stage 18; its ported drawing is deleted. The same pixel claim: the art pixel for pixel offscreen,
  0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts vertex by
  vertex. Its clicks and the craft's window and grid come from the document's zones. The gate is 1.0 ms
  a frame over the deleted drawing. Timed is the whole turn of `DrawTheCastleWindows` (the fill with its placings, the
  document and its flush) against the old one (the fill and the ported drawing), in a whole frame with its present, at
  1920 × 1080 on lavapipe, six runs of 600 frames a side. The medians of the runs' differences, OpenGL and SDL GPU:
  Senior's gates 0.4 and 0.8 ms, its statues 0.3 and 0.5 ms, its taxes 0.4 and 0.5 ms, and the registration with 40
  guilds 0.3 and 0.3 ms. A document is laid out for its zones only when its page changes: before that, each zone the
  fill asked for laid it out again, up to seven times a frame (0.3 to 0.5 ms of the taxes' frame). The real client
  agrees (2026-12-27): 0 px against the base's `Main` in 12 states (the four tabs as the guild's master and without
  rights, a taxes' arrow pressed, the craft with an item, a button's help, 75 % interface size), on OpenGL and SDL GPU,
  at 1024 × 768 and 1920 × 1080, and the same screens and packets after the clicks.
- **Step 6, the trade (shop Task 10, 2026-12-26).** `comercio.rml` (model `trade`) is a season1 document drawn at the
  HUD's stage 18 from `Hud::TradeView`; its ported drawing is deleted. The pixel claim: the art pixel for pixel
  offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts
  vertex by vertex. Its places come from the document's zones. The real client agrees (2026-12-27): 0 px against the
  base's `Main` in 9 states (empty, both sides' items and zen, a button's help, each side's OK, a guild's mark, 75 %
  interface size), on OpenGL and SDL GPU, at 1024 × 768 and 1920 × 1080, and the same screens and packets after the
  clicks.
- **Step 6, the personal shops (shop Task 11, 2026-12-26).** `tienda-personal.rml` (model `personalShop`) is a season1
  document drawn at the HUD's stage 18 from `Hud::PersonalShopView`; its ported drawing is deleted. The pixel claim: the
  art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every
  recorded state; the texts vertex by vertex. The states that name a screen of their own are compared there
  (800 × 600 and 2560 × 1440). The real client agrees (2026-12-27): 0 px against the base's `Main` in 5 states (one's
  own shop closed with prices and open, another's, and an item pointed at in each), on OpenGL and SDL GPU, at
  1024 × 768 and 1920 × 1080, and the same screens and packets after opening, closing and buying.
- **Step 6, the labels over the world (over the world Task 4, 2026-12-27).** `textos-del-mundo.rml`, `nombres.rml` and
  `barras-de-vida.rml` (model `worldLabels`) draw the labels in the game; the ported drawing (`WorldLabelsDrawing`) is
  deleted. The pixel claim: every recorded state but the one that stops with an error, art pixel for pixel offscreen,
  0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by vertex
  (`ExpectTheSameVertices`). A `mu-text` or `mu-labels` with `cache="labels"` keeps its letters in a third cache of 256
  slots: without it, more than 256 texts in a frame made every letter be rasterized and uploaded again in every frame
  (8.4 ms against 2.4 ms, `test_record_cost`). The floor items' names are one `mu-labels` element instead of one
  `mu-text` each: the cost over the frame-time budget on SDL GPU was RmlUi's update, style and layout of an element per
  name (`data-for`), not the GUI draws. With it the cost is within the budget on both backends (+1.0 ms with
  60 names, +3.0 ms with 300): the whole frame's mean is at most +0.67 ms with 60 names and +1.47 ms with 300, measured
  on an idle machine in blocks of 24 frames of each drawing, since turning them frame by frame locked each onto one of
  lavapipe's two frame sizes (`Client/tests/data/world-labels/crowd.txt`).
- **The example skin's texts over the world (2026-12-28).** `globos.rml`, `carteles.rml` and the three `worldLabels`
  documents of `ejemplo` are native RmlUi, in the skin's letters. Two pieces of the engine make them affordable. A
  document with `<body mu-merge="true">` has its premultiplied draws joined (`GuiMerge`): a draw goes with the last one
  of its texture and scissor unless something drawn since lies over its place, so no pixel changes; without the
  attribute (season1's documents) nothing does. `<mu-names>` draws a `<mu-labels>` list in the skin's letters, each name
  on its plate, and centres it on the box that the game measured. What costs on the software OpenGL is the pixels: a
  PNG plate and a text shadow took the crowd (40 heads talking, 8 signs, 1920 × 1080) 8 ms over season1's; flat plates
  without round corners keep it under the +1.0 ms of the test (`test_crowd_frame_time`, by blocks that take turns).
  The game does not hold a bubble inside the screen, its draw holds each box (0x554000), so a document with one plate for
  the whole bubble would cut it at the right and at the bottom. `places` also gives the place with the whole bubble held
  by that rule (`heldLeft`, `heldTop`), with 24 pixels of room at each side for a plate wider than the box. The rule
  leaves the bar 47/640 of the screen's height, and the bar has 48/480 of the Hud, so season1 hides part of the last row
  under it: `heldTop` stops over the Hud's bar too. `left` and `top`, which season1 reads, stay. The model does that
  arithmetic, not the document: RmlUi finds each field by its name for every head in every frame, and a dozen of them a
  head cost 0.5 to 0.7 ms more than three (40 heads, the main thread's time).
- **What the player types in a skin's letters (2026-12-28).** `<mu-edit letters="0.9">` measures and draws the text, the
  caret and the selection with RmlUi's font engine, in the element's `font-family`; without the attribute it is
  season1's, vertex by vertex. `mu-letter-size` was no way to it: it sizes the game's font. Nor was RmlUi's own
  `<input>`: it would hold the text, the limit and the keys, which are the game's. The model still gives characters, not
  pixels, and none of them depends on a letter's width but two. The game scrolls a long line by columns of its own
  letters: the element starts at that column and moves the text just enough for the caret to be in its box, measured in
  the skin's. It needs the caret's place in the off half of its blink too, or the text would move with it, so the model
  gives it beside the lit one (`…CaretPlace`). Nothing is kept from one draw to the next: the windows of a kind share
  their document, and a scroll kept in the element would be the other chat's. The game also wraps a letter's body in
  its own letters, so a row that is wider in the skin's takes smaller ones. The click needs nothing: the game does not
  look for the letter under the mouse, a click on a field takes the caret to the end (0x468d50).
- **The running text in a skin's letters (2026-12-28).** The banner's queue drops its front letters, four at a time, once
  they left the screen, and moves the text by their width in the game's letters (0x46a850): letters of another width
  would jump at each drop. So the queue also keeps the whole notice, how far it ran and the whole way it has to go, all
  in the game's own letters, and the model `slides` gives them as `notice` and `run` (0 to 100), with the queue's
  `opacity` and the notice's `noticeColor` without it. A drop changes none of the four, and nothing the game does reads
  them. A document places its text with two percents of `run`, one of the strip and one of the text's own width
  (`marquesina.rml` of `ejemplo`): the notice comes in and goes out with the game's whatever its letters measure, and no
  C++ knows how wide they are. An element of the engine would have had to measure and draw what RmlUi already does. In
  RmlUi `left` changes neither the layout nor the letters' meshes, so a notice that moves only moves
  (`ANoticeThatOnlyMovesRebuildsNothing`): 0.03 to 0.04 ms a frame in Release, against 0.01 still and 0.10 to 0.14 with
  letters that change. A bound `width` would be laid out in every frame, and `overflow: hidden` clips only what stuck
  out in the last layout, so the path has `clip: always`. season1 keeps its three strips and its text, pixel by pixel.
- **Step 6, the damage numbers (over the world Task 9, 2026-12-27).** `danio.rml` (model `damage`) is a season1 document
  drawn inside the world pass, at the tail's last stage, from `Combat::DamageView`; `Combat::DrawDamage` is deleted. One
  `<mu-glyphs>` draws every digit and word of a miss from one string. The pixel claim: every recorded state, over black
  and over a lit background, at 1024 × 768, 1280 × 1024 (its one state) and 1920 × 1080, 0 px on OpenGL and on SDL GPU
  (lavapipe) at a render scale of 100, 75, 67 and 50 %. **One accepted difference:** on SDL GPU at 97 % on 1920 × 1080,
  the state `cien` (a hundred numbers one over another) differs in 9 pixels over black (up to 13 of 255) and 10 over the
  lit one (up to 22); every other state is 0 at 97 % too. `test_damage_pixels` allows that state at that scale 10 pixels
  and 22 of 255, and nothing else.
  The likely cause, not proven beyond the places of the pixels: the document's vertices go through pixels of the 1920
  screen before the scaled viewport, one rounding more than the card's own coordinates.
  **The world's viewport on SDL GPU:** at 1280 × 1024 it starts at a fraction of a row of the scaled frame, and at 24 of
  the percents from 50 to 100 the scissor kept one row that the card cuts (93 to 256 pixels of `cortado-por-arriba`;
  measured on lavapipe only). A scaled scissor now goes to the pixels whose centers are inside it, as a viewport does
  (`GpuPassRecorder.cpp`): 0 px at the 24, measured once, and the test keeps 90 and 99 % for that screen.
  The cost, the whole turn (fill, show, draw, flush and present) against the ported drawing in the same run, 600 frames
  a side in blocks of 100, 1920 × 1080, software renderers, medians: with 3, 20 and 100 numbers of three digits, +0.04,
  +0.05 and +0.20 ms on OpenGL and +0.10, +0.10 and +0.37 ms on SDL GPU, within the 1.0 ms gate. With a `<mu-img>` for
  each glyph it was +0.24, +1.06 and +4.38 ms on OpenGL and +0.21, +4.11 and +17.17 ms on SDL GPU. It was measured on a
  machine with other work (load about 4).
  The real client agrees on the labels and the numbers (2026-12-27): 0 px against the base's `Main`, over a black world,
  in the names (monster, NPC, floor items with Alt, 60 of them) and the numbers (normal, excellent, critical, double,
  miss, the hero's, several at once, each at three moments) on OpenGL and SDL GPU at 1024 × 768 and 1920 × 1080, also
  at 75 % interface size and at 75 % render scale on SDL GPU; and the same packets and screens after the clicks on an
  item's name, a monster and an NPC. The clock and the numbers' moment are held still by a capture patch. A gate's text
  and the life stone's bars are not reached with the fake server: `test_world_label_pixels` holds them offscreen.
- **Step 6, the chaos box and the keypad (shop Task 15, 2026-12-27).** `caos.rml` (model `chaosBox`, drawn on the right
  canvas) and `teclado.rml` (model `keypad`, drawn on the HUD's canvas) are season1 documents; their ported drawing is
  deleted. The pixel claim: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and
  1920 × 1080, for every recorded state; the texts vertex by vertex. The keypad's recording was drawn with no canvas
  scope, on the stretched canvas, where its pixels are compared. On the HUD's canvas at 1920 × 1080 its art is compared
  with the recorded 1024 × 768 vertices put on that canvas; its texts there are for the real client's captures (shop
  Task 17). The typed number is never handed over; the key under the mouse is, as it is seen. The gate is 1.0 ms a frame
  over the deleted drawing: timed is the window's turn (fill, document and flush) in a frame with its present and no
  read back, at 1920 × 1080 on lavapipe, one backend a run, 50 alternating blocks of 24 frames, three runs, means.
  The document costs 0.26 to 0.37 ms more for each window on either backend. The real client has not compared them yet.
- **Step 6, the pet trainer (shop Task 16, 2026-12-27).** `entrenador.rml` (model `trainer`: the menu and the recovery)
  and `entrenador-caja.rml` (model `trainerBox`) are season1 documents on the right canvas; the trainer's ported drawing
  is deleted, and with it `Ui::DrawTheCellsOfAView`, so no grid is drawn by ported code but the castle's craft list,
  which is its family's. The pixel claim: the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at
  1024 x 768 and 1920 x 1080, for every recorded state; the texts vertex by vertex. A skin that moves a button moves its
  click; one that does not name the menu's third button has none, and the cross keeps its click one unit to the left
  of its art (07 Q-C958). The frame's gate is 1.0 ms, timed as the chaos box's (the window's turn in a frame with its
  present, 1920 x 1080, lavapipe, one backend a run, 50 alternating blocks of 24 frames, three runs, means, load 2.5 to
  3.4): the box costs 0.23 to 0.29 ms more than the deleted drawing, the recovery 0.09 to 0.12 ms. The real client has
  not compared them yet.
- **The siege's minimap with a moving field (events Task 15).** 400 dots that all move in every frame, against the
  deleted ported drawing, 50 alternating blocks of 24 frames at 1920 x 1080 on a quiet machine (2026-12-27): OpenGL
  6.942 to 7.941 ms (+1.00), SDL GPU (lavapipe) 4.139 to 4.693 ms (+0.55). Accepted.

- **Step 6, the closing (2026-12-28).** Every family is drawn by season1's documents, and the six points of its plan
  (`docs/superpowers/plans/2026-12-23-family-over-the-world.md`, "The end of step 6") hold: step 6 is done. Point 2 says
  what its captures did not reach.
  1. *After the scene only documents and 3D items draw, but for the sands and the smoke.* Holds for the scripted
     frames: every frame of a game scene's script (`GuiScene`, `support/GuiAudit.h`) and of the front end's
     (`FrontEndScene`) is audited, `GuiAuditTest` holds the audit, and `DocumentCoverageTest` makes every document of
     season1 draw in an audited frame. Two are drawn only by other suites: `mantener.rml`
     (`test_options_panel_scenes`) and `carta-escribir.rml` (`test_season1_friends`).
  2. *In the real client, the ported 2D switched off after the scene (`--audit-gui`) changes no pixel.* Holds for the
     460 captures of 2026-12-28 (7f2cb486): 0 px, and the audit found nothing to take out. A shim drew one frame of the
     running client three times at a stopped clock: with the audit, without it, and with it again as the control.
     - 384 are 48 screens on season1 and the example skin, OpenGL and SDL GPU (lavapipe), 1024 x 768 and 1920 x 1080:
       the bar, the inventory, the character, the chat, the tooltips, Alt, /move, the notices, the party, the commands,
       the guild's three tabs, the friends with a letter open, the Esc menu, the options' four tabs, the shop, the
       vault with its keypad, the trade, a personal shop, the trainer, the NPCs' dialogs, the chaos box, the entries of
       Devil Square and Blood Castle, the siege's windows, Crywolf's and the jewel mix. 16 more are the maps of Blood
       Castle, Devil Square and Chaos Castle, on four of the eight configurations.
     - 60 leave the scene's 3D out, because it moves between two draws of one frame (the control changes as many pixels
       as the audit, or more): the login and the selection on the eight configurations, their menus, the rooms, the
       account window, the credits and the character's creation at 1920 x 1080, and the status icons with the duel and
       the war, F1's help, the inventory over them, window 0x2000 and the golden archer's on four.
     - The control that must differ does: without the siege's smoke, which the audit leaves, 621 022 to 1 733 134 px
       change.
       That smoke still had Tarkan's sands as its textures. With its own (3cd5631a), the siege and Crywolf again, on
       OpenGL at 1024 x 768: the audit 0 px, and 619 476 and 662 049 px without the smoke.
     - Not audited: the two loading screens, which end no scene. They are the log's "a frame without a scene end was not
       audited", said once for each run, and `cargando.rml` and `cargando-mundo.rml` draw them.
     - Not every document was open. Among those not reached: Crywolf's contract question, writing a letter, a friend's
       chat, the pets' window, the damage numbers, the duel's request, the guild's positions, the set's tooltip and
       `mantener.rml`. The suites that point 1 names draw them.
  3. *`Ui::GameHudContext` has no batch and no text drawer.* Holds: it has the canvas, the measure of the texts and, for
     the few pieces that draw with what the last one left, `Ui::FramePaint` (a color and a blend). No piece leaves the
     batch in a state for the next any more, so the tests that compared that state with the recorded one are gone.
  4. *CI fails if a file of `game/` outside a list names `Render::SpriteBatch` or `ITextDrawer`.* Holds:
     `check_ported_drawing.py` with `ported-drawing.tsv`, held by `test_check_ported_drawing.py`.
  5. *The list has only the exceptions.* Holds: `Hud/WorldSands` (the HUD's sands and smoke), `Scenes/LoginScene.cpp`
     (the login's backgrounds and sands) and `Scenes/CharacterSelectScene.cpp` (the selection's backgrounds): the world,
     not the interface.
  6. *season1's README names every document with its piece and `contracts.md` every model.* Holds: the README's table,
     `OptionsPanelTest.ContractsFileListsTheModels` holds `contracts.md` to the models' bindings, and it has a section
     for each model the documents name (compared by hand on 2026-12-28).

  The frame time of the pieces drawn over the world is in their entries above (the labels, the damage numbers).
