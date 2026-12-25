# The shop, the vault, the trade and the chaos box in season1 (interface step 6, family 3) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The NPC shop, the vault with its keypad, window 0x2000, the trade, the personal shop, the chaos box, the pet
trainer and the numbers of their grids are drawn by season1 documents filled from views, pixel-identical to today.
Their clicks, their helps and the 3D items of their grids find their places in those documents, and the ported drawing
is deleted.

**Architecture:** Each window's module fills a plain view at its turn in the frame, with the ported reads, `rand()` and
writes in their order, and hands it to its document through a port. The document's zones come back as a layout
(`Kernel::LayoutBox`) that the kernel's state keeps. The steps, the draw-time mouse tests, the grids' 3D items, their
numbers, the drops and the automatic move read that layout, where they read the original's constants today. One shared
task moves all those readers first, so that after it three lanes work in different files. The stack starts from
`claude/char-t3-shared` (`e79d035f`), which contains `claude/lanes-meet` (`a51c5240`) and adds the shared text modes
and `Ui/HelpView.h`.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of work
step 6, § Testing). The roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md`, section 3. The shape and
the pattern of ports are `2026-12-15-family-character.md`'s; the border with the dialogs is
`2026-12-15-family-dialogs.md`'s. The lessons are `/tmp/plan-reports/lessons.md` (1 to 17) and rulings R1 to R21. The
research is `Client/docs/research/06-render-escenas-y-ui.md` (§ Los dibujos de las ventanas de los NPC, § La caja del
caos, § El entrenador), `04-protocolo.md` (§ Las ventanas de los NPC) and `07-quirks-y-bugs.md` (Q-C650, Q-C923,
Q-C924, Q-C925, Q-C948, Q-C955, Q-C958, Q-C959, Q-C962, Q-C965). The copy (`7645886`,
`Client/assets/Spike/identical/`: `shop.rml`, `vault.rml`, `trade.rml`, `personal-shop.rml`, `chaos.rml`,
`trainer.rml`, `grid-numbers.rml`) is read for technique, never merged. It has no keypad and no window 0x2000.

## What is there today

Paths are under `Client/src/game`, lines at `a51c5240`. Every window below is drawn at stage 18 of the HUD
(`Hud/GameHud.cpp:1920-1924`), on the Right canvas, in the order of `Ui/PanelRegistry.cpp:92-94`. The keypad is at
stage 30 (`Hud/GameHud.cpp:1932`), on the Hud canvas. The grids' items and numbers have their stage in their row.

| Piece | Drawing | Step | Corner | What the drawing reads and writes besides pixels |
| --- | --- | --- | --- | --- |
| Shop 0x5f4720 | `Npc/NpcWindowDrawing.cpp:423` | `Npc/NpcWindowSteps.cpp:374`, sell `:585` | writes 0x78aba28 (260, 0) at `:430` | `IsOpen` first, 1 `rand()`; "repair all" spends `pendingClick` (`:274-279`) |
| Vault 0x5f4e30 | `:464` | `:463` | the same, `:470` | the own record twice, 3848 `rand()` each (`:346`, `:382`) |
| Window 0x2000 | `:490` | `:684` | writes the inventory's (450, 0) at `:498` | blend Alpha, texture on |
| Trade 0x5f3b40 | `Hud/GameInventoryHud.cpp:1081` | `Social/GameSocialSteps.cpp:148` | writes 0x78a5a1c (260, 0) at `:1089` | `IsOpen`, 1 `rand()`; uploads the other guild's mark (`:929`) |
| Personal shop 0x5f3030 | `:1336` | `PersonalShop/PersonalShopWindow.cpp:612` | writes 0x78aba58 (260, 0) at `:1343`; the own shop's step too, `:627` | leaves the blend Opaque (`:1331`) |
| Chaos box 0x5febf0 | `ChaosMix/ChaosBoxDrawing.cpp:397` | `Npc/NpcWindowSteps.cpp:513` | writes 0x78aba28 at `:404` | `mixPrice` to 0, then the quote (`:419`, `:425`), which the mix button reads (`NpcWindowSteps.cpp:341`) |
| Trainer 0x44b510 | `PetTrainer/PetTrainerDrawing.cpp:565` | `PetTrainer/PetTrainer.cpp:302` | none: screen constants | the recovery quotes both pets with their `rand()` and opens the own record per row (`:367`, `:392`) |
| Keypad 0x5e9b10 | `Warehouse/WarehouseKeypad.cpp:440` | `:350`, first in `StepThePanels` | none: screen constants | nothing; leaves the big bold font |
| Grids' 3D items 0x5f7610 | `Hud/GameInventoryHud.cpp:576`, stage 27 | — | reads all the corners | `IsOpen` of the shop and the trade, 1 `rand()` each; each item's own |
| Grids' numbers 0x5f7840 | `:661`, stage 28 | — | reads all the corners | the same two `rand()`; with the inventory closed, also in the first check (`:667-672`) |

**What family 1 moved.** The inventory's window, its numbers, its 3D items and its steps read `hud.inventoryLayout`
(`Hud/GameInventoryHud.cpp:646-658`, `Hud/GameUi.cpp:1511`, `:1685`), and `CountsOfTheGrid` (`:447`) gives any grid's
numbers as data.

**What is left of the grids**, all with constants:

- 3D items: `Hud/GameInventoryHud.cpp:406-414` (+15, +50), `:509-520` (+15, +110; trainer 275, 110), `:557-573` (trade
  +15, +70 and +270), `:617-627` (personal shop +15, +110).
- Numbers: `:677-713`, through `DrawTheGridCounts` (`:495`).
- Hover, pick up, buy and right click: `Hud/GameUi.cpp:1260` (trade), `:1302` (personal shop), `:1338` (NPC), `:1423`
  (trainer).
- Drops: `:1555`, `:1567`, `:1583`. Selling by dropping: `Npc/NpcWindowSteps.cpp:585`, on a box of 180 × 320, wider and
  taller than the grid (`:115-118`).
- The mouse over each window, 190 × 433: `Hud/GameUi.cpp:1431`.
- The automatic move to the vault: `Items/GridItemUse.cpp:164-192`.
- The drop on the ground looks only at the corner: `Items/InventoryMoves.cpp:822`. The trainer's line there compares
  with 0x78aba28, which the trainer never writes. It stays.

**The close button of the shop, the chaos box and the vault is the inventory's**, clicked 5 units to the right of its
art. The art is at 20 and the click at 25 (`Kernel/WindowLayouts.h`, `InventoryLayout::close` and `npcClose`). The three
steps test the inventory's corner plus `npcClose` (`OnTheInventorysCross`, `Npc/NpcWindowSteps.cpp`); season1's zone
of that name gives the box (85711412).

**0x78aba28 has two more writers, both family 8's**: the event NPC windows, at the step
(`Events/EventNpcWindows.cpp:466`, `:472`) and at the draw (`:224`, `:270`), and the castle's craft list, once, at its
step (`CastleSiege/CastleWindowSteps.cpp:331`). The craft list shows the chaos box's 32 cells in the castle's own
window (`CastleSiege/CastleSeniorDrawing.cpp:337`), and its clicks and items go through the same three readers as the
chaos box.

## Calls this plan makes (Claude's, for Emanuel to check)

Each call has a number so that it can be vetoed by its number.

1. **Seventeen PRs in three lanes after a shared start.** Task 1 builds the family's test support and records the
   grids. Task 2 moves every step, item, number and drop onto layouts, with no visible change. Task 3 gives the numbers
   of these grids their document. After that, lane A (shop, vault, window 0x2000), lane B (trade, personal shop) and
   lane C (chaos box, trainer, keypad) share no file of the product except one-line wirings. Task 17 joins them.
2. **One layout per window, in one struct for the NPC windows** (`Kernel::NpcWindowLayouts`, in
   `Ui::GameUiState::npcLayouts` beside the corner). A window writes 0x78aba28 from its own `window` box, at its draw,
   as today. Its other boxes count from the corner. No window reads another's layout. Family 8 only adds its two
   members (`devilSquare`, `bloodCastle`) and changes one branch of `NoteTheMouseOverTheWindows`.
3. **The castle's craft list has its own grid box** (`castleCraft`), with the chaos box's default. A skin that moves
   the chaos box's grid must not move the clicks of a castle window that family 8 has not converted yet.
4. **The corner is written twice in a draw**: before the fill, from the layout of the last draw, and after `show`, from
   the layout that came back. In season1 both are the same. In another skin, the 3D items of the first frame then stand
   in the document's cells.
5. **The clicks on "close" follow the inventory's `npcClose`**, as main already does (85711412): the shop's, the chaos
   box's and the vault's steps read it, and no window layout has a close of its own for them. A skin that moves the
   inventory's `npcClose` moves the three clicks.
6. **Two zones for one button only where today's draw and step disagree**: the trainer's small close (the click starts
   at 393, the art and the help at 394, Q-C958) and the keypad's keys (Q-C923; the art stands inside or beside the
   click's box). Every other button uses one box for the click, the hover and the help: I compared the edges, and both
   sides are half-open at the same numbers.
7. **The trainer's third menu button stays a zone without art.** The step walks three buttons and only two are drawn
   (`PetTrainer/PetTrainer.cpp:140`): a press on the empty place spends the click. Season1 names the zone. A skin that
   does not name it gives it an empty box, not the original's: nobody would look for an invisible button.
8. **Window 0x2000 belongs to this family.** Its code is in the shop's file, and an answer of the NPC talk opens it
   (`Npc/In/NpcReplies.cpp:155`). Its document is `acuerdo.rml`: instructions, a box to tick and two buttons. Accepting
   leads to the keypad.
9. **One document for the numbers of all the other grids** (`grillas-numeros.rml`), at stage 28 after the inventory's.
   The view gives each number its place, so a moved grid moves its numbers with no rule in the document.
10. **The clock's values are data.** The arrow's top is an exact float (`28 + sin(T · 0.01)`, on the x87), and the
    pulse is the two hex digits of its alpha (75 to 255). The document keeps the red and joins the two in
    `data-attr-text-color`.
11. **The keypad's shuffle stays in the step.** `Npc::OpenTheKeypad` (`NpcWindowSteps.cpp:366`) draws the 40 `rand()`
    when the keypad opens. The view carries the ten digits in their shown order, and the typed number as asterisks
    only: no document ever holds what the player typed.
12. **The other's guild mark is uploaded in the fill** and shown through `game:<slot>`, as the war score does
    (`Guild/GuildView.h:74`, `guerra.rml:13`). It is a list: several entries of the guild table can match
    (`Hud/GameInventoryHud.cpp:920-935`).
13. **The trade's helps stay plain texts**, as the original draws them (`TradeHelp`, `Hud/GameInventoryHud.cpp:870`),
    and the other windows' use `mu-help`.
14. **The border with the dialogs family (7).** Family 7 owns the dialogs: the chaos box's *dialog* 0x8e, the jewel
    mix, the bundle list, the personal shop's title and price box 0x91, 0x9c, the money box 0x73 and the dialog's item.
    Family 3 owns the *windows*. § Lanes and conflicts names each file.
15. **Kinds are Spanish words; fields and zones are English**, as the bar's and the inventory's are. New kinds:
    - keys: `normal`, `encima`, `apretada`;
    - the mix's name: `nada`, `mezcla`; the rate line: `normal`, `extra`;
    - the other's level: `nivel-10`, `nivel-50`, `nivel-100`, `nivel-200`, `nivel-300`;
    - a trainer's button: `normal`, `encima`, `sin-mascota`; its price: `normal`, `sin-mascota`, `falta`;
    - an OK: `normal`, `esperando`; the personal shop's state: `abierta`, `cerrada`.
    Zen and cells use the inventory's words.
16. **The first step after an opening keeps the last corner** (Q-C650). The shop, the vault, the chaos box, the trade
    and the other's shop open by packet, after the draw, so the next step reads the corner of the last draw, or (0, 0)
    before any. A real path reaches it (ruling R19 asks for one), so Tasks 1, 4, 8 and 12 record it. The own personal
    shop does not have it: its step writes the corner before it reads it.
17. **Pictures.** Before Task 5, Emanuel gets one dark picture, 1920 × 1080, with the labels «Tienda», «Baúl»,
    «Teclado del baúl», «Acuerdo», «Comercio», «Tienda personal», «Caja del caos», «Entrenador» and «Objetos en 3D:
    siguen en 3D, la piel dice dónde van», and one line: «Se ve igual; después se puede cambiar desde la piel. Si la
    piel mueve un botón, el clic lo sigue.». After Task 17 he gets the «Antes», «Después» and «Diferencia» sheets.

## Choices for Emanuel

These are his. The plan goes on with my pick if he does not answer.

1. **The keypad's clicks do not match its drawing** (the first row is clicked 4 units above where it is seen, the
   second 2, Q-C923), and the trainer's close help is one column off (Q-C958). Keep both in season1, or fix them there?
   *My pick: keep them in this family, whose promise is "se ve igual". Each fix is later one line of its document.*
2. **The trainer shows half of what it charges** when the pet's durability is 0 (Q-C955: the text keeps the price from
   before it was doubled). *My pick: keep it here, and fix it in a small PR of its own if he wants it. It is the
   game's text, not the skin's, and the server sees no change.*
3. **A close button of its own for the shop, the vault and the chaos box** in the example skin, instead of the
   inventory's. *My pick: no. The inventory is always open beside them, and its button already closes both.*

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window". "What the server sees does not change: packets,
  their bytes and their timing."
- "The model is filled at the point of the frame where the window is drawn today." Each fill keeps today's reads and
  writes in order: the § What is there today column "besides pixels", each error with its address, `hud.textColors`,
  `hud.dcFont`, and `hud.arrowsTextWidth` and `Height`, which `WindowDrawing::DrawText`, `DrawInBox` and
  `DrawCenteredText` leave. `IsOpen` of the shop and of the trade stays the first call of each site, as many times as
  today.
- After its port runs, a fill leaves the batch as the deleted code left it: colour, blend, alpha test and texture.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- A skin that moves a zone moves its click (his card of 2026-12-15, ruling R3). A document without a zone keeps the
  original's box, except call 7. Cells keep their 20 units (the overview's call 6).
- Every document takes no input (`pointer-events: none` on its body). "The intent runs at the point of the game's step
  where the click fires today, so packets and their order are the same."
- The grids' items stay 3D (`Items::DrawUiItem`, stage 27, with their `rand()`). Only their boxes come from layouts.
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations. By `modules.tsv`, `Npc` may use `ChaosMix` and
  `PetTrainer` but not `Warehouse` or `Hud`; `ChaosMix`, `PetTrainer` and `Warehouse` may not use `Hud`. So what they
  share lives in `Ui` or `Kernel`, and the keypad's port is in `Hud::ModuleStates`.
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it." Each
  documents task lists where every deleted check comes back (lesson 8).
- The pixel claim, word for word in ADR 0036 and each documents PR: the art pixel for pixel offscreen, 0 px on OpenGL
  and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts vertex by vertex. Each
  pixel test is shown red once, with a document broken on purpose.
- Recordings (lessons 1, 3, 13 to 17; R5, R11, R18): states made by the game's openers and packets, then the inputs; a
  hand-written field only where no opener exists, named in the report; `after.txt` holds every drawn text's bytes in
  hex, in draw order; `handoff.txt` holds the whole `BatchHandOff` "in" and "out" at real seams; no two states with the
  same bytes unless their names say so; mouse points computed from the layouts' edges; no hash of the ported drawing in
  a compared line; "nothing happens" is an exact check of the state and the probe.
- A re-recording runs on a scratch worktree whose `Client/src` is Task 1's head, never with new code, and the PR says
  so.
- Every art a document names draws with the game's sampling (lesson 6). All of this family's art is in a set of
  `Assets::ArtSamplingSets()` except `accept_box01.jpg` (slot 0x122), which the terrain uploads with nearest and clamp;
  the default for an art in no set is the same. Task 2's test pins it.
- `Client/assets/Interface/contracts.md` is generated. After a merge it is generated again, never merged by hand.
- MuMain has no license: its behaviour only, never its code or RCSS. RmlUi facts beyond what the season1 documents
  already use are looked up with Context7 first.
- Gates (lesson 10): run each test directory a task touches (`gui`, `ui`, `scenes`, `render_parity`, `protocol`,
  `characterization`, `app`). On every changed `.cpp`, a copy of `/tmp/gui-kit/werror-full.py` set to the worktree. On
  every changed `.cpp` and `.h`, tests included, `clang-tidy-18 -p <build> -quiet -checks='-*,misc-include-cleaner'
  --extra-arg=-Werror --extra-arg=-ferror-limit=0`. `/tmp/gui-kit/checks.sh` (functions of at most 60 lines),
  `clang-format-18 -i`, `check_layers.py`. An asserts build (`-DCMAKE_CXX_FLAGS_RELEASE=-O1`). `git diff --cached |
  grep -c local-stub` prints 0. For MSVC: `const auto x = std::ranges::find(...)`, no `getenv`, files read with \r\n.
- One implementer for each worktree (R21), one branch and PR for each task, merges up with `git merge --no-edit`, never
  a rebase, never `git stash`. CI repairs go on the lowest branch that brings the finding (R20). A constant the
  deleted drawing leaves without a reader is deleted, not silenced. Commits end with the session's two trailer lines.

## Review Focus

1. **The random numbers.** The shop's and the trade's `IsOpen` draw one `rand()` at each of their sites: the mouse over
   the windows, the grid step, the window's step, the sale, the draw, the items and the numbers. One call more or less
   changes every later packet's padding. Covered by `after.txt` in Tasks 1, 4 and 8, and by the `rand()` column of
   every `presses-*.txt`, replayed in Tasks 2, 3, 5 to 7, 9 to 11 and 13 to 16.
2. **A press in the first step after an opening.** The step reads the last draw's corner, or (0, 0). On the Right
   canvas, with (0, 0): (10, 110) is on the UI (a press sends nothing and does not walk), (300, 150) walks. After a
   draw, or after another window that writes the same corner, it is the reverse. A walk closes the shop (`C1 03 31`),
   the vault (`C1 03 82`), the trade (`C1 03 3D`) and the chaos box when it is empty (`C1 03 87`; with items it shows
   the message and stays open), not the other's shop. The NPC windows share one corner; the trade
   and the personal shop have their own. The vault's and the trade's zen buttons are at (26, 390) from the corner. The
   chat log, out of its window (placement 0), keeps the step from the windows where it covers them: (10, 10) walks,
   and with placement 1 it is on the UI. Covered by the stretches `primer-paso-*` of Tasks 1, 4 and 8, and
   `TheFirstStepKeepsTheLastCorner` in Tasks 5 and 9.
3. **The spent click of "repair all".** The step sends C1 05 34 FF without spending the click, and the draw of the same
   frame spends it. If the fill loses that write, the click also reaches the next step. Covered by the stretch
   `reparar-todo` of Task 4 and `RepairAllSpendsTheClickInItsFill` in Task 5.
4. **The chaos box's price.** The draw writes `mixPrice`, and the mix button reads it one step later. A fill that
   returns early (the mix requested) must still leave it at 0. Covered by `TheFillWritesThePriceTheMixButtonReads` in
   Task 13 and Task 12's `caos/presses.txt`.
5. **The next ported piece after the personal shop and the trainer** starts from their hand-off: Opaque after the
   personal shop, and Alpha with the menu's colours after the trainer. Covered by
   `TheNextPortedPieceGetsTheSameState` in Tasks 6, 7, 10, 11, 15 and 16.
6. **A click one unit inside and outside each edge** of every box, at 1.6 and 2.25 pixels a unit, after a resize and at
   an interface size of 150 %, picks what the ported rectangle picked. Covered by the edge presses of every
   `presses-*.txt` and each documents task's `TheDocumentsLayoutIsTheOriginals`.

## Lanes and conflicts

```
char-t3-shared <- T1 <- T2 <- T3 <-+- T4  <- T5  <- T6  <- T7            lane A: shop, vault, window 0x2000
                                   +- T8  <- T9  <- T10 <- T11           lane B: trade, personal shop
                                   +- T12 <- T13 <- T14 <- T15 <- T16    lane C: chaos box, trainer, keypad
claude/shop-meet (no PR) = T7 + T11 + T16  <- T17
```

Tasks 4, 8 and 12 only add tests. They start from Task 1's head, beside Tasks 2 and 3, and record there. Before its PR,
each merges Task 3 up and replays: the replay proves that Tasks 2 and 3 changed nothing.

| File | Who touches it | Resolution |
| --- | --- | --- |
| `Hud/GameUi.cpp`, `Npc/NpcWindowSteps.cpp`, `Social/GameSocialSteps.cpp`, `Items/GridItemUse.cpp`, `PetTrainer/PetTrainer.cpp`, `Kernel/WindowLayouts.h` | Task 2 only | the lanes do not touch them. Families 2 and 5 edit other functions of `GameUi.cpp` and add other structs to `WindowLayouts.h`: keep both |
| `PersonalShop/PersonalShopWindow.cpp` | Task 2 (`StepThePersonalShopWindow`, `:612`); family 7 (`StepTheShopDialog`, `StepTheConfirmBox`, `StepTheWarningAnswers`) | different functions: keep both |
| `Hud/GameInventoryHud.*` | Tasks 2 (the items' boxes) and 3 (the numbers), then Task 9 (moves two windows out); family 7 (`DrawTheDialogItem`, `:756`) | they are in one stack. The dialog's item stays where it is |
| `Npc/NpcWindowDrawing.*`, `Npc/NpcWindowState.h`, `NpcWindows.cpp` | lane A; lane C adds `trainerPorts` and passes it in one `case` | one line each |
| `ChaosMix/ChaosMixState.h` | lane C adds `ports`; family 7 owns `JewelBundleList` and `JewelMixState` there | one line |
| `ChaosMix/ChaosBoxDrawing.*`, `PetTrainer/*`, `Warehouse/*` | lane C | family 7 does not touch them |
| `ChaosMix/JewelBundleList.*`, `JewelMix.*`, `Hud/Dialogs/*`, `Events/*`, `CastleSiege/*`, `PersonalShop/ShopSigns.*` | families 7, 8 and 5 | this family does not touch them |
| `Hud/ModuleStates.h`, `Session/RuntimeStates.h`, `SessionContexts.cpp`, `Hud/HudPanels.cpp`, `Hud/GameHud.cpp` | Task 3 (`gridNumbers`), lane B (`trade`, `personalShop`), lane C (`keypad`) | one line each: keep all |
| `Scenes/GameFrame.h`, `GameScene.cpp`, `GameStages.h` | every documents task | one line each: keep all, in the family's order |
| `Gui/Contracts.cpp`, `contracts.md`, the season1 README, the tests' `CMakeLists.txt`, `module-map.tsv`, `canvas-sites.tsv` | every documents task | keep every section; generate `contracts.md` again; recount the tables with their tool |

## Files

| Where | What |
| --- | --- |
| `game/Kernel/WindowLayouts.h`, `HudState.h`, `PersonalShopState.h`, `game/Ui/GameUiState.h` | the layouts and where they live (Task 2) |
| `game/Ui/GridCells.*` (new), `game/Gui/GridCellFields.h` (new) | a grid's cells as data and their binding, taken out of the inventory (Task 2) |
| `game/Hud/GridNumbersView.h` (new), `game/Gui/GridNumbersWindows.*` (new) | the other grids' numbers (Task 3) |
| `game/Npc/NpcWindowViews.h` (new), `NpcWindowViewDrawing.*` (new, deleted in Tasks 6 and 7), `NpcWindowDrawing.*`, `NpcWindowState.h` | lane A's views, fills and ports |
| `game/Hud/TradeView.h`, `PersonalShopView.h`, `WarningPulse.*`, `GameTradeWindow.*`, `GamePersonalShopWindow.*` (new), `TradeDrawing.*`, `PersonalShopDrawing.*` (new, deleted in Tasks 10 and 11) | lane B's |
| `game/ChaosMix/ChaosBoxView.h`, `game/PetTrainer/TrainerViews.h`, `game/Warehouse/KeypadView.h` (new), each with a `…ViewDrawing.*` (new, deleted in Tasks 15 and 16) | lane C's |
| `game/Gui/NpcShopWindows.*`, `VaultWindows.*`, `AgreementWindows.*`, `TradeWindows.*`, `PersonalShopWindows.*`, `ChaosBoxWindows.*`, `TrainerWindows.*`, `KeypadWindows.*` (new) | the bindings |
| `game/Scenes/GameSceneGridNumbers.cpp`, `GameSceneNpcWindows.cpp`, `GameSceneTrade.cpp`, `GameSceneChaosAndTrainer.cpp` (new) | opening the documents and filling the ports |
| `Client/assets/Interface/skins/season1/`: `grillas-numeros.rml`, `tienda.rml`, `baul.rml`, `acuerdo.rml`, `comercio.rml`, `tienda-personal.rml`, `caos.rml`, `entrenador.rml`, `entrenador-caja.rml`, `teclado.rml` (new), one `.rcss` for each window, and `celdas.rcss` (Task 2: a grid's cells and their marks' colours, taken out of `inventario.rcss`) | season1's documents |
| `Client/tests/support/ShopScenes.*` (new), `Client/tests/data/shop/` (new, one folder per piece) | the recorder and the data that outlives the ported drawing |

Every window's own pieces of the tests are named in its task.

---

### Task 1: The family's scenes, and the grids recorded before anything changes

**Branch:** `claude/shop-t1-scenes`, from `claude/char-t3-shared`. Tests only.

**Files:**
- Create: `Client/tests/support/ShopScenes.h`, `.cpp`, `Client/tests/support/NotingTextDrawer.h` (`NotingTextDrawer` and
  `HexOf`, moved out of `CharacterScenes.h` in a commit of its own); modify `Client/tests/support/CMakeLists.txt`
- Create: `Client/tests/data/shop/grids/quads.txt`, `handoff.txt`, `items.txt`, `presses-tienda.txt`,
  `presses-baul.txt`, `presses-comercio.txt`, `presses-tienda-personal.txt`, `presses-otra-tienda.txt`,
  `presses-caos.txt`, `presses-entrenador.txt`, `presses-castillo.txt`
- Create: `Client/tests/scenes/test_shop_grid_scenes.cpp`; modify `Client/tests/scenes/CMakeLists.txt`

**Interfaces:**
- Consumes: S3 (`RecordedCase`, `CompareOrRecord`, `HandOffOf`, `RecordingGuiData`), S4 (`GuiScene`, `ScenePress`,
  `ReplayAgainst`, `Gesture`), `SceneTest::Receive`, `UiItemsRig` and `PutInventoryItem` (`InventoryScenes.h`),
  `CharacterScene` as the model of a HUD frame's world.
- Produces, in `Client::Tests`:

```cpp
enum class ShopPiece : std::uint8_t { Shop, Vault, Agreement, Trade, PersonalShop, ChaosBox, Trainer, Keypad, Numbers };

struct PieceState
{
    std::string name;
    ShopPiece piece{};
    std::function<void(ShopScene&)> setUp;   // the opener or the packet, then the inputs
    std::string sameAs{};                    // the state it must equal, if its name says so
};

struct PieceDrawing
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff in{};
    BatchHandOff out{};
    std::string after;   // rand(), textColors, dcFont, arrows' measure, corners, mouse, mixPrice, texts in hex
};

PieceDrawing DrawThePiece(ShopScene& scene, const PieceState& state);

// The scenes with a window open as the server opens it: the talk's answer (30), the trade's (37), the shop's (3F 05).
class ShopGuiScene : public GuiScene { protected: void OpenByPacket(ShopPiece piece); };

std::string ShopProbe(const GuiScene& scene);
```

  `ShopScene` is a HUD frame's world as `CharacterScene` is, with `UiItemsRig` for the 3D items. `ShopProbe` writes:
  the open panels, the three corners, `mouseOnUi`, `pendingClick`, `leftHeld`, the cursor item's type and origin,
  `field78abb28`, `field78abb2c`, `shopGridHovered`, `buyLock`, `repairMode`, `repairCursor`, the trade's `ownOk`,
  `otherOk`, `okWait` and `changed`, the current dialog, `warningKind`, `mixPrice`, `chaosMixState`, the trainer's
  mode, the keypad's mode, its typed length (never its digits) and `field78abb08`.

- [ ] **Step 1: Write the grid states** for `quads.txt`, `handoff.txt` (stage 28) and `items.txt` (stage 27), each at
  1024 × 768 and 1920 × 1080:
  - each of the eight grids (shop, vault, trade's own and other's, chaos box, castle's craft list, trainer's box, and
    the personal shop's, with the own shop and with the other's) with a potion of 1, of 2 and of 255, a bundle of
    level 0 and of level 2, and a 2 × 4 item;
  - each grid empty; the shop beside an inventory with numbers; the trade with numbers in only one grid;
  - the craft list with a hero who cannot craft (no item, no number).
- [ ] **Step 2: Write one script for each grid** with a shared `GridScript(const GridCase&)`, which computes its points
  from the grid's box. Each has these stretches:
  - `primer-paso-…`: the packet opens the window and the next step has the mouse at (10, 110) or (300, 150) (Review
    Focus 2), for the shop, the vault, the trade and the other's shop, with no earlier draw, after a draw and after an
    earlier window that the game's own closing closed;
  - `encima`, on an item, on an empty cell, and one unit inside and outside each edge of the grid;
  - `levantar` and `dejar`, in the same grid, one cell to the right, in the inventory, from the inventory, on the
    window outside the grid, and on the ground;
  - `clic-derecho`, with the vault both ways; the inventory's plan saw it move nothing, so this script puts an item
    with room on the other side and asserts the move;
  - shop: `comprar`, `comprar-otra-vez` (the lock), `comprar-reparando`, `vender` on the grid, right of it (175 to 194
    from the corner), below it (350 to 369), and one unit outside the sale's box;
  - chaos box and craft list: with `chaosMixState` at 0 and 1.
  Each stretch asserts the change it is named for. Each script ends with an idle step.
- [ ] **Step 3: Record** with `MU_RECORD_GUI_DATA=1`, read each file once for silent twins, and run the tests without
  it. Tests: `TheGridsNumbersAreTheRecorded`, `TheGridsItemsStandWhereTheyStood`, `ThePressesDoWhatTheyDid` (one for
  each script), `EveryStateDiffersFromItsTwin`, `TheHandOffsAreARealFrames`.
- [ ] **Step 4: Run the `scenes` suite.** All pass. `git diff --stat claude/char-t3-shared -- Client/src` is empty.
- [ ] **Step 5: Checks and commit.** `test(client): the shop family's scenes and its grids as they are today (shop Task
  1)`.

### Task 2: The layouts, and every reader on them

**Branch:** `claude/shop-t2-layouts`, on Task 1's. No visible change.

**Files:**
- Modify: `Client/src/game/Kernel/WindowLayouts.h`, `Kernel/HudState.h` (`TradeLayout tradeLayout`),
  `Kernel/PersonalShopState.h` (`PersonalShopLayout layout`), `Ui/GameUiState.h` (`Kernel::NpcWindowLayouts npcLayouts`)
- Modify: `Hud/GameUi.cpp` (`:438-439`, `:462-463`, `:1260-1470`, `:1555-1638`), `Hud/GameInventoryHud.cpp` (`:406-414`,
  `:509-520`, `:557-633`, `:677-713`), `Items/GridItemUse.cpp:164`, `Npc/NpcWindowSteps.cpp` (`:374`, `:463`, `:513`,
  `:585`, `:684`), `Social/GameSocialSteps.cpp:148`, `PersonalShop/PersonalShopWindow.cpp:612`,
  `PetTrainer/PetTrainer.cpp` (`:58-79`, `:133`, the three steps), `Warehouse/WarehouseKeypad.*` (`KeypadKeyAt`)
- Create: `Client/src/game/Ui/GridCells.h`, `.cpp`, `Client/src/game/Gui/GridCellFields.h`; modify
  `Hud/InventoryView.h`, `Hud/GameInventoryHud.cpp` (the inventory's cells), `Gui/InventoryWindows.*`
- Create: `Client/assets/Interface/skins/season1/celdas.rcss`; modify `inventario.rcss`, `inventario.rml` and
  `Client/tests/gui/data/skins/movida/inventario.rml` (they link it)
- Test: `Client/tests/scenes/test_shop_layouts.cpp`, `Client/tests/ui/test_grid_cells.cpp` (new)

**Interfaces:**
- Produces, in `Kernel/WindowLayouts.h` (each with a defaulted `operator==`):

```cpp
// 0x78aba28's windows. `window` is in screen units: the corner the window's draw writes, and the UI's box. The other
// boxes count from the corner the frame holds.
struct ShopLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox grid{15, 50, 160, 300};
    LayoutBox sellArea{15, 50, 180, 320};
    LayoutBox buy{25, 365, 24, 24};
    LayoutBox sell{55, 365, 24, 24};
    LayoutBox repair{85, 365, 24, 24};
    LayoutBox repairAll{115, 365, 24, 24};
};
struct VaultLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox grid{15, 50, 160, 300};
    LayoutBox deposit{26, 390, 24, 24};
    LayoutBox withdraw{76, 390, 24, 24};
    LayoutBox lock{126, 390, 24, 24};
};
struct ChaosBoxLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox grid{15, 110, 160, 80};
    LayoutBox mix{75, 300, 44, 32};
};
struct CastleCraftLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox grid{15, 110, 160, 80};
};
// Window 0x2000: its draw writes the inventory's corner.
struct AgreementLayout
{
    LayoutBox window{450, 0, 190, 433};
    LayoutBox checkbox{25, 240, 16, 16};
    LayoutBox accept{35, 320, 120, 24};
    LayoutBox back{35, 350, 120, 24};
    LayoutBox close{25, 395, 24, 24};
};
// All in screen units: the trainer has no corner.
struct TrainerLayout
{
    LayoutBox small{213, 90, 213, 200};
    std::array<LayoutBox, 3> menu{{{259, 180, 120, 22}, {259, 210, 120, 22}, {259, 240, 120, 22}}};
    std::array<LayoutBox, 2> recovery{{{259, 150, 120, 22}, {259, 210, 120, 22}}};
    LayoutBox smallClose{393, 265, 24, 24};
    LayoutBox smallCloseHelp{394, 265, 24, 24};
    LayoutBox box{260, 0, 190, 433};
    LayoutBox grid{275, 110, 160, 80};
    LayoutBox mix{335, 300, 44, 32};
    LayoutBox boxClose{280, 395, 24, 24};
};
// Screen units on the Hud canvas: what is clicked, not what is drawn (Q-C923).
struct KeypadLayout
{
    std::array<LayoutBox, 11> keys = Detail::DefaultKeypadBoxes(); // {223 + 40 · (i % 5), 150 + 40 · (i / 5), 32, 32}
    LayoutBox ok{265, 235, 70, 21};
    LayoutBox cancel{343, 235, 70, 21};
};
struct NpcWindowLayouts
{
    ShopLayout shop;
    VaultLayout vault;
    ChaosBoxLayout chaosBox;
    CastleCraftLayout castleCraft;
    AgreementLayout agreement;
    TrainerLayout trainer;
    KeypadLayout keypad;
};
struct TradeLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox otherGrid{15, 70, 160, 80};
    LayoutBox ownGrid{15, 270, 160, 80};
    LayoutBox money{26, 390, 24, 24};
    LayoutBox ok{97, 390, 24, 24};
    LayoutBox close{137, 390, 24, 24};
};
struct PersonalShopLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox grid{15, 110, 160, 80};
    LayoutBox open{30, 396, 56, 24};
    LayoutBox close{105, 396, 56, 24};
    LayoutBox title{20, 65, 150, 24};
};
// The grid of the chaos box's 32 cells: its own window's, or the castle's craft list's.
[[nodiscard]] constexpr const LayoutBox& ChaosGridOf(const NpcWindowLayouts& layouts, bool chaosBoxOpen);
```

  and in `Ui/GridCells.h`:

```cpp
struct GridCell
{
    bool filled = false;
    ItemMark mark{};
    friend bool operator==(const GridCell&, const GridCell&) = default;
};
// The cells as WindowDrawing::DrawTheGridBoxes draws them, by rows. `inEffect` is the mark whose colour is set before
// the first cell, and comes back as the one after the last (the trade's second grid starts from the first's).
[[nodiscard]] GAME_API std::vector<GridCell> GridCellsOf(std::span<const Kernel::ItemState> cells, ItemMark& inEffect);
```

  `GameGui::GridCellFields {bool filled; std::string mark;}` and its record list are `InventoryCellFields` under a
  shared name.
- `KeypadKeyAt(const Kernel::KeypadLayout& layout, std::int32_t mouseX, std::int32_t mouseY)`: its two callers pass
  `GameUi().npcLayouts.keypad`.
- The corners stay where they are, written where they are written: this task replaces only what is added to them, and
  the constants of the `window` boxes' corners stay in the draws until each lane's views task.
- The closes of the shop, the chaos box and the vault are not touched: their steps already test the inventory's corner
  plus `inventoryLayout.npcClose`.

- [ ] **Step 1: Write the failing tests.** `test_shop_layouts.cpp`, with the layouts moved in the state (no document):
  - `TheDefaultsAreTheOriginals`: every box against the numbers of § What is there today, `static_assert` where it fits.
  - `AMovedGridMovesItsHoverItsDropItsItemsAndItsNumbers`, for each of the eight grids.
  - `TheAutomaticMoveAimsAtTheMovedVault`, `TheSaleFollowsItsArea`, `ABuyFollowsTheMovedGrid`.
  - `AMovedButtonMovesItsClick`, for each button of each window: the press at the new place does what the recorded press
    did, and the press at the old place does nothing.
  - `TheMouseOverAWindowFollowsItsSize`, for each window.
  - `TheCraftListKeepsItsGridWhenTheChaosBoxMoves`, and the other way round.
  - `TheClosesFollowTheInventorys` (shop, chaos box) and `TheFamilysArtIsSampledAsTheGames` (nearest and clamp for all
    but `CursorSitDown.tga`, which is linear; `accept_box01.jpg` included).
  - `test_grid_cells.cpp`: `EachWarningHasItsMark`, `AnUnknownWarningKeepsTheMarkInEffect`,
    `TheMarkInEffectComesOut`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Move the readers**, one module at a time, and delete each constant without a reader.
- [ ] **Step 4: Move the inventory's cells to `Ui::GridCell`.** `InventoryCell` and `InventoryCellFields` go;
  `contracts.md` does not change. The `[mark=…]` colours and the `.cell` places of `inventario.rcss` go to
  `celdas.rcss`, for 8 columns and up to 15 rows. The inventory's parity and pixel tests hold it.
- [ ] **Step 5: Run Task 1's replays and the `scenes`, `ui`, `gui`, `protocol` and `characterization` suites.** All pass
  with no data changed: `test_npc_window_steps.cpp`, `test_trade_grids.cpp`, `test_grid_item_use.cpp`,
  `test_cursor_item.cpp`, `test_personal_shop_window.cpp`, `test_game_social_steps.cpp`, `test_pet_trainer.cpp` and
  `test_event_npc_windows.cpp` are not edited, except for `KeypadKeyAt`'s new argument in `test_warehouse_keypad.cpp`.
- [ ] **Step 6: Checks and commit.** `WindowLayouts.h`'s header comment gets the rule of call 2 for family 8.
  `refactor(client): the NPC windows', the trade's and the personal shop's places are layouts (shop Task 2)`.

### Task 3: The other grids' numbers in season1

**Branch:** `claude/shop-t3-grid-numbers`, on Task 2's. View and document in one PR: there is no window around them.

**Files:**
- Create: `Client/src/game/Hud/GridNumbersView.h`, `Client/src/game/Gui/GridNumbersWindows.h`, `.cpp`,
  `Client/src/game/Scenes/GameSceneGridNumbers.cpp`, `Client/assets/Interface/skins/season1/grillas-numeros.rml`
- Modify: `Hud/GameInventoryHud.*` (`DrawTheGridNumbers`; delete `DrawTheGridCounts` and `DrawTheGridNumbersOf`),
  `Hud/GameHud.cpp:1105`, `Hud/ModuleStates.h`, `Session/RuntimeStates.h`, `SessionContexts.cpp`,
  `Scenes/GameFrame.h`, `GameScene.cpp`, `GameStages.h`, `Gui/Contracts.cpp`, `contracts.md`, the season1 README
- Test: `Client/tests/gui/test_season1_grid_numbers.cpp`, `Client/tests/render_parity/test_grid_number_pixels.cpp`
  (new), `test_shop_grid_scenes.cpp`, `test_game_inventory_hud.cpp`

**Interfaces:**
- Consumes: Task 2's layouts; `CountsOfTheGrid`.
- Produces:

```cpp
struct GridNumber
{
    std::int32_t left = 0; // the corner, the grid's place, the cell and the number's own 13 or 14
    std::int32_t top = 0;
    std::int32_t value = 0;
    bool bundle = false;   // 7 × 8; else 9 × 10
};
struct GridNumbersView { std::vector<GridNumber> numbers; };
struct GridNumbersPorts { std::function<void(const GridNumbersView& view)> show; };
```

  `DrawTheGridNumbers(context, panels, const InventoryPorts* inventory, const GridNumbersPorts* others)`. Model
  `gridNumbers`, one list `numbers`, no zone. The view keeps the grids' order (`:677-713`) and its `IsOpen` calls.
  The batch is left (Alpha, and `NumberColor` if there is any number) **before** `show`, as `ShowTheInventoryNumbers`
  does (`Hud/GameInventoryHud.cpp:656-658`): only then is the GUI point of `show` stage 28's return. `show` runs once,
  after the last grid: `out frame` of Task 1's
  `handoff.txt`, which Task 1 reads by running stage 28 again, can be read there.

- [ ] **Step 1: Write the failing tests:** `EachStateDrawsAsThePortedNumbers` (every state of `grids/quads.txt`, both
  sizes), the pixel test for every state, `TheNumbersComeAfterTheInventorys`, `NoGridOpenShowsNothing`,
  `TheNextPortedPieceGetsTheSameState`, and in `test_shop_layouts.cpp` the numbers' half of
  `AMovedGridMovesItsHoverItsDropItsItemsAndItsNumbers` read from the view.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the view, the document and the scene's wiring** (`OpenTheGridNumbers(GameFrame&)`,
  `CloseTheGridNumbers(GameFrame&)`: the ports are cleared before the windows go). Delete the two functions.
- [ ] **Step 4: Move the numbers' checks of `test_game_inventory_hud.cpp` onto the view**:
  `TheShopAndWarehouseNumbersStartAtTheNpcCorner` and `TheNumbersShowThePotionsAndTheJewelBundles` read
  `GridNumbersView`. `TheChaosBoxGridDrawsFromTheNpcWindowCorner` and `TheTrainerBoxGridDrawsAtItsFixedCorner` keep
  their items' half.
- [ ] **Step 5: Run the `gui`, `scenes`, `render_parity` and `characterization` suites.** The inventory's data does not
  change.
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's document draws the numbers of every grid (shop Task
  3)`.

---

## Lane A: the shop, the vault and window 0x2000

### Task 4: Record the shop, the vault and window 0x2000

**Branch:** `claude/shop-t4-record-npc`, written from Task 1's head, its PR on Task 3's branch. Tests only.

**Files:**
- Create: `Client/tests/data/shop/tienda/`, `baul/` and `acuerdo/`, each with `quads.txt`, `handoff.txt`, `after.txt`
  and `presses.txt`
- Create: `Client/tests/scenes/test_npc_window_scenes.cpp`; modify its `CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1's `DrawThePiece`, `ShopGuiScene` and `ShopProbe`.

- [ ] **Step 1: Write the states.**
  - Shop: closed (1 `rand()`, nothing drawn); one that does not repair and one that does; the cursor at 0, 1 and 2; the
    repair mode; each of the four helps; "repair all" hovered with and without a pending click; the price 0, 100 000,
    1 000 000 and 10 000 000 (each kind); taxes 0 and 3; cells of every mark and an unknown one first; an accented
    title.
  - Vault: closed; unlocked and locked; zen of each kind; the fee at levels 1, 100 and 400, locked and not; each
    button hovered, and pressed; the lock with the keypad open, and also hovered and pressed (three quads).
  - Window 0x2000: not accepted, accepted; it starts from Opaque and with the texture off, to show that it sets both.
- [ ] **Step 2: Write the scripts.** Every button inside and outside each edge, and:
  - shop: `primer-paso-tienda` (Review Focus 2); the repair cursor on and off; `reparar-todo` (the packet, then the click spent by the
    draw, then an idle step); a purchase after a repair; the close at the inventory's 25 to 48 and one unit outside; a
    shop that does not repair ignores the three buttons;
  - vault: `primer-paso-baul` (Review Focus 2), with the button's press at (36, 400); deposit and withdraw to dialog 0x73, answered with an amount
    and with Cancel; the lock to the keypad, locked and unlocked; the close at 215 to 238;
  - window 0x2000: the box on and off; accept without and with it; the question's Yes (keypad mode 6) and No; back (the
    `C1 03 31`); the close that nothing draws.
- [ ] **Step 3: Record, read for twins, replay.** Tests: `TheWindowsAreTheRecorded`, `ThePressesDoWhatTheyDid` (three),
  `EveryStateDiffersFromItsTwin`, `TheHandOffsAreARealFrames`.
- [ ] **Step 4: Merge Task 3 up and replay again, with no data changed.**
- [ ] **Step 5: Checks and commit.** `test(client): the shop, the vault and window 0x2000 as they are today (shop Task
  4)`.

### Task 5: The three windows fill views

**Branch:** `claude/shop-t5-npc-views`, on Task 4's. No visible change.

**Files:**
- Create: `Client/src/game/Npc/NpcWindowViews.h`, `NpcWindowViewDrawing.h`, `.cpp` (the ported drawing from the views)
- Modify: `Npc/NpcWindowDrawing.*` (the fills), `NpcWindowState.h` (`ports`), `NpcWindows.cpp` (`Draw`)
- Test: `Client/tests/scenes/test_npc_window_views.cpp` (new), `test_npc_window_scenes.cpp`

**Interfaces:**
- Consumes: Task 2's layouts and `Ui::GridCell`; `Ui::HelpView`, `Ui::ZenKind`.
- Produces, in `Client::Npc`:

```cpp
struct ShopView
{
    std::vector<Ui::GridCell> cells; // 8 × 15, by rows
    std::string title;
    std::string tax;
    bool buying = false;  // repairCursor at 0
    bool selling = false; // at 1
    Ui::HelpView buyHelp;
    Ui::HelpView sellHelp;
    // The rest only with field78abb09.
    bool repairs = false;
    bool repairing = false;
    bool repairAllPressed = false; // the click its fill spent
    Ui::HelpView repairHelp;
    Ui::HelpView repairAllHelp;
    std::string priceLabel;
    std::string price;
    Ui::ZenKind priceKind{};
};
struct VaultButtonView
{
    bool pressed = false;
    Ui::HelpView help;
};
struct VaultView
{
    std::vector<Ui::GridCell> cells;
    std::string title;
    bool locked = false;
    std::string zenLabel;
    std::string zen;
    Ui::ZenKind zenKind{};
    std::string feeLabel;
    std::string fee;
    VaultButtonView deposit;
    VaultButtonView withdraw;
    VaultButtonView lock;
    bool keypadOpen = false; // the lock drawn pressed once more
};
struct AgreementView
{
    std::array<std::string, 8> lines;
    bool accepted = false;
    std::string acceptance;
    std::string acceptLabel;
    std::string backLabel;
};
struct NpcWindowPorts
{
    std::function<std::optional<Kernel::ShopLayout>(const ShopView& view)> showShop;
    std::function<std::optional<Kernel::VaultLayout>(const VaultView& view)> showVault;
    std::function<std::optional<Kernel::AgreementLayout>(const AgreementView& view)> showAgreement;
};
```

  `NpcWindowState::ports` is a `NpcWindowPorts`. The three `DrawThe…` keep their signatures. Each one: `IsOpen`; the
  corner from its layout's `window`; the fill, with its mouse tests on the layout; the port, or the temporary drawing
  without it; the layout and the corner from what came back (call 4); the batch's hand-off. No draw writes a close box
  (call 5).

- [ ] **Step 1: Write the failing tests** in `test_npc_window_views.cpp`, on every state of Task 4 and by field:
  `EachStateFillsItsView`, `TheFillSpendsTheSameRandoms`, `RepairAllSpendsTheClickInItsFill`,
  `AShopThatDoesNotRepairStopsAtTheSale`, `AMissingTextStopsWithItsAddress` (each text, with the address of today),
  `ThePortsLayoutIsKept`, `TheCornerIsTheLayoutsBeforeAndAfter`, `TheVaultsCloseFollowsTheInventorys`
  (the step, with `npcClose` moved),
  `TheAgreementWritesTheInventorysCorner`, `TheFirstStepKeepsTheLastCorner` (Review Focus 2).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Split the three windows**, the shop first.
- [ ] **Step 4: Run Task 4's quads, hand-offs, `after.txt` and scripts through the temporary drawing.** No data changes.
  `test_npc_window_drawing.cpp` passes unedited.
- [ ] **Step 5: Checks and commit.** `refactor(client): the shop, the vault and window 0x2000 fill views (shop Task 5)`.

### Task 6: The shop in season1

**Branch:** `claude/shop-t6-shop-document`, on Task 5's.

**Files:**
- Create: `season1/tienda.rml`, `tienda.rcss` (it links `celdas.rcss` too, as every document with a grid),
  `Gui/NpcShopWindows.h`, `.cpp`, `Scenes/GameSceneNpcWindows.cpp`, `tests/gui/data/skins/movida/tienda.rml` (the
  window 20 units left, the grid 10 lower, "repair all" 30 lower)
- Modify: `Gui/Contracts.cpp`, `contracts.md`, `Scenes/GameFrame.h`, `GameScene.cpp`, `GameStages.h`, the README
- Delete: the shop's part of `NpcWindowViewDrawing.*`
- Test: `tests/gui/test_season1_npc_shop.cpp`, `tests/render_parity/test_npc_window_pixels.cpp` (new),
  `test_npc_window_scenes.cpp`, `test_npc_window_drawing.cpp`

**Interfaces:**
- Consumes: Task 5's `ShopView` and `NpcWindowPorts::showShop`; `LayoutBoxOf`, `DocumentLayers`, `ViewFields`.
- Produces: `GameGui::NpcShopWindows` with `Open(Gui::GuiHost&)`, `Kernel::ShopLayout Show(const Npc::ShopView&, const
  Render::CanvasTransform&)` and `Draw(const Render::CanvasTransform&, Render::GuiDrawList&)`: the shape every binding
  of this family has. Model `shop`. Zones: `window`, `grid`, `sell-area`, `buy`, `sell`, `repair`, `repair-all`. Without
  a zone, `Show` gives the default box. `OpenTheNpcWindows(GameFrame&)` and `CloseTheNpcWindows(GameFrame&)`, which
  Task 7 extends.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_npc_shop.cpp`: `EachStateDrawsAsThePortedWindow`, `TheDocumentsLayoutIsTheOriginals` (both sizes, a
    resize, 150 %), `ASkinWithoutAZoneKeepsTheOriginalBox`.
  - The pixel test, for every recorded state, on both backends and sizes. Show it red once.
  - `test_npc_window_scenes.cpp`: `TheShopsPressesDoWhatTheyDid`, `AMovedShopMovesItsClicksItsItemsAndItsNumbers`
    (`movida`), `TheShopIsDrawnAtItsTurn` (after the inventory, before the next window), and
    `TheNextPortedPieceGetsTheSameState`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the document, the binding and the wiring; delete the shop's ported drawing.**
- [ ] **Step 4: Move the shop's tests of `test_npc_window_drawing.cpp`:**
  - `TheClosedShopOnlySpendsItsQuery`, `AMissingTextStopsWithItsAddress`: `test_npc_window_views.cpp`, no port called.
  - `TheShopDrawsItsBackGridTitleTaxAndTwoButtons`: the states `no-repara` and the view's `title`, `tax`, `cells`.
  - `TheShopModePressesBuyOrSell`, `TheRepairingShopDrawsRepairAndItsPrice`,
    `TheRepairModePressesRepairAndBigPricesAreRed`: `buying`, `selling`, `repairs`, `repairing`, `priceKind`.
  - `AButtonUnderTheMouseShowsItsHelp`: the four helps. `RepairAllSpendsThePendingClick`: Task 5's test and the script.
- [ ] **Step 5: Run the `gui`, `scenes`, `render_parity`, `protocol` and `characterization` suites.** The inventory's
  recordings do not change.
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's document draws the NPC shop (shop Task 6)`.

### Task 7: The vault and window 0x2000 in season1

**Branch:** `claude/shop-t7-vault-documents`, on Task 6's.

**Files:**
- Create: `season1/baul.rml`, `baul.rcss`, `acuerdo.rml`, `acuerdo.rcss`, `Gui/VaultWindows.*`,
  `Gui/AgreementWindows.*`, `movida/baul.rml` (the grid 10 lower, "deposit" 30 to the right), `movida/acuerdo.rml` (the
  box and "accept" 10 lower)
- Modify: `Scenes/GameSceneNpcWindows.cpp`, `Contracts.cpp`, `contracts.md`, the README
- Delete: `Npc/NpcWindowViewDrawing.*`
- Test: `tests/gui/test_season1_vault.cpp`, `test_season1_agreement.cpp` (new), `test_npc_window_pixels.cpp`,
  `test_npc_window_scenes.cpp`; delete `test_npc_window_drawing.cpp`

**Interfaces:**
- Consumes: Tasks 5 and 6.
- Produces: `GameGui::VaultWindows` (model `vault`; zones `window`, `grid`, `deposit`, `withdraw`, `lock`) and
  `GameGui::AgreementWindows` (model `agreement`; zones `window`, `checkbox`, `accept`, `back`, `close`). The vault's
  close is the inventory's `npcClose` and has no zone here (call 5).

- [ ] **Step 1: Write the failing tests**, the same as Task 6's for each document, and:
  `TheKeypadPressesTheLockOnceMore`, `TheMovedInventorysCloseMovesTheVaults` (`movida/inventario.rml`),
  `TheAgreementsCloseHasNoArt`, `TheVaultIsDrawnAfterTheTrainersPlace`, `TheAgreementIsDrawnAfterThePet`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write both documents, their bindings and their wiring; delete the ported drawing.**
- [ ] **Step 4: Move the rest of `test_npc_window_drawing.cpp` and delete the file:** `TheClosedWarehouseDrawsNothing`
  (no port called, no `rand()`), `TheWarehouseDrawsItsZenItsFeeAndItsButtons` (`zen`, `zenKind`, `fee` and the 7696
  `rand()`), `TheWarehouseFeeRoundsByItsSize` (`fee` over its table of levels),
  `TheLockedWarehouseTintsItsTitleAndShowsTheLock` (`locked`), `TheWarehouseButtonsPressAndShowTheirHelp` (the three
  `VaultButtonView`), `ThePanel2000DrawsTheAcceptanceAndBothButtons` (`AgreementView`).
- [ ] **Step 5: Run the five suites of Task 6.**
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's documents draw the vault and window 0x2000 (shop
  Task 7)`.

---

## Lane B: the trade and the personal shop

### Task 8: Record the trade and the personal shop

**Branch:** `claude/shop-t8-record-trade`, written from Task 1's head, its PR on Task 3's branch. Tests only.

**Files:**
- Create: `Client/tests/data/shop/comercio/`, `tienda-personal/`, each with `quads.txt`, `handoff.txt`, `after.txt` and
  `presses.txt`; `tienda-personal/presses-otra.txt`
- Create: `Client/tests/scenes/test_trade_scenes.cpp`; modify its `CMakeLists.txt`

- [ ] **Step 1: Write the states.**
  - Trade: closed (1 `rand()`); each OK off, on and waiting; the zen button hovered and pressed; each help; the zen of
    each kind on both sides; the other's level 1, 50, 100, 200 and 300; the clock at the arrow's highest, middle and
    lowest and at the pulse's 75, middle and 255 (clamped); no guild, one guild with its mark, two entries of the table
    with the same key; the other's name of ten letters; both grids with marks, the second grid's first cell with an
    unknown one after a coloured last cell.
  - Personal shop: closed; the own shop closed and open, without and with a title; the other's with a title and with an
    empty one; mode 0 (only the warning); the title of 36 bytes; the strip's height at 100 % and 150 %; the pulse at
    two clocks.
- [ ] **Step 2: Write the scripts.** Every button inside and outside each edge, and:
  - trade: `primer-paso-comercio` (Review Focus 2); with the own OK waiting, the close button's vertex colors (white); zen to its dialog, answered; the OK, again (off), with the item on the cursor, while
    it waits, and after a change (the warning, answered both ways); the other's OK, change and zen by packet; cancel;
  - own shop: open without a title (the title's dialog, answered), open with one, apply, close when closed (the click is
    spent, nothing is sent) and when open; the title's box; the price's dialog after a drop;
  - other's shop: `primer-paso-otra-tienda` (Review Focus 2); the foot's places do nothing; a purchase with each answer.
- [ ] **Step 3: Record, read for twins, replay.** The same four tests as Task 4.
- [ ] **Step 4: Merge Task 3 up and replay again, with no data changed.**
- [ ] **Step 5: Checks and commit.** `test(client): the trade and the personal shop as they are today (shop Task 8)`.

### Task 9: The trade and the personal shop fill views

**Branch:** `claude/shop-t9-trade-views`, on Task 8's. No visible change.

**Files:**
- Create: `Hud/GameTradeWindow.h`, `.cpp`, `Hud/GamePersonalShopWindow.h`, `.cpp`, `Hud/WarningPulse.h`, `.cpp`: first
  commit, a pure move out of `GameInventoryHud.cpp:784-1376`
- Create: `Hud/TradeView.h`, `Hud/PersonalShopView.h`, `Hud/TradeDrawing.*`, `Hud/PersonalShopDrawing.*`
- Modify: `Hud/GameInventoryHud.*`, `HudPanels.cpp:86-91`, `ModuleStates.h`, `Session/RuntimeStates.h`,
  `SessionContexts.cpp`, `canvas-sites.tsv`, `module-map.tsv`
- Test: `Client/tests/scenes/test_trade_view.cpp`, `test_personal_shop_view.cpp` (new), `test_trade_scenes.cpp`

**Interfaces:**
- Consumes: Task 2's `TradeLayout`, `PersonalShopLayout`, `Ui::GridCell`.
- Produces, in `Client::Hud`:

```cpp
// min(sin(T · 0.005) · 200 + 275, 255) on the x87, cut as _ftol does (0x5f4623 and 0x5f34fe).
[[nodiscard]] std::uint8_t WarningPulseAlpha(float worldClock);

struct TradeOkView
{
    bool on = false;
    bool waiting = false; // in red
};
struct TradeGuildView
{
    Render::TextureSlot mark{};
    std::string name;
};
struct TradeView
{
    std::vector<Ui::GridCell> otherCells; // 8 × 4
    std::vector<Ui::GridCell> ownCells;
    std::vector<TradeGuildView> guilds; // the entries of the table with the other's key
    std::string title;
    TradeOkView otherOk;
    TradeOkView ownOk;
    bool moneyPressed = false;
    Ui::HelpView moneyHelp; // plain texts (call 13)
    Ui::HelpView okHelp;
    Ui::HelpView closeHelp;
    std::string zenLabel;
    std::string otherZen;
    Ui::ZenKind otherZenKind{};
    std::string ownZen;
    Ui::ZenKind ownZenKind{};
    std::string otherName;
    float arrowTop = 28.0f; // exact, from the corner
    std::string levelLabel;
    std::string level;
    std::int32_t levelBracket = 10; // 10, 50, 100, 200 or 300
    std::string heroName;
    std::uint8_t pulseAlpha = 255;
    std::string warning;
    std::array<std::string, 3> lines;
};
struct TradePorts { std::function<std::optional<Kernel::TradeLayout>(const TradeView& view)> show; };

struct PersonalShopView
{
    std::string title;
    bool own = false; // the strip and the two buttons
    bool open = false;
    std::string status;
    std::int32_t statusHeight = 0; // the font's step in reference units, plus 2
    std::string name;
    std::vector<Ui::GridCell> cells; // 8 × 4
    std::string openLabel;
    std::string closeLabel;
    std::uint8_t pulseAlpha = 255;
    std::string warning;
    bool linesShown = false; // modes 1 and 2
    std::array<std::string, 5> lines;
    std::array<std::string, 2> pulsingLines;
};
struct PersonalShopPorts
{
    std::function<std::optional<Kernel::PersonalShopLayout>(const PersonalShopView& view)> show;
};
```

  `ModuleStates` gets `const TradePorts* trade` and `const PersonalShopPorts* personalShop`; `RuntimeStates` holds
  `tradePorts` and `personalShopPorts`. The windows' pattern is Task 5's. The personal shop's step also writes the
  corner from `layout.window` (`PersonalShopWindow.cpp:627`, whose constants go).

- [ ] **Step 1: Write the failing tests**, on every state of Task 8 and by field: `EachStateFillsItsView`,
  `TheFillSpendsTheSameRandoms`, `TheArrowAndThePulseAreTheX87s` (against the recorded quads at ten clocks),
  `EveryMatchingGuildIsListedAndUploaded`, `WithoutTheMarksTableItStopsWithItsAddress`,
  `TheSecondGridStartsFromTheFirstsMark`, `TheShopsNameFollowsItsMode`, `WithoutAScreenTheStripStops`,
  `ThePersonalShopLeavesTheBlendOpaque`, `ThePortsLayoutIsKept`, `TheFirstStepKeepsTheLastCorner` (Review Focus 2).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Move the two windows to their files** (its own commit; nothing else changes in it), then split each.
- [ ] **Step 4: Run Task 8's data through the temporary drawings.** No data changes. `test_game_trade_window.cpp` and
  `test_game_personal_shop_window.cpp` pass with only their include changed.
- [ ] **Step 5: Checks and commit.** `refactor(client): the trade and the personal shop fill views (shop Task 9)`.

### Task 10: The trade in season1

**Branch:** `claude/shop-t10-trade-document`, on Task 9's.

**Files:**
- Create: `season1/comercio.rml`, `comercio.rcss`, `Gui/TradeWindows.*`, `Scenes/GameSceneTrade.cpp`,
  `movida/comercio.rml` (the own grid 10 lower, the OK 20 to the left)
- Modify: `Contracts.cpp`, `contracts.md`, `GameFrame.h`, `GameScene.cpp`, `GameStages.h`, the README
- Delete: `Hud/TradeDrawing.*`
- Test: `tests/gui/test_season1_trade.cpp`, `tests/render_parity/test_trade_pixels.cpp` (new), `test_trade_scenes.cpp`,
  `test_game_trade_window.cpp`

**Interfaces:**
- Consumes: Task 9; `Gui::GameSource` (S7).
- Produces: `GameGui::TradeWindows` (model `trade`; zones `window`, `other-grid`, `own-grid`, `money`, `ok`, `close`).
  `arrowTop` is bound with `BindExact`. `pulseAlpha` reaches the document as two hex digits, `pulse`, and the text's
  colour is `pulse + '0000d2'`. `guilds` is a list of `item.mark` (`game:<slot>`) and `item.name`.
  `OpenTheTrade(GameFrame&)`, `CloseTheTrade(GameFrame&)`.

- [ ] **Step 1: Write the failing tests**, Task 6's for this document, and: `TheOthersMarkIsTheGamesTexture` (the
  pixels uploaded by the fill, on both backends), `TwoGuildsDrawTwoMarks`, `TheArrowMovesWithTheClock`,
  `AMovedTradeMovesBothGridsAndTheOk` (`movida`).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the document, the binding and the wiring; delete the ported drawing.**
- [ ] **Step 4: Move `test_game_trade_window.cpp`'s drawing tests:** `ClosedItDrawsNothing` (no port, 1 `rand()`),
  `TheOpenTradeDrawsTheWindowOfTheOther` (the view's texts and kinds), `TheOthersGuildDrawsItsMarkAndName` (`guilds`),
  `TheButtonsLightAndTheArrowMoves` (`moneyPressed`, `ownOk`, `otherOk`, `arrowTop`). `TheGridsDrawTheItemsOfBoth`
  stays.
- [ ] **Step 5: Run the five suites of Task 6.**
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's document draws the trade (shop Task 10)`.

### Task 11: The personal shop in season1

**Branch:** `claude/shop-t11-personal-shop-document`, on Task 10's.

**Files:**
- Create: `season1/tienda-personal.rml`, `tienda-personal.rcss`, `Gui/PersonalShopWindows.*`,
  `movida/tienda-personal.rml` ("open" and "close" swapped, the title's box 10 lower)
- Modify: `Scenes/GameSceneTrade.cpp`, `Contracts.cpp`, `contracts.md`, the README
- Delete: `Hud/PersonalShopDrawing.*`
- Test: `tests/gui/test_season1_personal_shop.cpp` (new), `test_trade_pixels.cpp`, `test_trade_scenes.cpp`,
  `test_game_personal_shop_window.cpp`

**Interfaces:**
- Consumes: Tasks 9 and 10.
- Produces: `GameGui::PersonalShopWindows` (model `personalShop`; zones `window`, `grid`, `open`, `close`, `title`). The
  strip is a `mu-rect` whose height is `statusHeight`; the pieces the original draws with no blend keep
  `mode="opaque"`: the strip's place in the order, the name's back and the cells.

- [ ] **Step 1: Write the failing tests**, Task 6's for this document, and: `TheStripFollowsTheInterfaceSize` (100 % and
  150 %), `TheOthersShopHasNoButtons`, `SwappedButtonsSwapTheirClicks` (`movida`),
  `TheNextPortedPieceGetsTheSameState` with the blend Opaque.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the document, the binding and the wiring; delete the ported drawing.**
- [ ] **Step 4: Move `test_game_personal_shop_window.cpp`'s drawing tests:** `ClosedItDrawsNothing`,
  `TheClosedOwnShopDrawsItsStatusAndItsButtons` (`own`, `open`, `status`, `statusHeight`, the labels),
  `TheOpenOwnShopShowsItsTitle` and `TheOtherShopShowsItsNameAndItsLines` (`name`, `lines`),
  `WithoutAModeOnlyTheWarningIsWritten` (`linesShown`), `WithoutTheTextsItCuts` (each address).
  `TheGridDrawsItsItemsAndItsNumbers` stays, its numbers read from Task 3's view.
- [ ] **Step 5: Run the five suites of Task 6.**
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's document draws the personal shop (shop Task 11)`.

---

## Lane C: the chaos box, the trainer and the keypad

### Task 12: Record the chaos box, the trainer and the keypad

**Branch:** `claude/shop-t12-record-chaos`, written from Task 1's head, its PR on Task 3's branch. Tests only.

**Files:**
- Create: `Client/tests/data/shop/caos/`, `entrenador/`, `teclado/`, each with `quads.txt`, `handoff.txt`, `after.txt`
  and `presses.txt`
- Create: `Client/tests/scenes/test_chaos_family_scenes.cpp`; modify its `CMakeLists.txt`

- [ ] **Step 1: Write the states.**
  - Chaos box, with the mix set by `ScanTheChaosBox` over real items where a recipe exists: modes 0, 1 and 2; the mix
    requested (title only, `mixPrice` 0); no mix; each name path of `TheMixName` (the cape, 0x16 and 0x17, the pairs,
    0x1c with cape 3 and 4, a plain one up to 4 and from 5, the second wings); the rate with its extra; a potion's price
    and its line; each group of warnings, in mode 0 and in mode 1; the mix button hovered, and pressed; taxes 0 and 3.
  - Trainer: modes 0, 1, 2 and 3. Menu: each label hovered; the close's column 393 (no help), 394 and 417. Recovery:
    each `PetQuoteLine` for each pet; with less zen than the price; durability 0 (Q-C955); each row hovered, with and
    without its pet. Box: no mix and both mixes; the mix button hovered and pressed; the close's help; taxes 0 and 3.
  - Keypad: modes 1 to 6; typed lengths 0, 1, 4 and 10; each key hovered and pressed (two in each row, and the erase
    key); OK and Cancel hovered; the mouse 4 units above the first row's art (lit, Q-C923).
- [ ] **Step 2: Write the scripts.** Every button inside and outside each edge, and:
  - chaos box: `primer-paso-caos` (Review Focus 2), with the box empty (a walk sends `C1 03 87`) and with an item in it
    (the message, still open); the mix with no price, without zen, without the level, without room, and accepted (the dialog, answered
    both ways); the close at the inventory's 25 to 48; the close with an item in the box (the message, still open);
  - trainer: both menu buttons; the third, empty place (the click is spent, nothing else); each recovery with and
    without zen (the `C1 05 34` with the price's low byte, Q-C948); the close at 393; the box's mix (0x0d and 0x0e) and
    its close, with and without items;
  - keypad: every key and its erase; OK with too few digits; the unlock (Q-C924), a new password with its repeat, right
    and wrong; four equal digits; the removal; the personal number (Q-C925); cancel; a press outside; and a press on
    the inventory and on the vault while it is open, which must do nothing.
- [ ] **Step 3: Record, read for twins, replay.** The same four tests as Task 4. `after.txt` and the scripts hold the
  typed length and the packets, as the server gets them.
- [ ] **Step 4: Merge Task 3 up and replay again, with no data changed.**
- [ ] **Step 5: Checks and commit.** `test(client): the chaos box, the trainer and the keypad as they are today (shop
  Task 12)`.

### Task 13: The chaos box and the keypad fill views

**Branch:** `claude/shop-t13-chaos-keypad-views`, on Task 12's. No visible change.

**Files:**
- Create: `ChaosMix/ChaosBoxView.h`, `ChaosBoxViewDrawing.*`, `Warehouse/KeypadView.h`, `KeypadViewDrawing.*`
- Modify: `ChaosMix/ChaosBoxDrawing.*`, `ChaosMixState.h` (`ports`), `Warehouse/WarehouseKeypad.*`,
  `Hud/GameHud.cpp:1932`, `Hud/ModuleStates.h`, `Session/RuntimeStates.h`, `SessionContexts.cpp`
- Test: `Client/tests/scenes/test_chaos_box_view.cpp`, `test_keypad_view.cpp` (new), `test_chaos_family_scenes.cpp`

**Interfaces:**
- Consumes: Task 2's `ChaosBoxLayout`, `KeypadLayout`, `Ui::GridCell`; `Ui::HelpView`.
- Produces:

```cpp
namespace Client::ChaosMix
{
struct ChaosWarning
{
    std::int32_t row = 0; // 0 to 2: y 240, 255 and 270
    std::string text;
};
struct ChaosBoxView
{
    std::vector<Ui::GridCell> cells; // 8 × 4
    std::string title;
    std::string tax;        // empty in mode 2 and later, whose title is 4 lower
    bool requested = false; // the mix asked for: nothing below
    std::string name;
    bool named = false;     // mezcla; else nada
    std::string rate;
    bool rateBonus = false; // extra
    std::string potionLine; // drawn before the price, on the third warning's row
    std::string price;
    std::string jewel;
    std::string jewelSecond;
    std::vector<ChaosWarning> warnings; // in drawing order
    bool mixPressed = false;
    Ui::HelpView mixHelp;
};
struct ChaosBoxPorts { std::function<std::optional<Kernel::ChaosBoxLayout>(const ChaosBoxView& view)> show; };
}
namespace Client::Warehouse
{
enum class KeyLook : std::uint8_t { Normal, Hovered, Pressed };
struct KeyView
{
    std::string digit; // empty for the erase key
    KeyLook look{};
};
struct KeypadView
{
    std::string title;
    std::string prompt;
    float barLeft = 0.0f; // exact
    float barWidth = 0.0f;
    std::int32_t starsLeft = 0;
    std::string stars; // one asterisk for each typed digit, and nothing else of them
    std::array<KeyView, 11> keys;
    bool okHovered = false;
    bool cancelHovered = false;
};
struct KeypadPorts { std::function<std::optional<Kernel::KeypadLayout>(const KeypadView& view)> show; };
}
```

  `ChaosMixState::ports` is a `ChaosBoxPorts`. `DrawTheKeypad(context, npcWindows, const KeypadPorts* ports)`;
  `ModuleStates::keypad` and `RuntimeStates::keypadPorts`. The keypad's hovered key is still
  `KeypadKeyAt` over its layout, as its step's.

- [ ] **Step 1: Write the failing tests**, on every state of Task 12 and by field: `EachStateFillsItsView` (both),
  `TheFillWritesThePriceTheMixButtonReads` (also requested, and with a mix without a price), `EachNamePathHasItsName`,
  `AnInvitationPastTheRatesStopsWithItsAddress`, `ALongTextStopsWithItsAddress` (the buffers 0x84 and 0xac),
  `TheViewNeverHoldsTheTypedDigits`, `TheShuffledDigitsAreShownInTheirOrder`, `TheKeypadFillDrawsNoRandom`,
  `TheKeypadLeavesTheBigBoldFont`, `ThePortsLayoutIsKept` (both).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Split both windows.**
- [ ] **Step 4: Run Task 12's chaos and keypad data through the temporary drawings.** No data changes.
- [ ] **Step 5: Checks and commit.** `refactor(client): the chaos box and the keypad fill views (shop Task 13)`.

### Task 14: The trainer fills its views

**Branch:** `claude/shop-t14-trainer-views`, on Task 13's. No visible change.

**Files:**
- Create: `PetTrainer/TrainerViews.h`, `TrainerViewDrawing.*`
- Modify: `PetTrainer/PetTrainerDrawing.*`, `Npc/NpcWindowState.h` (`trainerPorts`), `Npc/NpcWindows.cpp:114-116`
- Test: `Client/tests/scenes/test_trainer_views.cpp` (new), `test_chaos_family_scenes.cpp`

**Interfaces:**
- Produces, in `Client::PetTrainer`:

```cpp
enum class TrainerLabel : std::uint8_t { Normal, Hovered, NoPet };
enum class TrainerPrice : std::uint8_t { Normal, NoPet, Short };
struct TrainerButtonView
{
    std::string label;
    TrainerLabel look{};
    std::string price; // the recovery's; the menu's is empty
    TrainerPrice priceLook{};
    bool bold = false; // the price keeps its label's font
};
// The menu (mode 1) and the recovery (mode 2).
struct TrainerSmallView
{
    bool recovery = false;
    std::string title;
    std::string line;
    std::string name; // the menu's; the recovery builds it and does not draw it (Q-C959)
    std::array<TrainerButtonView, 2> buttons;
    Ui::HelpView closeHelp;
};
// The box (mode 3).
struct TrainerBoxView
{
    std::vector<Ui::GridCell> cells; // 8 × 4
    std::string title;
    std::string tax;
    std::string name;
    bool named = false;
    std::string rate;
    std::string price; // empty without a mix
    std::string jewel;
    std::string jewelSecond;
    bool mixPressed = false;
    Ui::HelpView mixHelp;
    Ui::HelpView closeHelp;
};
struct TrainerPorts
{
    std::function<std::optional<Kernel::TrainerLayout>(const TrainerSmallView& view)> showSmall;
    std::function<std::optional<Kernel::TrainerLayout>(const TrainerBoxView& view)> showBox;
};
```

  `DrawTheTrainer(context, items, taxes, const TrainerPorts& ports)`. Each port gives the whole layout, with the boxes
  of the other modes as they were. The grid of the box is read by Task 2's readers in the same frame, after `showBox`.

- [ ] **Step 1: Write the failing tests:** `EachStateFillsItsView`, `TheRecoverySpendsTheSameRandoms` (each quote and
  each own record), `ARowWithoutItsPetIsNeverBold`, `TheRecoveryChecksTheNameItDoesNotDraw`,
  `TheZeroDurabilityPriceStaysHalf` (Q-C955), `AThirdMixStopsWithItsAddress`,
  `TheCloseHelpStartsOneColumnRight` (393 and 394), `ThePortsLayoutIsKept`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Split the three modes.**
- [ ] **Step 4: Run Task 12's trainer data through the temporary drawing.** No data changes.
- [ ] **Step 5: Checks and commit.** `refactor(client): the pet trainer fills its views (shop Task 14)`.

### Task 15: The chaos box and the keypad in season1

**Branch:** `claude/shop-t15-chaos-keypad-documents`, on Task 14's.

**Files:**
- Create: `season1/caos.rml`, `caos.rcss`, `teclado.rml`, `teclado.rcss`, `Gui/ChaosBoxWindows.*`,
  `Gui/KeypadWindows.*`, `Scenes/GameSceneChaosAndTrainer.cpp`, `movida/caos.rml` (the grid
  10 lower, the mix button 20 to the right), `movida/teclado.rml` (the whole keypad 40 to the left, OK and Cancel
  swapped)
- Modify: `Contracts.cpp`, `contracts.md`, `GameFrame.h`, `GameScene.cpp`, `GameStages.h`, the README
- Delete: `ChaosMix/ChaosBoxViewDrawing.*`, `Warehouse/KeypadViewDrawing.*`
- Test: `tests/gui/test_season1_chaos_box.cpp`, `test_season1_keypad.cpp`,
  `tests/render_parity/test_chaos_family_pixels.cpp` (new), `test_chaos_family_scenes.cpp`,
  `test_warehouse_keypad.cpp`; delete `test_chaos_box_drawing.cpp`

**Interfaces:**
- Produces: `GameGui::ChaosBoxWindows` (model `chaosBox`; zones `window`, `grid`, `mix`), on the Right canvas;
  `GameGui::KeypadWindows` (model `keypad`; zones `key`, index 0 to 10, `ok`, `cancel`), on the Hud canvas: the step
  runs on it too (`Hud/GameUi.cpp:1723`). In season1 the `key` zones stand at rows 150, 190 and 230 and the art at
  154, 192 and 230. `barLeft` and `barWidth` are bound with `BindExact`.
  `OpenTheChaosAndTheTrainer(GameFrame&)` and its close.

- [ ] **Step 1: Write the failing tests**, Task 6's for each document, and: `TheKeysZonesAreTheClicksNotTheArts`,
  `SwappedButtonsSwapTheirClicks` (`movida`), `TheKeypadIsDrawnOverTheBar` (stage 30, before the siege's panel),
  `NothingBehindTheKeypadTakesAClick`, `NoDocumentReadsTheTypedDigits` (the model's fields).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write both documents, their bindings and their wiring; delete the ported drawings.**
- [ ] **Step 4: Move the drawing tests.**
  - `test_chaos_box_drawing.cpp`: `TheUpgradeShowsItsNameRateAndTaxedPrice`, `TheNameAndRateFollowTheKind`,
    `TheBuiltNamesAndThePotionPrice` (`name`, `named`, `rate`, `rateBonus`, `price`, `potionLine`),
    `TheMixButtonPressesAndShowsItsHelp`, `TheOtherModesAndTheRequestedMix` (`tax`, `requested`, `mixPrice`),
    `AnInvitationPastTheRatesDrawsNoChance` (its address).
  - `test_warehouse_keypad.cpp`: `ClosedItDrawsNothing`, `ThePasswordModeDrawsTheFrameTheBarAndTheKeys` (`barLeft`,
    `barWidth`, `keys`), `TheTypedDigitsAreStars`, `TheModeChoosesTheTitleAndThePrompt`,
    `TheKeyUnderTheMouseLightsUpAndPresses`, `TheEraseKeyAndTheButtonsLightUp`, `AMissingTextStopsWithItsAddress`. The
    step's tests stay in the file.
- [ ] **Step 5: Run the five suites of Task 6.**
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's documents draw the chaos box and the keypad (shop
  Task 15)`.

### Task 16: The trainer in season1

**Branch:** `claude/shop-t16-trainer-documents`, on Task 15's.

**Files:**
- Create: `season1/entrenador.rml` (modes 1 and 2), `entrenador-caja.rml` (mode 3), `entrenador.rcss`,
  `Gui/TrainerWindows.*`, `movida/entrenador.rml` (the first button 10 lower, no third zone),
  `movida/entrenador-caja.rml` (the grid 10 lower)
- Modify: `Scenes/GameSceneChaosAndTrainer.cpp`, `Contracts.cpp`, `contracts.md`, the README
- Delete: `PetTrainer/TrainerViewDrawing.*`
- Test: `tests/gui/test_season1_trainer.cpp` (new), `test_chaos_family_pixels.cpp`, `test_chaos_family_scenes.cpp`;
  delete `test_pet_trainer_drawing.cpp`

**Interfaces:**
- Produces: `GameGui::TrainerWindows` with `Kernel::TrainerLayout Show(const PetTrainer::TrainerSmallView&, …)` and
  `Show(const PetTrainer::TrainerBoxView&, …)`; models `trainer` and `trainerBox`. Zones of the first: `window`,
  `menu-button` (0 to 2), `recovery-button` (0 and 1), `close`, `close-help`. Of the second: `window`, `grid`, `mix`,
  `close`. A `menu-button` 2 the document does not name is an empty box (call 7).

- [ ] **Step 1: Write the failing tests**, Task 6's for each document, and: `TheThirdPlaceSpendsTheClick` (season1),
  `ASkinWithoutTheThirdPlaceHasNone` (`movida`), `TheCloseIsClickedOneColumnLeftOfItsArt`,
  `TheBoxsItemsStandInTheDocumentsCells`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write both documents, the binding and the wiring; delete the ported drawing.**
- [ ] **Step 4: Move `test_pet_trainer_drawing.cpp` and delete it:** `TheIdleModesDrawNothing` (no port called),
  `TheMenuDrawsItsTitleLinesAndLabels` (`TrainerSmallView`), `TheMenuCloseHelpIsOneColumnRightOfTheStep` (Task 14's test
  and `close` against `close-help`), `TheRecoveryQuotesEachPetWithItsRecordCloses` (the `rand()` count and `price`),
  `TheRecoveryWithZenShowsTheCost` (`priceLook`), `TheBoxWithoutAMixShowsTheEmptyName` and
  `TheBoxShowsTheMixOfTheLastStep` (`named`, `name`, `price`), `TheBoxButtonsShowTheirHelp` (the two helps).
- [ ] **Step 5: Run the five suites of Task 6.**
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's documents draw the pet trainer (shop Task 16)`.

---

### Task 17: The lanes together, the real client's captures and the docs

**Branch:** `claude/shop-t17-captures`, on `claude/shop-meet`: Task 7's head with Tasks 11 and 16 merged up, made by the
implementer of this task.

**Files:**
- Modify: `docs/adr/0036-rmlui.md` (the family's line with the pixel claim, the two-zone buttons, the shared corner's
  rule for family 8), the season1 README (the family's summary), `Client/tests/render_parity/test_frame_parity.cpp`

- [ ] **Step 1: Meet.** Generate `contracts.md`, recount `module-map.tsv` and `canvas-sites.tsv`, and run every suite
  and every gate. Add `TheShopFamilyMatchesAcrossBackends` to `test_frame_parity.cpp`: one full frame for each of the
  nine windows, with its grid's items and numbers.
- [ ] **Step 2: Copy the binaries** (main and its `.so`) of Task 1's head ("Antes") and of this head ("Después") to a
  scratch folder.
- [ ] **Step 3: Capture**, one at a time, with the world in black, on OpenGL and SDL GPU, at 1024 × 768 and 1920 × 1080,
  with the fake server's packets: the shop with and without repair, the vault locked and not, its keypad, window
  0x2000, the trade with a guild's mark, both personal shops, the chaos box with a mix, and the trainer's three modes.
  Each binary is captured against itself as the control. Every 2D pair differs by 0 pixels. The clock's pieces (the
  arrow and the pulses) are captured with the clock held, as the control is. A state the fake server cannot give is
  named in the PR, with the offscreen test that stands for it.
- [ ] **Step 4: `--stats`** on both backends, before and after, with the shop and the inventory open: the PR's body.
- [ ] **Step 5: The sheets** go to the controller for Emanuel (call 17).
- [ ] **Step 6: Commit.** `docs(client): the shop family in season1, captured (shop Task 17)`.

---

## Execution waves

One implementer and one reviewer for each task, each implementer in a worktree of its own.

| Wave | Tasks | From | Overlap and its cost |
| --- | --- | --- | --- |
| 1 | 1 | `claude/char-t3-shared` | alone: every other task uses its scenes |
| 2 | 2 ∥ 4 ∥ 8 ∥ 12 | Task 1's head | none: 2 is the product, the others are tests and data. The tests' CMake lists, a line each |
| 3 | 3 ∥ 5 ∥ 13 | 3 from 2's head; 5 and 13 from 4's and 12's, with 2 merged up | 5 and 13 merge 3 up before their PRs. `ModuleStates.h`, `RuntimeStates.h` and `SessionContexts.cpp`, a line each (3 and 13) |
| 4 | 6 ∥ 9 ∥ 14 | 5; 8 with 3 merged up; 13 | `NpcWindowState.h` and `NpcWindows.cpp`, a line each (5's and 14's): they meet in Task 17 |
| 5 | 7 ∥ 10 ∥ 15 | 6, 9, 14 | `Contracts.cpp`, `contracts.md`, `GameFrame.h`, `GameScene.cpp`, `GameStages.h` and the README, a section or a line each: they meet in Task 17 |
| 6 | 11 ∥ 16 | 10, 15 | the same files |
| 7 | 17 | the three lanes | alone: one capture at a time on the machine |

With two agents, lanes A and C go first (they share two one-line wirings) and lane B after them. With one, the tasks'
order is the stack's. The machine has 4 cores and other families build on it: two builds at a time is the limit, so
the reviewers of a wave read while its implementers build.

**Other families.** Family 2's tasks 4 to 9 and family 5 edit other functions of `Hud/GameUi.cpp`; Task 2 is the only
task here that touches it, so it merges their newest heads up before its PR. Family 7 edits
`PersonalShopWindow.cpp` and `ChaosMixState.h` in other lines. Family 8 starts after Task 2: it adds its layouts by the
rule of call 2.

**Sizing (lesson 9).** Task 2 is wide but mechanical: if its implementer runs short, the grid cells (its step 4) go to a
PR of their own before Task 5. If a documents task passes about 3 000 changed lines without data, its step 4 goes to a
follow-up PR on the same branch, with the deletion, before the next task merges it up.

## Self-review

- **Spec coverage.** Every piece of the roadmap's section 3 has a record, a view and a document: shop 4, 5, 6; vault 4,
  5, 7; window 0x2000 4, 5, 7; trade 8, 9, 10; personal shop 8, 9, 11; chaos box 12, 13, 15; trainer 12, 14, 16; keypad
  12, 13, 15; the grids' numbers 1, 3; their items, steps and drops 1, 2. The bundle list (`JewelBundleList.cpp`), which
  the roadmap names here, is family 7's (its call 8). The roadmap's behaviour list is in the scripts of Tasks 1, 4, 8
  and 12.
- **Steps.** No step leaves a decision open. The bodies the tests fix are not written out.
- **Names.** A layout's name is the same in Task 2, in its port and in its binding: `ShopLayout`, `VaultLayout`,
  `AgreementLayout`, `TradeLayout`, `PersonalShopLayout`, `ChaosBoxLayout`, `TrainerLayout`, `KeypadLayout`. The
  keypad's typed number is `stars` in the view and in the model.
- **Review focus.** Each of the six names a test and the task that adds it.
- **Not checked.** I built and ran nothing. The fake server's packets for the trainer and window 0x2000 were not tried;
  Task 1's `OpenByPacket` is the first to need them. Texts 462 to 469 (window 0x2000's) were not read, so its name
  `acuerdo.rml` comes from its box and its buttons.

## After this family

Family 8 (events and siege) adds `devilSquare` and `bloodCastle` to `NpcWindowLayouts` and takes `castleCraft` over.
Family 6 (tooltips) reads the grids' layouts for its anchors.
