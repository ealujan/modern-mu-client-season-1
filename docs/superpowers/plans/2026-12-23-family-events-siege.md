# The events, the castle and the siege in season1 (interface step 6, family 8) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every window and HUD piece of the events and the castle siege is drawn by season1 documents filled from plain
views, pixel-identical to today, and its ported drawing is deleted. That is 19 pieces: the Devil Square and Blood
Castle windows; the event chips with their serial entry and 3D items; the castle's registration, Senior and hunt
windows; the siege weapon, gate, skill bar, clock, minimap panel and switch holders; Crywolf's interface and contract;
the event countdown, the castle points, the event time and the war's outcome.

**Architecture:** Each ported draw becomes a fill. It runs at today's point of the frame, keeps today's reads, writes
and `rand()` in their order, and writes a plain view. Then it hands the view to a port of its module's state, and
`game/Gui` draws the season1 document there (flush the sprites, draw the document, flush the GUI), as the guild does
(`Scenes/GameSceneGuild.cpp:37-54`). The clicks read their boxes back from the documents' zones through
`Ui::OpenWindowZones`, which keep the original's boxes until each window's first draw. The family is cut in four lanes
that share only a short tests-only first task: A event windows, B castle windows, C the battle, D Crywolf and the
notices. Each lane has its own views, ports, binder, scene file, documents, recordings and tests.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md`. Roadmap:
`docs/superpowers/plans/2026-12-14-families-overview.md`, "### 8. Events and siege". Code read: `claude/lanes-meet`
(a51c5240); paths below are under `Client/src/game/` unless they say otherwise.

## What the family is today

HUD stages are the numbers of `Hud/GameHud.cpp`'s comments. "rand" says what the draw spends.

| Piece | Draw | Step | Stage, canvas | Writes while drawing |
| --- | --- | --- | --- | --- |
| Devil Square | `Events/EventNpcWindows.cpp:222-265` | `:334-373` | 18, Right | NPC corner (224-225), `devilSquareLevels`; rand: the own record per row |
| Blood Castle | `EventNpcWindows.cpp:268-314` | `:376-416` | 18, Right | NPC corner (270-271); rand: the own record per row |
| Chips (types 1 to 5) | `Events/EventChipWindow.cpp:577-632` | `:527-575` | 18, Right | inventory corner (586-587), `pendingClick`, `leftHeld`, the EDIT, its focus, `focusedList` |
| Chips' 3D items | `EventChipWindow.cpp:634-655` | none | 27, Right | rand of `DrawUiItem` |
| Registration | `CastleSiege/CastleRegistrationDrawing.cpp:194-234` | `CastleWindowSteps.cpp:168-203` | 18, Right | window box, `button`; the lists; rand: the marks' count |
| Senior | `CastleSeniorDrawing.cpp:379-402` | `CastleWindowSteps.cpp:512-545` | 18, Right | window box, 7 buttons, both taxes and `releasedClick` (226-243) |
| Hunt | `CastleHuntDrawing.cpp:131-156` | `CastleWindowSteps.cpp:245-288` | 18, Right | window box, 4 buttons, `enter` state; rand: the visitor's zen |
| Siege weapon | `CastleSiege/SiegeControlsDrawing.cpp:119-165` | `SiegeBattleUi.cpp:125-168` | 18, Right | none |
| Siege gate | `SiegeControlsDrawing.cpp:167-204` | `SiegeBattleUi.cpp:170-194` | 18, Right | none |
| Skill bar | `SiegeControlsDrawing.cpp:285-334` | `SiegeBattleUi.cpp:315-391` | 25, Hud | `skillPressed` (235-236), font and colors (329-331); rand: 60, and the own record on hover |
| Clock | `SiegeControlsDrawing.cpp:247-283` | none | 16, Hud | `blink`, `blinkTime` (258-262) |
| Siege panel | `SiegePanelDrawing.cpp:300-320` | `SiegePanelSteps.cpp:151-161` | 31, Right | `offsetX`, `offsetY` (104-105), `status[4]` (173); rand: `IsOpen`, two per actor |
| Switch holders | `Hud/GameHud.cpp:1642-1695` | none | 4, Left | frees the object outside the zone (1666); rand: two cells |
| Crywolf interface | `Events/Crywolf/CrywolfInterfaceDrawing.cpp:656-669` | `Hud/GameUi.cpp:281-310` | 21, Hud | notice, slide, tips, boss bar, clock, results' close |
| Crywolf contract | `CrywolfInterfaceDrawing.cpp:671-711` | `CrywolfContract.cpp:160-216` | 26, Hud | the DC's colors for the rest of the HUD (676), its close |
| Countdown | `Hud/GameHud.cpp:851-869` | none | 11, Left | `field08` goes back after 30 s (`Events/In/EventPackets.cpp:1279-1333`) |
| Castle points | `Events/EventDrawing.cpp:526-572` | none | 11, Hud | `chaosCastleArea` (469-479), colors |
| Event time | `Guild/GuildDrawing.cpp:259-284` | none | `0x637668`, Hud | font; rand of `WorldWidth()` |
| War outcome | `GuildDrawing.cpp:338-385` | `Hud/Dialogs/GameDialogSteps.cpp:944-957` | `0x637668`, Hud | font, colors, blend |

Order at stage 18 (`Ui/PanelRegistry.cpp:91-94`): the weapon and gate, the warehouse, the event NPC windows and the
chips, the quest … the guild, the three castle windows, the panels' dialog. The event time runs after the whole HUD
(`Scenes/GameInterfacePass.cpp:492`), before the old windows.

### What others already moved, or keep

- Chat's plan (Tasks 8 and 9) takes stages 6 to 10 and 15 (`estados`, `avisos-heroe`, `macro`, `marquesina`). It leaves
  stages 4, 11, 16, 21, 25, 26, 31 and the event time here. The chat log's move under Crywolf's state is chat's.
- Social took stages 2, 3 and 14 (the war and soccer score, the party's bars, the duel). F3 23 is its data.
- Dialogs (its call 9) takes the event boxes 0x8b, 0x97 and 0x9b (`Events::DrawTheEventBoxText`). Its call 12 steps
  0xa7 and leaves the outcome's drawing here. The castle's popups are its panels' dialog.
- Stage 1's sands (Crywolf's too) are weather over the world, not a window. They stay ported (call 13).

### The two shared corners

- **0x78aba28, the NPC corner (`GameUi().npcWindowX/Y`).** Devil Square and Blood Castle write (0x104, 0) in the draw
  and in the step (`EventNpcWindows.cpp:466-473`). Senior's craft tab writes it once, in the step that opens the tab
  (`CastleWindowSteps.cpp:331-332`).
  Family 3's shop, vault and chaos box write it too. The step reads it for "the mouse is over the window"
  (`Hud/GameUi.cpp:1442-1464`, 0xbe by 0x1b1) and for the grids (1343-1375, 1561-1562).
- **Family 3 defines this corner's layout** (`2026-12-23-family-shop.md`, its calls 2 and 3 and its Task 2):
  `Kernel::NpcWindowLayouts` in `Kernel/WindowLayouts.h`, held in `Ui::GameUiState::npcLayouts`. Each window writes the
  corner from its own `window` box. This family adds two members, `devilSquare` and `bloodCastle`, both
  `EventNpcLayout {LayoutBox window{260, 0, 190, 433};}`, and takes over `castleCraft` (`CastleCraftLayout`: `window`
  the same, `grid` (15, 110, 160, 80)), which family 3 leaves with its defaults.
- **Who waits.** Task 4 needs only the struct. If family 3's Task 2 is not merged, Task 4 adds `NpcWindowLayouts` with
  these two members alone, under the same names and in the same place, and the merge keeps every member. Task 10 needs
  `castleCraft` and its readers, so its last step waits for family 3's Task 2.
- **The craft tab's cells and its items do not coincide.** The window is drawn at x 257 (`CastleSeniorDrawing.cpp:382`)
  and its cells at (257 + 15, 65 + 47) = (272, 112) (`:33`, `:337`). The items, the hover and the drops count from the
  corner: (260 + 15, 110) = (275, 110) (`Hud/GameInventoryHud.cpp:507-515`, `Hud/GameUi.cpp:1343`, `:1375`). So the
  items stand 3 units to the right of the cells and 2 above them, and season1 keeps that.
- **0x78a5a14, the inventory's corner (`Hud().inventoryX/Y`).** Only the chips use it here. They write it after the
  inventory's document wrote it (stage 18's order) and never touch `Kernel::InventoryLayout`. Its other users are the
  inventory, window 0x2000 (family 3) and the set-label tooltip (family 6). `ChipsScenesTest`
  (`Client/tests/scenes/test_inventory_scenes.cpp:426-437`) already guards the hand-over.

### Where the draw's box is not the step's

These get two zones, `<name>` for the art and `<name>-clic` for the step (the dialogs' rule):

| Place | Draw | Step |
| --- | --- | --- |
| Registration's tabs | y 88 or 90, 18 or 16 high (`CastleRegistrationDrawing.cpp:178-179`) | y 91, 16 high (`CastleWindowSteps.cpp:176`) |
| Senior's tabs | y 48 or 50 (`CastleSeniorDrawing.cpp:362-364`) | y 50, 16 high (`CastleWindowSteps.cpp:291-300`) |
| Senior's gates and statues | y 118 for the first gate (`CastleSeniorDrawing.cpp:212-221`) | y 122: each 4 lower (`CastleWindowSteps.cpp:398-406`) |
| Hunt's checkbox | (485, 115) and its label | (470, 115, 150, 24) (`:254`) |
| Weapon's action | (470, 325, 150, 48) | x 470 to 620, y 330 to 378, inclusive (`SiegeBattleUi.cpp:154`) |
| Gate's action | (470, 325, 150, 48); it lights in the step's box | (470, 325, 213, 64), half-open (`:180`) |
| Siege panel's opacity | the digits at (+25, +32) | (+5, +28, 38, 16), inclusive (`SiegePanelSteps.cpp:71`) |
| War outcome's OK | (285, 280, 70, 20) | x 0x11d to 0x163, y 0x106 to 0x11a, inclusive: 18 units higher |

Every other place has one zone. The comparison (strict, half-open or inclusive) stays in the code that compares today.

### How each state is reached (recordings come only through these)

| State | Map | Opener |
| --- | --- | --- |
| Devil Square, Blood Castle | any | the NPC talk reply 0x30 (`Npc/In/NpcReplies.cpp:153`, `:157`) → `EventNpcPanel`, `SecondEventNpcPanel` |
| Chips 1 to 5 | any | packet 94 (`Events/In/EventPackets.cpp:791-818`); the counts by 95, the numbers by 96, the serial result by 9D |
| Registration | any | B2 00 with 1 or 2 (`CastleSiege/In/CastleSiegeReceive.cpp:145-172`); B2 01 to 04; the lists by B4 and B5 |
| Senior | any | talk 0x30 → `CastleSiegeListPanel` (`NpcReplies.cpp:165-168`); B3 the NPCs; B2 08 the taxes, 10 the money |
| Hunt | any | B9 03 with mode 1, 2 or 3 (`CastleHuntReceive.cpp:42-60`) |
| Weapon | any | B7 00 with result 1 and mode 1 or 2 (`CastleBattleCommands.cpp:260-267`) |
| Gate | any | B2 11 with result 1 (`:225-236`); its two looks by the actor's gate state (B2 13) |
| Siege flags, clock | 30 | B2 17 (active, and the clock's reset), B2 1E (its hours and minutes) |
| Skill bar | 30 | B2 17, then B2 19 (the side: `byte360` 6, 7, 8 or 12, `CastleBattleActors.cpp:116-128`); points by B8 01 |
| Siege panel 0, 1, 2 | 30 | the entry (`SiegeBattleUi.cpp:197-227`: no guild, a guild, a union's master); B2 1D, B6, BB |
| Switch holders | 30 | B2 20, twice (`CastleBattleReceive.cpp:78-95`), with the hero inside x 150-200, y 180-230 |
| Countdown | 9, 11 to 17, 18 to 23 | the entry arms the object (`Session/MapLoad.cpp:428-448`), then 92 (`EventPackets.cpp:717-723`) |
| Castle points | 11 to 17, 18 to 23 | the entry, then 9B with 0, 1, 4 (Blood Castle) or 6 (Chaos Castle) (`:883-…`) |
| Event time, outcome | any | F3 22 (`:1170-1175`), F3 24 with `present` below 3 (`:1211-1221`) |
| Crywolf's notice, state, rank | 34 | BD 00, 02, 04, 05, 07 (`Events/Crywolf/In/CrywolfPackets.cpp:85-308`) |
| Crywolf's results | any | BD 08 (`:310-328`) |
| Crywolf's contract | 34, stage 3 or 4 | a click on an altar (`CrywolfContract.cpp:218-256`), or BD 03 |
| Dialog 0xa7 (the outcome's step) | any | **none in `Client/src`**: set by hand, named so, as `test_game_dialog_steps.cpp:1323` does |

The repository's data has maps 9, 11, 18, 30 and 34 (`Client/assets/Data/world10`, `12`, `19`, `31`, `35`). A test
enters one with `T16::SceneTest::Teleport` (`Client/tests/scenes/test_game_t16_support.h:149`).

## Calls this plan makes (Claude's, for Emanuel to check)

1. **Four lanes after one short task.** The base is `claude/char-t3-shared` (9a16742a: `claude/lanes-meet`, the shared
   `mu-text` modes, `Ui::HelpView` and `Kernel/WindowLayouts.h`'s family layouts). The roadmap puts this family after 3
   and 5. Only three small points need them, and each has its rule in § Lanes and conflicts: the NPC layout, the event
   boxes' rows and the outcome's step. So the lanes start now.
2. **A dead twin goes.** `Events::DrawTheEventTime` (`EventDrawing.cpp:482-524`) has no caller but four lines of
   `test_event_drawing.cpp` (183, 225, 260, 277). The game calls `Guild::DrawTheEventTimeAndOutcome`. The live code
   moves to `Events` as the fill, both others are deleted, and the four tests run on the fill. The twin's stop for a
   text longer than the original's stack buffer stays: the original would overwrite its stack.
3. **The event time and the outcome become the events' code.** They read only `Kernel::GuildBattle` and the guild
   directory, so `Events` can fill them (`modules.tsv`: `Events` may not include `Guild`, and does not need to).
4. **Every click comes from its document** (Emanuel's card of 2026-12-15). Windows that open use
   `Ui::OpenWindowZones`: the original's boxes until the first draw after each opening. The castle's old buttons need no
   such rule: their fill writes `base.x`, `base.y` in the draw and the step reads them a frame later
   (`CastleWindowDrawing.cpp:58-60`, `Ui::ClickTheButton`), so the fill takes the box from the zone of that same frame.
5. **The writes made while drawing stay in the fills, in order.** The table above lists them. The ones a test must pin:
   `devilSquareLevels` (the step sends by them), `chaosCastleArea` (packet 9B's collapses ask for it), the taxes and
   `releasedClick`, `offsetX/Y` (the order sent to the server is computed from them), `status[4]`, `skillPressed`,
   `blink`, Crywolf's counters, the countdown's reset, the freed switch holders and the colors left in the DC.
6. **The minimap is data.** The view carries the crop as four floats (u, v, du, dv), and lists of dots, marks and
   members with their places and kinds. The document draws them with `data-for`. A dot outside the map's box is drawn as
   today (`SiegePanelDrawing.cpp:64` does not clip actors; it clips the marks and the members).
7. **The minimap has a frame-time gate** (chat's call 14). With 399 live actors on map 30 at 1920 × 1080, the
   document's median frame may exceed the ported one's by at most 1.0 ms, on OpenGL and on SDL GPU. Past it, one element
   `mu-dots` replaces the dots' `data-for`: one attribute with every dot, one geometry. It is not built unless the gate
   fails.
8. **The map's art keeps its sampling.** `World31\Map1.jpg` and `Map2.jpg` are Linear and Clamp
   (`Terrain/WorldTerrain.cpp:413-421`), and no set of `Assets::ArtSamplingSets()` lists them. A document would read
   them Nearest. Their two entries move to `Assets::SiegeMapTextureSet`, which the terrain's loader and the sampling
   list both use. `game:<slot>` does not reach slot 0x69d (`engine/Gui/GuiTextures.cpp:94-104`: only the guild's slots).
9. **The serial entry is a `mu-edit`** (S6), filled by `Ui::ViewOfTheEdit` from `ChatInput().dialogEdit` as today: 12
   letters, capitals and digits, 150 × 14. The keys, the focus and the bytes stay the game's.
10. **The chips' 3D items stand in the document's zones** `objeto` 0 and 1, with (540, 298) and (540, 333) until the
    first draw. The pass, its `rand()` and the items stay (`EventChipWindow.cpp:634-655`).
11. **One document for Crywolf's interface**, with three parts (results, notice, defense): nothing is drawn between
    them. The contract is another: the battle skill (stage 25) draws in between. The skill bar's help is its own
    document too, because the skill's tooltip (family 6's) is drawn between the bar and the help
    (`SiegeControlsDrawing.cpp:320-328`).
12. **A set of documents per canvas.** `GameGui::DocumentLayers::Place` lays every document of a set on the canvas it is
    given (`Gui/DocumentLayers.cpp:58-65`). Two canvases in one set would lay all of them out twice a frame. Each binder
    keeps one `DocumentLayers` for each canvas, on one model.
13. **Not here:** stage 1's sands, the siege skill's tooltip (family 6), the event boxes' rows and the castle's popups
    (family 7), the crown's and the gates' 3D, the chaos box's "+n%" of BD 09 (family 3).
14. **A failed fill draws nothing.** Today a missing text stops after part of the window is drawn. The error, its
    address and the writes made before it stay. The tests that count the part drawn count the writes instead
    (`AnUnresolvedOpacityFtolKeepsTheBasePrefixAndReportsItsAddress`, `AFirstUnrecognizedStatusDoesNotInvent…`).
15. **The documents take no input** (`pointer-events: none`). Keys, presses, focus and held arrows stay the game's.
16. **Colours are kinds where the game chooses, data where they are a leftover** (dialogs' call 6). The words are listed
    in each views task and in `contracts.md`.
17. **The characterization goldens** keep their `sent`, `rand` and `state` columns. `EventEntry`'s `draw` column changes
    only with `/tmp/prove-golden.py`'s proof, in the documents tasks.
18. **Pictures before the views** (overview § Pictures). The controller makes one dark 1920 × 1080 PNG with Spanish
    labels: «Plaza del Diablo», «Castillo de Sangre», «Fichas y número de serie», «Registro del asedio», «Senior:
    puertas, estatuas, impuestos y mezcla», «Zona de caza», «Arma y puerta del asedio», «Skill del asedio», «Reloj de
    la batalla», «Minimapa del asedio», «Interruptores», «Crywolf: estado, aviso y resultados», «Contrato de Crywolf»,
    «Cuenta regresiva», «Puntos del castillo», «Tiempo del evento» and «Resultado de la guerra». It carries one line:
    «Se ve igual; después se puede cambiar desde la piel. Si la piel mueve un botón, el clic lo sigue.». After each
    documents task he gets the «Antes», «Después» and «Diferencia» sheets.

## Choices for Emanuel

1. **A fourth stack.** The roadmap allows three stacks open at once, and this family has four lanes. *Pick:* run A, B
   and C at once, and D too if a machine is free. D's PRs open after lane A's are merged, so he still reviews three.
2. **The war outcome's OK.** Today its click box is 18 units above the button (a quirk of the original, written in
   `Client/docs/research/2026-11-18-cl9-h6-cierre.md:29`), and only dialog 0xa7 steps it, which nothing in `Client/src`
   opens. So after an F3 24 the frame stays until the return to the selection. *Pick:* this family keeps today's
   behaviour (season1 stays identical) and he decides on a small fix afterwards: open 0xa7 with the F3 24 and put the
   click on the button. There is no original mode (ADR 0032), so nothing forbids it.
3. **The dots outside the minimap.** Today an actor out of the crop is drawn over the frame and beyond. *Pick:* keep it
   in season1 and let a skin clip it with one property (`overflow: hidden` on the map's box).

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window". "What the server sees does not change: packets,
  their bytes and their timing."
- "The model is filled at the point of the frame where the window is drawn today", with call 5's writes in order.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations. `Events`, `Events/Crywolf`, `CastleSiege` and
  `Hud` are layer 9, `Gui` 10, `Scenes` 11. `CastleSiege` may not include `Guild` or `Events`.
- Recording first. A recording is made with the code of the stack's base; a later re-recording runs on a scratch
  worktree whose `Client/src` is that base's, and the PR says so. A merge that changes a file under
  `Client/tests/data/` fails.
- States come from § How each state is reached. A state set by hand says so in its name (`a-mano-…`) and why.
- Hand-offs "in" and "out" come from real frames at the real seams, as a whole `BatchHandOff` (color, blend, alpha test,
  texture). The weapon window sets no blend before its background (`SiegeControlsDrawing.cpp:95-99`), so its "in"
  matters.
- Replayed lines carry no hash of the ported drawing. `after.txt` holds the texts' bytes in hex. Typed text is UTF-8.
  Two states with the same bytes are declared twins, and a test asserts it.
- One idle step after each press. Mouse points are computed from the code's edges: one pixel in and one out.
- Every pixel test is seen RED once. The claim, word for word in ADR 0036 and each documents PR: "the art pixel for
  pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the
  texts vertex by vertex".
- What a deleted quad test checked comes back as an assertion on the view or the scene, listed per test in the PR body.
  Constants that only the deleted drawing used go with it.
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`). New kinds are Spanish words in it.
- MuMain has no license: behavior only, never its code or RCSS. Look up with Context7 any RmlUi API the repository does
  not use yet. In a `data-for`, no iterator is named after a field, and `item.*` is read one element below.
- Gates, per task: ctest by directory (`gui`, `ui`, `scenes`, `render_parity`, `protocol`, `characterization`, `app`);
  `python3 /tmp/gui-kit/werror-full<suffix>.py` on every changed `.cpp`; `clang-tidy-18 -p <build dir> -quiet
  -checks='-*,misc-include-cleaner'` on every changed `.cpp` and `.h`; `bash /tmp/gui-kit/checks.sh <worktree>`
  (functions of at most 60 lines); `clang-format-18 -i`; `git diff --cached | grep -c local-stub` prints 0. MSVC:
  `const auto*` from a `std::array` search, `if constexpr` for constant conditions, no `getenv`, files read with CRLF.
- One PR per task, stacked in its lane (`claude/evt-t<N>-<topic>`); merges go up (`git merge --no-edit`), never rebase;
  commits end with the session's two trailer lines.

## Review Focus

1. **An order placed on the minimap** at zoom 1 and 2 with the hero near each edge: the order (C1 B2 1D,
   `Protocol/CastleSiege/SiegeControls.cpp:25-29`) carries the same cell, computed from the `offsetX/Y` the fill left. A
   skin that moves the map moves the click and sends the same cell. Task 15's `AnOrderSendsTheCellUnderTheMouse` and
   `AMovedMapSendsTheSameCell`.
2. **A window opened by a packet and clicked before its first draw**: the original's boxes. Then drawn, closed and
   opened again on another screen size. Tasks 4, 5, 9, 10, 14, 18: `AJustOpened…UsesTheOriginalsBoxes`.
3. **The state the draw leaves for a packet**: a 9B collapse after the castle points were drawn and before; a Devil
   Square click in the same step the window opened (`devilSquareLevels` still old). Task 17's
   `TheTrapAreaFollowsThePointsDrawn` and Task 3's `TheStepSendsByTheLevelsTheFillLeft`.
4. **The colors and font left in the DC**: in Crywolf's defense every later HUD text without a color of its own goes out
   in 0xff1594ff over 0 (`CrywolfInterfaceDrawing.cpp:676`), with and without the contract open. Task 18's
   `TheDefenseLeavesItsColorToTheRestOfTheHud`.
5. **The ported piece after each document** gets the same `SpriteBatch` state: the inventory grids after the chips, the
   chat log after the clock, the skill's tooltip between the bar and its help, the old windows after the event time.
   Each documents task's `TheNextPieceGetsTheSameState`, probed from real frames.
6. **A full battlefield**: 399 actors, 7 marks and 40 members inside and outside the crop, within the frame-time gate.
   Task 15's `TheFullFieldStaysWithinItsFrameTime`.

## Lanes and conflicts

| Lane | Tasks | Owns |
| --- | --- | --- |
| shared | 1 | `tests/support/EventMaps.*`, the entry hook in `GuiScenes.*` |
| A event windows | 2 → 3 → 4 → 5 | `Events/EventNpcWindows`, `EventChipWindow`, `Gui/EventWindows`, `Scenes/GameSceneEvents.cpp` |
| B castle windows | 6 → 7, 8 → 9, 10 | `CastleSiege/Castle*Drawing`, `CastleWindowSteps`, `Gui/CastleDocuments`, `Scenes/GameSceneCastle.cpp` |
| C the battle | 11 → 12, 13 → 14, 15 | `CastleSiege/Siege*`, `Gui/SiegeDocuments`, `Scenes/GameSceneSiege.cpp` |
| D Crywolf and notices | 16 → 17 → 18, 19 | `Events/Crywolf`, `Events/EventDrawing`, `Gui/EventNotices`, `Scenes/GameSceneNotices.cpp` |
| all | 20 | the lanes' merge, the captures, the docs |

No lane edits another's module files. What they still share:

| File | Shared with | Ours | Resolution |
| --- | --- | --- | --- |
| `Gui/Contracts.cpp`, `assets/Interface/contracts.md` | every lane, every family | one section per lane (`eventos`, `castillo`, `asedio`, `avisos`) | keep all; generate `contracts.md` again |
| `Scenes/GameFrame.h`, `GameScene.cpp` | every lane, every family | one member and one Open/Close line per lane | keep all |
| `tests/*/CMakeLists.txt`, `canvas-sites.tsv`, `module-map.tsv` | every lane, every family | new files, removed draw sites | keep all; recount with the tool |
| `Events/EventsState.h` | A and D | A: `windowPorts`, `windowZones`; D: `noticePorts`, `noticeZones` | keep both |
| `CastleSiege/CastleSiegeState.h` | B and C | B: `windowPorts`, `windowZones`; C: `siegePorts`, `siegeZones` | keep both |
| `Hud/GameHud.cpp` | C (4, 16, 25, 31), D (11, 21, 26), chat (6 to 10, 15, 17), character, family 6 | one call per stage; stages 4 and 11 lose their bodies | keep the stage order |
| `Hud/GameUi.cpp` | A (1461-1464), D (281-310), family 3's Task 2 (1260-1470, 1555-1638), family 2 | A: the event windows' branch of `NoteTheMouseOverTheWindows` | A merges family 3's Task 2 up; the rest are different functions |
| `Kernel/WindowLayouts.h` | family 3's Task 2 | `NpcWindowLayouts::devilSquare`, `bloodCastle` (§ The two shared corners) | keep every member |
| `Events/EventDrawing.*` | family 7's Task 6 (`FillTheEventBoxRows`) | D deletes 187-226, 452-572 | D merges family 7's branch up before Task 19's PR |
| `Hud/Dialogs/GameDialogSteps.cpp` | family 7 (its Task 5 adds the dialogs' zones) | `StepTheWarOutcome` (944-957) | D's Task 19 waits for family 7's Task 5 |
| `Guild/GuildDrawing.*` | family 7's Task 12 | D deletes 259-315 and 338-385 | different functions; merge up |
| `Assets/TextureSets.h`, `ArtSampling.cpp` | every family | C's `SiegeMapTextureSet` | keep both lists' entries |

## Files

| Where | What |
| --- | --- |
| `Kernel/WindowLayouts.h` | `EventNpcLayout`, and `NpcWindowLayouts::devilSquare` and `bloodCastle` (Task 4) |
| `Ui/BoxedText.h` (new) | `Ui::BoxedText`, moved from `Guild::GuildText` (`Guild/GuildView.h:25`), which becomes its alias |
| `Events/EventWindowView.h`, `EventWindowFill.*` (new) | lane A's views and ports; the fills of `EventNpcWindows.cpp` and `EventChipWindow.cpp` |
| `CastleSiege/CastleWindowView.h` (new), `Castle*Drawing.cpp` → `CastleRegistrationFill.cpp`, `CastleSeniorFill.cpp`, `CastleHuntFill.cpp` | lane B's |
| `CastleSiege/SiegeView.h` (new), `SiegeControlsFill.cpp`, `SiegePanelFill.cpp`, `SwitchHolders.*` (new) | lane C's; the holders leave `Hud/GameHud.cpp` |
| `Events/EventNoticeView.h`, `EventNoticeFill.*`, `Events/Crywolf/CrywolfFill.*` (new) | lane D's |
| `Gui/EventWindows.*`, `CastleDocuments.*`, `SiegeDocuments.*`, `EventNotices.*` (new) | one model and one binder per lane |
| `Scenes/GameSceneEvents.cpp`, `GameSceneCastle.cpp`, `GameSceneSiege.cpp`, `GameSceneNotices.cpp` (new) | opening the documents, the ports and the zones |
| `Client/assets/Interface/skins/season1/*.rml`, `eventos.rcss`, `asedio.rcss` (new) | the 18 documents of the table below |
| `Client/tests/support/EventMaps.*`, `EventScenes.*`, `CastleScenes.*`, `SiegeScenes.*`, `NoticeScenes.*` (new) | the maps, the states and the probes |
| `Client/tests/data/events/`, `castle/`, `siege/`, `notices/` (new) | the recordings |

| Document | Piece | Canvas |
| --- | --- | --- |
| `plaza-del-diablo.rml`, `castillo-de-sangre.rml` | the event NPC windows | Right |
| `fichas.rml` | the chips, with the serial entry | Right |
| `asedio-registro.rml`, `asedio-senior.rml`, `asedio-caza.rml` | the castle windows | Right |
| `asedio-arma.rml`, `asedio-puerta.rml` | the siege controls | Right |
| `asedio-minimapa.rml` | the siege panel | Right |
| `asedio-habilidad.rml`, `asedio-habilidad-ayuda.rml`, `asedio-reloj.rml` | the skill bar, its help, the clock | Hud |
| `asedio-interruptores.rml` | the switch holders | Left |
| `crywolf.rml`, `crywolf-contrato.rml` | Crywolf | Hud |
| `evento-cuenta.rml` | the countdown | Left |
| `evento-puntos.rml` | the castle's points and time | Hud |
| `evento-tiempo.rml` | the event time and the war's outcome | Hud |

---

### Task 1: Tests can enter an event map and send its packets (`claude/evt-t1-event-maps`)

**Branch:** from `claude/char-t3-shared`. Tests only, and short: the four lanes wait for it.

**Files:**
- Create: `Client/tests/support/EventMaps.h`, `.cpp`; modify `Client/tests/support/CMakeLists.txt`
- Modify: `Client/tests/support/GuiScenes.h`, `.cpp` (`GuiScene::SetUp`, lines 116-130)
- Test: `Client/tests/scenes/test_event_maps.cpp` (new)

**Interfaces:**
- Consumes: `T16::SceneTest::Teleport` and `Receive` (`test_game_t16_support.h:123`, `:149`), `HideTheSiegePanel`
  (`:209`).
- Produces, in `Client::Tests`:

```cpp
struct EntryMap { std::uint8_t map = 0; std::uint8_t x = 125; std::uint8_t y = 135; std::uint8_t gate = 1; };

// In GuiScene, both virtual: the map the scene starts in (none: Lorencia, as today), entered before EnterTheGame; and
// whether SetUp hides the siege panel of a hero without a guild (true, as today).
virtual std::optional<EntryMap> StartsIn() const;
virtual bool HidesTheSiegePanel() const;

// EventMaps.h: the server's packets as bytes, one builder for each opener of § How each state is reached.
namespace Packets
{
std::vector<std::byte> NpcTalk(std::uint8_t kind, std::span<const std::uint8_t> rates = {});   // 30
std::vector<std::byte> EventCountdown(std::uint8_t type);                                       // 92
std::vector<std::byte> EventPlayState(std::uint8_t state, std::uint16_t remaining, std::uint16_t maxKill,
                                      std::uint16_t currentKill);                               // 9B
std::vector<std::byte> ChipWindow(std::uint8_t type, std::uint32_t count, std::array<std::uint16_t, 3> muto); // 94
std::vector<std::byte> ChipCount(std::uint32_t count);                                          // 95
std::vector<std::byte> MutoNumbers(std::array<std::uint16_t, 3> numbers);                       // 96
std::vector<std::byte> SerialResult(std::string_view text);                                     // 9D
std::vector<std::byte> EventTime(std::uint8_t kind, std::uint16_t seconds);                     // F3 22
std::vector<std::byte> GuildWarOutcome(std::uint8_t present, std::string_view first, std::uint16_t firstScore,
                                       std::string_view second, std::uint16_t secondScore);     // F3 24
std::vector<std::byte> Castle(std::uint8_t subcode, std::span<const std::uint8_t> body);        // B2
std::vector<std::byte> SiegeWeaponOpen(std::uint16_t key, std::uint8_t mode);                   // B7 00
std::vector<std::byte> HuntZone(std::uint8_t mode, bool allowed, std::uint32_t fee, std::uint32_t max,
                                std::uint32_t step);                                            // B9 03
std::vector<std::byte> Crywolf(std::uint8_t subcode, std::span<const std::uint8_t> body);       // BD
}
```

- [ ] **Step 1: Write the failing tests** in `test_event_maps.cpp`:
  - `TheSceneStartsInTheMapItNames`, over maps 9, 11, 18, 30 and 34: `World().CurrentMap()` after `SetUp`, and
    `events.eventObject`'s kind (Devil Square, Blood Castle, Chaos Castle, none, none).
  - `TheSiegePanelStaysWhenTheSceneKeepsIt`: map 30 without a guild has panel kind 0 and `visible` 1.
  - `EachPacketReachesItsHandler`: each builder changes the one field its handler writes (one row each).
- [ ] **Step 2: Run them.** Expected: they do not compile, since `StartsIn` does not exist.
- [ ] **Step 3: Write the hook and the builders.** A body whose layout has no reader field name takes the bytes as they
  are (`Castle`, `Crywolf`).
- [ ] **Step 4: Run `scenes` and `gui`.** All pass: every existing `GuiScene` still starts in Lorencia.
- [ ] **Step 5: Checks and commit.** `test(client): enter the event maps and send their packets (events Task 1)`.

---

## Lane A: the event windows

### Task 2: Record the event NPC windows and the chips (`claude/evt-t2-record-npc-chips`)

**Branch:** from Task 1's. Tests only.

**Files:**
- Create: `Client/tests/support/EventScenes.h`, `.cpp`; `Client/tests/data/events/quads.txt`, `handoff.txt`,
  `after.txt`, `items.txt`, `presses-npc.txt`, `presses-fichas.txt`
- Create: `Client/tests/scenes/test_event_window_scenes.cpp`

**Interfaces:**
- Consumes: Task 1; S3 (`RecordedCase`, `WriteRecordedCases`, `HandOffOf`), S4 (`ReplayAgainst`, `ScenePress`).
- Produces: `struct EventState { std::string name; std::function<void(GuiScene&)> open; };`,
  `std::span<const EventState> EventStates();`, `std::string EventProbe(const GuiScene&)`: both corners, the open
  panels, `field78abb00`, `devilSquareLevels`, `mutoNumbers`, the serial result, the EDIT's length, caret and focus,
  `focusedList`, `pendingClick`, `leftHeld`, `mouseOnUi`, the font and the DC's colors.

- [ ] **Step 1: Write the states**, each at 1024 × 768 and 1920 × 1080: the quads, the hand-off in and out, the next
  ported piece's first quad and texts (the quest's window or the banner), the `rand()` count, and the items' boxes.
  - Devil Square: a Dark Knight; a Magic Gladiator (the second level table); each of the six rows hovered; a row
    hovered with an item on the cursor (it does not light, `Hovered`).
  - Blood Castle: levels 15 (closed all), 80, 270 and 400, classes of both tables; an open row hovered, a closed one.
  - Chips: Rena with 0 and 3 chips, the stone with 0 and 2, Muto with numbers and without (0xffff), type 5, each with
    its top button free, hovered, and pressed held and released; the NPC missing from the table (no title); the close
    button's help.
  - Serial: empty; "ABC123DEF456" typed (12 letters, a 13th refused); the caret on, off and moved; a held arrow; a
    selection; the confirm button hovered and pressed; the result blinking on both signs of the sine (world clock 100
    and 400).
- [ ] **Step 2: Write the scripts**, from `Fighter` and with the packets each press gets back:
  - NPC windows: a row clicked with the right level and the invitation (C1 05 90, then 90 with each result 1 to 6),
    with the wrong level (686, 687), without the ticket (677, 854); Blood Castle's C1 05 9A and its answer; Esc; one
    pixel in and out of each row's four edges.
  - Chips: the Muto button (C1 04 98 01, then 96), Rena and stone (C1 05 95, then 95), the button held for 5 frames;
    the serial typed and confirmed (C1 12 9D, then 9D), with a full inventory (896); letters the filter refuses; the
    close (C1 03 97 and the inventory's `rand()`), with the serial open too (`CloseTheSerialEntry`).
- [ ] **Step 3: Record** with today's code and `MU_RECORD_GUI_DATA=1`.
- [ ] **Step 4: Write `TheRecordedEventWindowsAreTodays` and `TheEventWindowPressesReplay`.** They pass, and a recording
  run fails.
- [ ] **Step 5: Run `scenes`; checks and commit.** `test(client): record the event windows and the chips (events
  Task 2)`.

### Task 3: The event windows fill views (`claude/evt-t3-event-window-views`, no visible change)

**Files:**
- Create: `Events/EventWindowView.h`, `Events/EventWindowFill.h`, `.cpp`, `Events/EventWindowDrawing.h`, `.cpp` (the
  ported drawing from the view; Tasks 4 and 5 delete it)
- Modify: `Events/EventNpcWindows.cpp`, `EventChipWindow.cpp`, `EventsState.h`
- Test: `Client/tests/scenes/test_event_window_views.cpp` (new); Task 2's tests and the two existing test files stay
  green and unchanged

**Interfaces (produces):**

```cpp
namespace Client::Events
{
enum class EventWindowLayer : std::uint8_t { DevilSquare, BloodCastle, Chips };

struct EventRowView { Ui::BoxedText text; std::string kind; };    // "normal", "encima" or "cerrada"
struct EventNpcView
{
    std::string title;
    std::vector<EventRowView> rows;                               // 6 squares or 7 bridges
    std::vector<std::string> story;                               // 670 to 675, or 832 in lines of 26 bytes
};

struct EventChipView
{
    std::int32_t x = 0, y = 0;                                    // the inventory's corner, as the draw writes it
    std::string type;                                             // "rena", "piedra", "serie", "muto" or "fondo" (5)
    std::string title;                                            // empty when the NPC table lacks 236
    std::string button;                                           // "normal", "sin-fichas" or "apretado"
    std::string buttonText;
    std::vector<std::string> texts;                               // the type's four, and the counts' two labels
    std::array<std::string, 2> counts;                            // "x%d"
    std::array<std::string, 4> serialTexts;                       // 893, 916, 917, 894
    std::optional<Ui::EditView> field;                            // the EDIT, with type "serie"
    std::string confirm;                                          // "normal", "encima" or "apretado"
    std::string confirmText;
    std::string result;                                           // 9D's text, empty without one
    std::string resultKind;                                       // "claro" or "apagado", by the sine's sign
    Ui::HelpView closeHelp;
};

struct EventWindowViews { const EventNpcView* npc = nullptr; const EventChipView* chips = nullptr; };
struct EventWindowPorts { std::function<void(EventWindowLayer, const EventWindowViews&)> show; };
// EventsState gains: const EventWindowPorts* windowPorts = nullptr; std::array<Ui::OpenWindowZones, 3> windowZones;

Core::Expected<void, std::string> FillTheDevilSquare(Ui::GameHudContext&, EventsState&, EventNpcView&);
Core::Expected<void, std::string> FillTheBloodCastle(Ui::GameHudContext&, EventNpcView&);
Core::Expected<void, std::string> FillTheChips(Ui::GameHudContext&, EventsState&, EventChipView&);
}
```

`Ui::BoxedText` is lane B's Task 7 on paper; **whichever of Tasks 3 and 7 lands first moves `Guild::GuildText` there**
(one commit, no other change), and the other merges it up.

- [ ] **Step 1: Write the failing tests.** `TheViewsAreTheRecordedTexts` (each state's texts in their order);
  `TheStepSendsByTheLevelsTheFillLeft` (the step before the first fill uses the older levels, then the new ones);
  `EachRowSpendsTheOwnRecordsRandoms` (3848 for each row); `ThePressedButtonSpendsTheClickInTheFill`;
  `TheFieldIsSetUpEveryFrame` (the filter, the limit 12, the focus and `focusedList`); `TextsComeInUtf8`.
- [ ] **Step 2: Run them.** Expected: they do not compile.
- [ ] **Step 3: Split the draws** into the fills and `EventWindowDrawing` from the views. The reads and writes keep
  their order; `windowPorts` stays null, so the ported drawing draws.
- [ ] **Step 4: Run `scenes` and Task 2's replays.** 0 vertices differ.
- [ ] **Step 5: Checks and commit.** `refactor(client): the event windows fill views (events Task 3)`.

### Task 4: Devil Square's and Blood Castle's documents (`claude/evt-t4-npc-documents`)

**Files:**
- Create: `Gui/EventWindows.h`, `.cpp`; `Scenes/GameSceneEvents.cpp`;
  `Client/assets/Interface/skins/season1/plaza-del-diablo.rml`, `castillo-de-sangre.rml`, `eventos.rcss`
- Create: `Client/tests/gui/test_season1_events.cpp`, `Client/tests/render_parity/test_event_window_pixels.cpp`,
  `Client/tests/gui/data/skins/movida/plaza-del-diablo.rml`
- Modify: `Events/EventNpcWindows.*` (its drawing deleted, the steps read the zones, `EventNpcPanels::Opened`),
  `Hud/GameUi.cpp:1461-1464`, `Kernel/WindowLayouts.h`, `Scenes/GameFrame.h`, `GameScene.cpp`, `Gui/Contracts.cpp`
- Test: `test_event_npc_windows.cpp` (its three drawing tests move onto the view and the zones)

**Interfaces:**
- Consumes: Task 3's views and ports.
- Produces: `class GameGui::EventWindows` with `Open(Gui::GuiHost&, Core::Log&)`, `Show(layer, views, canvas)`,
  `Draw(layer, canvas, list)`, `Zone(layer, zone, index) -> std::optional<Ui::Rect>`;
  `Scenes::OpenTheEventWindows(GameFrame&)`, `CloseTheEventWindows(GameFrame&)`;
  `Kernel::EventNpcLayout {LayoutBox window{260, 0, 190, 433};}` as `npcLayouts.devilSquare` and `.bloodCastle`.
- Zones: `ventana` (the layout's `window`, which gives the corner and the UI's box), `cuadro` (index 0 to 5:
  (25, 187 + 40i, 140, 35) from the corner), `puente` (0 to 6: (25, 170 + 35i, 140, 30)). The rows compare half-open.

- [ ] **Step 1: Write the failing tests.** In `gui`: `EachStateDrawsAsThePortedWindow` (vertex by vertex),
  `TheContractNamesTheEventWindows`. In `render_parity`: `TheDocumentsDrawTheEventWindowsOfThePortedGameAt1024x768`
  and `…At1920x1080`, on both backends. In `scenes`: `TheRowZonesAreTheOriginalsAtEveryPixel` (at both sizes, after a
  resize to 1600 × 900 and at 150 %); `AJustOpenedWindowUsesTheOriginalsBoxes`; `AMovedRowMovesItsClick` with `movida`
  (a row 40 units lower and the window 20 to the left: the art, the light, the click, the corner and "the mouse is over
  the window" move together); `TheNextPieceGetsTheSameState`.
- [ ] **Step 2: Run them.** Expected: the documents do not exist. See the pixel test RED once with a wrong width.
- [ ] **Step 3: Write the documents, the binder and the scene file.** The rows are a `data-for` over `rows`; the
  stylesheet tints by `kind`. The corner is written before the fill from the layout and again after `show`, as
  family 3's windows do (its call 4). The step writes it from the layout.
- [ ] **Step 4: Move the steps onto the zones, delete the ported drawing** (`EventWindowDrawing`'s two windows) and its
  constants, and move the three tests: the ranges, the colours and the lines are asserted on `EventNpcView`.
- [ ] **Step 5: Run every suite of the gates; checks and commit.** `feat(client): Devil Square's and Blood Castle's
  windows in season1 (events Task 4)`.

### Task 5: The chips' document, the serial entry and the 3D items (`claude/evt-t5-chip-document`)

**Files:**
- Create: `Client/assets/Interface/skins/season1/fichas.rml`; `Client/tests/gui/data/skins/movida/fichas.rml`
- Modify: `Events/EventChipWindow.*`, `Gui/EventWindows.*`, `Scenes/GameSceneEvents.cpp`, `Gui/Contracts.cpp`
- Delete: `Events/EventWindowDrawing.*`
- Test: `test_event_chip_window.cpp` (its six drawing tests move), Task 4's test files, `test_inventory_scenes.cpp`
  (unchanged and green)

**Interfaces:**
- Consumes: Tasks 3 and 4; `Ui::ViewOfTheEdit`.
- Produces zones, from the inventory's corner (450, 0): `ventana` (its size is the step's mouse box, 0x1b1 high),
  `boton` (chips (35, 231, 120, 22), Muto (35, 220, 120, 24): the document has one for each and shows one), `confirmar`
  (35, 290, 120, 22), `cerrar` (the inventory's close), `objeto` 0 (540, 298) and 1 (540, 333) with the item's own size
  (`Items::ItemSizeOf`), as places only. The opening is packet 94: `EventPackets.cpp:791-818` calls
  `windowZones[Chips].Opened()`.

- [ ] **Step 1: Write the failing tests.** The parity, pixel, zone and hand-off tests of Task 4 over the chips' states,
  plus: `TheSerialFieldDrawsAsTheEdit` (caret, selection, held arrow, first column); `TheItemsStandInTheirZones` and
  `TheItemsStandInTheOriginalsPlacesUntilTheFirstDraw`; `AMovedConfirmMovesItsClickAndItsPress` (the gray, the release
  and the click move, and the press is spent in the fill); `TheChipsWriteTheCornerAfterTheInventory`.
- [ ] **Step 2: Run them.** Expected: `fichas.rml` does not exist.
- [ ] **Step 3: Write the document** and give the 3D items the zones' left and top. Today's press runs in the draw, so
  the fill reads the button's zone of the last frame.
- [ ] **Step 4: Delete the ported drawing**, `DrawTheSerialEdit` with it, and move the six tests onto `EventChipView`.
- [ ] **Step 5: Run the gates; prove `EventEntry`'s golden if its `draw` changed; commit.** `feat(client): the event
  chips in season1 (events Task 5)`.

---

## Lane B: the castle windows

### Task 6: Record the castle windows (`claude/evt-t6-record-castle`)

**Branch:** from Task 1's. Tests only.

**Files:** create `Client/tests/support/CastleScenes.h`, `.cpp`; `Client/tests/data/castle/quads.txt`, `handoff.txt`,
`after.txt`, `presses-registro.txt`, `presses-senior.txt`, `presses-caza.txt`;
`Client/tests/scenes/test_castle_scenes.cpp`.

**Interfaces:** consumes Task 1 and `JoinTheGuild` (`GuildScenes.h:126`; the guild's packets come with it). Produces
`CastleStates()` and `CastleProbe` (the three windows' boxes, each button's `base.x`, `base.y` and `state`, both taxes
and the server's, the selected gate and statue, the lists' scroll, selection and capture, `editedFee`, the panels'
dialog's handle, `releasedClick`, `pendingClick`, the NPC corner, the font and colors).

- [ ] **Step 1: Write the states** at both sizes: quads, hand-offs in and out, the next piece (the panels' dialog or the
  banner), `rand()` and measures.
  - Registration (B2 00 with state −1 to 9): the three tabs of each state that changes them; the owner unknown and
    known; the hero as master and not, registered and not, his guild the owner (button off); 0, 1 and 200 marks in the
    inventory; both lists with 0, 3 and 40 guilds, scrolled, a row chosen, the bar's arrow held; the button and each
    tab hovered; the close help.
  - Senior: both tabs of NPCs with every record alive, one dead, at each life, defense and recovery level, each
    selected; buttons hovered and pressed; tab 2 as master and not (its tab is red); the arrows free and pressed at 0, 1
    and 3; the money 0 and 2^33; the craft tab with and without the master, with items in the grid; the fourth tab's
    height while tab 2 is chosen (`CastleSeniorDrawing.cpp:361-364`).
  - Hunt: modes 0, 1 (allowed with enough zen, with exactly the fee, not allowed), 2 and 3 (allowed and not, the fee at
    0 and at the maximum, each button hovered).
- [ ] **Step 2: Write the scripts**: each tab pressed (B4 or B5 asked for); the register and the mark (B2 01, B2 04) and
  their answers; the give-up popup's yes; a list row, the wheel, PageUp and PageDown, the bar dragged; Senior's buy,
  repair and each upgrade with their popup's yes (B2 05, 06, 07) and the answer; a gate and a statue chosen from the
  icon's top and bottom rows (the 4-unit gap); each tax arrow released, the taxes applied (B2 09), the money typed
  (B2 10); the craft with and without 4 × 5 free cells; the inventory opened and closed by the fourth tab; the hunt's
  checkbox by its label, plus, minus, apply and enter (B9 05, and its popup without money); each close and Esc; a
  popup open blocking the tabs.
- [ ] **Step 3: Record, write `TheRecordedCastleWindowsAreTodays` and `TheCastlePressesReplay`, run `scenes`, commit.**
  `test(client): record the castle windows (events Task 6)`.

### Task 7: Registration and hunt fill views (`claude/evt-t7-registration-hunt-views`, no visible change)

**Files:**
- Create: `Ui/BoxedText.h`, `CastleSiege/CastleWindowView.h`, `CastleSiege/CastleViewDrawing.h`, `.cpp` (the ported
  drawing from the views; Tasks 9 and 10 delete it)
- Modify: `CastleSiege/CastleRegistrationDrawing.cpp`, `CastleGuildListDrawing.cpp`, `CastleHuntDrawing.cpp`,
  `CastleWindowDrawing.*`, `CastleSiegeState.h`, `Guild/GuildView.h`
- Test: `Client/tests/scenes/test_castle_views.cpp` (new)

**Interfaces (produces):**

```cpp
namespace Client::CastleSiege
{
enum class CastleLayer : std::uint8_t { Registration, Senior, Hunt };
enum class CastleButtonId : std::uint8_t                 // the zone's index in `boton`
{ Register, NpcAct, UpgradeLife, UpgradeDefense, UpgradeRecovery, ApplyTaxes, TakeMoney, Craft, HuntCommit, HuntPlus,
  HuntMinus, HuntEnter };

struct CastleButtonView { CastleButtonId id{}; bool shown = false; Ui::OldButtonView look; };  // ViewOfTheButton's
struct CastleTextView { Ui::BoxedText text; std::string kind; };  // "titulo", "normal", "nota", "rosa", "negro",
                                                                  // "alcanza" or "no-alcanza" (the visitor's zen)
struct CastleTabView { Ui::BoxedText label; std::string kind; };  // "elegida", "normal" or "prohibida"

struct CastleColumnView { std::string text; std::int32_t left = 0; };  // it ends at its anchor (Text::EndingAt)
struct CastleGuildRowView
{
    std::int32_t top = 0;
    std::string kind;                                    // "elegida" (alpha 0.5), "inscripta" (alpha 0.2) or empty
    Render::PackedColor color{};                         // the DC's: a registered row lit keeps the last one's
    std::string name;
    std::vector<CastleColumnView> columns;               // two for the registered guilds, three for the siege's
};
struct CastleRegistrationView
{
    std::string title, master, guild;
    std::array<CastleTabView, 3> tabs;
    std::string page;                                    // "estado", "inscripcion", "marcas", "aviso" or "lista"
    std::vector<CastleTextView> lines;                   // the page's texts, each named by its place: `slot`
    CastleButtonView button;
    std::optional<Ui::OldListFrame> list;                // the registered or the siege guilds
    bool registeredList = false;
    std::vector<CastleGuildRowView> rows;                // the ones shown, in their order
    Ui::HelpView closeHelp;
};

struct CastleHuntView
{
    std::string mode;                                    // "administrador", "visitante", "cerrada" or "simple"
    std::string title;
    std::vector<CastleTextView> lines;
    bool allowed = false;                                // the checkbox
    std::string fee, edited, unit;                       // right-aligned at 540 and 550
    std::array<CastleButtonView, 4> buttons;
    Ui::HelpView closeHelp;
};

struct CastleViews { const CastleRegistrationView* registration = nullptr; const CastleSeniorView* senior = nullptr;
                     const CastleHuntView* hunt = nullptr; };
struct CastlePorts
{
    // The layer's document laid out with its view: its zones answer for this frame.
    std::function<void(CastleLayer, const CastleViews&)> place;
    std::function<std::optional<Ui::Rect>(CastleLayer, std::string_view zone, int index)> zone;
    std::function<void(CastleLayer, const CastleViews&)> show;
};
// CastleSiegeState gains: const CastlePorts* windowPorts = nullptr; std::array<Ui::OpenWindowZones, 3> windowZones;
}
```

- [ ] **Step 1: Write the failing tests**: `TheRegistrationViewIsEachStatesPage`, `TheMarksAreCountedOncePerDraw` (its
  `rand()`), `TheGuildListSkipsTheOthersUntilStateFour` (`CastleGuildListDrawing.cpp:79-81`),
  `TheHuntViewIsEachMode`, `TheVisitorsButtonGoesBackToFreeAfterTheFill`, `TheFillWritesTheButtonsPlaces`.
- [ ] **Step 2: Run them.** Expected: they do not compile.
- [ ] **Step 3: Split the draws.** The boxed texts carry their columns, because the box is rx · width through `_ftol`
  (`CastleWindowDrawing.cpp:27-36`). `CastleSeniorView` is declared here and filled in Task 8.
- [ ] **Step 4: Run `scenes` and Task 6's replays**: 0 vertices differ.
- [ ] **Step 5: Checks and commit.** `refactor(client): registration and hunt fill views (events Task 7)`.

### Task 8: Senior's window fills a view (`claude/evt-t8-senior-view`, no visible change)

**Files:** modify `CastleSiege/CastleSeniorDrawing.cpp`, `CastleWindowView.h`, `CastleViewDrawing.*`; test
`test_castle_views.cpp`. It starts from Task 7's first commit (`CastleWindowView.h`) and runs beside it.

**Interfaces (produces):**

```cpp
struct CastleNpcView                                     // a gate or a statue on the plan
{
    bool shown = false, alive = false, chosen = false, statue = false;
    float full = 0, life = 0, defense = 0, recovery = 0; // the bars' exact widths
};
struct CastleSeniorView
{
    std::int32_t x = 0;                                  // 450, or 257 with the craft tab
    std::string title;
    std::array<CastleTabView, 4> tabs;                   // the fourth's height follows tab 2 (0x6698d0)
    bool fourthTabTall = false;
    std::string page;                                    // "puertas", "estatuas", "impuestos", "mezcla", "sin-permiso"
    std::vector<CastleNpcView> npcs;                     // 6 or 4
    std::vector<CastleTextView> lines;
    std::array<std::string, 4> arrows;                   // "normal" or "apretada"
    std::array<CastleButtonView, 7> buttons;
    std::vector<std::string> cells;                      // the 8 × 4 grid: "libre", "ocupada" or "encima"
    Ui::HelpView closeHelp;
};
```

- [ ] **Step 1: Write the failing tests**: `EachNpcsBarsAreTheirExactWidths`, `ADeadGateShowsOnlyItsBuyButton`,
  `ATaxArrowChangesTheTaxAndSpendsTheReleaseInTheFill` (from `SeniorTaxArrowsModifyOnlyOnTheReleasedSignalDuringDraw`),
  `OneReleaseMovesOneArrow`, `TheCraftPageReadsTheGridOfTheChaosBox`, `TheFourthTabsHeightFollowsTheThird`.
- [ ] **Step 2 to 5:** as Task 7. Commit: `refactor(client): Senior's window fills a view (events Task 8)`.

### Task 9: The registration's and the hunt's documents (`claude/evt-t9-registration-hunt-documents`)

**Branch:** from Task 8's head, with Task 7 merged.

**Files:**
- Create: `Gui/CastleDocuments.h`, `.cpp`; `Scenes/GameSceneCastle.cpp`; `asedio-registro.rml`, `asedio-caza.rml`,
  `asedio.rcss` in season1; `Client/tests/gui/test_season1_castle.cpp`,
  `Client/tests/render_parity/test_castle_pixels.cpp`; `movida/asedio-registro.rml`
- Modify: `CastleSiege/CastleWindowSteps.cpp` (45-288), `CastleWindowLifecycle.cpp` (`Opened` calls the zones'
  `Opened`), `CastleViewDrawing.*`, `Gui/Contracts.cpp`, `Scenes/GameFrame.h`, `GameScene.cpp`
- Test: `test_castle_windows.cpp` (its registration, list and hunt drawing tests move)

**Interfaces:** consumes Task 7's views and ports, 4b's templates `s1-boton` and `s1-barra-lista`. Produces
`GameGui::CastleDocuments` (`Open`, `Place`, `Zone`, `Show`, `Draw`) and the zones, from the window's corner:

| Zone | Registration | Hunt |
| --- | --- | --- |
| `ventana` | (450, 0, 190, 433) | the same |
| `solapa`, `solapa-clic` (0 to 2) | the art (15 + 54i, 88 or 90); the click (15 + 54i, 91, 54, 16) | |
| `boton` (by `CastleButtonId`) | (70, 115), (70, 199) or (70, 367), 50 × 18, by page | (120, 183), (120, 203), (70, 228), (70, 329, 105 or 95) |
| `lista` | (20, 125, 157, 235) | |
| `casilla`, `casilla-clic` | | (35, 115) and (20, 115, 150, 24) |
| `cerrar` | (25, 395, 24, 24) | the same |

The list's rows, bar and wheel keep `Ui::OldList`'s arithmetic from the box of `lista`, as the guild's lists do. The old
list hangs from its bottom (`rectMode` 2, `base.y` 360, 235 high: `CastleSiegeState.h:38-49`), so `base.y` is the
zone's top plus its height.

- [ ] **Step 1: Write the failing tests**: parity, pixels, zones at every pixel, the next piece's state, the contract;
  `AMovedButtonMovesItsClickAFrameLater` (the fill writes the zone into `base`), `AMovedListMovesItsRowsAndItsWheel`,
  `AJustOpenedRegistrationUsesTheOriginalsTabBoxes`.
- [ ] **Step 2: Run them**, and see the pixel test RED once.
- [ ] **Step 3: Write the documents, the binder and the scene file.** The page picks its block with `data-if`; a page's
  lines keep their tops in the stylesheet, and the lists' columns are data.
- [ ] **Step 4: Move the steps, delete both ported drawings, move the tests**: the columns' ends
  (`SiegeGuildColumnsEndAtTheNativeAnchors…`, `RegisteredGuildColumns…`), the restored blends (`Registration…`,
  `HuntAdmin…`), the arrows' height and the visitor's lower button become assertions on the views and the hand-offs.
- [ ] **Step 5: Run the gates; commit.** `feat(client): registration and hunt in season1 (events Task 9)`.

### Task 10: Senior's document (`claude/evt-t10-senior-document`)

**Files:** create `asedio-senior.rml` in season1 and in `movida`; modify `CastleWindowSteps.cpp` (290-545),
`Gui/CastleDocuments.*` (it fills `npcLayouts.castleCraft`; family 3's Task 2 moved the readers); delete
`CastleViewDrawing.*`, `CastleGuildListDrawing.cpp`'s and `CastleSeniorDrawing.cpp`'s drawing; test
`test_castle_windows.cpp`'s Senior tests.

**Interfaces:** zones `ventana`, `solapa` and `solapa-clic` (0 to 3), `puerta` and `puerta-clic` (0 to 5), `estatua` and
`estatua-clic` (0 to 3), `plano-clic` ((15, 87, 160, 165): the step asks it first, `CastleWindowSteps.cpp:400`),
`flecha` (0 to 3; read by the fill, where the arrow acts), `boton`, `grilla` (15, 112, 160, 80), `cerrar`.
`castleCraft` comes from the craft page's zones after each draw: `window` is `ventana` moved 3 units to the right, and
`grid` starts 2 units above `grilla`. In season1 that gives (260, 0) and (15, 110), today's numbers. The step that opens
the tab writes the corner from `castleCraft.window`. The fill writes it again only if the box moved since the last
draw, so in season1 the draw never writes it, as today.

- [ ] **Step 1: Write the failing tests**: Task 9's set over Senior's states, and `AMovedArrowMovesItsClickInTheFill`,
  `AMovedGateMovesItsArtAndItsClickKeepsTheirGap`, `TheCraftGridsArtAndItemsMoveTogetherAndKeepTheirGap` (the items, the
  hover and the drop), `TheCraftTabMovesTheWindowAndItsZones` (450 → 257 in the same frame).
- [ ] **Step 2: Run them.** Expected: `asedio-senior.rml` does not exist.
- [ ] **Step 3: Write the document; move the steps; delete the drawing; move the tests** (`SeniorTaxes…`,
  `SeniorCraft…`, `SeniorAndRegistrationTextsKeepTheLastMeasure`).
- [ ] **Step 4: Run the gates**, with family 3's Task 2 merged and its `TheCraftListKeepsItsGridWhenTheChaosBoxMoves`
  green.
- [ ] **Step 5: Commit.** `feat(client): Senior's window in season1 (events Task 10)`.

---

## Lane C: the battle

### Task 11: Record the battle's interface (`claude/evt-t11-record-battle`)

**Branch:** from Task 1's. Tests only.

**Files:** create `Client/tests/support/SiegeScenes.h`, `.cpp`; `Client/tests/data/siege/quads.txt`, `handoff.txt`,
`after.txt`, `presses-armas.txt`, `presses-minimapa.txt`, `presses-skill.txt`, `minimap-ported.txt`;
`Client/tests/scenes/test_siege_scenes.cpp`; `Client/tests/render_parity/test_siege_frame_time.cpp`.

**Interfaces:**
- Consumes: Task 1 with `StartsIn() = {30}` and `HidesTheSiegePanel() = false`; `JoinTheGuild`.
- Produces: `SiegeStates()`; `SiegeProbe` (the whole `SiegePanelState`, `SiegeBattleUiState`, `siegePanelKind`, the
  holders' presence, `byte371`, `byte372`, `mouseOnUi`, `pendingClick`, `rightClick`, the font and the colors);
  `void FillTheField(GuiScene&, int actors)`; `SiegeTimes MeasureTheMinimap(Backend, Core::PixelSize, int frames)`
  with `struct SiegeTimes { double medianMs; double p95Ms; };`.

- [ ] **Step 1: Write the states** at both sizes: quads, hand-offs in and out of stages 4, 16, 18, 25 and 31, the next
  piece of each, `rand()`.
  - Holders: none; the first, the second and both halves; the hero's side giving the name and not; the hero one cell
    outside each edge (the draw frees the object); names of 8 and 10 bytes.
  - Clock: the reset place (243, 400), 1 h 05 with the minute's borrow, hours 0, both blinks (world clock ±1000 ms),
    the tick's wrap.
  - Weapon: modes 1 and 2, no choice, each choice, each hovered, the action off and on, the close help. Gate: closed
    and open, the action lit from (480, 380) (outside the art), the close help.
  - Skill bar: each of the roles 6, 7, 8 and 12 (B2 19 as an assistant, a master and a battle master); enough points
    and not (the red tint); each arrow pressed; the icon hovered (the tooltip, then the help over it); the help's box
    hovered only at (100, 41).
  - Minimap: kinds 0, 1 and 2; zoom 1 and 2; the hero at the four corners and the middle; opacity 0.5, 0.6 and 1.0; 0,
    5 and 399 actors of kinds 1, 2 and 4, friends and enemies, inside and outside the crop; the seven marks with
    states 0 to 3, on their flash's first and last frames; 0 and 40 members; each row chosen with its menu (6 and 7
    shifted), a menu's row hovered, an order in the hand over the map and out of it; Tab hidden.
- [ ] **Step 2: Write the scripts.** Weapon: each choice and the action (C1 B7 01, then 31), the action at y 329, 330,
  378 and 379, the close, Esc. Gate: open and close (C1 B2, then 31), a click at x 639 and 640. Minimap: the zoom and
  the opacity (each pixel in and out of their edges), a row, an order, a cell of the map at both zooms (C1 B2 1D), a
  right click on a row and on the map, a panel opened over it. Skill: Shift, the wheel over the bar, each arrow at
  both ends of the list, the skill used without points.
- [ ] **Step 3: Record**, and measure the ported minimap with 399 actors at 1920 × 1080 with `MU_MEASURE_SIEGE=1`
  (`minimap-ported.txt`, each backend's median and p95 over 600 frames).
- [ ] **Step 4: Write `TheRecordedBattleIsTodays` and `TheBattlePressesReplay`; run `scenes`; commit.**
  `test(client): record the siege's interface (events Task 11)`.

### Task 12: The controls, the skill bar, the clock and the holders fill views (`claude/evt-t12-battle-views`)

**Files:**
- Create: `CastleSiege/SiegeView.h`, `CastleSiege/SwitchHolders.h`, `.cpp` (moved from `Hud/GameHud.cpp:1610-1695`),
  `CastleSiege/SiegeViewDrawing.h`, `.cpp` (the ported drawing from the views; Tasks 14 and 15 delete it)
- Modify: `CastleSiege/SiegeControlsDrawing.cpp`, `SiegeBattleUi.h`, `CastleSiegeState.h`, `Hud/GameHud.cpp`
- Test: `Client/tests/scenes/test_siege_views.cpp` (new)

**Interfaces (produces):**

```cpp
namespace Client::CastleSiege
{
enum class SiegeLayer : std::uint8_t { Weapon, Gate, Skill, SkillHelp, Clock, Panel, SwitchHolders };

struct SiegeChoiceView { std::string label; std::string kind; };       // "normal", "encima" or "elegida"
struct SiegeWeaponView
{
    std::int32_t mode = 0;                                             // 1: three small and a big; 2: two and a big
    std::string title;
    std::array<std::string, 3> notes;                                  // 1409 to 1411
    std::vector<SiegeChoiceView> choices;                              // the big one last
    std::string action; bool actionOn = false;
    Ui::HelpView closeHelp;
};
struct SiegeGateView
{
    std::string title;
    std::array<std::string, 3> notes;                                  // 1476 to 1478, the last over 0xff0000a0
    bool opened = false, lit = false;
    std::string action;
    Ui::HelpView closeHelp;
};
struct SiegeSkillView
{
    bool shown = false, enough = false;
    float iconU = 0, iconV = 0;
    std::int32_t points = 0, cost = 0;
    std::string up, down;                                              // "normal" or "apretada"
    Ui::HelpView help;                                                 // 1474, its own layer
};
struct SiegeClockView { bool shown = false, dot = false; std::int32_t x = 0, y = 0, hours = 0, minutes = 0; };
struct SwitchHoldersView { std::array<Ui::HelpView, 2> lines; };       // each at its own top

struct SiegeViews                                                      // only the layer's own pointer is set
{
    const SiegeWeaponView* weapon = nullptr; const SiegeGateView* gate = nullptr; const SiegeSkillView* skill = nullptr;
    const SiegeClockView* clock = nullptr; const SiegePanelView* panel = nullptr;
    const SwitchHoldersView* holders = nullptr;
};
struct SiegePorts { std::function<void(SiegeLayer, const SiegeViews&)> show; };
// CastleSiegeState gains: const SiegePorts* siegePorts = nullptr; std::array<Ui::OpenWindowZones, 7> siegeZones;

Core::Expected<void, std::string> DrawTheSwitchHolders(Ui::GameHudContext&, CastleSiegeState&);   // stage 4
}
```

- [ ] **Step 1: Write the failing tests**: `LeavingTheSwitchZoneFreesTheHoldersInTheFill`,
  `TheHoldersNameShowsOnlyToItsSide`, `TheClockBlinksOncePerSecondOfTheWorldsClock`, `TheClockBorrowsOneMinute`,
  `TheSkillBarSpendsItsSixtyRandomsAndClearsItsArrow`, `TheHelpLeavesWhiteNormalText`,
  `TheGateLightsInItsClicksBox`, `AWeaponsBigChoiceIsItsLast`.
- [ ] **Step 2: Run them.** Expected: they do not compile.
- [ ] **Step 3: Split the draws**; stage 25 keeps bar → tooltip → help. `Hud/GameHud.cpp` calls the moved holders.
- [ ] **Step 4: Run `scenes` and Task 11's replays**: 0 vertices differ.
- [ ] **Step 5: Checks and commit.** `refactor(client): the siege's controls fill views (events Task 12)`.

### Task 13: The minimap fills a view (`claude/evt-t13-minimap-view`, no visible change)

**Files:** modify `CastleSiege/SiegePanelDrawing.cpp`, `SiegeView.h`, `SiegeViewDrawing.*`; test `test_siege_views.cpp`.
It starts from Task 12's first commit (`SiegeView.h`) and runs beside it.

**Interfaces (produces):**

```cpp
struct SiegeDotView { std::int32_t left = 0, top = 0; std::string kind; };  // from the map's corner, 3 × 3:
                                    // "neutral", "amigo", "enemigo", "npc", "heroe", "miembro", "miembro-1" or
                                    // "miembro-2"
struct SiegeMarkView                                                   // a mark on the map, or the one in the hand
{
    std::int32_t left = 0, top = 0, number = 0, order = 0;             // order 0 to 3: the art 0x6a0 to 0x6a3
    float width = 0, height = 0, du = 0, dv = 0, digitHeight = 8;
    float flash = 1;                                                   // the green and blue of its tint
};
struct SiegeOrderRowView { std::int32_t number = 0; bool chosen = false; float du = 0, dv = 0, width = 0, height = 0; };

struct SiegePanelView
{
    std::int32_t x = 0, y = 0;                                         // (489, 259)
    std::int32_t zoom = 1;
    float alpha = 1;
    std::int32_t percent = 100;
    float u = 0, v = 0, du = 0, dv = 0;                                // the map's crop
    std::vector<SiegeDotView> dots;                                    // the actors in their order, then the hero
    std::vector<SiegeDotView> members;
    std::vector<SiegeMarkView> marks;
    std::optional<SiegeMarkView> inHand;
    bool commander = false;                                            // kind 2: the seven rows
    std::array<SiegeOrderRowView, 7> rows;
    bool menuShown = false; std::int32_t menuTop = 0; std::array<bool, 3> menuLit{};
};
```

- [ ] **Step 1: Write the failing tests**, most from `test_siege_battle_ui.cpp`:
  `TheFillReadsEachActorTwiceEvenOutside`, `TheCropFollowsTheHeroAtBothZooms`, `TheOffsetIsTheSideWithoutBits`
  (`SiegePanelDrawing.cpp:50-57`), `AMarksFlashCountsDownInTheFill`, `AMarkOutsideTheCropKeepsItsFlash`,
  `AnUnknownMarkKeepsTheLastMeasures`, `AFirstUnknownMarkStopsWithItsAddress`, `ThePercentOfNanIsZero`,
  `TheMenusRowsSixAndSevenRise`.
- [ ] **Step 2 to 5:** as Task 12. Commit: `refactor(client): the siege minimap fills a view (events Task 13)`.

### Task 14: The controls', the skill bar's, the clock's and the holders' documents (`claude/evt-t14-battle-documents`)

**Branch:** from Task 13's head, with Task 12 merged.

**Files:**
- Create: `Gui/SiegeDocuments.h`, `.cpp`; `Scenes/GameSceneSiege.cpp`; in season1 `asedio-arma.rml`,
  `asedio-puerta.rml`, `asedio-habilidad.rml`, `asedio-habilidad-ayuda.rml`, `asedio-reloj.rml`,
  `asedio-interruptores.rml`; `Client/tests/gui/test_season1_siege.cpp`,
  `Client/tests/render_parity/test_siege_pixels.cpp`; `movida/asedio-arma.rml`, `movida/asedio-puerta.rml`
- Modify: `CastleSiege/SiegeBattleUi.cpp` (125-194, 315-391), `CastleWindowLifecycle.cpp:161-170` (the zones'
  `Opened`), `SiegeViewDrawing.*`, `Gui/Contracts.cpp`, `Scenes/GameFrame.h`, `GameScene.cpp`
- Test: `test_siege_battle_ui.cpp` (its control, skill and clock drawing tests move)

**Interfaces:** consumes Task 12. Produces `GameGui::SiegeDocuments` with one `DocumentLayers` per canvas (Right, Hud,
Left) and the zones, on their canvas:

| Document | Zones |
| --- | --- |
| `asedio-arma.rml` | `ventana` (450, 0, 190, 400), `arma` 0 to 3 (each choice's box, the big one last), `accion`, `accion-clic` (470, 330, 150, 48), `cerrar` (470, 395, 24, 24) |
| `asedio-puerta.rml` | `ventana`, `accion`, `accion-clic` (470, 325, 213, 64), `cerrar` |
| `asedio-habilidad.rml` | `barra` (0, 0, 128, 32: the step's wheel and arrows), `icono` (25, 4, 18, 24), `subir`, `bajar`, `ayuda` (0, 10, 128, 32) |

The skill's tooltip goes to (`icono`.left + 30, `icono`.top + 65), today's (55, 69).

- [ ] **Step 1: Write the failing tests**: parity, pixels, zones at every pixel, hand-offs, the contract;
  `TheActionLightsAndClicksInItsOwnZones`, `AMovedActionMovesBothItsZones`, `TheTooltipFollowsTheIcon`,
  `TheHelpDrawsOverTheTooltip`, `AJustOpenedGateUsesTheOriginalsBoxes`.
- [ ] **Step 2: Run them**, and see the pixel test RED once.
- [ ] **Step 3: Write the documents, the binder and the scene file.** The clock's four numbers are `mu-number`s, the
  shadow first; the clock's place is data (B2 17 sets it). The clock takes no click, so it names no zone.
- [ ] **Step 4: Move the steps; delete the drawing; move the tests** (`TheSkillDrawConsumes…`, `TheSkillIcon…`,
  `TheClockUsesOneMinuteBorrow…`).
- [ ] **Step 5: Run the gates; commit.** `feat(client): the siege's controls in season1 (events Task 14)`.

### Task 15: The minimap's document (`claude/evt-t15-minimap-document`)

**Files:**
- Create: season1 `asedio-minimapa.rml`, `movida/asedio-minimapa.rml`
- Modify: `CastleSiege/SiegePanelSteps.cpp`, `Gui/SiegeDocuments.*`, `Assets/TextureSets.h`, `Assets/ArtSampling.cpp`,
  `Terrain/WorldTerrain.cpp:413-421`; delete `CastleSiege/SiegeViewDrawing.*`
- Test: `test_siege_battle_ui.cpp` (its map tests move), `test_castle_minimap_textures.cpp`, Task 14's test files,
  `test_siege_frame_time.cpp`

**Interfaces:**
- `Assets::SiegeMapTextureSet` (two entries, `World31\\Map1.jpg` 0x69d and `Map2.jpg` 0x69e, Linear and Clamp), read by
  `Terrain::CastleSiegeTextures` and listed in `ArtSamplingSets()`. The document names `Data/World31/Map1.jpg`.
- Zones from the panel's corner: `panel` (0, 0, 151, 173), `mapa` (23, 45, 128, 128), `zoom` (127, 13, 24, 22),
  `opacidad` (the digits) and `opacidad-clic` (5, 28, 38, 16), `fila` 0 to 6 (3, 49 + 17i, 19, 18), `orden` 0 to 2
  (22, `menuTop` + 18i, 30, 18). A `mapa` of another size is warned about once and keeps 128 × 128, as the guild's grid
  does, because its size is the map's scale.
- The order's cell is the mouse from `mapa`'s corner, plus `offsetX/Y`, times the zoom.

- [ ] **Step 1: Write the failing tests**: Task 14's set over the minimap's states; `TheMapSamplesAsTheTerrainsLoader`
  (both backends, zoom 1, a bilinear pixel); `AnOrderSendsTheCellUnderTheMouse` (each corner of the map, both zooms);
  `AMovedMapSendsTheSameCell`; `AResizedMapIsWarnedAboutOnceAndKeepsItsScale`;
  `TheListsShrinkWithoutAWarning` (399 actors, then 3: no "Data array index out of bounds");
  `TheFullFieldStaysWithinItsFrameTime`, behind `MU_MEASURE_SIEGE=1`.
- [ ] **Step 2: Run them.** See the sampling test RED with the set missing.
- [ ] **Step 3: Write the document.** Its order is today's: map, frame, dots, hero, zoom, digits, members, hand, marks,
  rows and menu. The dots read `item.*` one element below their `data-for`.
- [ ] **Step 4: Measure the gate.** Within +1.0 ms: note the numbers in the PR. Past it: write `mu-dots` in
  `engine/Gui/Season1/MuDots.*` as its own commit (attributes `points`, `size` and `colors`; test
  `TheDotsAreTheQuadsOfAsManyRects` in `test_season1_elements.cpp`), look up RmlUi's geometry calls with Context7 if it
  needs one the elements do not use yet, and measure again.
- [ ] **Step 5: Move the steps, delete the drawing, move the tests, run the gates, commit.** `feat(client): the siege
  minimap in season1 (events Task 15)`.

---

## Lane D: Crywolf and the notices

### Task 16: Record Crywolf and the notices (`claude/evt-t16-record-crywolf-notices`)

**Branch:** from Task 1's (or from Task 5's head, if choice 1 keeps three stacks). Tests only.

**Files:** create `Client/tests/support/NoticeScenes.h`, `.cpp`; `Client/tests/data/notices/quads.txt`, `handoff.txt`,
`after.txt`, `presses-crywolf.txt`, `presses-resultado.txt`; `Client/tests/scenes/test_notice_scenes.cpp`.

**Interfaces:** produces `NoticeStates()` and `NoticeProbe` (the whole `Kernel::CrywolfInterface`, the event object,
`chaosCastleArea`, `timeKind`, `timeValue`, the outcome, the dialog, `leftHeld`, `pendingClick`, the font and colors).

- [ ] **Step 1: Write the states**: quads, hand-offs of stages 11, 21, 26 and of the event time, the next piece of
  each, `rand()`.
  - Countdown: kinds 1 to 14 at 0, 15 and 30 s, and 1 ms after (it resets); map 9, 11 and 18.
  - Points: Blood Castle in states 0, 1 and 4 with 0, 100 and no target, the time at 16 min, 14 min (hundredths), 4 min
    (red) and 0; the match's time outside its maps; Chaos Castle with a target 1, 11 and 21 below (each trap area).
  - Event time: kinds 0 and 3, at 600, 61, 60, 59 and 9 s, over ten minutes, with the inventory open (the world's
    width). Outcome: the first wins, loses and draws; names of 1 and 10 bytes (the tenth without a zero); the button
    hovered; both pieces at once.
  - Crywolf: each altar byte; the light at 0, 50 and 100; the count 0 and 3; the boss at 0, 50 and 100, sliding down
    and back; the clock with and without the alarm; the five tips; the notice's 4 messages entering, staying and
    leaving, with its rank and nine digits; the results won and lost with 1 to 5 places, each class; the contract's
    question and notice, with one and two lines, each button free, hovered and pressed; the results and the state
    together.
- [ ] **Step 2: Write the scripts**: the results closed by their button, and a click anywhere else (it is spent:
  `GameUi.cpp:281-310`); the altar clicked by an elf, the Yes (C1 06 BD 03), the No, the Yes with a banned pet, the OK
  of each BD 03 answer; the stage changed by BD 00 with the contract open; a 9B collapse before and after the points
  are drawn; `a-mano-0xa7`: the outcome's OK at y 261, 262, 282 and 283, and on the button's art (nothing happens).
- [ ] **Step 3: Record, write `TheRecordedNoticesAreTodays` and `TheNoticePressesReplay`, run `scenes`, commit.**
  `test(client): record Crywolf and the event notices (events Task 16)`.

### Task 17: Crywolf and the notices fill views (`claude/evt-t17-notice-views`, no visible change)

**Files:**
- Create: `Events/EventNoticeView.h`, `Events/EventNoticeFill.h`, `.cpp`, `Events/Crywolf/CrywolfFill.h`, `.cpp`,
  `Events/NoticeViewDrawing.h`, `.cpp` (the ported drawing from the views; Tasks 18 and 19 delete it)
- Modify: `Events/EventDrawing.*`, `Events/Crywolf/CrywolfInterfaceDrawing.*`, `Events/EventsState.h`,
  `Guild/GuildDrawing.*` (259-315, 338-385 deleted), `Hud/GameHud.cpp` (851-869, 1862, 1882),
  `Scenes/GameInterfacePass.cpp:327-331`
- Test: `Client/tests/scenes/test_notice_views.cpp` (new); `test_event_drawing.cpp` (its four event time tests call the
  fill), `test_guild_drawing.cpp` (its outcome test moves to `test_notice_views.cpp`)

**Interfaces (produces):**

```cpp
namespace Client::Events
{
enum class NoticeLayer : std::uint8_t { Countdown, CastlePoints, EventTime, Crywolf, CrywolfContract };

struct CastlePointsView
{
    std::vector<Ui::BoxedText> points; Ui::BoxedText title; std::int32_t titleTop = 0;
    std::string time; std::int32_t timeLeft = 0, timeTop = 0; std::string timeKind;        // "normal" or "poco"
};
struct EventTimeView
{
    std::string time; std::string timeKind; Ui::BoxedText timeBox, shadowBox;              // "normal" or "ultimo"
    bool outcomeShown = false;
    std::string title, versus;
    std::array<std::string, 2> names; std::array<std::int32_t, 2> nameLefts{};             // 230 − 5n, 400 − 5n
    std::array<std::string, 2> scores;                                                     // "(%d)"
    std::vector<Ui::BoxedText> verdict; std::string verdictKind;                           // "empate" or "ganador"
    bool okLit = false;
};
// Every centred text of these windows is a Ui::BoxedText with the column the game measured (`Ui::DrawHudCentered`).
struct CrywolfPlaceView                                   // only the places with points; an empty one keeps its gap
{
    std::int32_t top = 0;                                                                  // 0xaf + 15 · place
    std::array<Ui::BoxedText, 4> cells;                                                    // place, name, class, points
};
struct CrywolfView
{
    bool resultsShown = false; std::vector<CrywolfPlaceView> places; std::string result;   // "ganado" or "perdido"
    std::array<Ui::BoxedText, 6> resultTexts;                                              // four headers, two lines
    std::string resultButton;                                                              // normal, encima, apretado
    bool noticeShown = false; std::int32_t banner = 0; float bannerLeft = 0, bannerAlpha = 0;
    float rankLeft = 0; bool rankShown = false; std::int32_t rank = 0; std::array<std::int32_t, 9> digits{};
    bool defense = false; float decorationTop = 0; std::array<std::string, 5> altars;      // "" or the altar's kind
    bool counted = false; Ui::BoxedText count;
    bool bossShown = false; Ui::BoxedText boss; float bossWidth = 0, bossDu = 0;
    std::int32_t minutes = 0, seconds = 0; bool alarm = false;
    float lightWidth = 0, lightDu = 0;
    std::vector<std::string> tips;
};
struct CrywolfContractView
{
    bool shown = false; std::string kind;                                                  // "pregunta" or "aviso"
    std::array<std::string, 2> buttons;                                                    // normal, encima, apretado
    std::array<Ui::BoxedText, 2> lines; std::array<std::int32_t, 2> lineTops{};            // the first rises with two
};
struct NoticeViews                                        // only the layer's own pointer is set
{
    const std::string* countdown = nullptr; const CastlePointsView* points = nullptr;
    const EventTimeView* time = nullptr; const CrywolfView* crywolf = nullptr;
    const CrywolfContractView* contract = nullptr;
};
struct NoticePorts { std::function<void(NoticeLayer, const NoticeViews&)> show; };
// EventsState gains: const NoticePorts* noticePorts = nullptr; std::array<Ui::OpenWindowZones, 5> noticeZones;

Core::Expected<void, std::string> DrawTheEventObject(Ui::GameHudContext&, EventsState&);          // stage 11
Core::Expected<void, std::string> DrawTheEventTimeAndOutcome(Ui::GameHudContext&, EventsState&);  // the scene's stage
namespace Crywolf
{
Core::Expected<void, std::string> DrawTheCrywolfInterface(Ui::GameHudContext&, EventsState&);     // stage 21
Core::Expected<void, std::string> DrawTheCrywolfContract(Ui::GameHudContext&, EventsState&);      // stage 26
}
}
```

- [ ] **Step 1: Write the failing tests**: `TheTrapAreaFollowsThePointsDrawn` (then a 9B collapses its area),
  `TheCountdownEndsInTheFill`, `TheEventTimeAsksTheWorldsWidthOnce` (its `rand()`), `ATimeLongerThanItsBufferStops`,
  `AnOutcomeNameReadsTheScoreAfterIt` (from `TheOutcomeReadsTenBytesAndTheAdjacentSecondScore`),
  `TheNoticeStepsInTheFill`, `TheBossSlidesOneStepAFrame`, `TheTipTurnsEveryTenSeconds`,
  `APressedResultsButtonClosesInTheFill`, `TheDefenseLeavesTheContractsColor`.
- [ ] **Step 2: Run them.** Expected: they do not compile.
- [ ] **Step 3: Move the event time to `Events` (call 3), delete both others (call 2), and split the draws.** Each
  counter keeps its place in the order: the results, the notice, then the defense.
- [ ] **Step 4: Run `scenes` and Task 16's replays**: 0 vertices differ.
- [ ] **Step 5: Checks and commit.** `refactor(client): Crywolf and the event notices fill views (events Task 17)`.

### Task 18: Crywolf's documents (`claude/evt-t18-crywolf-documents`)

**Files:**
- Create: `Gui/EventNotices.h`, `.cpp`; `Scenes/GameSceneNotices.cpp`; season1 `crywolf.rml`, `crywolf-contrato.rml`,
  `crywolf.rcss`; `Client/tests/gui/test_season1_notices.cpp`, `Client/tests/render_parity/test_notice_pixels.cpp`;
  `movida/crywolf-contrato.rml`
- Modify: `Events/Crywolf/CrywolfContract.*` (160-216; `ContractWindowContext` gains the zones), `CrywolfFill.*`,
  `CrywolfPackets.cpp` and `CrywolfContract.cpp:96-146` (the results' and the contract's `Opened`),
  `Hud/GameUi.cpp:281-310`, `NoticeViewDrawing.*`, `Gui/Contracts.cpp`, `Scenes/GameFrame.h`, `GameScene.cpp`
- Test: `test_crywolf_interface.cpp` (its 13 tests move onto the views and the scenes), `test_crywolf_contract.cpp`

**Interfaces:** zones on the Hud canvas, all compared strictly on every side, as today: `crywolf` has `aceptar`
(300, 300, 54, 30); `crywolf-contrato` has `no` (330, 250, 54, 30), `si` (250, 250, 54, 30) and `aceptar`
(290, 250, 54, 30). The art of the set is Linear (`CrywolfTextureSet`), so the documents take the mode that keeps it.

- [ ] **Step 1: Write the failing tests**: parity, pixels, zones at every pixel, hand-offs, the contract;
  `TheDefenseLeavesItsColorToTheRestOfTheHud` (the chat input and the bar's texts after it),
  `AClickOutsideTheResultsIsStillSpent`, `AMovedYesMovesItsClickAndSendsTheSameAltar`,
  `AJustOpenedContractUsesTheOriginalsBoxes`.
- [ ] **Step 2: Run them**, and see the pixel test RED once.
- [ ] **Step 3: Write the documents, the binder and the scene file.** The banner's place and alpha, the boss's and the
  light's widths and their `du` are exact floats (`BindExact`).
- [ ] **Step 4: Move the steps, delete the drawing and its constants, move the tests.**
- [ ] **Step 5: Run the gates; commit.** `feat(client): Crywolf in season1 (events Task 18)`.

### Task 19: The notices' documents and the outcome's click (`claude/evt-t19-notice-documents`)

**Branch:** from Task 18's head, with family 7's Tasks 5 and 6 merged (`Ui::DialogZones`, `FillTheEventBoxRows`). If
they are not ready, Steps 1 to 3 go on without them and the outcome's click waits, as the PR's last commit.

**Files:** create season1 `evento-cuenta.rml`, `evento-puntos.rml`, `evento-tiempo.rml`; modify `Gui/EventNotices.*`,
`Hud/Dialogs/GameDialogSteps.cpp:944-957`, `Events/EventNoticeFill.*`; delete `Events/NoticeViewDrawing.*` and
`EventDrawing.cpp`'s points; test `test_event_drawing.cpp`, `test_game_dialog_steps.cpp:1323`, Task 18's test files.

**Interfaces:** zones of `evento-tiempo.rml`: `aceptar` (285, 280, 70, 20) lights the button, half-open;
`aceptar-clic` (285, 262, 70, 20) is the step's, inclusive. The countdown and the points name no zone. `DrawnOn` keeps
the event time on the Hud canvas; the countdown's document lies on the Left one.

- [ ] **Step 1: Write the failing tests**: parity, pixels, hand-offs, the contract;
  `TheOutcomesTwoZonesAreTheOriginals`, `TheCountdownStaysOnTheLeftOnAWideScreen`,
  `TheEventTimeDrawsAfterTheHudAndBeforeTheOldWindows`.
- [ ] **Step 2: Run them**, and see the pixel test RED once.
- [ ] **Step 3: Write the documents; delete the drawing; move the tests.** The outcome's rows draw Additive over its
  frame, as today, and the piece after it starts White and Opaque.
- [ ] **Step 4: Move the outcome's step onto its zone** through family 7's `Ui::DialogZones`.
- [ ] **Step 5: Run the gates; commit.** `feat(client): the event notices in season1 (events Task 19)`.

---

### Task 20: The lanes meet; captures and docs (`claude/evt-t20-family-closing`)

**Branch:** from lane A's head, with B, C and D merged up in that order. If two lanes are ready and the others are not,
the controller may run it in two halves; the second one repeats Steps 1, 3 and 5.

**Files:** modify `docs/adr/0036-rmlui.md`, `Client/assets/Interface/skins/season1/README.md`,
`Client/docs/research/08-pendientes.md` (the outcome's missing opener), `coverage/module-map.tsv`,
`tools/architecture/canvas-sites.tsv`, `docs/learning/PROGRESS.md`; create
`Client/tests/scenes/test_event_family_scenes.cpp`.

- [ ] **Step 1: Merge the lanes and run every suite.** A conflict in `contracts.md` is solved by generating it again.
- [ ] **Step 2: Write the test of the pieces that met**: `TheSiegesFrameKeepsItsOrder` (map 30 with the holders, the
  clock, the weapon window, the skill bar and the minimap at once: each document between its neighbours) and
  `TheCrywolfFrameKeepsItsOrder` (the state, the contract and the event time together).
- [ ] **Step 3: Check that no ported drawing is left**: `grep` finds no `SpriteBatch` in `Events/EventNpcWindows.cpp`,
  `EventChipWindow.cpp`, `EventDrawing.cpp`, `Events/Crywolf/`, `CastleSiege/Castle*` and `CastleSiege/Siege*`, and
  `canvas-sites.tsv` has no row of theirs.
- [ ] **Step 4: Capture the real client**, one capture at a time, on Xvfb with the world drawn, with each piece opened
  by the lab server's packets, at 1024 × 768 and 1920 × 1080, before (the stack's base) and after. The sheets «Antes»,
  «Después» and «Diferencia» go to the controller. The 3D behind the windows differs; the windows do not.
- [ ] **Step 5: Write the docs and commit.** `docs(client): the events and the siege in season1 (events Task 20)`.

## Execution

Subagent-driven, one implementer per worktree and one reviewer per task. The later task merges the earlier one's fixes
up.

| Wave | Lane A | Lane B | Lane C | Lane D |
| --- | --- | --- | --- | --- |
| 0 | Task 1, alone and short | | | |
| 1 | 2 | 6 | 11 | 16 |
| 2 | 3 | 7 ∥ 8 | 12 ∥ 13 | 17 |
| 3 | 4 | 9 | 14 | 18 |
| 4 | 5 | 10 | 15 | 19 |
| 5 | 20, on the four heads | | | |

- Inside a lane, 8 starts from Task 7's first commit and 13 from Task 12's: the header with every view of the lane.
  After that they touch different files, except the ported drawing from views, where each has its own functions.
- With only three stacks (choice 1), lane D runs after lane A, from Task 5's head, and Task 20 waits for it.
- Six implementers can work in wave 2. Captures and frame-time measures run one at a time, with no build beside them.
- What waits for other families: Task 19 for family 7's Tasks 5 and 6; Task 10's last step for family 3's Task 2
  (`castleCraft`). Family 6 does not wait: its plan leaves `SiegeControlsDrawing.cpp` to this one, and Task 14 changes
  only the place passed to `DrawTheSkillTooltip`.

## Self-review

- **Coverage.** Each of the 19 pieces of the first table has its states (2, 6, 11, 16), its view (3, 7, 8, 12, 13, 17),
  its document and zones (4, 5, 9, 10, 14, 15, 18, 19) and its deletion in the same task as its document. The points the
  dispatch asked for: the corners (§ The two shared corners), what others moved (§ What others already moved), the
  openers (§ How each state is reached), the minimap's positions as data (calls 6 to 8, Tasks 13 and 15), the serial
  entry with `mu-edit` (call 9, Task 5).
- **Types.** Every view type is defined in the task that produces it. Borrowed ones were looked up on the base:
  `Ui::OpenWindowZones` (`Ui/WindowZones.h:21`), `Ui::HelpView`, `Ui::EditView`, `Ui::OldListFrame`,
  `Ui::OldButtonView` and `Ui::ViewOfTheButton` (`Ui/OldControlViews.h:25`, `:70`). `Ui::DialogZones` is family 7's and
  not written yet.
- **Names.** `windowPorts` and `windowZones` in `EventsState` are lane A's and `noticePorts`, `noticeZones` lane D's; in
  `CastleSiegeState`, `windowPorts` and `windowZones` are lane B's and `siegePorts`, `siegeZones` lane C's.
  `Ui::BoxedText`, `Kernel::NpcWindowLayouts` and `Assets::SiegeMapTextureSet` are written the same everywhere. A zone
  is `<name>` for the art and `<name>-clic` for the step's box.
- **Review Focus.** 1 and 6: Task 15. 2: Tasks 4, 5, 9, 10, 14 and 18. 3: Tasks 3 and 17. 4: Task 18. 5: every
  documents task.
- **Proportion.** Twenty tasks for 19 pieces in about 5,500 lines of code read; four of them record, five make no
  visible change, and each documents task has at most six small documents or one large one.
- **Not verified.** Nothing was built or run for this plan. The frame time of 399 dots is unknown until Task 15.
