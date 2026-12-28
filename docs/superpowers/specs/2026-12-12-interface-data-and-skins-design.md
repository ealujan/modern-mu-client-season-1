# The interface as data and skins: RmlUi with the season1 skin, the options panel first

- **Status:** approved by Emanuel on 2026-12-12 08:40Z ("okey, entonces continuemos con el plan", in the project chat,
  after "es demostrativo que a futuro es facil tener otra, no? no digo que vamos a tener dos interfaces"). He reviewed it
  in Spanish as the Claude Doc [Interfaz en RmlUi: datos + pieles](https://claude.ai/artifact/WLeFnDgwYkJd8BcjQRBpr4)
  (rev 14) with pictures; this file is its English form for the repository. Calls he did not make are marked
  "(Claude's call)".
- **Plan:** [2026-12-12-interface-data-and-skins.md](../plans/2026-12-12-interface-data-and-skins.md), steps 0 to 3.
  Steps 4 to 6 get their own plans when they start.
- **Amends:** the [HD interface design](2026-12-07-hd-interface-design.md) of 2026-12-07 and its correction in PR #13
  (§ What this changes in the HD design).
- **Measured on:** `main` at `9e9a088`; the identical copy on the spike branch `claude/project-thread-kbpaki` at
  `7645886`.

## The ask

- 2026-12-10 15:57Z: rebuild every interface in RmlUi, identical to today's client. Done on the spike branch.
- 2026-12-10 23:57Z: "que sea facil de customizar [...] o que sea facil de desacoplar por una nueva".
- 2026-12-11 00:28Z: he must be able to change it himself, by editing files, without C++ and without building on
  each change. 00:29Z: players must not: "que el cliente ya lo tenga compilado".
- 2026-12-11 00:23Z: finish the identical copy first, then this. 19:43Z (card): "Pasar a datos + pieles".
- 2026-12-11 20:08Z (card): "season1 fija, una piel tuya". season1 stays identical to the original; his redesign goes
  in another skin; the player's build carries the skin chosen when it is built; no skin choice for players for now.
- 2026-12-11 04:39Z to 2026-12-12 00:47Z: a new options panel (Esc), modeled on MuMain's tabbed window, in the art of
  our login options window. He approved its look and its size ("esta bien", 00:47Z) and asked for the interface size
  row (22:43Z).
- 2026-12-12 08:34Z to 08:40Z: the options panel comes first, right after the base (the order in the picture
  `modernizacion/datos-pieles/6-orden-panel-primero.png`, project files). The example skin is a demonstration that
  another look is easy; the game ships one interface.

**Why.** Redesign a window (move it, change its art, colors and letters) by touching only its skin, and be able to swap
the whole interface for a new one without touching the game.

## What exists today

1. **main.** The interface is ported code: about 100,000 lines that draw quads in 640 × 480 reference units into
   `Render::SpriteBatch`, and the same functions decide where each click lands. main draws with OpenGL or SDL GPU
   (`Render/Gl`, `Render/Gpu`, ADR 0034) and places the 2D on canvases (`Render::CanvasTransform`, ADR 0031) capped by
   the interface ceiling and the `[Video] InterfaceScale` preference (75 to 150 %). RmlUi is not in main.
2. **The identical copy** (spike branch, never merged). 70 RmlUi documents draw the whole interface with 0 pixels of
   difference: bar, windows, chat, balloons, tooltips, login, selection. It is a recording: the ported code still
   computes everything and records each piece (place, image, text); the document puts it in the same place. Positions
   are fixed in each `.rml`; dialogs, chat and tooltips replay draw calls in order; clicks are still the ported code's;
   it draws through an OpenGL-only renderer (`app/Spike/RmlGlRenderer`) behind environment variables. It proved
   RmlUi gives the same pixels. It cannot be redesigned. What it brings to main: its elements `mu-img` and `mu-text`
   (`app/Spike/MuImage`, `MuText`), which repeat the original's arithmetic to the fraction of a pixel, and its capture
   scripts.
3. **The HD design on main** (2026-12-07, corrected by PR #13) already chose MuMain's shape: an `engine/Gui` module that
   hosts RmlUi, a view model per window filled by the game each frame, an intent per player action, a `game/Gui` module
   that binds them to documents, and a parity check (same packets, same state, same `rand()`) before a family's ported
   drawing is deleted. What changes now is the look: the first skin is season1, today's, not the HD theme `mu`.

## Approaches

| Approach | What it is | Why or why not |
| --- | --- | --- |
| **Data + skins (chosen)** | The game fills a view model per window and serves its actions; a skin is a folder of `.rml`, `.rcss` and art | What MuMain does and what the HD design said. Moving a button in the skin moves its click. Testable without a screen, by packets and state |
| Keep the recorded copy | Make the spike's 70 documents editable | Cheapest, but places and clicks stay in C++: changing a window still means C++ |
| Lua drives the interface | Scripts decide what shows and what a click does | Freest, but what the server sees (packets, `rand()` order) would move into scripts, which are harder to test. Kept for later, for skin logic only |
| Our own JSON format | Windows described in our data, our layout engine | RmlUi already does layout, styles and events |

## Goals

1. A window's look, place, art, colors and letters live in its skin; changing them needs no C++ and no rebuild in a
   development build.
2. season1 gives the same pixels as today's client, window by window, and is the fallback for any window a skin lacks.
3. One behavior: whichever skin draws a window, the same click sends the same packet at the same point of the step.
4. Players cannot edit the interface: the shipped executable carries its skins inside.
5. The options panel is the first window built this way, with the look he approved.

## Non-goals and anti-goals

- Not here: the HD look (theme `mu`, upscaled art, smooth letters) of the 2026-12-07 design, which may come later as
  another skin; Lua in skins; players choosing or adding skins; any change in what the server sees; the 180-pixel chat
  window that cuts words (fixed when its family moves).
- A failure even if it runs: a season1 window one pixel off the ported one; a skin that changes a packet or the
  `rand()` stream; an interface file loose in a player's install; a broken document that takes the game down.

## Constraints

- What the server sees does not change: packets, their bytes and their timing.
- RmlUi 6.3 from vcpkg (the pinned baseline's `rmlui` port, `freetype` feature by default), MIT. ADR 0036 records it.
- ADR 0028: an outside library has one owner. RmlUi is private to the `Engine` library: only `engine/Gui` includes it.
  `game/Gui` binds through `engine/Gui`'s own interface, so the `Game` library never sees an RmlUi header (Claude's
  call; a second owner would mean a second RmlUi state in the process).
- The layers of `Client/modules.tsv`, CODING_RULES, English, few comments, stacked PRs, never merged without him.
- MuMain has no license: its behavior and structure are a reference, never its code or its RCSS.

## The design

The game says **what** there is and what happens on each click. The skin says **how** it looks. Between them, each
window has a contract: the data it shows and the actions it can ask for.

### 1. The data of each window

- **View model:** a plain struct the window's module fills each frame, with no RmlUi type in it. The bar carries life,
  mana, experience, AG, the potions and the skill's icon; the options panel carries every setting and its choices.
- Texts come composed as the game composes them ("Zen: 1,000,000"), converted from Windows-1252 to UTF-8
  (`Core::DecodeWindows1252`).
- What decides a color or an art today goes as a **kind**, not a color: an excellent item is `excelente`, and the skin
  decides that it is green.
- What the game computes from state (where a tooltip opens, which cell is free) goes as data: the item's rectangle,
  not the final pixel.
- The model is filled at the point of the frame where the window is drawn today. The ported drawing draws `rand()` and
  reads the protection table while it draws, and that order stays.
- **Intent:** each player action is the function that validates and sends ("use potion 2", "buy at cell 14"), taken
  from the window's ported step without changing it.
- **The contract file:** `Client/assets/Interface/contracts.md` lists each window's model name, fields and actions. A
  test generates it from the bindings and fails when the file differs, so it is always current (Claude's call).

### 2. Modules and libraries

| Where | Layer | What it holds |
| --- | --- | --- |
| `engine/Render`: `Render::GuiDrawList` | 4 | The documents' output as data: meshes (position, premultiplied color, UV; indexed triangles), textures, commands (mesh, translation, texture, scissor). Backends read it, as they read `SpriteBatch` |
| `engine/Gui` (new, `Engine` library) | 5 | The only module that includes RmlUi. `GuiHost` (one context per screen, documents' lifetime, input in, "the interface took it" out), the render interface that writes a `GuiDrawList`, the system interface (the game's clock, the log), the file interface (skin folder or embedded), the skin loader with fallback, reload, the debugger, the season1 elements, and `GuiModel`, a binding interface with no RmlUi type in it |
| `engine/Render/Gl`, `engine/Render/Gpu` | 5 | Each draws a `GuiDrawList` with a premultiplied-alpha pipeline and scissors |
| `game/Gui` (new, `Game` library) | 10 | One binding per window: its view model's fields and its intents onto a `GuiModel`; which document opens when. Above the feature modules, below `game/Scenes` |
| `app/` | | The skin's name (`--skin` in development builds), the embedded skins, the reload key |

The draw list sits in `engine/Render` so both backends can read it without seeing `engine/Gui` (same layer, which
`check_layers.py` forbids). **Frame order:** `Frame::SceneCanvas` gains the draw list and a `flushGui` beside
`flushSprites` and `flushModels`. A scene that draws a document at a window's point flushes the sprites, has the host
render that document into the list, and flushes it; so what is above and below the window (3D items, other windows,
the cursor) stays as today (Claude's call on the mechanism).

### 3. Skins

- A skin is a folder `Client/assets/Interface/skins/<name>/`: one `.rml` per window with a fixed name (`opciones.rml`,
  `barra.rml`, `inventario.rml`...), its `.rcss` and its art.
- A skin may bring **only some windows**; the others come from season1. A new skin can start by changing the bar alone.
- **season1** uses its own elements (`mu-img`, `mu-text` and whatever else the families need), moved from the copy,
  which repeat the original's arithmetic. A new skin may use RmlUi's common elements: images, boxes, smooth letters of
  any size, transitions.
- season1 takes its art from `Data/Interface`, which ships with the game. A new skin brings its PNGs in its folder.
- **Scale:** documents stand on the client's canvases. season1's elements map reference units through the
  `CanvasTransform` of their canvas, as the copy does; a new skin's `dp` is the same canvas magnification. So the
  interface size preference applies to every skin, season1 included.
- **Places:** the skin decides where each window goes. The game says which windows are open; season1 repeats today's
  rule (the inventory moves aside for its neighbor). For 3D items and tooltips the game reads back from the document
  where each grid ended up instead of computing it.

### 4. Clicks and keys

- Events go to the documents first. A click on an element with an action calls its intent and goes no further.
- A click no document takes goes to the windows still ported, then to the world.
- The intent runs at the point of the game's step where the click fires today, so packets and their order are the same.
- Items are picked and placed as in the original, one click to take and one to drop; RmlUi's drag and drop is not
  used.

### 5. How he edits a skin (development builds only)

- He runs the client from the repository and it reads the skin from its folder.
- The skin reloads when a file is saved and with Ctrl+R. A change of style keeps the window's state; a change of
  `.rml` reopens it; a change of art reloads it.
- Another key opens RmlUi's debugger: each element, its style, its box and its events.
- A document with an error goes to the log and the window falls back to season1, so the game never breaks.
- `--skin <name>` picks the skin at start. A short guide, "Cómo cambiar una ventana", and an example skin to copy come
  in step 5.
- A development build is one built with the CMake option `MU_SKIN_FOLDER=ON`, the default of the local presets; the
  release packages build with it off (Claude's call).

### 6. Players do not touch it

- The shipped build carries its skins **inside the executable**: at build time the chosen skin's folder and season1
  become program data, and RmlUi reads them from memory through its own `Rml::FileInterface`.
- No interface file in the install; no reload, no debugger, no option to read another folder.
- Not impossible to break (someone could patch the executable), but it stops casual edits, which is what he asked.
- Each redesign ships as a new client version.

### 7. The options panel

- **Look** (approved 2026-12-12 00:47Z): the art of the login options window (`op2_back1` top, `op1_back2` bottom,
  `op1_back3/4` sides, `op1_stone` fill), tabs from `op1_b_all`, fields and lists from `op2_volume1` with a gold
  triangle, checks `op2_ch`, sliders `op2_volume1/2/3`, the `exit_01` close button and a Cerrar button. 360 × 265
  texels at 5/6 of a reference unit per texel, on the Hud canvas: 600 × 442 pixels at 1080p and 100 %. Pictures in the
  project files, `modernizacion/opciones/tamano-interfaz/mas-grande/`.
- **Tabs and rows** (only settings the client has): Pantalla (Resolución, Modo de pantalla, Tamaño de la interfaz 75
  to 150 % in steps of 5, Sincronía vertical, Límite de FPS), Gráficos (Escala del 3D, Nitidez, Brillo de ítems),
  Sonido (Volumen, Efectos, Música, Aviso de mensaje privado), Juego (Ataque automático, Barra de ayuda, Dragones de
  la barra). A gold mark under the size slider shows where this screen stops growing, with a hint line past it
  (Claude's idea, shown and not vetoed).
- **Behavior:** applies at once what the client can change while running. Resolution, display mode and the interface
  size apply at the next start until step 6 of the resolution plan. It saves what changes to `config.ini` (a writer
  that changes only those keys and keeps the rest of the file), replaces both options windows of today (the login's,
  `FrontEnd/OptionsWindow`, and the game's, dialog `0x93`), and sends the server the same option packet (`C1 F3 30`,
  `SaveTheOptions`) at the same moments as today.

## Order of work

Each step is a small PR stacked on the one before; he merges.

| Step | What | What he sees |
| --- | --- | --- |
| 0 | This spec and its plan | documents only |
| 1 | RmlUi in main: the vcpkg dependency, ADR 0036, CI on Linux and Windows | nothing changes |
| 2 | The base: `GuiDrawList` and both backends, `engine/Gui`, skins from a folder or embedded, fallback, reload, debugger, `--skin`, the season1 elements | a test document, nothing else |
| 3 | The options panel: its model, intents, season1 document, the config writer; both old options windows retired | the approved panel, in the game and at login |
| 4 | The bar in season1: model, intents, document; its ported drawing deleted | identical to today |
| 5 | The guide and the example skin (pictures first) | the example skin, when he picks it |
| 6 | The rest by family, in the copy's order: inventory and grids; character; shop, vault, trade and chaos; party, guild and friends; chat, notices and balloons; tooltips; dialogs; events and siege; login, selection and loading. Two PRs each: one splits the model from the drawing (no visible change), one adds the document and deletes the ported drawing. What is drawn over the world (names, health bars, damage numbers, world texts, the cursor, the map banner) comes last | identical, family by family. Every family is drawn by documents (2026-12-28); the step is not closed (ADR 0036, "Step 6, the closing") |

## Testing

A window moves to season1 only when it gives the same pixels and does the same as the ported one:

- **Vertices, without a screen.** From the same state, a test compares the quads season1's document produces with the
  ported drawing's. Before a family's ported drawing is deleted, its vertices are kept as test data, so the check
  outlives it. Runs in CI, no GPU.
- **Captures.** The copy's scripts, world in black, at 1024 × 768 and 1920 × 1080: 0 pixels of difference. The audit
  mode (only RmlUi draws) shows nothing ported is left. Pictures to him before each family.
- **Behavior.** Scripted scenes against the test server (open the inventory, move an item, buy, sell, trade, send a
  chat line, answer each dialog): packets, state and `rand()` equal to those recorded with the ported window.
- **Skins.** A test loads every document of every skin and fails on an RmlUi error or on a field or action its
  contract lacks.
- **Both backends.** The tests that compare OpenGL with SDL GPU add frames with documents.
- **The options panel** has no ported version to match: its document is checked against the approved mockup by
  capture, its rows by model tests, the config writer by round trips, and the packet by the existing dialog tests.

## What this changes in the HD design (2026-12-07)

- The first and only shipped skin is season1, identical to today; the HD theme `mu`, the upscaled art and the smooth
  letters are a possible later skin.
- The interface scale is the resolution plan's preference (`[Video] InterfaceScale`, 75 to 150 %) and applies to every
  skin; the HD design's `UiScale` is gone.
- Its milestone order (M2 to M8) is replaced by § Order of work. Its modules (`engine/Gui`, `game/Gui`), view models,
  intents and parity suite stand, with the draw list moved to `engine/Render` and RmlUi private to `Engine`.

## Claude's calls, for him to check

- RmlUi private to `Engine`; `game/Gui` binds through `engine/Gui`'s `GuiModel`.
- `Render::GuiDrawList` in `engine/Render`; documents drawn at their window's point by flushing as the 3D does.
- The contract file generated and checked by a test.
- `MU_SKIN_FOLDER` marks development builds.
- Models carry composed texts and kinds, not colors or final positions; season1 keeps the game's one-bit letters.
- The copy's code is not merged; only its season1 elements and capture scripts move to main.
- Reload on save and with Ctrl+R.
