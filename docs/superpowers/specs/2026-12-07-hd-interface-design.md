# Modern HD interface: MU's look on RmlUi, sharp from 1080p to 4K

- **Status:** design for Emanuel's review. Route C, the whole interface on RmlUi, chosen by him on 2026-12-07 17:09Z
  (§ Approaches). Docs only; no code starts before he merges this.
- **Plan:** [`2026-12-07-hd-interface.md`](../plans/2026-12-07-hd-interface.md).
- **Amended by:** the [interface as data and skins](2026-12-12-interface-data-and-skins-design.md) (2026-12-12): the
  shipped skin is season1, `[Video] InterfaceScale` takes the place of `UiScale`, and its order of work replaces M2 to M8.
- **Builds on:** the wide screens work ([spec](2026-12-04-wide-screens-design.md), ADR 0031, PRs #715, #716, #718 and
  #719, merged on 2026-12-07, main `96c58c5`).

## The ask

Emanuel, 2026-12-07 15:57Z: "necesito que me hagas un plan detallado [...] que sea exhausto y quiero modificar la
interface, quiero modernizarla pero sin que pierda el toque del original, es solo un spec bien detallado y
alternativas y cuales quedarian mejor, por favor que sea librerias populares y si queres, inclui de pego, pero la
idea es que usemos una interface hud moderna manteniendo la impronta del original, en hd, etc". Then, at 16:00Z and
16:01Z: "podes incluir mumain, y otros mu, openmu etc" and "entiendo que https://github.com/mikke89/RmlUi es una
pero hay varias mas, populares". After the first version of this spec: "seguro que RmlUi es la alternativa? porque
te había pedido varias otras también" (17:08Z, answered by the full table of § The library), route C on the card
(17:09Z) and "también incluí en el plan HD" (17:10Z: the HD art and text are part of every milestone).

**How this was read.** "inclui de pego" is taken as "incluí de paso" (while at it, also include), and his next two
messages say what to include: MuMain, OpenMU, other MU clients, and RmlUi among several popular libraries. "hub" is
read as HUD.

Earlier decisions, and what became of them:

- 2026-12-04 16:15Z (`sixty-fps-own-behavior`): fidelity binds the original mode only; a new feature is opt-in,
  has its own behavior and is modelled on how other clients do it. (The original mode is gone; see the last item.)
- 2026-12-04 20:16Z to 21:19Z (wide screens): each 2D piece anchored to its edge at one uniform scale, the bottom bar
  whole and centered, the life and mana orbs never stretched or cut, letters as at 1,024 × 768.
- 2026-11-27 (`mutools-studio-design`): he rejects templated looks ("AI slop") and light pages; he likes Alegreya and
  Alegreya Sans.
- CODING_RULES § 10: look for a library first (vcpkg, Context7); a heavy dependency takes an ADR; he dislikes
  vendored code.
- 2026-12-08 (ADR 0032): the original mode is removed; the client is modern and single, and only the packets and the
  timings the server checks stay fixed. This revision of 2026-12-09 follows it: one interface, swapped family by
  family.

**Intent.** Play at 1,920 × 1,080, 2,560 × 1,440 and 3,840 × 2,160 with an interface that reads as MU at first
sight (the stone bar, the red and blue orbs, the slot grid with 3D items, gold titles) but is sharp, legible and,
where it helps, behaves like a 2026 interface. There is one interface; the packets and the timings the server checks
do not change.

## What exists today

Measured on `main` `fc259d4` and on the wide screens stack's top (`feat/wide-screens-front-end`).

1. **The interface is a port, not a toolkit.** About 100,000 lines draw and step the 2D: `game/Ui` 21,800,
   `game/Hud` 13,173, `game/Scenes` 11,897, `game/FrontEnd` 8,360, `game/Tooltips` 6,385, plus the windows inside the
   feature modules (`Guild`, `CastleSiege`, `Events`, `Chat`, `ChaosMix`, `PersonalShop`, `Messenger`, `Quests`,
   `Party`, `Pets`, `Warehouse`). Each function reproduces one of main.exe's (06 § HUD y ventanas onward) and draws
   quads in 640 × 480 reference units into `Render::SpriteBatch`, a CPU-side list of vertices and draw commands
   (texture slot, the original's three blends, the alpha test) that `Render/Gl/GlSpriteRenderer` flushes.
2. **The layout.** At the original's five sizes the 2D stretches per axis (Original; ADR 0032 removes this). At any
   other size the wide screens stack lays it on three 640 × 480 canvases at one scale `s = min(W / 640, H / 480)`,
   anchored left, center and right (Anchored, ADR 0031). `canvas-sites.tsv` lists the 146 functions of the game that
   draw 2D with their canvas, and `check_canvas_sites.py` keeps it complete: it is a ready inventory of every piece.
3. **The art is the original's and small.** `Client/assets/Data/Interface` holds 272 textures (144 `.ozj`, 128
   `.ozt`), 5.25 megapixels in all, none longer than 512 pixels, 234 of them not a power of two:

   | Kind | Files | Megapixels | Share of the pixels |
   | --- | ---: | ---: | ---: |
   | Login and loading pictures, stored as tiles (`lo_back_*`, `im*_*`, `LSBg*`) | 24 | 3.48 | 66 % |
   | Window backgrounds, frames and the bar's strips (`Menu01..03`, `Item_Back*`) | 41 | 0.75 | 14 % |
   | 256 × 256 atlases (skills, commands, status icons) | 6 | 0.39 | 7 % |
   | Map name banners, 166 × 90, with painted lettering | 19 | 0.28 | 5 % |
   | Mid-size panels | 25 | 0.18 | 3 % |
   | Buttons and button sheets, some with painted "OK" | 37 | 0.09 | 2 % |
   | Icons and cursors of 40 pixels or less | 120 | 0.06 | 1 % |

   The JPEGs are near lossless (4:4:4, quantisation entries 1 to 3), so there are no compression blocks to repair.
   Some opaque JPEGs are drawn additive or with black as the empty color.
4. **The magnification is the problem.** At 1,920 × 1,080 `s` is 2.25, at 2,560 × 1,440 it is 3 and at
   3,840 × 2,160 it is 4.5. A 256 × 48 strip of the bar covers 576 × 108 pixels at 1080p and 1,152 × 216 at 4K.
5. **The text is one bit.** `Render/Text/FreeTypeRasterizer` renders `FT_RENDER_MODE_MONO` with the v35 interpreter,
   to match the original's `CreateFontA` with `NONANTIALIASED_QUALITY` (Q-C76). The face comes from
   `[Video] FontFile`; the original's is the system's (Arial on the Windows XP probe). In Anchored the letters are 19
   pixels tall at 1080p (his choice), with stair-stepped edges. Each text is rasterised into 256 × 32 boxes
   (`TextBox.h`, the original's 0x465a00) and `TextCache` keeps at most `TextBoxHeight` rows of a cell: a cell taller
   than 32 pixels is cut. In Anchored that already happens to the big bold font at 1,080 rows (2 (19 − 1) = 36) and to
   the normal letters at 3,840 × 2,160 (38); worth its own fix on the ported path only if M8 is far off, because that
   path is deleted there (the documents never use these boxes).
6. **3D inside the 2D.** The items of the inventory, the shops and the trade are 3D models drawn in small viewports
   inside their windows (`ScreenLayout::PanelViewport`). They are already resolution independent.
7. **The options.** The game's Options window (dialog `0x93`) has rows MuRet added under the original's: 60 FPS and
   the bar's dragons. `[Video]` holds `Width`, `Height`, `DisplayMode`, `Pacing`, `MaxFps`, `VSync`, `FontFile`,
   `BoldFontFile` and `BarDragons`.
8. **The tests are headless.** CI has no GPU. The 2D is pinned by tests that read the batch (vertices, commands)
   and by goldens; only `tests/render_gl` needs a context.

Four sample images made from the real textures were shown to Emanuel in the thread on 2026-12-07 (the bar, the
text, the inventory background and six pieces, before and after at 1080p; scripts and images in the project files,
not in the repo). They use a stock 4× model with no clean-up, on purpose: the frames, claws and dragons come out
clean, while the painted "Q W E" and "OK" letters and the dotted gold lines melt. That is the evidence behind the
art route below.

## What other projects do

Read on 2026-12-07 (primary pages where a link is given; the full research notes are in the project files).

### MU clients

| Project | Interface technology | What it did |
| --- | --- | --- |
| [MuMain](https://github.com/sven-n/MuMain) (the OpenMU project's C++ client, Season 6 source) | **RmlUi 6.3** since autumn 2026 ([docs](https://github.com/sven-n/MuMain/blob/main/docs/rmlui-ui-system/README.md): "The legacy UI migration is complete: RML/RCSS owns presentation and layout, while C++ owns game behavior, view models and engine integration"). Dear ImGui only for its developer editor | Replaced its whole 2D with RmlUi documents and deleted the old toolkits. The original look is a **theme** (`legacy`, the default), beside `modern` (flat, new layouts) and `classic` (the 0.97 art). Live 3D (items, previews) stays native, shown through render targets. Scale: 640 × 480 reference, `min(W / 640, H / 480)` capped at 2 to 2.25 per region, times a `UIScalePercent` of 75 to 150. HD art: texture packs that mirror `Data/`, 2× or 4× with the logical size kept, per-file fallback to the original |
| [OpenMU](https://github.com/MUnique/OpenMU) | none | A server. Its client is MuMain |
| [xulek/muonline](https://github.com/xulek/muonline) (C#, MonoGame) | its own control tree, 1,280 × 720 virtual screen | A new dark HUD with bars instead of orbs: the layout family is MU's, the signature is gone |
| [NextMU](https://github.com/kuncarous/nextmu) | NoesisGUI (commercial, XAML) | Dormant |
| Webzen | in-house until Season 6; Scaleform GFx (Flash) from about Season 8 or 9 (not verified beyond forum thread titles) | The bar with a red orb on the left and a blue one on the right, the slot grid with 3D items and the windows docked on the right survive every generation; the chrome changes |

What MuMain's migration teaches, from its own pull requests and documents:

- **Fidelity had to be proven with pairs of screenshots.** Its first port drew text 1.5 times too large, glyphs 2 %
  wider than the old renderer's (wraps moved) and gold text in blue (byte order). It took 113 scripted scenarios at 8
  window sizes, 987 and later 3,840 paired captures, to bring the legacy theme within 1 to 2 pixels.
- **Draw first, logic later.** In the largest step "native classes keep state, logic, hit tests and input; only their
  drawing is replaced" (PR #656).
- **Two themes are a standing tax:** every window change is made in each.
- **A fork that made an "Ultra-HD interface"** with Real-ESRGAN plus a redrawn frame kit lists what goes wrong: seams
  between the bar's pieces, color fringes from pixels under alpha 0, black-keyed JPEGs drawn solid, and rounded
  buttons that were tried and then reverted to the original shapes.
- **Library limits it wrote down:** no `text-shadow` (use `font-effect`), `font-family` not inherited reliably, a
  slider inside a scaled panel computes the wrong value, sprites bleeding into their neighbours until the coordinates
  were kept half a texel inside, `dp` and `px` drifting apart at any scale other than 100 %.

### Remasters of other classics

| Case | Technique | Outcome |
| --- | --- | --- |
| Diablo II: Resurrected | same layout repainted at high resolution, a key that switches to the legacy picture, a large font option | the reference for "still the same game"; its art moved back toward the original after the alpha |
| EverQuest (2023) | a new UI engine swapped in window by window with the same look | shipped with four windows converted; the old ones kept working beside them |
| DevilutionX, OpenRCT2 | the original's own UI code, one uniform scale | kept the feel at no cost; pixels magnified |
| Ultima Online | a redesigned client beside the classic one | the redesign never passed half of the players |
| World of Warcraft Classic (2026) | modern UI code shared with the classic interface, no way back | player pushback |
| Warcraft III: Reforged | redesign promised, original removed | the cautionary case |

**The pattern.** The steps that keep the feel stack, cheapest first: one uniform scale with anchors (done), text at
the screen's own resolution, the same art at 2× or 4× with the logical size frozen, and only then a declarative UI
layer for what needs new behavior. Every backlash came from replacing the original without a way back, or from moving
what players reach for without looking.

## What "the original's touch" is

The signatures the interface must keep, each checkable against the research and the traces of the original at
640 × 480:

1. The bar at the bottom center, the **red life orb on the left and the blue mana orb on the right**, the liquid
   falling from the top, the number over it.
2. Between the orbs, the potion slots with their counts, the current skill, the AG gauge, the small buttons and the
   experience strip.
3. **Carved stone and dark metal with gold line work.** Texture, never flat color.
4. Windows **docked on the right**, 190 reference units wide, side by side, the world visible at their left.
5. The **slot grid**: square cells, items that span several, each a small lit 3D model, the tints for "fits here" and
   "does not".
6. The equipment slots around the body.
7. **Text that carries meaning by color** (`Ui/KitColors.h`: white, blue, gold, green item names; gold titles; red
   warnings).
8. Tooltips as a dark box of centered colored lines.
9. The chat at the bottom left, the messages at the top left, the map name banner in its painted italic.
10. The gauntlet cursor and its variants.
11. The login, the server list and the selection as stone lists over a 3D scene.

## Goals

1. **Sharp at 1080p, 1440p and 4K:** no magnified pixels in the bar, the windows, the icons and the cursor, and
   smooth letters, with every piece where the original has it.
2. **Piece by piece, each piece whole:** the RmlUi interface replaces the ported 2D one family at a time. Each piece
   lands whole (its documents, its HD art, its behavior) and its ported drawing is deleted in the same PR.
3. **Modern where it pays:** a UI scale that the player sets, tooltips and lists that size to their content,
   transitions, a settings screen (resolution, display mode, scale, FPS, volume), built on RmlUi.
4. **One behavior:** whether the ported code or a document draws a window, the same click sends the same packet. A
   scenario suite proves it, with its expectations recorded from the ported piece.

## Non-goals and anti-goals

- **Not in this plan:** HD textures for the 3D world (models, terrain, effects); a new art direction or a second
  theme; gamepad navigation and couch-distance text (26 pixels at 1080p does not fit the original's layout); free
  floating windows (the map's own window aside); Korean, Chinese or other scripts (the texts are Windows-1252 today;
  the design leaves the door open); any gameplay feature other than the interactive map of § 8; server changes;
  publishing the HD art outside this repository; making the ported interface itself sharper (route A, not chosen).
- **A failure even if it runs:** an interface that looks like a different game (bars instead of orbs, flat panels, a
  moved bar); raw AI upscales shipped as final (melted gold lines and letters); within a family that has moved, a
  blurry piece (the per-file fallback is allowed only while a file waits for review; between families a mixed look is
  expected until M8); a font that overflows its boxes; a piece no test runs; a document that answers a click
  differently from the ported piece it replaced.

## Constraints

- Modern, with the server's contract intact (ADR 0032 § 8): the packets and the timings the server checks do not
  change. The look and the rest of the behavior are free and come from what plays well and from how MuMain and
  others do it; a departure needs an ADR only if it changes what the server sees or a global decision.
- Dependencies through `vcpkg.json`, checked with Context7, an ADR for the heavy one, no vendored code. If the pinned
  baseline lacks a port or a version, moving the baseline is its own PR that runs the goldens.
- The engine's rules hold: the library split of ADR 0028 (an outside library has one owner or is shared), the layers
  of `modules.tsv`, no SDL or OpenGL outside their libraries, hidden visibility, MSVC `/W4` and GCC warnings as
  errors (third-party headers as system headers).
- English; few comments; no magic numbers; lint before each push; milestone PRs, stacked when they share files; never
  merged without his consent.
- The art is Webzen's. An HD pack is a derivative with the same status as `Client/assets/Data`: it stays in this
  private repository. Only models with a permissive license make it (allow-list in the pipeline's README).

## Approaches

### The route (his choice)

| | Route | What he gets | Cost and risk |
| --- | --- | --- | --- |
| A | HD only. The ported windows stay as they are; the art comes from an HD pack and the text is smooth | The original interface, sharp. Nothing moves | Lowest: no new library. Nothing "modern" |
| B | HD first, then a modern layer on RmlUi, piece by piece | A within a few PRs; then each window moves to RmlUi, with A's drawing as the fallback | A's cost, then a second way of drawing each window |
| C | **Everything on RmlUi, as MuMain did (chosen)** | The modern interface on one library, with MU's look as its theme | The ported interface and the RmlUi one live side by side until M8, one family per PR, so a mixed look lasts until then |

**Chosen: C**, his tap of 2026-12-07 17:09Z (the card recommended B). What C means here, against MuMain: MuMain deleted
its old drawing and re-created the original look as a `legacy` theme on RmlUi, then spent 3,840 paired screenshots
matching it. MuRet, like MuMain, ends with one RmlUi interface. It still needs no `legacy` theme and no pixel matching,
because nothing promises the old pixels any more: its interface has one theme, `mu`, MU's look in HD. The HD art pack
and the smooth text are still needed, and only the documents use them.

### The library for the modern layer

Every popular option was checked on 2026-12-07: license files, release notes and vcpkg port manifests read live
(`microsoft/vcpkg`, `ports/<name>/vcpkg.json`); stars from page copies of September to December 2026. "SDL3 + GL 3.3"
says how its output would reach MuRet's frame, which is SDL3 with an OpenGL 3.3 core context and its own loader, and
whether a headless test can read it as the tests read `SpriteBatch` today.

**Libraries made for user interfaces**

| Library | License | vcpkg | SDL3 + GL 3.3 | Can it look like MU? | Who uses it | Verdict |
| --- | --- | --- | --- | --- | --- | --- |
| **[RmlUi](https://github.com/mikke89/RmlUi)** 6.3 | MIT | `rmlui` 6.3 (`freetype`, `lua`, `svg`, `lottie`) | its geometry goes to a `RenderInterface` the client writes (8 functions: vertices, indices, texture, scissor), so it can fill a CPU batch and be tested headless; upstream also ships SDL3 and GL3 backends | yes, natively: `ninepatch` and tiled frames, sprite sheets with a `resolution`, font effects (outline, glow, shadow), transitions, `<progress>` with a clipped fill image (the orbs), drag and drop, a `dp` unit for the UI scale | **MuMain** (its whole interface since autumn 2026), ROSE Online (MMORPG), The Thing: Remastered and Killing Time: Resurrected (Nightdive), Unvanquished, Beyond All Reason, Zelda 64: Recompiled | **chosen**: the only one that is popular, maintained, MIT, in vcpkg, designed for a shipped game's interface and that hands its output to the application. Costs: one lead maintainer (4,400 stars), RCSS is a subset of CSS, no text shaping in the default font engine, effects such as `box-shadow` or blur need more work in the renderer |
| [Dear ImGui](https://github.com/ocornut/imgui) 1.93.1 | MIT | `imgui` 1.93.1 (`sdl3-binding`, `opengl3-binding`, `freetype`) | official SDL3 and GL3 backends; `ImDrawData` is plain vertices, readable in tests | badly: styles are colors, sizes and rounding; stone and gold means drawing every widget by hand. Its FAQ: "Dear ImGui is NOT designed to create a user interface for games" | 77,000 stars; nearly every studio, for tools and debug panels (MuMain's developer editor); player-facing only in a few emulator menus | **no** for the game's interface; **yes** for a future developer overlay |
| [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear) 4.13 | MIT or public domain | `nuklear` 4.13.3 | demo backends for SDL3 and GL3; CPU command list | somewhat: image and nine-slice styles, but fonts baked at fixed sizes | 11,400 stars; tools and small games | no: an ImGui with image skins and the same limits (no retained layout, no animation) |
| [MyGUI](https://github.com/MyGUI/mygui) 3.5.4 | MIT | `mygui` 3.5.4 (only its dummy renderer) | OpenGL 3 renderer upstream; with vcpkg the client writes the render manager | yes: XML skins, layouts, MSDF fonts, high-DPI scale | **OpenMW** (Morrowind's engine: inventory, trade, dialogue) | second best: proven on an RPG, active again in 2026, but a small community (850 stars) and an older singleton design; nothing it does that RmlUi does not |
| [TGUI](https://tgui.eu) 1.13 | zlib | `tgui` 1.8.0 (old) | an SDL3 + OpenGL 3.3 backend; draws by itself | partly: texture themes, aimed at forms | tools and indie apps | no: application widgets; vcpkg five versions behind |
| CEGUI | MIT | none | | historically yes (Ogre games, Torchlight) | | no: unmaintained since about 2022, not in vcpkg |
| libRocket | MIT | none | | | | no: dead; RmlUi is its continuation |
| NanoGUI | BSD-3 | `nanogui` 2019-09-23 (the old repository) | owns its own GLFW window | no: a flat application look | scientific viewers | no: the vcpkg port is from 2019 and it wants its own window |
| [NoesisGUI](https://www.noesisengine.com/) 4.0.1 | proprietary | none | a reference GL render device; the client injects input | yes, the best: XAML, vector art, storyboards | Baldur's Gate 3; **NextMU** (an open MU client) | no: EUR 195 per project for the indie tier, no free tier (ten-minute evaluation sessions), closed SDK that cannot live in the repository |
| [Ultralight](https://ultralig.ht/) 2.0 | proprietary | none | draws to a bitmap or through a GPU driver the client writes | yes, with HTML and CSS | launchers | no: free tier capped at 60 FPS without a JavaScript JIT; closed binary |
| CEF (Chromium) | BSD | none | separate processes, draws to a pixel buffer | yes, a full browser | game launchers and stores | no: several processes and hundreds of megabytes for a HUD |
| Coherent Gameface | commercial | none | vendor SDK | yes | Minecraft, Sea of Thieves, Black Desert Online, Civilization VII | no: AAA middleware, sales contract |
| [Slint](https://slint.dev/) 1.19.1 | GPLv3, royalty-free or commercial | none | wants to own the window; the game would draw inside Slint's frame | yes: own markup, nine-slice images | desktop and embedded apps | no: needs a Rust toolchain, not in vcpkg |
| Qt Quick (QML) 6.12 | LGPLv3 | `qtdeclarative` 6.12.0 | renders into a GL texture through `QQuickRenderControl`; two event loops | yes: `BorderImage`, states, animations | Tibia's official client; many apps | no: Qt's runtime and six DLLs inside the game (today Qt is only the world editor's) |
| Sciter | proprietary | `sciter-js` (binary) | | yes, HTML and CSS | apps | no: closed binary |
| egui | MIT or Apache | none | | | | no: Rust only |

**Building blocks, not interfaces** (what a home-made toolkit would be made of):

| Library | License | vcpkg | What it would give | Verdict |
| --- | --- | --- | --- | --- |
| Clay 0.14 | zlib | `clay` 0.14 | flexbox-like layout that outputs a list of rectangles, texts and images | only if the custom route ever needs reflow |
| Yoga 3.2.2 | MIT | `yoga` 3.2.2 | React Native's flexbox | same |
| NanoVG | zlib | `nanovg` | vector drawing on GL ("not actively maintained") | no |
| Skia 148 | BSD-3 | `skia` 148 | the best 2D and text engine | no: far too heavy for textured quads |
| ThorVG 1.1.4, lunasvg 3.5 | MIT | `thorvg`, `lunasvg` | SVG and Lottie rasterised to textures | only if the frames are ever redrawn as vectors |
| SDL3_ttf 3.2.2 | zlib | `sdl3-ttf` 3.2.2 (`harfbuzz`) | text with shaping, fallback fonts, SDF | later, for scripts that need shaping; its GL text engine is not released |
| Rive runtime | MIT (runtime) | none | animated vector pieces from the Rive editor | no: ties the art to one vendor's editor |
| litehtml 0.10 | BSD-3 | `litehtml` | HTML layout for rich text | no |

**Our own code (the custom route).** Keep the ported windows and `SpriteBatch` and add only small pieces: the HD
art, smooth text, a nine-slice helper, maybe Clay or Yoga where something must reflow. It is route A of this spec and
the cheapest way to make the existing interface sharp. As the base for the new interface it loses: a widget layer
with focus, scrolling, text fields, transitions and data binding is what RmlUi already is, and CODING_RULES § 10
forbids rebuilding it.

**Ranking for this client:** 1. RmlUi; 2. MyGUI (if RmlUi ever fails the spike of § Milestones); 3. Dear ImGui, only
for a developer overlay. **What would change the pick:** paying for a license and accepting a closed SDK would make
NoesisGUI the best looking; giving up a new interface altogether makes the custom route (route A) enough.

**Why RmlUi over the rest:** it is the only popular, maintained, MIT library in vcpkg that is designed for a
shipped game's interface and hands its geometry to the application instead of drawing by itself. Its precedent in this
very game family is public and documented. Its known costs: one lead maintainer, layout that may move a pixel between
versions (pin it, re-bless goldens on upgrade), no text shaping in the default font engine, advanced effects
(`box-shadow`, filters, rounded clipping) that need stencil and framebuffer work in the render interface, and no
one-bit text (irrelevant here: the documents never use it).

### The HD art

| | Route | Result | Cost |
| --- | --- | --- | --- |
| 1 | Raw AI upscale | Frames and pictures clean; painted letters and thin gold lines melt; invented grain on flat stone (seen in the samples) | hours of machine time |
| 2 | **AI upscale as the base, scripted preparation and hand clean-up where it fails (chosen)** | What the well-regarded packs do: the model for the bulk, a person for line work, lettering and seams | the preparation scripts, then per-family review; the letters are set again with a font, not upscaled |
| 3 | Chrome redrawn as vectors | Exact lines at every scale | 60 to 150 hours of drawing and a real risk of drifting from the look |
| 4 | Full repaint by an artist | The best possible | not available |

The split favours route 2: two thirds of the pixels are 24 painted pictures, where the models do well; the hard part
is 248 small files. Pixel-art scalers (xBRZ, hqx) do not suit painted art. Models: `RealESRGAN_x4plus`
(BSD-3-Clause) and `4x-PBRify-UpscalerV4` (CC0) are on the allow-list; the popular UltraSharp, Remacri and HDCube are
CC BY-NC-SA and stay out.

### The HD text

| | Route | Notes |
| --- | --- | --- |
| 1 | **RmlUi's own font engine: FreeType, antialiased, rasterised at the exact pixel size (chosen)** | Comes with `rmlui[freetype]` and uses the FreeType the client already builds. Glyph pages per face and size, kerning, font effects (shadow, outline, glow). Nothing to write |
| 2 | A custom `Rml::FontEngineInterface` over MuRet's `FreeTypeRasterizer` with a smooth mode | Only if the default engine's look fails his review; one more class to keep |
| 3 | SDF or MSDF (`msdfgen`) | For text that scales continuously or glows; softer at small sizes; its vcpkg port pulls Skia by default. Later, if ever |
| 4 | SDL3_ttf with HarfBuzz behind a custom font engine | Worth it only when a script that needs shaping arrives |

The ported one-bit text is not touched: it keeps drawing the pieces not yet moved and goes with the last of them. The
32-row clip of § What exists today belongs to that path, so it is worth a fix only if M8 is far off; the documents
never use those boxes.

### The scale

One rule for the documents: the RmlUi context's density ratio is `s · UiScale / 100`, with `s = min(W / 640, H / 480)`
not capped (his wide screens choice), so at 100 % one `dp` is one reference unit of the original. MuMain caps its
regions at 2 to 2.25 and a fork removed the caps; here the player's setting does that job: 100 % keeps the original's
proportion to the screen, a lower value shrinks the interface and shows more world. The ratio never falls under 1. The
operating system's display scale never enters the formula (SDL3 windows count pixels; multiplying it in is the double
count the MuMain fork had to remove). Each document anchors itself with RCSS (`bottom`, `right`, `left: 50%`), so the
nine anchors a scaled interface needs come with the layout engine and no canvas changes.

## The design

### 1. One interface, swapped family by family

There is no `[Video] Interface` setting, no `--interface`, no `Render::InterfaceKind`, no experimental state that only
the config reaches and no switch while playing. The player sees one interface, and no setting is needed because each
family's documents replace its ported drawing when its PR merges.

- **M1** lands the RmlUi host with no document on it: every frame is unchanged and every golden is green.
- **From M2 on,** each family's PR makes its documents what every player sees and deletes that family's ported drawing
  in the same PR. A piece whose family has not moved is drawn by the ported code as today.
- **The one-bit text path** (`Render/Text/FreeTypeRasterizer` as the ported 2D uses it) goes with the last ported
  piece.

`[Video] UiScale = 50 .. 100` (percent, default 100) and `--ui-scale` apply to the documents and at start. The
settings screen gets a row for it by the last milestone at the latest; a change recomputes the density ratio as a
resize does.

### 2. RmlUi inside the engine

- **The dependency.** `rmlui` from vcpkg with its `freetype` feature (the shape of FreeType the client already
  builds), no Lua, linked as a shared library with one state. A new ADR records it, with the measurements of the
  spike (build on the three CI jobs, frame cost, binary size).
- **`engine/Gui`** (new module, `Engine` library, layer 4 beside `engine/Render`; sees RmlUi, never SDL or OpenGL):
  - `Gui::GuiBatch`: the frame's RmlUi output as data: compiled meshes (position, premultiplied color, UV; indexed
    triangles) and commands (mesh, translation, texture, scissor, and later a transform). Tests read it as they read
    `SpriteBatch`.
  - `Gui::BatchRenderInterface` implements `Rml::RenderInterface` into that batch. `LoadTexture` resolves a name
    through the HD pack (§ 4) and reports the original's size; `GenerateTexture` receives the font pages.
  - `Gui::GuiSystem` (RmlUi's system and file interfaces): time from the game's clock (a fake clock in tests makes
    transitions deterministic), the log, the clipboard through a port; documents, style sheets and fonts from
    `Client/assets/Interface/`.
  - `Gui::GuiHost`: one context sized to the window, the density ratio of § The scale, the documents' lifetime, input
    in (`ProcessMouseMove`, buttons, wheel, keys, text) and "the interface took it" out.
- **`Render/Gl/GlGuiRenderer`** (`OpenGL` library) draws a `Gui::GuiBatch` with a premultiplied-alpha program, after
  the sprite batch of the pieces still drawn by the ported code. The first version supports what textured quads,
  nine-patches, text and scissors need. Transforms, clip masks and layers come only when a document needs them, each
  with its test.
- **Input.** The platform's events go to the host first, then to the ported pieces, then to the world. A click the
  interface took goes no further. `body { pointer-events: none; }` in every document so the empty parts let the
  world through (MuMain's finding). Text input and IME through SDL3's text events.
- **3D inside a document.** The ported pass that draws the items of every open grid (`DrawTheGridItems`, 0x5f7610)
  runs once per frame as today, in its order (the shop's grid draws a `rand()`). A custom element `<item-grid>` only
  reports its rectangle; the host emits one batch command, "the grid items pass", after the documents' backgrounds,
  and the pass runs under a canvas built from each grid's rectangle. The grid numbers and the cursor item follow it.
  No render target in the first version; MuMain needed them because its RmlUi draws last.
- **The composition.** `Client/tools/architecture/modern-pieces.tsv` lists every piece of the interface (from
  `canvas-sites.tsv`'s groups) with who draws it: `ported` or its document. The scene asks the table, per piece,
  who draws and who takes the mouse; never both. A check keeps the table complete and in step with
  `canvas-sites.tsv`. With every row `ported` (M1), the frame is the same batch as before the host.

### 3. The text

- **RmlUi's font engine** rasterises antialiased glyphs at the exact pixel size of each use (the size in `dp` times
  the density ratio) and keeps them in glyph pages; no box of 256 × 32, no one-bit pass.
- **Faces with open licenses,** in `Client/assets/Fonts/` with their license files: the theme's pair for body and
  numbers and for titles and item names, and Arimo (Arial's metrics, the original's face on the Windows XP probe) as
  the alternative. The pair is an open decision (§ Open decisions). `[Video] FontFile` (and `BoldFontFile`) keeps
  serving the ported one-bit text until it goes, and is removed with it.
- **The game's texts** are Windows-1252 bytes; the bindings hand RmlUi UTF-8 through `Core::DecodeWindows1252`.
- **The original's shadowed letters** are `font-effect: shadow(...)` and `outline(...)` (RmlUi has no `text-shadow`);
  colors come from the theme's tokens, which come from `Ui/KitColors.h`.
- **Sizes:** no body text under 8 `dp` (18 pixels at 1080p, the Xbox guideline for PC; 36 at 4K), and at most 10.7,
  the widest the original's layouts hold.
- FreeType's and RmlUi's output change between versions: the font pages' goldens are pinned to the vcpkg baseline and
  re-blessed on purpose when it moves.

### 4. The HD art pack

- **Where.** `Client/assets/DataHd/` mirrors `Data/`: `DataHd/Interface/Menu01.png` replaces
  `Data/Interface/Menu01.OZJ`. `[Video] HdData` overrides the folder. The original files are never touched. Only the
  documents read the pack; the ported code never does.
- **The rule.** A replacement is a PNG whose size is the original's times a whole factor, 2, 3 or 4, on both axes.
  The factor is the quotient; no marker in the file. A file that breaks the rule is refused with a log line and the
  original is used. A missing file falls back to the original, per file.
- **The logical size stays, by construction.** The documents and their sprite sheets are written in the original
  file's pixels, which are reference units. `LoadTexture` uploads the HD file's pixels but reports the original's
  size to RmlUi, so every sprite rectangle, every UV and every natural size is the same whether the HD file exists or
  not; the HD file only raises the texel density. Sprite sheets keep `resolution: 1x` and the density ratio does the
  scaling. With the fallback a piece is in its place, only softer.
- **Blends.** The original draws some opaque JPEGs additive and some with black as the empty color. The GUI program is
  premultiplied, so an image the document marks additive is uploaded with its color and alpha zero, which adds it to
  what is under it; black-keyed art gets its alpha from the pipeline (and, in the fallback, from the loader's same
  clamp). The mark is a suffix on the source the document writes (`#additive`, `#black-key`).
- **The table.** `Client/tools/hd-interface/interface-art.tsv`: one row per original file with its kind (picture
  tile, frame or strip, atlas with its cell size, banner, button sheet with its states, icon, cursor, glyph sheet),
  how it is drawn (opaque, alpha, additive, black-keyed), whether it carries painted letters, its stitch group (the
  login and loading tiles), the milestone whose documents use it, the model and steps that made its HD file, and its
  review state. `check_hd_interface.py` fails CI on an original without a row, on an HD file that breaks the size
  rule, on a row marked done without its file, and on a document that names an image of a milestone not yet `done`.
- **Sampling.** The HD file with mipmaps and trilinear filtering, color bled under transparent pixels by the pipeline,
  premultiplied at upload, atlas cells with a gutter so neighbours do not bleed (sprite rectangles half a texel inside,
  MuMain's finding). If his look at 1080p finds the thin lines soft, the follow-up resamples each piece once on the
  CPU, in linear light, to the pixel rectangle it covers.
- **Decoding.** PNG through `libspng` from vcpkg (BSD-2-Clause), private to the `Engine` library as libjpeg-turbo is:
  the texture loaders live in `engine/Data`, which sees no SDL, so SDL3's own PNG loader is not reachable there. The
  task checks the port's version in the pinned baseline with Context7 and vcpkg first (CODING_RULES § 10).
- **The pipeline** (`Client/tools/hd-interface/`, Python, outside `mutools`' stdlib-only core; it runs on a developer
  machine, never in the client or in CI):
  1. decode each original to PNG (the `.ozj` and `.ozt` readers `mutools` already has);
  2. prepare by kind: stitch the picture tiles, cut the atlases into cells, pad the edges (wrap on tiling axes,
     replicate elsewhere), split color from alpha and bleed color under transparent pixels, erase painted letters;
  3. upscale 4× with an allow-listed model, alpha with Lanczos;
  4. clean up: clamp the blacks of black-keyed sprites, restore alpha by kind (binary, soft edge, gradient), set the
     letters again from a font matched to the original's (the buttons' "OK", "Cancel", the hotkey letters), reassemble
     sheets and tiles;
  5. verify: sizes, tiled 2 × 2 for every repeating piece, the three states of each button side by side, a
     before-and-after contact sheet per family for his review.
  The model's name, version and file hash are recorded per row.
- **Letters become text where the document can do it.** A painted word on a button or a banner is, in a document, a
  blank piece of art with the word set in the theme's face: the 19 map name banners become one blank banner and 19
  strings, the buttons' "OK" and "Cancel" become labels. The pipeline sets painted letters again only where the art
  keeps them (the hotkey letters on the bar, the number glyph sheets if a document draws them as art).
- **Size.** 4× for the chrome, the atlases, the icons and the cursors (about 1.8 megapixels of originals, 29 of HD
  files); 2× for the 24 pictures, which are authored 800 wide and magnified less (3.5 megapixels, 14 of HD files).
  About 50 MB of PNG in the repository (not measured; `Data` is 370 MB).
- **Each family lands with its documents.** A milestone that moves a window brings the HD files that window uses, so
  a moved piece is never drawn with half its art soft. The items in the windows stay 3D.

### 5. Models, intents and one behavior

- **A view model per piece:** a plain struct the feature module fills from its state each frame (the hero's life and
  mana, the inventory's cells, a shop's prices), with no RmlUi type in it. **An intent per player action:** the
  function that validates and sends (`Out/`'s actions, or the part of a ported step function that decides, extracted
  first in a refactor PR that changes no behavior).
- **The ported drawing's order stays.** The ported drawing reads the protection table and draws `rand()`
  while it draws (the character window 12 to 18 accesses a frame, the shop's items one `rand()`), and the sends draw
  theirs before sending. So a piece moves in two parts: first its drawing is split into a read that fills the view
  model, with every access and draw of today in the same order, and a draw that only draws from it (a refactor with no
  change in the frame); then the document side calls the same read at the same point of the frame and hands the view
  to the document. A document event is queued and delivered to the piece's step, which runs the intent where its hit
  test would have fired. The CRT `rand()` stream and the bytes of every packet are then the same before and after the
  move.
- **`game/Gui`** (new module, above the feature modules) binds each view model to its document's data model and each
  document event to its intent. It is the only game module that includes RmlUi. Feature modules never branch on who
  draws; the theme never changes what a click does.
- **The parity suite.** A list of scripted scenarios (open the inventory, move an item, equip, drop, buy, sell, trade,
  store, mix, add a stat point, change the skill, send a chat line, each dialog's answers) run through the existing
  session tests' fake server against the ported piece and against its documents. Each side maps an action to its own
  input (reference coordinates for the ported piece, an element for the document), so a scenario is written once. The
  expectations are recorded from the ported piece (the base of the PR); the bytes of the packets sent, the state reached
  and the CRT `rand()` state of the documents must match them. The record is kept as files in the tests, so the suite
  still gates after the ported piece is gone. A piece moves to a document only with its scenarios green.

### 6. The look

- **One theme, `mu`,** in `Client/assets/Interface/themes/mu/`: design tokens (RCSS variables) for the colors
  (sampled from the original art and from `KitColors.h`, never invented), the type scale, the spacing unit and the
  frame pieces; one template for the window chrome; the documents in `Client/assets/Interface/documents/`. MuRet needs
  no `legacy` theme: nothing promises the old pixels.
- **Frames from the HD pack,** as `ninepatch` decorators and sprite sheets, so a window can grow without stretching
  its ornaments. The orbs are a `<progress>` with the pack's fill image, their value eased over a few frames.
- **Items are picked and placed as in the original:** a click takes the item to the cursor and another click puts
  it down, with the cells' tints; RmlUi's drag and drop is not used.
- **The first version of every piece keeps its place and size** in reference units (now `dp`): the bar's order and
  spacing, the 190-unit windows on the right, the cell size, the chat at the bottom left. What may differ, and only
  this: tooltips and lists sized to their content and kept on screen; hover and pressed states; open and close
  transitions of at most 150 ms, never on a value the player reads in a fight; smooth scrolling; the settings screen,
  which is new; kerning and lining tabular figures.
- **The checks his taste asks for:** no flat cards, no all-caps eyebrow labels, no blue-and-gold template look;
  each document is compared with the ported window it replaces (the PR's base) in the pictures before its
  milestone is merged.

### 7. Order of the pieces

By value and by what each proves; each step brings the HD art its documents use and deletes its family's ported
drawing:

| Step | Pieces | HD art in the step | Proves |
| --- | --- | --- | --- |
| M2 | the bottom bar (orbs, experience, potions, skill, buttons), base tooltips, the settings screen | the bar's strips, orbs and buttons, `Menu0*`, the hotkey letters | the host over the game, the theme, a model, an intent, the parity suite, the pack end to end |
| M3 | inventory and equipment, warehouse, trade, NPC shop, personal shop, chaos machine, jewel bundles, item tooltips | the window chrome kit, `Item_Back*`, the slot tints, the buttons | the grid items pass, pick and place with the cursor item, the grid shared by seven windows |
| M4 | character sheet, skill list, quests, pets, commands, the /move window | the `Skill`, `skill2`, `command`, `cmdType` atlases | lists, stat buttons, atlases with gutters |
| M5 | chat log and input, party, guild and alliance, friends and letters, duel, dialogs and notices | the guild marks' frame, the message boxes, the party and status icons (`StatusIcon`) | text input, IME, scrolling |
| M6 | event and siege windows (Blood Castle, Devil Square, Chaos Castle, Crywolf, Castle Siege), NPC dialogs | their panels and icons | the long tail |
| M7 | login, server list, selection and creation, loading, credits | the 24 pictures at 2× (stitched tiles), the front end's frames | documents over the front end's 3D scenes |
| M8 | names, health bars, damage numbers, balloons, shop signs, the map name banner, the cursor | the blank banner, the cursors, the small world icons | the world's labels; every row of `modern-pieces.tsv` a document |

### 8. The interactive map

Emanuel, 2026-12-07 18:44Z, on the interactive map ([PR 728](https://github.com/ema-ljn/MuRet/pull/728): a corner
minimap, a movable window and a full overlay, click to walk, party members, markers): "lo agregaría para cuando
queramos modernizar el HUD". So the map is part of the new interface:

- **What it is and how it works** stay in its own spec and plan (`2026-12-07-interactive-map-design.md`,
  `2026-12-07-interactive-map.md`): the top-down bake and the walkable field, the map renderer, the picture cache,
  the route planner and follower, the NPC data file, party positions, markers, the atlas and travel. None of that
  depends on the interface.
- **How it is shown** comes from here: the widget's frame, buttons, menu, footer, marker list and tooltips are
  documents in the theme `mu`, and the picture is a custom element `<map-view>` that only reports its rectangle; the
  host emits one "map pass" command there, drawn by the map's own renderer, as the grid items pass is (the map's spec
  § 13 already foresaw it). The widget's place and size stay the map's own C++ (`MapWidget`: docking, clamping, the
  ease between modes), written into the view model; the documents bind to them, and a drag or resize on a `<handle>`
  comes back as an intent.
- **Where it is turned on:** `[Map] Enabled` (and `--map`) stays the map's own switch, off by default until his look
  decides otherwise (engine upgrade spec § 7), and its row is in the settings screen.
- **When:** M10, after M9. Its engine parts can be built earlier, alone, if he asks.

## Testing

- **A frame changes only when its family moves:** M1 changes no frame, so every existing test and golden stays green
  and the batch's bytes for a frame of each scene are equal before and after. A family PR re-blesses, on purpose, the
  goldens of the scenes its pieces draw in, and its PR text describes the diff: the draw frames change; the packets
  sent, `rand()` and the state do not. A golden whose sent, rand or state stream changes is a bug, not a re-bless.
- **Host and documents:** per document, the `Gui::GuiBatch` for a fixed view model against a golden (positions,
  texture names, scissors, colors), with the fake clock; the font pages compared by hash; input consumed or passed;
  the tables' checks; with every row `ported`, the sprite batch equal to the one before the host.
- **HD art:** the size rule (accepts 2, 3, 4; refuses the rest), the per-file fallback, the original's size reported
  to RmlUi in both cases, the additive and black-keyed uploads; the two checks in CI.
- **Scale:** the density ratio per size and percent, its floor of 1; draw and mouse round trips through the host.
- **The parity suite** gates each move: its expectations are recorded from the ported piece (the base of the PR) and
  the documents must match them.
- **Pictures for his eye:** a local tool renders the same scripted scenes before (the PR's base) and after (the PR) at
  1,920 × 1,080 and 2,560 × 1,440 and lays them side by side (CI cannot; `tests/render_gl` stays the only GPU code).
  Each milestone that changes what he sees ends with those pairs in the thread before its merge is asked.
- **Performance:** the 2D's CPU cost per frame measured before the move (the ported 2D) and after it in the heaviest
  town scene; the budget is the frame of the 60 FPS pace (16.6 ms) with the world's cost unchanged.

## Milestones

| PR | What | Why in this order |
| --- | --- | --- |
| Spike | not merged: RmlUi from vcpkg on the three CI jobs, the bar as a document over the game, with two HD files | measures before the dependency is taken; shown to him with the numbers |
| M1 | the `UiScale` setting, the ADR, `engine/Gui`, `GlGuiRenderer`, the input order, the pieces table, the parity harness | the host with nothing on it (no setting but `UiScale`); every frame unchanged |
| M2 | the HD pack's loader, the art table and its check, the pipeline, the fonts, the theme, and the bar, the tooltips and the settings screen with their art, their ported drawing deleted | the first visible piece, end to end; the type pair chosen on a real screen |
| M3 to M8 | the pieces, in § 7's order, one family per PR with its HD art, each family's ported drawing deleted in its PR (the one-bit text with the last) | each PR leaves every moved piece sharp and equal in behavior |
| M9 | the settings screen's row for the UI scale (if M2's screen does not already cover it), the end of the ported 2D's leftovers, the performance measured | the move is done and measured |
| M10 | the interactive map of § 8 | his decision: the map comes with the modern HUD |

## Risks

| Risk | Answer |
| --- | --- |
| The AI art looks melted where the eye goes (gold lines, letters) | route 2 from the start: letters become text or are set again, lines repaired, his review per family; the per-file fallback keeps a piece in place while its file waits |
| A blurry piece inside a family that has moved | a family lands with its documents and its art; the table's review state gates it; between families a mixed look is expected until M8 |
| The new interface looks like another game | places and sizes kept in `dp`; tokens sampled from the art; before and after pictures per milestone |
| Players miss the old interface; there is no way back (ADR 0032) | places and sizes kept in `dp`, the theme sampled from the art, his look and before and after pictures per family |
| A moved piece answers a click differently from the ported one | the parity suite, recorded from the ported piece, gates every move; intents are shared code |
| A long move with the interface half done | each family is whole when it lands; the work can stop after any milestone with every piece either ported or a document |
| RmlUi moves layout by a pixel on upgrade, or its lead maintainer stops | pinned by the baseline, goldens re-blessed on purpose; the library sits behind `engine/Gui` and `game/Gui` only; MyGUI is the fallback (§ The library) |
| Third-party headers under `/W4` and `-Wconversion` | system include directories; the spike compiles on the three jobs first |
| Premultiplied alpha beside the original's blends | its own batch and GL program; the sprite batch is not touched; additive art uploaded with alpha zero |
| The pack's weight in git | 4× only where it shows, 2× for the pictures; measured in M2 before the bulk |
| A scale setting that locks the player out | the ratio never under 1; the config and the command line still reach it |

## Open decisions

1. **The route:** decided, C (his tap, 2026-12-07 17:09Z).
2. **The theme's type.** Recommended: Alegreya Sans Medium for body and numbers and Alegreya for titles (he likes
   them; both OFL; the sans is 8 % narrower than Arial at the same size, so it fits), with Arimo selectable. Asked in
   M2 on the real bar and settings screen, not on a sample.
3. **Where the pack lives** if 50 MB in git bothers him: Git LFS or a release asset. Recommended: plain git, as
   `Data`.

## Left to the builder

Type and function names; the table's column names; the ADR numbers (the next free ones when each PR opens); the
layer numbers of `engine/Gui` and `game/Gui` in `modules.tsv`; the documents' internal structure; which ported step
functions need an intent extracted first; the suffix spelling of the blend marks; the mipmap filter.
