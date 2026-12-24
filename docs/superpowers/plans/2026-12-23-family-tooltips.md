# The tooltips and the help overlays in season1 (interface step 6, family 6) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every box that 0x5af090 draws (the item, repair, pet, skill, order, status and set tooltips, F1's helps, the
item help and the letter portrait's help) is drawn by season1 documents from one plain view, pixel-identical to
today, and the ported drawing is deleted.

**Architecture:** All twelve call sites already fill the same 30 lines (`Tooltips::TooltipLines`) and end in one
function, 0x5af090. So the builders stay as they are, with their reads, writes and `rand()`, and only that function
splits: a fill measures and places the box into a `Ui::TooltipView`, and `ShowTheTooltip` hands it to a port in
`Ui::GameHudContext`. `GameGui::TooltipWindows` binds the view to four documents that share one template and one
RCSS, and draws the right one on the canvas its caller set. The split is added beside the untouched function, so each
lane records from today's drawing and then moves its own callers.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of
work step 6, § Testing). Roadmap: `docs/superpowers/plans/2026-12-14-families-overview.md` (§ 6; calls 4 and 6 to 8;
S2, S3, S4 and S8). Lessons: `/tmp/plan-reports/lessons.md` and rulings R5, R11, R15, R18, R20 and R21. Research:
`Client/docs/research/06-render-escenas-y-ui.md` § Los tooltips and § HUD y ventanas. The copy (`7645886`,
`Client/assets/Spike/identical/tooltips-right.rml`) recorded pieces in order; it is read for technique, never merged.

**Base:** `claude/char-t3-shared` (`e79d035f`), which holds `claude/lanes-meet` (`a51c5240`) and the RCSS properties
`mu-text-color` and `mu-background`. Every `file:line` below is `claude/lanes-meet`'s, under `Client/src/game/`.

## What draws a tooltip today

0x5af090 is `Tooltips::DrawTheTooltipBox` (`Tooltips/GameTooltips.cpp:463`). It measures the lines, places the box and
draws it. Nothing else draws a tooltip's pixels. Files without a folder below are in `Tooltips/`. "Own record" means
one or more protected accesses, 3848 `rand()` when the count closes at 0; "skill entry" means 60.

1. **The item**, 0x5b2aa0 `DrawTheItemTooltip` (`ItemTooltips.cpp:266`, box at `:262`). Stage "tooltips" (0x63769b), on
   the canvas in `GameUiState::tooltipCanvas`. Above the anchor; below the item when it does not fit. While drawing: the
   own record, the shop's `IsOpen` with its `rand()` (`:138`), skill entries, and `byte9306`.
2. **Repair**, 0x5b8150 `DrawTheRepairTooltip` (`ItemTooltips.cpp:337`, box at `:241`). As the item, with the height in
   unsigned integers. While drawing: `Panels().repairMode` becomes 2 (`:217`) or 1 (`:372`), which the cursor reads.
3. **The pets**, 0x422990 `DrawThePetTooltip` (`PetTooltip.cpp:338`, box at `:217`), called by the item's. Above; when
   it does not fit, at the anchor. While drawing: the first hover sends the A9 (`:94`) and draws nothing; later ones
   run `UpdatePetStats` (`:359`) and write the horse's option into the item (`:180`).
4. **A skill**, 0x5b90b0 `DrawTheSkillTooltip` (`SkillTooltip.cpp:616`, box at `:236`). Stage "tooltips", on
   `tooltipCanvas`; and the siege's skill at HUD stage 25, on Hud (`Hud/GameHud.cpp:1878`,
   `CastleSiege/SiegeControlsDrawing.cpp:320`). Above, with no flip: its top may be negative. While drawing: the own
   record and skill entries.
5. **The raven's orders**, 0x421c10 `DrawTheCommandTooltip` (`SkillTooltip.cpp:265`), called by the skill's, through the
   same box.
6. **The sale's warning**, 0x5f7dfe `DrawTheSaleTooltip` (`GameTooltips.cpp:535`): the item's tooltip at (0x109, 0x78)
   on Hud, with the mouse in x 245 to 284 and y 115 to 174.
7. **The set window**, 0x40e850 `DrawTheSetWindow` (`GameTooltips.cpp:278`, box at `:320`). Stage "tooltips", on
   Right, at the inventory's corner + (0x5f, 0x28), 0x78 wide. It puts `byte9304` back to 0 after its box.
8. **The set label**, 0x40eca0 `DrawTheSetLabel` (`GameTooltips.cpp:660`, box at `:702`). Stage "set label"
   (0x6376c6), on Hud, at (0, 0). An unused set puts `byte9305` to 0 and draws nothing.
9. **A status icon's help**, 0x5a6600 `DrawTheStatusHelp` (`Hud/GameHud.cpp:430`, box at `:488`). HUD stage 6, on
   LeftTop (`:1745`), at the icon's x + 10 and 0x1d. While drawing: the own record and a skill entry.
10. **F1's two helps**, 0x5b0550 `DrawTheFunctionHelp` (`GameHelps.cpp:43`, box at `:80`). Stage "overlays"
    (0x6376bb), on Hud, called by `DrawTheOverlays` (`Hud/GameHud.cpp:1938`), at (1, 1). It writes `durabilityWarning`
    = 1 (`:79`).
11. **The item help**, `DrawTheItemHelp` (`GameItemHelp.cpp:475`), the same stage, mode 3. A framed box at (1, 1)
    (`:279`), then a title (`:352`) and rows (`:382`) for each column, frameless; the x moves by a measured sample.
    While drawing: the level table's refill (14 closes of the own record), `durabilityWarning` = 1 (`:249`), and
    `overlayMode` = 0 for an arrow.
12. **The letter portrait's help**, 0x497e52 `DrawThePortraitHelp` (`Messenger/LetterPortrait.cpp:850`, box at `:905`).
    Stage "old windows" (0x637673), on Hud, at the middle of the portrait's bottom. It is the only box in mode 1.

Facts the plan rests on:

- **The width is measured at the draw, by 0x5af090 itself**, each line in its own font. It uses `hud.dcFont`, and the
  last line's height decides every row. The builders measure only the height before it, with the first character of
  line 0 in *whatever font the last piece left in the DC* (`ItemTooltips.cpp:232` and `:251`, `PetTooltip.cpp:205`,
  `SkillTooltip.cpp:229`).
- **No tooltip writes the measure of 0x77f31b8** (`hud.arrowsTextWidth/Height`). Its writers are the HUD and the
  dialogs, and `GameMessages.cpp:117` and `Hud/GameHud.cpp:1789` read it later. The split must go on not writing it.
- **The flip:** left and right are 0x5af090's (never below 0; at `W/rx − width − 1` past the right edge). Up or down is
  each caller's, as the list says. Nothing flips a box that passes the bottom.
- **The lines last from one tooltip to the next.** The bodies clear 20 colours and the texts, nobody clears the bold,
  and the status and order helps clear nothing. The leftovers are visible (Q-C592, 593, 596, 597, 720, 721, 1043 and
  1044). This is why the builders are not touched.
- **The anchor is a point and a canvas** in `Ui::GameUiState` (`skillTooltipX/Y`, `tooltipCanvas`). Its writers are
  the grids (`Hud/GameUi.cpp:953` to `:959`), the equipment (`Items/InventoryMoves.cpp:1421` to `:1430`), the skill
  list and the raven's orders (`GameUi.cpp:1779`) and the bar's skill (`:1969`). The canvases a tooltip takes are
  Right (windows), Hud (the bar, the sale) and, for the status help, LeftTop.
- **The colour names in the code read the dword the wrong way round.** `Render/PackedColor.h` says 0xAABBGGRR, so
  `TooltipWhiteOnBlue` (0xff0000a0) is white on dark red, `TooltipWhiteOnRed` (0xffa00000) is white on dark blue,
  `TooltipWhiteOnTeal` (0xff0066a0) is on ochre and `TooltipGreenOnRed` (0xffc83c3c) is on blue. The pixels are right.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **The builders do not change; only the box does.** One view, one fill and one port serve all the pieces above. The
   lines' quirks, the packets, the `rand()` and the horse's option stay where they are.
2. **The split is added beside 0x5af090, not in its place.** Task 1 adds the fill and the view's drawing and calls
   them from nobody. Each lane records its states with today's function still drawing, then moves its callers. So no
   recording needs a scratch worktree (lesson 1), and Task 9 deletes the old function when nobody calls it.
3. **Eleven kinds, a closed list of Spanish words** (roadmap call 7), one per colour of 0x5af368:

   | Word | Colour today | What the game says with it |
   | --- | --- | --- |
   | `normal` (0) | white | the plain lines |
   | `opcion` (1) | light blue | options, bonuses, a skill's name, a help's title |
   | `falta` (2) | red | a requirement not met, no trade, not enough zen, ten million or more |
   | `dorado` (3) | gold | +7 or more, jewels, quest items, a set's title, a million or more |
   | `excelente` (4) | green | an excellent item, a hundred thousand or more |
   | `aviso` (5) | white on dark red | a warning, or a class it is not for |
   | `arcangel` (6) | magenta | the Archangel's weapons (and one siege potion line) |
   | `nota` (7) | white on dark blue | how to use it ("right click to enter") |
   | `tu-fila` (8) | white on ochre | the hero's or the item's row in a table of levels |
   | `conjunto` (9) | green on blue | the name of a set's piece |
   | `apagado` (10) | grey | a set option that is not active |

   A number above 10, which no writer uses, keeps the line above's kind, as the original keeps its colour.
4. **Four documents, one template.** `ayuda-objeto.rml` (item, repair, pet, sale), `ayuda-habilidad.rml` (skill,
   order, siege skill, status), `ayuda-conjunto.rml` (set window and label) and `ayudas.rml` (F1, item help, portrait).
   The roadmap names three; the set's is its own because a skin will want it to look like a panel, not a tooltip. All
   four use the template `s1-ayuda` (`caja-ayuda.rml`) and `ayudas.rcss`, so one edit changes them all.
5. **Each document has its own model** (`itemTooltip`, `skillTooltip`, `setTooltip`, `helps`) with the same fields.
   Two boxes often show in one frame (F1's help or a letter's, and an item under the mouse), and one model would
   rebuild both every frame.
6. **The game goes on placing the box; the view also says where it hangs from.** `left`, `top`, `width`, `height` and
   each line's columns are what season1 uses (roadmap call 6). `anchorX`, `anchorTop` and `anchorBottom` are the item's
   rectangle the spec asks for ("the item's rectangle, not the final pixel"), and `gap` is the half rows the game left
   above a line, for a skin that lays the lines out with its own letters. season1 uses neither.
7. **One new element, `mu-frame`**, draws the frame's four edges and its background with the original's arithmetic,
   moved to `Render::DrawTooltipFrame`, as `mu-help` does with `Render::DrawHelpBox`.
8. **The item help is one document drawn once.** Its framed box and its columns' frameless boxes (over twenty calls to
   0x5af090) go into one view: the frame's `lines` and the columns' `cells`. Showing one document twenty times a frame
   would lay it out twenty times.
9. **`Ui::HelpView` does not fit here.** It is the one-line help of 0x554340 (`Ui::DrawHelp`), and none of the twelve
   pieces calls that function. Its callers belong to the other families, which use it.
10. **No zones.** A tooltip takes no click today and its documents take no input. A skin that moves one moves nothing
    else.
11. **`Tooltips/FloorItemNames.cpp` stays out.** The floor items' names are drawn in the "hover" stage with their own
    letters, not by 0x5af090; the roadmap gives that stage to family 10.
12. **Nothing waits for family 3.** The anchor is only a point, and the grid's step gets its corner from whoever calls
    `StepTheGrid` (`GameUi.cpp:999`). The shop's, the vault's and the chaos box's tooltips work today with the
    original's corners (`:1354`, `:1361`, `:1375`), and the trainer's with its constants (`:1423`). See § What this
    family needs from the others.
13. **Ten tasks in three lanes** in place of the roadmap's two PRs, after one short shared task.
14. **Pictures before Task 3.** The controller makes one dark 1920 × 1080 PNG with the labels «Objeto», «Objeto con
    precio», «Reparar», «Mascota», «Habilidad», «Orden del cuervo», «Estado», «Conjunto puesto», «Cartel del
    conjunto», «Ayuda (F1)», «Ayuda del objeto» and «Ayuda del retrato», and the line «Se ve igual; después se puede
    cambiar desde la piel.». After Tasks 3, 5 and 8 he gets the «Antes», «Después» and «Diferencia» sheets.

## Choices that are Emanuel's

1. **The eleven words of call 3.** He edits them in the RCSS. My pick: the table as it is.
2. **Should each line also say what it is** (`nombre`, `precio`, `requisito`, `clase`…), so a skin can put the price
   at the bottom or the name bigger? My pick: not now. It touches every builder, season1 does not need it, and a
   second word per line can be added later without breaking a skin.

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and
  "packets, state and `rand()` equal to those recorded with the ported window". "What the server sees does not change:
  packets, their bytes and their timing."
- "The model is filled at the point of the frame where the window is drawn today." The document is drawn there too,
  inside the same access scopes (`GameTooltips.cpp:567` holds the own record open around the box).
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "converted from
  Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `check_layers.py` reports 0 violations
  (`Kernel` 7, `Ui` 8, `Tooltips`, `Hud`, `Messenger` and `CastleSiege` 9, `Gui` 10, `Scenes` 11).
- `Client/assets/Interface/contracts.md` is generated and its test fails when it differs. The kinds and the sources go
  in it, with their Spanish words. The season1 README names each new document and element.
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it."
- Recordings follow lessons 13 to 17: states through the game's openers and packets, no silent twins (`sameAs` or a
  different name), each drawn text's bytes in hex in draw order, hand-offs "in" and "out" from real frames, no hash of
  the ported drawing in a replayed line (R18), mouse points computed from the code's edges.
- Pixel claim, word for word in ADR 0036 and in each PR that turns a document on: "the art pixel for pixel offscreen,
  0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts vertex by
  vertex". Each pixel test is shown RED once, with a document broken on purpose.
- MuMain has no license: its behavior only, never its code or RCSS. A RmlUi API the repository does not use yet is
  looked up with Context7 first.
- Gates before each PR, as `/tmp/gui-kit/agent-rules.md` gives them: the test directories `gui`, `ui`, `scenes`,
  `render_parity`, `protocol`, `characterization` and `app`, with asserts on; `clang-format-18`; `werror-full`;
  clang-tidy's include cleaner with `--extra-arg=-Werror --extra-arg=-ferror-limit=0` on every changed `.cpp` and `.h`;
  `checks.sh` (functions of at most 60 lines); `check_canvas_sites.py` with its table; `local-stub` count 0. The
  goldens keep `sent`, `rand` and `state`; the `draw` column changes only with `/tmp/prove-golden.py`'s proof.
- One PR per task, on `claude/tip-t<N>-<topic>`. Merges go up (`git merge --no-edit`), never rebase; a CI repair goes on
  the lowest branch that brings the finding (R20). Commits end with the session's two trailer lines.

## Review Focus

1. **A tooltip right after another one.** What the last box left decides the next: the font in the DC moves the top,
   an old bold makes a line wider, an old third line shows in a status help (Q-C597). Hover a bold-titled skill, then an
   item, then a status icon without text. The `despues-de-…` states of Tasks 2, 4 and 7.
2. **Two boxes in one frame**: F1's help with an item under the mouse, and one document used twice in a frame (two
   letters with their help on; a status icon at LeftTop and the siege's skill at Hud, both under the mouse on a very
   wide screen). Task 6's `TheSameDocumentServesTwoTooltipsInAFrame`, Task 8's `TwoLettersShowTheirHelps` and Task 9's
   `AnItemAndTheHelpShareAFrame`.
3. **The screen's edges**: the last column of the grid on the right edge, an item in the top row (below it), a skill
   whose top is negative, and a box taller than the screen. Task 1's `borde-…`, `arriba-negativo` and
   `mas-alto-que-la-pantalla` states.
4. **The screen or the interface size changes with a tooltip open.** The lines' columns are pixels of the area, so an
   old view at a new size draws cut letters. The view must be the new frame's. Task 6's
   `TheBoxFollowsAResizeAndAnInterfaceSize`, at 75 % and 150 %.
5. **Accents, bytes outside the code page and long lines**: "Daño mágico", a pet's name with 0x81, a 99-byte line.
   Each reaches the screen in the same letters. Task 1's `EveryByteComesBackInTheDrawing`.

## Lanes and conflicts

```
char-t3-shared ── 1 (shared) ─┬─ 2 record items ───────── 3 items on their document ───┐
                              ├─ 4 record skills & sets ─ 5 skills & sets on theirs ───┤
                              └─ 6 the element, the documents, the wiring ─┐           ├─ 9 meet ─ 10 captures
                                 (merges up into 2 and 4 when reviewed)    └ 7 ─ 8 ────┘
```

- **Lane A** (Tasks 2, 3): items, repair, pets, the sale. **Lane B** (4, 5): skills, orders, siege, status, sets.
  **Lane C** (6, 7, 8): the engine's element, the documents and the scene, then the help overlays.
- With three agents all three start after Task 1. With two, the first takes 1, 6, 2 and 3 and the second 4, 5, 7 and 8.
- Tasks 2 and 4 record from Task 1's branch before they merge Task 6. Task 6 draws nothing until a caller moves, so the
  replays must stay green after that merge. Task 3 needs 2 and 6; Task 5 needs 4 and 6; Task 8 needs 7 (on 6).
- PR bases: 1 → 6 → {2 → 3, 4 → 5, 7 → 8}; 9 takes 3 and merges 5 and 8.

Files the lanes share, and who else edits them:

- `Ui/TooltipView.h`, `Tooltips/TooltipBox.*`, `tests/support/TooltipScenes.h`: Task 1 only. A lane that needs a change
  asks the controller; it goes on Task 1's branch and is merged up.
- `Tooltips/GameTooltips.cpp`: lane B only (`:320`, `:702`). Lane A edits `ItemTooltips.cpp` and `PetTooltip.cpp`.
- `Scenes/GameSceneTooltips.cpp`, its list `ShownTooltips`: lane C makes it, and each lane adds its own entries. Keep
  every entry; Task 9 deletes the list.
- `Gui/Contracts.cpp`, `contracts.md`, season1's `README.md`, the model list of `test_options_panel.cpp`: lane C only,
  and every other family. Keep every section and generate `contracts.md` again.
- `Scenes/GameFrame.h`, `GameScene.cpp`, `GameStages.h`, `GameInterfacePass.cpp` (`HudContextOf`, `:110`): lane C only,
  and every other family. One line each.
- The CMake lists of `tests/scenes` and `tests/render_parity`: every lane and family, one line each.
- `Hud/GameHud.cpp:488` (`DrawTheStatusHelp`): lane B, and family 5, whose Tasks 8 and 9 make the icons a fill (its call
  8 keeps this box ours). Ours is one line. Whoever lands second keeps the help right after `estados.rml`.
- `Hud/GameHud.cpp:1938` (`DrawTheOverlays`): family 7 only, for /move. We change the functions it calls, not it.
- `Messenger/LetterPortrait.cpp:905`: lane C, one line; family 4c is done.
- `CastleSiege/SiegeControlsDrawing.cpp`: nobody here. It draws through `DrawTheSkillTooltip`. Family 8, planned at the
  same time, leaves that tooltip to us, drawn between its skill bar and the bar's help, as today.
- `tools/architecture/canvas-sites.tsv`, `docs/research/coverage/module-map.tsv`: Tasks 1, 6 and 9, and every family.
  Recount with the tools.

## What this family needs from the others

- **Family 1 (done):** the inventory's layout moves its grid's corner, so the tooltip follows. Task 3 proves it with
  the skin `movida`.
- **Family 3 (planned at the same time):** nothing before we start. When it moves the shop's, vault's, trade's,
  chaos's and trainer's grids to layouts, it must keep two things: pass the layout's corner to `StepTheGrid` as `left`
  and `top`, and keep writing `field78aba27` (the shop's grid, which the price line reads). Then its tooltips move with
  its grids. Its plan should carry `AMovedGridMovesItsTooltip` for each of its windows; Task 3's test is the model.
- **Family 7 (dialogs):** its Task 8 puts the sale dialog's 3D item in the zone `objeto`. The sale tooltip's mouse box
  (`GameTooltips.cpp:537`) and its anchor (0x109, 0x78 = the box's left + 20 and top + 5) should follow it. Whichever
  family lands second does it: six lines in `DrawTheSaleTooltip`, through `Ui::DialogZones`. Until then a skin that
  moves the dialog's item leaves its tooltip behind. Nothing breaks in season1.
- **Family 5 (chat):** only the merge rule above.
- **Family 10 (over the world):** nothing. Its plan takes `Tooltips/FloorItemNames.*`, as call 11 leaves it.

## Files

New files, and what each one is for (`Client/src/` unless said):

- `engine/Render/TooltipFrame.h`, `.cpp`: `DrawTooltipFrame`, 0x5af1f5's edges and background.
- `game/Ui/TooltipView.h`: the view, its kinds and sources, and the port that `Ui/GameHudContext.h` gains.
- `game/Tooltips/TooltipBox.h`, `.cpp`: 0x5af090. Today's function and its helpers (moved), the fill, `ShowTheTooltip`,
  and the drawing from the view, which Task 9 deletes.
- `engine/Gui/Season1/MuFrame.h`, `.cpp`: `<mu-frame>`.
- `game/Gui/TooltipWindows.h`, `.cpp`: the four models and documents, and the words of the kinds and sources.
- `game/Scenes/GameSceneTooltips.cpp`: opens and closes the documents and their port.
- `Client/assets/Interface/skins/season1/`: `caja-ayuda.rml` (the template), `ayudas.rcss` (the colours),
  `ayuda-objeto.rml`, `ayuda-habilidad.rml`, `ayuda-conjunto.rml` and `ayudas.rml`.
- `Client/tests/support/`, the states and the harness, one file per lane: `TooltipScenes.h` (Task 1),
  `ItemTooltipScenes.h` (2), `SkillTooltipScenes.h` (4), `TooltipDocuments.h` (6) and `HelpScenes.h` (7).
- `Client/tests/data/tooltips/`: `box-*`, `items-*`, `skills-*` and `helps-*` (quads, hand-offs, after lines, presses).
- `Client/tests/scenes/`: `test_tooltip_box.cpp`, `test_item_tooltip_scenes.cpp`, `test_skill_tooltip_scenes.cpp`,
  `test_help_scenes.cpp`. `Client/tests/gui/`: `test_season1_tooltips.cpp`. `Client/tests/render_parity/`:
  `test_tooltip_pixels.cpp`, `test_item_tooltip_pixels.cpp`, `test_skill_tooltip_pixels.cpp`, `test_help_pixels.cpp`.

---

### Task 1: The box's view and its fill, beside today's box (`claude/tip-t1-box`, shared, no visible change)

**Branch:** from `claude/char-t3-shared`. Two commits: the recording, then the code.

**Files:**
- Create: `Client/src/engine/Render/TooltipFrame.h`, `.cpp`; `Client/src/game/Ui/TooltipView.h`;
  `Client/src/game/Tooltips/TooltipBox.h`, `.cpp`
- Modify: `Client/src/game/Ui/GameHudContext.h`; `Client/src/game/Tooltips/GameTooltips.h`, `.cpp` (0x5af090 and its
  helpers, `:122`, `:142` to `:221` and `:362` to `:502`, move to `TooltipBox.*`); the engine's and the game's CMake
  lists; `canvas-sites.tsv`; `module-map.tsv`
- Create: `Client/tests/support/TooltipScenes.h`, `Client/tests/data/tooltips/box-quads.txt`, `box-after.txt`,
  `Client/tests/scenes/test_tooltip_box.cpp`
- Unchanged and green: every existing tooltip test (they include `GameTooltips.h`, which includes `TooltipBox.h`)

**Interfaces:**
- Consumes: S3 (`RecordedCase`, `CompareOrRecord`, `HandOffOf`, `VerticesOf`, `ExpectTheSameVertices`),
  `InventoryScene`'s fake letters, `ScopedInterfaceScale`.
- Produces, in `Ui/TooltipView.h`:

```cpp
namespace Client::Ui
{
// Which piece fills the box. The documents read the word: objeto, reparar, mascota, habilidad, orden, estado, conjunto,
// cartel, teclas, ayuda-objeto and retrato.
enum class TooltipSource : std::uint8_t
{
    Item, Repair, Pet, Skill, Order, Status, SetWindow, SetLabel, FunctionHelp, ItemHelp, Portrait,
};
// The eleven colours of 0x5af368 by what they mean, in its order: normal, opcion, falta, dorado, excelente, aviso,
// arcangel, nota, tu-fila, conjunto and apagado.
enum class TooltipKind : std::uint8_t
{
    Normal, Option, Missing, Gold, Excellent, Warning, Archangel, Note, HeroRow, SetPiece, Off,
};
struct TooltipLineView
{
    std::string text; // UTF-8
    TooltipKind kind{};
    bool bold = false;
    std::int32_t left = 0, top = 0;            // 640 × 480 units, whole, as 0x5af090 truncates them
    std::int32_t firstColumn = 0, columns = 0; // the area's pixels, ITextDrawer::DrawColumns' own numbers
    std::int32_t gap = 0;                      // half rows above it: 1 for each "\n", 2 for each " "
};
struct TooltipAnchor // what the box hangs from: its middle, and the item's top and bottom (equal without an item)
{
    std::int32_t x = 0, top = 0, bottom = 0;
};
struct TooltipView
{
    TooltipSource source{};
    bool framed = true;
    std::int32_t left = 0, top = 0;
    float width = 0.0f, height = 0.0f;  // exact
    TooltipAnchor anchor;
    std::vector<TooltipLineView> lines; // the drawn ones: a "\n" or a " " is the next line's gap
    std::vector<TooltipLineView> cells; // the item help's columns, drawn after the lines, without a frame
};
// All of them have a defaulted operator==.
struct TooltipPorts
{
    // The view's document shown and drawn now on `canvas`; false if it has none open.
    std::function<bool(const TooltipView& view, const Render::CanvasTransform& canvas)> show;
};
} // namespace Client::Ui
```

- `Ui::GameHudContext` gains, last, `const TooltipPorts* tooltips = nullptr;`.
- Produces, in `Tooltips/TooltipBox.h` (`GAME_API`):

```cpp
struct TooltipBox
{
    Ui::TooltipSource source{};
    std::int32_t x = 0, y = 0, count = 0;
    std::int32_t width = 0; // 0x5af090's fourth argument: 0 to measure
    std::int32_t mode = 2;  // 0x467060's: 1 left, 2 centred, 3 right
    bool framed = true;
    Ui::TooltipAnchor anchor;
};
// 0x5af090 without its drawing: the measure, the place, and the DC's font and text colours it leaves.
Core::Expected<Ui::TooltipView, std::string> FillTheTooltip(Ui::GameHudContext& context, const TooltipBox& box);
// The view through the port or, without one that takes it, drawn as 0x5af090 draws. Leaves white and Opaque.
void ShowTheTooltip(Ui::GameHudContext& context, const Ui::TooltipView& view);
// Both: what a caller of 0x5af090 becomes.
Core::Expected<void, std::string> PutTheTooltip(Ui::GameHudContext& context, const TooltipBox& box);
```

- `Render::DrawTooltipFrame(SpriteBatch&, int left, int top, float width, float height, Color edge = {0, 0, 0, 1},
  Color fill = {0, 0, 0, 0.8f})` (`ENGINE_API`): the body of `DrawTheFrame` (`GameTooltips.cpp:406`), which calls it
  now. It ends with `EnableTexture()` and leaves the alpha test off.
- `Tests::TooltipScene` (`TooltipScenes.h`): a world with a batch, the fake letters, a noting text drawer and a
  `GameHudContext` on a chosen screen, canvas and interface size. `AfterLine(const TooltipScene&)` gives, in one line,
  `dcFont`, `textColors`, 0x77f31b8's pair, `durabilityWarning`, `repairMode`, `overlayMode`, `byte9304`, `byte9305`
  and `byte9306`, `tooltip.next` and `halves`, the own record's, skills' and cells' access counts, the `rand()` spent,
  the packets sent, and each drawn text's bytes in hex, in draw order. The three lanes list their states with:

```cpp
struct TooltipState
{
    std::string_view name;
    std::string_view sameAs;                     // the state it repeats on purpose, or empty
    std::function<void(TooltipScene&)> prepare;  // the world, before the stage
    std::function<void(TooltipScene&)> draw;     // the stage's function that shows the box
};
```

- [ ] **Step 1: Write the box's states and record them** from the untouched function, at 1024 × 768 and 1920 × 1080:
  `izquierda`, `centro` and `derecha` with and without the frame; `todos-los-colores` (the eleven, bold every other
  line); `saltos` ("\n", " " and a text between texts); `vacio-al-principio` (a framed box of 4 × 0); `vacio-al-medio`;
  `borde-izquierdo` (x 2) and `borde-derecho` (x 639) on Hud, Left and Right; `ancho-fijo` (0x78); `arriba-negativo`
  (y −40); `mas-alto-que-la-pantalla` (30 lines at y 400); `acentos`; `renglon-de-99`; `al-75` and `al-150`.
  Commit: `test(client): record the tooltips' box (tooltips Task 1)`.
- [ ] **Step 2: Write the failing tests** (`test_tooltip_box.cpp`), over every state:
  - `TodaysBoxDrawsTheRecording`: `DrawTheTooltipBox` against the two files. It passes already.
  - `TheViewDrawsTheRecording`: `PutTheTooltip` without a port gives the same vertices, hand-off and after line.
  - `TheViewHoldsThePlaces`: `left`, `top`, `width` and `height` bit for bit, and each line's columns in modes 1, 2
    and 3: 0 and the box; −(box − cx) / 2; cx − box.
  - `EachColourIsItsKind`: 0 to 10, and 11 after a gold line is `Gold`.
  - `TheGapCountsTheHalfRowsAbove`: "\n", "\n", text is 2; " ", text is 2; the next text is 0.
  - `EveryByteComesBackInTheDrawing`: bytes 0x20 to 0xff, one line each 16, drawn from the view as today.
  - `ThePortTakesTheBox`: a port that answers true leaves the batch without a quad, in white and Opaque, and gets
    `sprites.ActiveCanvas()`; one that answers false leaves the ported drawing.
  - `AModeTheOriginalLacksStops` and `MoreThanThirtyLinesStop`: today's two errors, word for word.
- [ ] **Step 3: Run them and watch them fail** (they do not compile without the header; then the view is empty).
- [ ] **Step 4: Implement.** Move 0x5af090 and its helpers to `TooltipBox.cpp` as they are, then add the fill, the
  drawing from the view and `ShowTheTooltip`. The fill writes `hud.dcFont` for each line and `hud.textColors` for each
  drawn one, in today's order. Nobody else calls the new functions.
- [ ] **Step 5: Run `test_tooltip_box` and the `scenes`, `render_parity`, `characterization` and `app` suites.** All
  pass, with no golden changed.
- [ ] **Step 6: Gates and commit.** `refactor(client): the tooltips' box as a view beside its drawing (tooltips
  Task 1)`.

## Lane A

### Task 2: Record the item, repair and pet tooltips (`claude/tip-t2-record-items`, tests only)

**Branch:** from Task 1's.

**Files:**
- Create: `Client/tests/support/ItemTooltipScenes.h`; `Client/tests/data/tooltips/items-quads.txt`,
  `items-handoff.txt`, `items-after.txt`, `items-presses.txt`; `Client/tests/scenes/test_item_tooltip_scenes.cpp`

**Interfaces:**
- Consumes: Task 1's `TooltipScene`, `TooltipState` and `AfterLine`; S4's `GuiScene`, `ScenePress`, `ReplayAgainst`;
  the inventory's `InventoryScenes.h` for the world and its items.
- Produces: `std::span<const TooltipState> ItemTooltipStates();` and
  `std::string TooltipProbe(const GuiScene&)`: `hoveredItem`, the anchor and its canvas, the pet query, `repairMode`,
  the `byte930x` and the horse's option bytes.

- [ ] **Step 1: Write the states**, each drawn by `DrawTheTooltips` at both sizes. The hover is what
  `HoverTheGridItem` writes, and the script below proves the step writes it.
  - Every item kind: a class weapon at +0, +9 and excellent; one missing strength; one of another class; a set piece
    worn, and one not worn with grey options; an Archangel weapon; a jewel; late wings; a stat fruit; the Lost Map with
    the hero under the first Kalima; the Chaos Castle armor; the transformation ring.
  - Prices: the NPC shop's with tax under a hundred thousand and at each of the three steps; the selling price; the own
    personal shop with and without a price; another's without enough zen; a ticket (no price).
  - Repair: whole, damaged, worn (mode 2), and an item with none.
  - Pets: the horse and the raven on their second hover, with and without room above, and in the shop.
  - Places: the grid's first and last columns, its top row (the box below), the equipment's Right anchor, a trade cell,
    the sale's (Hud).
  - `despues-de-una-habilidad`: the item after a bold-titled skill box (Q-C596). `al-75`, `al-150`, `acentos`.
- [ ] **Step 2: Probe the hand-offs.** `TheTooltipsStartAndEndAsInARealFrame`: in a `GuiScene`, the batch when the
  stage "tooltips" starts (after the options panel's stage) and when "messages" starts, against `items-handoff.txt`.
- [ ] **Step 3: Write the script** `items-presses.txt`. The windows open with the server's packets, and each hover is
  followed by one off the item and an idle frame:
  - an item of each grid (inventory, both trades, shop, own and other personal shop, vault, chaos box, trainer) and of
    the equipment;
  - the repair button, then a damaged and a worn item;
  - the horse: the first hover sends one `C1 06 A9`, nothing is drawn, the answer comes, the box shows and the option
    is in the item; then another place, which asks again;
  - a valuable item dropped on the shop (dialog 0x98), then the mouse one pixel inside and outside each edge of 245,
    285, 115 and 175;
  - a click on a cell under the tooltip of its neighbour.
- [ ] **Step 4: Record and replay.** `TheRecordedItemTooltipsAreTodays`, `ThePressesDoWhatTheyDid` and
  `TheStatesCoverTheKinds` (the states' lines use kinds 0 to 10) pass against today's code. Each stretch asserts the
  change it is named for.
- [ ] **Step 5: Run the `scenes` suite, gates, commit.** `test(client): record the item tooltips (tooltips Task 2)`.

### Task 3: The item, repair and pet tooltips on `ayuda-objeto.rml` (`claude/tip-t3-items`)

**Branch:** from Task 2's with Task 6's merged up. Two commits: the callers (no visible change), then the document.

**Files:**
- Modify: `Client/src/game/Tooltips/ItemTooltips.cpp` (`:241`, `:262`), `PetTooltip.cpp` (`:217`),
  `Client/src/game/Scenes/GameSceneTooltips.cpp` (one entry)
- Create: `Client/tests/render_parity/test_item_tooltip_pixels.cpp`
- Modify: `test_item_tooltip_scenes.cpp`; `Client/tests/scenes/test_item_tooltips.cpp`, `test_pet_tooltip.cpp` stay
  as they are: without a port the view draws

**Interfaces:**
- Consumes: Task 1's `PutTheTooltip`, Task 2's states, Task 6's `TooltipDocument::Item` and `TooltipPixels`.
- Produces: the sources `Repair`, `Item` and `Pet`. The item's and the repair's anchor is `{context.x, context.y,
  context.y + record.Height() * Ui::ItemCellPixels}`; the pet's bottom is its top, since it never goes below.

- [ ] **Step 1: Write the failing tests** (`test_item_tooltip_scenes.cpp`), over a port that keeps the view:
  - `TheItemViewHoldsItsLines`: for six states, the texts, kinds, bold and source.
  - `TheAnchorIsTheItemsRectangle`: a 2 × 3 item in the top row gives its 60 units, and the box starts at the bottom.
  - `TheFirstHoverOfAHorseShowsNothing`: no view and one packet.
- [ ] **Step 2: Run them (red), move the three calls, run them again (green).** The states, the hand-offs and the
  presses of Task 2 replay unchanged. Commit: `refactor(client): the item tooltips fill the view (tooltips Task 3)`.
- [ ] **Step 3: Write the failing document tests**:
  - `TheDocumentDrawsTheRecordedItemTooltips` (scenes): every state's vertices from the GUI draw list.
  - `TheNextPortedPieceGetsTheSameState`: the stage "messages" after the document, against `items-handoff.txt`.
  - `AMovedGridMovesItsTooltip`: with the skin `movida`, whose `inventario.rml` moves the grid, the same cell's tooltip
    moves by the same offset.
  - `test_item_tooltip_pixels`: every state, both backends, both sizes.
- [ ] **Step 4: Add `TooltipDocument::Item` to `ShownTooltips`.** The tests pass; the presses replay with the
  document. Show the pixel test RED once (a colour of `ayudas.rcss` changed), and put it back.
- [ ] **Step 5: Run every directory of the gates, commit.** `feat(client): season1 draws the item tooltips (tooltips
  Task 3)`.

## Lane B

### Task 4: Record the skill, status and set tooltips (`claude/tip-t4-record-skills`, tests only)

**Branch:** from Task 1's.

**Files:**
- Create: `Client/tests/support/SkillTooltipScenes.h`; `Client/tests/data/tooltips/skills-quads.txt`,
  `skills-handoff.txt`, `skills-after.txt`, `skills-presses.txt`; `Client/tests/scenes/test_skill_tooltip_scenes.cpp`

**Interfaces:**
- Consumes: Task 1's harness, S4.
- Produces: `std::span<const TooltipState> SkillTooltipStates();` and the lane's probe: `skillTooltip`, its anchor and
  canvas, `byte9304`, `byte9305`, `overlayMode` and the hero's status flags.

- [ ] **Step 1: Write the states**, both sizes, each through the function its stage calls (`DrawTheTooltips`,
  `DrawTheHud`, `DrawTheSetLabel`):
  - Skills: one of each class, one with a requirement missing, one with a note (`aviso`), the force skill with its wave
    name, one a pet gives; from the bar (0x140, 0x1bc) and from the list; one whose top is negative.
  - The raven's four orders. The siege's skill, with its slot found and not found.
  - The eight status icons; 0x35 with the old third line and a named record (Q-C597); 0xcc's three lines.
  - The set window with one set, with two, with a missing class mark (`falta`) and without options (nothing). The set
    label of a used set, of the one with the most options, and of an unused one.
  - `despues-de-un-objeto` for a skill, an order and a status icon. `al-75`, `al-150`, `acentos`.
- [ ] **Step 2: Probe the hand-offs** from real frames: the skill's and the set window's as Task 2's; the status
  help's "in" after its icon and "out" at the next HUD piece that draws; the siege's; the set label's "out" at
  "cursor". `TheSkillTooltipsStartAndEndAsInARealFrame`.
- [ ] **Step 3: Write the script** `skills-presses.txt`: the bar's skill hovered; the list opened and each skill
  hovered; the Dark Lord's orders; each status icon after the packet that gives it; the siege's skill; the inventory's
  set label hovered with a set worn and without one; `/<set>` typed in the chat, F1 (the label goes, the first help
  comes), and an unused set's name.
- [ ] **Step 4: Record and replay**, with the three tests of Task 2's step 4 under this lane's names.
- [ ] **Step 5: Run the `scenes` suite, gates, commit.** `test(client): record the skill, status and set tooltips
  (tooltips Task 4)`.

### Task 5: The skill, status and set tooltips on their documents (`claude/tip-t5-skills`)

**Branch:** from Task 4's with Task 6's merged up. Two commits, as Task 3.

**Files:**
- Modify: `Client/src/game/Tooltips/SkillTooltip.cpp` (`:224` to `:236`; `DrawTheBoxAbove` takes the source),
  `GameTooltips.cpp` (`:320`, `:702`), `Client/src/game/Hud/GameHud.cpp` (`:488`),
  `Client/src/game/Scenes/GameSceneTooltips.cpp` (two entries)
- Create: `Client/tests/render_parity/test_skill_tooltip_pixels.cpp`
- Modify: `test_skill_tooltip_scenes.cpp`

**Interfaces:**
- Consumes: Task 1's `PutTheTooltip`, Task 4's states, Task 6's `TooltipDocument::Skill` and `Set`.
- Produces: the sources `Skill`, `Order`, `Status`, `SetWindow` and `SetLabel`. Their anchors: the x and y the caller
  got before the height came off (skills, orders), or the box's own.

- [ ] **Step 1: Write the failing tests**: `TheSkillViewHoldsItsLines` (a skill, an order, a status icon, both sets:
  texts, kinds, source, `ancho-fijo`'s width), `TheSetWindowTurnsItselfOffAfterItsBox` (`byte9304` is still 1 inside
  the port and 0 after), `AStatusIconWithoutTextShowsTheOldLine` (Q-C597).
- [ ] **Step 2: Red, move the four calls, green.** Task 4's data replays unchanged. Commit: `refactor(client): the
  skill, status and set tooltips fill the view (tooltips Task 5)`.
- [ ] **Step 3: Write the failing document tests**: `TheDocumentsDrawTheRecordedSkillTooltips`,
  `TheNextPortedPieceGetsTheSameState` (messages, the next HUD piece, the cursor), `TheStatusHelpStaysOnLeftTop`, and
  `test_skill_tooltip_pixels` over every state.
- [ ] **Step 4: Add `Skill` and `Set` to `ShownTooltips`.** Green, with the pixel test shown RED once.
- [ ] **Step 5: Run every directory of the gates, commit.** `feat(client): season1 draws the skill, status and set
  tooltips (tooltips Task 5)`.

## Lane C

### Task 6: The element, the four documents and their wiring (`claude/tip-t6-documents`, no visible change)

**Branch:** from Task 1's. Nothing shows a view yet: `ShownTooltips` is empty and no caller has moved.

**Files:**
- Create: `Client/src/engine/Gui/Season1/MuFrame.h`, `.cpp`; `Client/src/game/Gui/TooltipWindows.h`, `.cpp`;
  `Client/src/game/Scenes/GameSceneTooltips.cpp`; the six season1 files of § Files;
  `Client/tests/gui/data/skins/movida/ayuda-objeto.rml`
- Modify: `Season1Elements.cpp`; `GameFrame.h`, `GameScene.cpp`, `GameStages.h`, `GameInterfacePass.cpp`; season1's
  `README.md`, `contracts.md`; the CMake lists; `module-map.tsv`
- Test: `Client/tests/support/TooltipDocuments.h`, `Client/tests/gui/test_season1_tooltips.cpp`,
  `Client/tests/render_parity/test_tooltip_pixels.cpp` (new); `test_season1_elements.cpp`, `test_tooltip_box.cpp`,
  `test_options_panel.cpp` (the contracts' model list)

**Interfaces:**
- Consumes: Task 1's view, port, `Render::DrawTooltipFrame` and box states; S2's `DocumentLayers` and `ViewFields`; S8's
  `mu-tint`, `mu-text-color` and `mu-background`.
- `<mu-frame edge="r g b a" fill="r g b a" mode="…" canvas="…">`: `DrawTooltipFrame` on the element's own left and top
  (rounded, as `mu-help`'s) and its exact width and height. Without the attributes, the original's black and 0.8 black.
- Produces, in `Gui/TooltipWindows.h`:

```cpp
namespace Client::GameGui
{
enum class TooltipDocument : std::uint8_t { Item, Skill, Set, Helps };
inline constexpr std::array<std::string_view, 4> TooltipDocuments{"ayuda-objeto", "ayuda-habilidad", "ayuda-conjunto",
                                                                  "ayudas"};
inline constexpr std::array<std::string_view, 4> TooltipModelNames{"itemTooltip", "skillTooltip", "setTooltip",
                                                                   "helps"};
[[nodiscard]] GAME_API TooltipDocument DocumentOf(Ui::TooltipSource source);
[[nodiscard]] GAME_API std::string_view WordOf(Ui::TooltipKind kind);
[[nodiscard]] GAME_API std::string_view WordOf(Ui::TooltipSource source);

class GAME_API TooltipModel // one per document
{
public:
    explicit TooltipModel(TooltipDocument document);
    [[nodiscard]] Gui::GuiModel& Model();
    void Fill(const Ui::TooltipView& view);
};

class GAME_API TooltipWindows
{
public:
    // Those of `documents` (season1's where the skin lacks one), each on its own model and layers. `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<TooltipWindows>, std::string>
    Open(Gui::GuiHost& host, std::span<const TooltipDocument> documents);
    // The view's document filled and laid out on `canvas`; false, and nothing done, if it is not open.
    [[nodiscard]] bool Show(const Ui::TooltipView& view, const Render::CanvasTransform& canvas);
    void Draw(Ui::TooltipSource source, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
};
} // namespace Client::GameGui
```

- The fields of every model: `source` (word), `framed`, `left`, `top`, `width` and `height` (exact), `anchorX`,
  `anchorTop`, `anchorBottom`, and `lines` (`text`, `kind`, `bold`, `left`, `top`, `columns`, `gap`), where `columns` is
  the text "`<first> <width>`" that `mu-text` reads. `helps` also has `cells`, with the same item fields.
- `caja-ayuda.rml`, the template the four documents hold (`<body data-model="itemTooltip"><template
  src="s1-ayuda"/></body>`):

```html
<template name="s1-ayuda" content="content">
<head/>
<body>
    <mu-frame class="ayuda-marco" data-if="framed" mode="alpha" data-style-left="left + 'dp'"
              data-style-top="top + 'dp'" data-style-width="width + 'dp'" data-style-height="height + 'dp'"/>
    <!-- After the frame the original leaves the alpha test off; without one it is on. -->
    <div data-for="line : lines">
        <mu-text class="ayuda-renglon" data-attr-mode="framed ? 'alpha-notest' : 'alpha'" data-attr-kind="line.kind"
                 data-attr-font="line.bold ? 'bold' : 'normal'" data-attr-text="line.text"
                 data-attr-columns="line.columns" data-style-left="line.left + 'dp'" data-style-top="line.top + 'dp'"/>
    </div>
    <div id="content"></div>
</body>
</template>
```

  `ayudas.rml` puts the `cells` loop inside the template, with `mode="alpha"`. Its iterator is `cell`.
- `ayudas.rcss` gives each kind its colour, `.ayuda-renglon[kind="opcion"] { mu-tint: 0.5 0.7 1; }` and so on: `falta`
  1 0.2 0.1; `dorado` 1 0.8 0.1; `excelente` 0.1 1 0.5; `arcangel` 1 0.1 1; `apagado` 0.4 0.4 0.4; and, in white,
  `aviso` `mu-background: #a00000ff`, `nota` `#0000a0ff`, `tu-fila` `#a06600ff`, `conjunto` `#3c3cc8ff` with
  `mu-text-color: #00ff00ff`. Every body has `pointer-events: none`.
- `GameSceneTooltips.cpp`: `OpenTheTooltips(GameFrame&)` and `CloseTheTooltips(GameFrame&)`, called beside the old
  windows' in `GameScene.cpp`. `GameFrame` gains `std::unique_ptr<GameGui::TooltipWindows> tooltips;` and
  `Ui::TooltipPorts tooltipPorts;`. The port shows, flushes the sprites, draws into `canvas.gui` and flushes the GUI.
  `HudContextOf` gives `.tooltips = &frame.tooltipPorts`. `ShownTooltips` is the list of open documents, empty here.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_elements`: `MuFrameDrawsThePortedFrame` (the vertices of `DrawTooltipFrame` for widths with a
    fraction and height 0, on Right, Hud and LeftTop, at three sizes) and `MuFrameTakesItsColours`.
  - `test_season1_tooltips`:
    - `EachDocumentDrawsTheRecordedBoxes`: every state of `box-quads.txt`, on each of the four documents.
    - `EachKindHasItsColours`: the eleven, against 0x5af368's floats and dwords.
    - `EverySourceHasItsDocument`: the eleven sources, with their words.
    - `TheCellsComeAfterTheLinesWithTheAlphaTest`: on `ayudas.rml`.
    - `AnUnchangedTooltipMarksNothing`: a second `Fill` with the same view leaves `TakeChanged()` empty.
    - `TheSameDocumentServesTwoTooltipsInAFrame`: two views on one document, on Hud and then LeftTop, draw both boxes.
    - `TheBoxFollowsAResizeAndAnInterfaceSize`: 1024 × 768 to 1600 × 900, then 75 % and 150 %, each view filled at
      its size.
    - `AMovedTooltipIsDrawnWhereTheSkinPutsIt`: `movida`'s, 30 units to the right.
    - `AClosedDocumentShowsNothing`: `Show` is false for a source whose document was not opened.
  - `test_tooltip_pixels`: the box states on both backends at both sizes, through `TooltipPixels`, the fixture in
    `TooltipDocuments.h` that Tasks 3, 5 and 8 use.
  - `test_tooltip_box`: `TheSceneOpensAndClosesTheTooltips`, in a `GuiScene`: the port is there from Enter to Leave, and
    a frame with an item under the mouse draws as before.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the element, the model, the documents and the wiring.
- [ ] **Step 4: Run every directory of the gates.** The goldens do not change. `contracts.md` gains four sections, whose
  notes give call 3's table and the sources' words in Spanish. The README gains the documents and `mu-frame`.
- [ ] **Step 5: Gates and commit.** `feat(client): the tooltips' documents and their element (tooltips Task 6)`.

### Task 7: Record the help overlays (`claude/tip-t7-record-helps`, tests only)

**Branch:** from Task 6's.

**Files:**
- Create: `Client/tests/support/HelpScenes.h`; `Client/tests/data/tooltips/helps-quads.txt`, `helps-handoff.txt`,
  `helps-after.txt`, `helps-presses.txt`; `Client/tests/scenes/test_help_scenes.cpp`

**Interfaces:**
- Consumes: Task 1's harness, S4.
- Produces: `std::span<const TooltipState> HelpStates();` and the lane's probe: `overlayMode`, `helpItem`,
  `durabilityWarning`, the item help's table and each letter's `help`.

- [ ] **Step 1: Write the states**, both sizes:
  - F1's first and second help.
  - The item help of a sword (all the damage columns), an armour, a shield, a staff, a sceptre, a scroll (one row), a
    set item, late wings and an item with no requirement; the first again after another item (the table refills); the
    level column with rows in red.
  - The item help at the design widths 640, 800, 1024 and 1280 (`GameItemHelp.cpp`'s layouts), and at 2560 × 1080.
  - `despues-de-una-habilidad`: the first column's title keeps line 0's bold.
  - The portrait's help with the letter in the middle and at the screen's top, and with two letters, both with it on.
  - `al-75`, `al-150`, `acentos`.
- [ ] **Step 2: Probe the hand-offs**: "in" after the stage "messages", "out" at "set label" and "cursor"; the
  portrait's from the old windows' stage, "in" after its icon and "out" at the next window's first piece.
- [ ] **Step 3: Write the script** `helps-presses.txt`: F1 four times (first, second, off, first); `/<item>` typed, then
  F1 (off); an arrow's name (the mode closes itself in the same frame); /move after the item help; the letter's help
  button pressed and released, with one letter and with two.
- [ ] **Step 4: Record and replay**, with the three tests of Task 2's step 4 under this lane's names.
- [ ] **Step 5: Run the `scenes` suite, gates, commit.** `test(client): record the help overlays (tooltips Task 7)`.

### Task 8: The help overlays on `ayudas.rml` (`claude/tip-t8-helps`)

**Branch:** from Task 7's. Two commits, as Task 3.

**Files:**
- Modify: `Client/src/game/Tooltips/GameHelps.cpp` (`:80`), `GameItemHelp.cpp` (`:279`, `HelpColumns`,
  `DrawTheColumns`, `DrawTheItemHelp`), `Client/src/game/Messenger/LetterPortrait.cpp` (`:905`),
  `Client/src/game/Scenes/GameSceneTooltips.cpp` (one entry)
- Create: `Client/tests/render_parity/test_help_pixels.cpp`
- Modify: `test_help_scenes.cpp`

**Interfaces:**
- Consumes: Task 1's `FillTheTooltip` and `ShowTheTooltip`, Task 6's `TooltipDocument::Helps`, Task 7's states.
- Produces: the sources `FunctionHelp`, `ItemHelp` and `Portrait`. `DrawTheItemHelp` fills the framed box, appends each
  column's filled lines to that view's `cells`, and shows it once at the end, where it leaves Opaque today
  (`GameItemHelp.cpp:519`). Each column still measures its sample with the font its box left. A column that stops with
  an error now stops before anything is drawn; the frame ends in that error either way.

- [ ] **Step 1: Write the failing tests**: `TheHelpViewHoldsItsLines` (F1's titles and texts, the portrait's three in
  mode 1), `TheItemHelpIsOneView` (one `show` a frame; the cells' texts, kinds and lefts for the sword at 1024),
  `AnArrowsHelpShowsNothing`.
- [ ] **Step 2: Red, move the calls, green.** Task 7's data replays unchanged, and so does family 4c's
  (`tests/data/friends/`). Commit: `refactor(client): the help overlays fill the view (tooltips Task 8)`.
- [ ] **Step 3: Write the failing document tests**: `TheDocumentDrawsTheRecordedHelps`,
  `TheNextPortedPieceGetsTheSameState` (the set label, the next old window), `TwoLettersShowTheirHelps`, and
  `test_help_pixels` over every state.
- [ ] **Step 4: Add `Helps` to `ShownTooltips`.** Green, with the pixel test shown RED once.
- [ ] **Step 5: Run every directory of the gates, commit.** `feat(client): season1 draws the help overlays (tooltips
  Task 8)`.

## Together again

### Task 9: The lanes meet; the tests on data; the ported drawing goes (`claude/tip-t9-meet`)

**Branch:** from Task 3's, with Tasks 5 and 8 merged up. The recordings under `tests/data/tooltips/` stay byte for byte.

**Files:**
- Modify: `Tooltips/TooltipBox.*` (delete `DrawTheTooltipBox`, `DrawTheFrame`, `DrawTheLines`, `DrawLine`,
  `SetLineColor`, `LineColors`' drawing use and the drawing from the view; `LineColors` stays, since the fill leaves
  `hud.textColors`), `GameTooltips.h`; `Scenes/GameSceneTooltips.cpp` (`ShownTooltips` goes, all four open);
  `TooltipWindows::Open` (loses its list); `Tooltips/TooltipLines.h` and its users (the enum's names);
  `canvas-sites.tsv`; the tests of Step 2

**Interfaces:**
- `enum TooltipColor` takes the kinds' names, so no name says a colour it does not have: `TooltipWhite`,
  `TooltipOption`, `TooltipMissing`, `TooltipGold`, `TooltipExcellent`, `TooltipWarning`, `TooltipArchangel`,
  `TooltipNote`, `TooltipHeroRow`, `TooltipSetPiece`, `TooltipOff`. The values do not change. Its own commit, with no
  other line.
- Without a port, `ShowTheTooltip` draws nothing and still leaves white and Opaque.

- [ ] **Step 1: Merge and run every suite**, with both drawings still there. Commit the merges.
- [ ] **Step 2: Move the tests onto the view**, one row at a time, with the ported drawing still present. Each test
  that reads quads or drawn texts today, and what it asserts after:
  - `test_game_tooltips`:
    - `TheBoxMeasuresFramesAndCentersEachLine`: the view's place, size and columns. The frame's five quads are Task 6's
      `MuFrameDrawsThePortedFrame`.
    - `AnEmptyLineEndsTheBoxAndSomeColorsCarryABackground`: the line count and the kinds. The colours are Task 6's
      `EachKindHasItsColours`.
    - `TheModeThreePutsEachLineAgainstTheRightEdge`, `TheModeOnePutsEachLineAgainstTheLeftEdge` and
      `TheTextBoxIsInPixelsAtAnotherResolution`: each line's `firstColumn` and `columns`.
    - `TheSetWindowListsTheWornSetAndTurnsItselfOff`, `TheSetLabelListsTheOptionsOfTheSet` and
      `AnUnusedSetTurnsTheLabelOff`: the lines, the source, `byte9304` and `byte9305`; no view for the last.
  - `test_item_tooltips`:
    - `TheSaleWarningShowsTheCursorItemUnderTheMouse`: a view or none, on each side of each edge.
    - `TheBoxGoesAboveTheItemOrBelowItWithoutRoom`: `top` and `anchor`.
    - `TheRepairTooltipOfAFullWeaponHasNoPrice`: the lines.
    - `ThePetTooltipTakesOverAfterClearingTheLines`, `TheEmptyItemDrawsNothing` and `SomeItemsHaveNoRepairTooltip`: no
      view.
  - `test_pet_tooltip`: `TheFirstHoverAsksForThePetAndDrawsNothing` and `AnotherPlaceTypeOrScalarAsksAgain`: no view and
    the packet. `TheSecondHoverDrawsTheHorse`, `TheSecondHoverDrawsTheRaven` and
    `AHeroWithTheLevelGetsAWhiteLineAndTheBoxStaysAtYWithoutRoom`: the lines and `top`.
  - `test_skill_tooltip`: `TheBoxGoesAboveYInEachResolution`: `top` at each size (its helper at `:339` stops calling the
    deleted function). `TheDarkLordCommandsShowTheirHelpWithoutTheRecord`: the order's lines.
  - `test_game_helps`: `TheFirstHelpDrawsItsBox`: the view. `TheBoxCutsWithAnotherModeAndPastItsLines`: both errors,
    through `FillTheTooltip`. `ASpaceOnlyMovesDownAndAWidthSetsTheBox`: the gaps and the width. The four others that
    read the batch (`:220`, `:233`, `:245`, `:260`): the view or none.
  - `test_game_item_help`: the eleven tests from `:383` to `:632`: `lines` and `cells`, with their texts, lefts, tops,
    bold and kinds at each design width.
  - `test_game_hud`: `TheMouseOverAStatusIconShowsItsHelp` and `AStatusIconWithoutTextKeepsTheThirdLine`: the view's
    lines. Their checks of the shared lines stay.
  - `test_siege_battle_ui`: `TheSkillIconUnderTheCursorDrawsTheSkillTooltipAfterTheSlotLookup`: the view, after the
    lookup.
  - `test_letter_portrait`: `TheWholePortraitDrawsTheModelAndThenItsHelp`: the icon's quad stays. The help is the view:
    x 116, 86 columns, three lines.

  A test not in the list (`rand()`, packets, lines, errors) does not change. The PR lists each row with the assertion
  that took its place (lesson 8).
- [ ] **Step 3: Add `AnItemAndTheHelpShareAFrame`** (`test_help_scenes.cpp`): in a `GuiScene`, F1's first help and an
  item under the mouse, then a letter with its help on and the same item. Both boxes' vertices are the recorded ones.
- [ ] **Step 4: Delete the ported drawing**, the list and the constants only it used. `git grep DrawTheTooltipBox` finds
  only the research, whose § Los tooltips gets one line that says where the drawing went.
- [ ] **Step 5: Rename the enum**, in its own commit: `refactor(client): the tooltips' colours by what they mean`.
- [ ] **Step 6: Run every directory of the gates.** The goldens' `draw` column changes only where a frame shows a
  tooltip, with the proof in the PR.
- [ ] **Step 7: Commit.** `refactor(client): the ported tooltip drawing goes (tooltips Task 9)`. If the tests' move
  passes 3,000 changed lines, steps 1 and 2 are one PR and the rest the next (lesson 9).

### Task 10: Real-client captures and the family's docs (`claude/tip-t10-captures`)

**Branch:** from Task 9's. Run by the one capture agent.

**Files:** `docs/adr/0036-rmlui.md` (one line, with the pixel claim), season1's `README.md` (the family's summary).

- [ ] **Step 1: Copy the binaries** (main and its `.so`) of Task 1's head («Antes») and Task 9's («Después») to a
  scratch folder.
- [ ] **Step 2: Capture**, world in black, OpenGL and SDL GPU, 1024 × 768 and 1920 × 1080: an item in the grid and one
  worn, an item in a shop, a skill, F1's two helps, an item help and a set label. Each binary against itself is the
  control. Every pair differs by 0 pixels. A state the fake server cannot reach is named in the PR, with the offscreen
  pixel test that stands for it.
- [ ] **Step 3: `--stats`** on both backends, before and after, with nothing open, with an item's tooltip and with the
  item help (about 170 texts, the family's largest document). The numbers go in the PR.
- [ ] **Step 4: The three sheets** go to the controller for Emanuel (call 14).
- [ ] **Step 5: Docs and commit.** `docs(client): the tooltips in season1, captured (tooltips Task 10)`.

---

## Execution waves

| Wave | Tasks at once | From | What they fight over |
| --- | --- | --- | --- |
| 1 | 1 | `claude/char-t3-shared` | nothing |
| 2 | 2, 4, 6 | Task 1's head | the tests' CMake lists, a line each |
| 3 | 3, 5, 7 | 2 + 6, 4 + 6, 6 | `ShownTooltips` (3 and 5, one entry each), the CMake lists |
| 4 | 8 | 7 | `ShownTooltips`, when it meets the others in Task 9 |
| 5 | 9, then 10 | 3 + 5 + 8 | alone |

With two agents: the first does 1, 6, 2, 3 and 9; the second 4, 5, 7 and 8 (5 waits for 6, which is done by then).

## After this family

- The sale tooltip follows the dialog's zone `objeto` when families 6 and 7 have both landed (§ What this family needs).
- Family 3's windows carry `AMovedGridMovesItsTooltip`.
- If Emanuel wants each line's role (choice 2), it is a second word in `TooltipLineView`, set by the builders.
