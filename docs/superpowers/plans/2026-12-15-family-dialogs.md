# The game's dialogs, the panels' dialog and the /move window in season1 (interface step 6, family 7) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every dialog still drawn by ported code is drawn by season1 documents filled from one dialog model,
pixel-identical to today. That covers the 47 dialogs of 0x62db60, the panels' dialog (0x660830) and the /move window
(0x448fa0). The dialog's 3D item stands in its document's box, and the ported drawing is deleted.

**Architecture:** 0x62db60 becomes a fill. At the dialogs' point of the frame (stage "dialogs", 0x637696), with the
ported reads, writes and `rand()` in their order, it fills a plain `Ui::DialogView`: the dialog's kind, its frame,
its rows with their tops, its buttons with their boxes and states, the paged arrows, the EDIT, the timer and the list.
It hands the view to `Hud::ModuleStates::dialogs`, the dialogs' ports. The panels' dialog fills the same struct from
`Guild/GuildDrawing.cpp` at its point in the HUD's stage, through `Guild::GuildState::dialogPorts`. The /move window
fills a `Hud::MoveWindowView` at the overlays. `game/Gui`'s `DialogWindows` binds the three views to seven season1
documents on one model through `GameGui::DocumentLayers` (S2), and draws each one at its point by flushing the
sprites and the GUI. The steps keep their rectangles (call 4). Only the dialog's 3D item reads its box back from the
documents (S1, `Ui::OpenWindowZones`).

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of
work step 6, § Testing). The roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md` (family 7: "one
dialog model (kind, rows with their tops, buttons)", call 6; it comes after 4b, the guild). The shape and the shared
machinery's names come from the inventory, `2026-12-14-family-inventory.md` (S1 to S5, S8). The front end
(`2026-12-14-family-front-end.md`) adds `Ui::OpenWindowZones` and the art's sampling (`GuiServices::artSampling`).
The social plan (`2026-12-14-family-social.md`, on `claude/family-social-plan`) adds S6 (`mu-edit`, `Ui::EditView`),
the old controls' views (`Ui::OldControlViews`) and the templates `s1-boton` and `s1-barra-lista`. The lessons of
families 1, 9 and 4 (`/tmp/plan-reports/lessons.md`) are carried task by task. The copy (`7645886`,
`Client/assets/Spike/identical/dialog.rml` and `move.rml`, layers 28 and 56 of `RmlSpike.cpp`) is read for
technique, never merged. It recorded pieces in order. This plan binds a model instead.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **Family 7 takes lane B's slot and starts from a merge of the three lanes.** The stack branches from the front
   end's last branch (`claude/fe-t8-loading-documents`, after its final re-review). Task 1 merges three branches into
   it: the guild (4b, `claude/social-t6-guild-documents`, `e316e3e5`); the social lane's `claude/social-t7-old-views`
   at its reviewed head, which brings `Gesture::Held`, `ScenePress::frames` and the chat rooms' probe (lesson 2);
   and the inventory's last branch (`claude/inv-t5-potions`, `bc34dbc1`). The front end gives `OpenWindowZones`, the
   art's sampling, `mu-button` and the area units. 4b gives the panels' dialog's owner, its templates and S7. The
   inventory's branch touches `GameHud.cpp` and `GameInventoryHud.cpp`, the files of the /move window and of the
   dialog item.
   - A trial merge of `12c760b4` with `e316e3e5` conflicts in 17 files (§ Lanes and conflicts). Task 1 resolves them
     once, so no task of this family meets them.
2. **One dialog model, `Ui::DialogView`**, for the 47 dialogs of 0x62db60 and the panels' dialog. It holds:
   - the kind (a Spanish word) and its document (`DialogLayer`);
   - the frame's top and rows, which the game computes from the content;
   - the rows: each text the game draws, with its left or centre, its top, its font and its colour kind;
   - the buttons: the art, the state, the box and the label;
   - the paged box's two arrows, the EDIT (S6's `Ui::EditView`), the panels' timer, the jewel list, and whether the
     3D item is drawn.

   The /move window has its own view (`Hud::MoveWindowView`): its columns and rows come from the screen's design
   width and the font's step, not from a dialog's rows. The model lives in `game/Ui` (layer 8), so `Hud` and `Guild`
   (layer 9) both fill it.
3. **Seven documents, one per dialog group**, on one model:
   - `dialogo-menu.rml`: the Esc menu 0x6e (1 kind);
   - `dialogo-aviso.rml`: the 0xf0 frame of 213 × 64 at (213, 60). It holds the generic OKs (17), the fixed yes/no
     (0x77, 0x78, 0x7f), the number boxes (0x7d, 0x95) and the money box (0x73): 23 kinds;
   - `dialogo-caja.rml`: the boxes on 0xfc and 0xfb from y 60 with the buttons of 0x7d368b8 (0x8a, 0x8c with its
     arrows, 0x8d with its answers, and the event boxes 0x8b, 0x97 and 0x9b): 6 kinds;
   - `dialogo-pregunta.rml`: the yes/no warnings from y 100 or 210 (0x94, 0x96, 0x98, 0x99, 0x9a, 0xa3, 0xa8, 0xa9 and
     0xaa), the personal shop's box (0x91) and the confirm box (0x9c), with the 3D item's zone `objeto`: 11 kinds;
   - `dialogo-mezcla.rml`: the chaos box mode (0x8e) and the jewel mix (0xa1, 0xa2, 0xa4, 0xa5 and 0xa6) with the
     bundle list: 6 kinds;
   - `dialogo-paneles.rml`: the panels' dialog, with its buttons by flag (OK, Yes and No, Confirm and Cancel), its
     timer and its field;
   - `mover.rml`: the /move window.

   Only one of the first five is shown in a frame: the one of the open dialog (0x7d3a10c). The panels' dialog and
   the /move window are shown at their own points. A shared `dialogo.rcss` holds the art's frames and the kinds'
   colours, and a template `s1-marco-caja` holds the 0xfc, 0xfb and 0xfc frame that four documents draw. This
   replaces the overview's `dialogo.rml` and `mover.rml` pair: one document of 47 kinds would be one file Emanuel
   cannot read and one task no implementer finishes (lesson 9).
4. **The dialogs keep their click rectangles in the game; a skin restyles a dialog but does not move its buttons
   yet.** Most of the rectangles are state the openers write (0x7d368b8's buttons: `(1, 0x47, 0x8c, 0x46, 0x15)`,
   `(3, 0x78, 0x5a, …)`, 0x9a's y of 0x78). The drawing and the step test different edges on purpose:
   - the jewels are drawn at 235 + 90 · k and chosen from 245 + 80 · k (07 Q-C951);
   - the generic OK lights in [0x11c, 0x161] × [0x62, 0x76], and its step's box is (0x11c, 0x62, 0x46, 0x15);
   - the Esc menu's hover is (0x103, 0x17c), open, and its step [0x104, 0x17c).

   One zone cannot carry both edges, and the steps live in `Hud`, `ChaosMix` and `PersonalShop` across three
   lanes. So the fill computes each button's state with the drawing's own test, as today, and the steps do not
   change. Moving a dialog's button from the skin needs zones in each step: a later step, which step 5's guide names,
   as 4c's old windows. The one thing a skin moves is the dialog's 3D item (overview: "the dialog item placed from its
   box"). It stands in `dialogo-pregunta.rml`'s zone `objeto`, with the original's (245, 115, 40, 60) until the first
   draw after each opening (`Ui::OpenWindowZones`, lesson 7).
5. **The writes made while drawing stay, in order, in the fills:**
   - the paged arrows spend the click (Q-C553);
   - the confirm box sets 0x7d3a10c back to 0x9c;
   - the EDITs of the money, number, shop and panels' boxes are set up every frame, with the focus and the draw
     counter (S6's `ViewOfTheEdit`);
   - every text's measure goes to 0x77f31b8 and 0x77f31bc (`hud.arrowsTextWidth` and `Height`), and the closing
     `hud.dcFont` and `hud.textColors` leave the dialogs;
   - the panels' dialog places its buttons (`PlaceThePanelDialog`), labels them and writes `elapsedSeconds`;
   - the bundle list keeps its frame for its step (0x46ebe0);
   - the /move window opens and closes the own record once per destination (3848 `rand()` each close, Q-C183);
   - the `sprintf` buffers that would overflow still stop the fill (`Fits`).
6. **Colours are kinds where the game chooses one, and data where it is a leftover.**
   - Rows: `normal` (white), `rojo` (427 and 428, the warnings' first row), `amarillo` (0xa9 and the answers),
     `respuesta-encima`, `naranja` (the bold warning rows, (1; 0.7; 0)), `alerta` ((1; 0.1; 0.1)), `celeste`
     ((0.9; 0.9; 1)), `titulo` (the mix title), `columna` and `titulo-mover` (/move), `permitido`, `denegado` and
     `falta` (a destination's three).
   - Buttons: `normal`, `encima`, `apretado`, `gris`, `elegido` and `no-elegido`.
   - Arrows: `tope`, `normal`, `encima` and `apretada`.
   - The colour and font a text inherits from the last one drawn go as data: the jewels' font and colour that "do
     not come back" (Q-C950), the 0xa4 notes in "the font the last jewel left", and the 0x9a yes "whose colour stays".
     Such a row's kind is `heredado`, with `font`, `color` and `background`. This is front end call 5's exception
     (Q-C83) and social T2-6's.
   - `contracts.md` lists the words.
7. **The EDITs are S6's `mu-edit`**, drawn from the game's field: the money box's [0x5763504] (filter 9, limit 8),
   the number boxes' [0x5763508] (limit 7), the shop box's and the panels' `dialogEdit`. Keys, focus, caret and bytes
   stay the game's.
8. **The jewel bundle list moves here, not in family 3.** `ChaosMix/JewelBundleList`'s drawing (0x4832e0) is
   called only from dialog 0xa4. It becomes rows of the dialog model, drawn with 4b's template `s1-barra-lista`
   (`lista-vieja.rml`) and with `Ui::FrameOfTheList` and `Ui::RowKindOf`. Lane A's family 3 plan must leave it out.
9. **The event boxes' text moves here, not in family 8.** 0x8b, 0x97 and 0x9b are boxes of 0x62db60 whose rows
   the event object writes (0x632a2b → 0x40bdd0, 0x40c440, 0x405220). `Events::DrawTheEventBoxText` becomes
   `Events::FillTheEventBoxRows`, which appends rows to the view in its order. Family 8 keeps the rest of
   `EventDrawing.cpp`.
10. **The in-game Esc menu is dialog 0x6e, not the front end's `menu.rml`.** Its five rows (381, 382, 383, 385 and
    384) keep their steps; the options row keeps opening the options panel (`0x93` never opens). The "remaining
    rows" the roadmap names are these four others, moved in Task 5.
11. **Ports live with the module that fills** (overview call 8). `Ui::DialogPorts` sits in `Hud::ModuleStates::
    dialogs` for the game's dialogs, `Hud::MovePorts` in `Hud::ModuleStates::move`, and a second `Ui::DialogPorts`
    in `Guild::GuildState::dialogPorts` for the panels' dialog. 4b's `GuildPorts` and its `Positions` layer
    (`gremio-cargos.rml`, the hook) do not change.
12. **Not documents here:**
    - 0x93, the old options, never opens;
    - 0xa7, the war's outcome, is stepped here but drawn by the event time stage (`Guild/GuildDrawing`'s verdict);
    - 0x71 and 0x76 are cut in the step;
    - an id with no drawing still stops with `CutTheDialog`'s error, from the fill;
    - the quest window's answers are family 2's (`ShowTheQuestDialog` writes the same rows; the quest window draws
      them).
13. **Twelve tasks instead of the overview's two PRs** (lesson 9): one merge, two recordings, four pairs of views and
    documents by group, and one task that moves the tests onto data and deletes the ported drawing. The views tasks
    make no visible change. Each documents task switches its group to documents and runs the pixel tests over every
    recorded state of its group.
14. **The characterization goldens keep their `sent`, `rand` and `state` columns.** Their `draw` column changes only
    with `/tmp/prove-golden.py`'s proof, in the documents tasks (inventory call 10).
15. **Pictures before Task 4** (overview § Pictures). The controller makes one dark 1920 × 1080 PNG with Spanish
    labels: «Menú (Esc)», «Avisos», «Preguntas (sí / no)», «Cantidad y dinero», «Cajas de mensajes», «Caja con
    páginas», «Respuestas del NPC», «Advertencias», «Tienda personal: título y precio», «Confirmar», «Mezcla de
    joyas», «Diálogo de los paneles», «Mover (/move)» and «Objeto del diálogo: sigue en 3D, la piel dice dónde va».
    It carries one line: «Se ve igual; después se puede cambiar desde la piel. Los botones de los diálogos siguen
    donde están hoy.». After Tasks 5, 7, 9 and 11 he gets the «Antes», «Después» and «Diferencia» sheets.

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window". "What the server sees does not change: packets,
  their bytes and their timing."
- "The model is filled at the point of the frame where the window is drawn today." The dialogs' fill runs at stage
  "dialogs" (0x637696), the panels' dialog's at the end of the HUD's windows (0x6579e0), the /move window's at the
  overlays (0x5b0550) and the dialog item at stage "dialog item" (0x6376dc), each keeping call 5's writes in order.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
  Typed text in test states is UTF-8 (lesson 4).
- The 3D item stays 3D: `Items::DrawUiItem`'s pass, its `rand()` and its far plane; only its box comes from the zone.
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations (`Kernel` 7, `Ui` 8, `Hud`, `Guild`,
  `ChaosMix` and `Events` 9, `Gui` 10, `Scenes` 11).
- "The intent runs at the point of the game's step where the click fires today, so packets and their order are the
  same." Every document of this plan takes no input (`pointer-events: none` on its body).
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it."
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`) and its test fails when it differs.
  New kinds go in it (lesson 12).
- `straight:` art samples as the game's texture sets do (`Assets/TextureSets.h` through `GuiServices::artSampling`).
  `CursorSitDown.tga` (the paged arrows) is `LinearClamp`; the others of this family are `NearestClamp` (lesson 6).
- Pixel claim, word for word in ADR 0036 and each documents PR: "the art pixel for pixel offscreen, 0 px on OpenGL
  and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts vertex by vertex"
  (lesson 5).
- MuMain has no license: its behavior only, never its code or RCSS. Look up any RmlUi API the repository does not use
  yet with Context7. `data-for="row, i : rows"` names the index; a model variable's name shadows an iterator's, so no
  iterator is named after a field (checked for call 3).
- Gates (lesson 10): ctest has no gui, ui or scenes labels. Run per directory: `gui`, `ui`, `scenes`, `render_parity`,
  `protocol`, `characterization`, `app`. Then:
  - `python3 /tmp/gui-kit/werror-full<suffix>.py` on every changed `.cpp`;
  - `clang-tidy-18 -p <build dir> -quiet -checks='-*,misc-include-cleaner'` on every changed `.cpp` and `.h`, tests'
    headers too, with the test flags of `/tmp/gui-kit/agent-rules.md`;
  - `bash /tmp/gui-kit/checks.sh <worktree>` (functions of at most 60 lines);
  - `clang-format-18 -i`;
  - `git diff --cached | grep -c local-stub` prints 0.
- One PR per task, each based on the previous task's branch (`claude/dlg-t<N>-<topic>`); merges between them go up
  (`git merge --no-edit`), never rebase; commits end with the session's two trailer lines.

## Review Focus

1. **A dialog answered with each of its ways out**: each button, Enter and Esc, and the third button of 0xa8. The
   packet the answer sends appears one step after the press, and the waiting dialog (0x7d3a110) opens in its place.
   The same packets, sounds and `rand()` as today: each group's replay in Tasks 5, 7, 9 and 11, from Task 3's
   scripts (lesson 2).
2. **The paged box's arrow pressed and held** at its limit and in the middle. The click is spent by the draw (Q-C553),
   and the page moves only in the step. With the click held for N frames, the colour is `apretada` the first frame
   and `encima` after. Task 4's `TheArrowSpendsTheClickInTheFill` and Task 7's held-arrow stretch.
3. **A dialog opened by a packet in a frame with no draw before the next step**, and the dialog item's first frame:
   the item is at (245, 115, 40, 60) until the document's first draw after the opening. Task 7's
   `TheItemStandsInTheOriginalBoxUntilTheFirstDraw`.
4. **Accented and long texts**: a party inviter "Ñandú", a trade partner's 10-byte name, a Dialog.bmd row that
   spills into the next 0x26 bytes, a 0xa3 jewel text split by 0x632c90, and the Korean 0x90 line drawn as its
   bytes. Each reaches the screen in the same letters. Tasks 4 and 6's `TextsComeComposedInUtf8` and
   `ARowThatSpillsReadsOnAsToday`.
5. **The ported piece after each document** gets the `SpriteBatch` colour, blend, alpha test and texture the deleted
   code left: the options panel and the tooltips after the dialogs, the event time after the panels' dialog, the set
   label after /move. Each documents task's `TheNextPortedPieceGetsTheSameState`, probed from real scene frames
   (lesson 3).

## Lanes and conflicts

Family 7 runs in lane B's slot. Its code meets lane C's (the panels' dialog is the guild's code, the EDITs are the
chat's input) and lane A's (the dialog item, the overlays, the chaos box, the personal shop). Every conflict is
resolved by merging the lower branch up (`git merge --no-edit`), never by rebasing. A recording under
`Client/tests/data/` that a merge changes fails the merge: the data stays byte for byte.

| File | Shared with | Ours | Resolution |
| --- | --- | --- | --- |
| `Gui/Contracts.cpp`, `.h`, `assets/Interface/contracts.md` | A, B, C | the `dialogs` and `move` sections | keep both sections; generate `contracts.md` again with its test |
| `skins/season1/README.md`, `docs/adr/0036-rmlui.md` | A, B, C | the dialogs' rows | keep both, in family order |
| `docs/research/coverage/module-map.tsv`, `tools/architecture/canvas-sites.tsv` | A, B, C | new files and moved draw sites | recount with the tool; keep the newer address of a row both sides changed (fe T4 polish lost one) |
| `Scenes/GameFrame.h`, `GameScene.cpp`, `GameInterfacePass.cpp` | A, B, C | the "dialogs", "overlays" and "dialog item" stages; `GameSceneDialogs.cpp` (new) holds our wiring | one line each in the shared ones; the stage list keeps the original's order (old windows, duel request, dialogs, options panel, tooltips…) |
| `tests/support/GuiScenes.*`, `GuiParity.*`, tests' `CMakeLists.txt` | A, B, C | `DialogScenes.*` (new) | keep both lanes' gestures (`Type` and `Text`, `Held`); the recordings' readers stay as they are |
| `engine/Gui/Season1/MuText.*`, `GuiTextures.h`, `Gui/DocumentLayers.*` | B, C | none after Task 1 | Task 1 keeps both features: 4b's `columns=` and S7, the front end's area units and art sampling |
| `Ui/OldWindowDraw.cpp`, `Ui/OldControls.*`, `OldControlViews.*` | C (4c Task 8) | read only; Task 12 deletes `DrawTheOldButton` if no caller is left | whichever lane lands second deletes the last caller's copy |
| `Guild/GuildDrawing.*`, `GuildPanels.cpp`, `GuildState.h` | C (4b done; 4c and family 5 do not touch them) | `DrawThePanelDialog` becomes a fill; `dialogPorts` | ours |
| `Ui/ChatInput.*` | C (family 5 moves the chat input) | read only (the dialogs' EDITs) | family 5 merges ours up |
| `Hud/GameHud.cpp` (`DrawTheOverlays`), `Hud/ModuleStates.h` | A (bar, inventory, family 2), C (family 5's notices), family 6 (the F1 helps in `DrawTheOverlays`) | the /move call and the `dialogs` and `move` ports | keep both members; the overlays keep their order |
| `Hud/GameInventoryHud.*` (`DrawTheDialogItem`) | A (families 1 to 3) | the item's box | ours: one function |
| `ChaosMix/JewelBundleList.*`, `ChaosMixState.h` | A (family 3) | the list's drawing becomes a fill (call 8) | ours; family 3's plan leaves it out |
| `Events/EventDrawing.*` | family 8 (no lane yet) | `FillTheEventBoxRows` (call 9) | ours; family 8 starts after |
| `Assets/TextureSets.h` and the art sampling's set list | A, B | the dialogs' art, if a set is missing | keep both lists' entries |

## Files

| Where | What |
| --- | --- |
| `game/Ui/DialogView.h` (new) | `DialogView`, its rows, buttons, arrows and list; `DialogLayer`; `DialogPorts` |
| `game/Hud/Dialogs/GameDialogFill.*` (new), `GameDialogDrawing.*` (the fill's callers; its drawing deleted in Task 12), `DialogViewDrawing.*` (new, deleted in Task 12) | the dialogs' fill by group, and the ported drawing from the view |
| `game/Hud/MoveWindowView.h` (new), `GameMoveWindow.*`, `GameHud.cpp`, `ModuleStates.h` | the /move window's view and ports |
| `game/Hud/GameInventoryHud.*` | the dialog item's box from the ports |
| `game/Guild/GuildDrawing.*`, `GuildPanels.cpp`, `GuildState.h` | the panels' dialog as a fill |
| `game/ChaosMix/JewelBundleList.*` | the bundle list as rows |
| `game/Events/EventDrawing.*` | the event boxes' rows |
| `game/Gui/DialogWindows.*` (new), `Contracts.cpp` | the binding, the places, the item's zone |
| `game/Scenes/GameSceneDialogs.cpp` (new), `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h` | opening the documents and the ports |
| `Client/assets/Interface/skins/season1/dialogo-*.rml`, `mover.rml`, `dialogo.rcss`, `marco-caja.rml` (new) | season1's documents and template |
| `Client/tests/support/DialogScenes.*` (new), `Client/tests/data/dialogs/` (new) | the states, the probe and the recordings |
| `Client/tests/scenes/test_dialog_views.cpp`, `test_dialog_scenes.cpp`, `Client/tests/gui/test_season1_dialogs.cpp`, `Client/tests/render_parity/test_dialog_pixels.cpp` (new) | the tests that outlive the ported drawing |

---

### Task 1: The lanes meet (`claude/dlg-t1-lanes`)

**Files:**
- Merge only: the 17 files of § Lanes and conflicts' trial merge (`contracts.md`, `README.md`, `module-map.tsv`,
  `GuiTextures.h`, `MuText.cpp`, `MuText.h`, `Gui/Contracts.h`, `Ui/OldWindowDraw.cpp`, `tests/gui/CMakeLists.txt`,
  `test_gui_render_interface.cpp`, `test_options_panel.cpp`, `test_season1_options.cpp`,
  `tests/render_parity/CMakeLists.txt`, `test_frame_parity.cpp`, `tests/support/GuiScenes.h`, `canvas-sites.tsv`,
  `docs/adr/0036-rmlui.md`), and whatever the other two merges add.

**Interfaces:**
- Consumes: the three lanes' heads named in call 1.
- Produces: one tree with S1 to S8, `OpenWindowZones`, `GuiServices::artSampling`, `mu-button`, `mu-edit` with
  `measure-font`, `EditView::dcFont`, 4b's templates and `OldControlViews`, `Gesture::Held`, `ScenePress::frames`,
  `GuiScene::EnableTheChatRooms` and `TakeTheChatRoomBytes`. Every lane's tests pass on it unchanged.

- [ ] **Step 1: Branch and merge.** Create `claude/dlg-t1-lanes` from `claude/fe-t8-loading-documents` and merge
  `claude/social-t6-guild-documents`, then `claude/social-t7-old-views`, then `claude/inv-t5-potions`, one merge
  commit each.
- [ ] **Step 2: Resolve by the rules.**
  - Engine files keep both features. `MuText` keeps 4b's `columns=` and the front end's area pixels and
    `measure-font`. `GuiTextures` keeps S7's `game:<slot>` and the sampling.
  - `contracts.md` is generated again, and `module-map.tsv` and `canvas-sites.tsv` recounted.
  - `GuiScenes.h` keeps both gestures.
  - No file under `Client/tests/data/` differs from either parent (`git diff <parent> -- Client/tests/data` is
    empty for each).
- [ ] **Step 3: Run the full gate** in your own build dir: the seven test directories, `check_layers.py`, werror-full
  and include-cleaner on every conflicted `.cpp` and `.h`, `checks.sh`. Expected: every suite passes with each
  lane's counts added (front end final: gui 650, ui 754, scenes 6574; social Task 7; inventory Task 5).
- [ ] **Step 4: Commit** the resolutions inside the merges. Write the conflict list and each ruling in the PR body.
  The PR body says it carries the guild's and the inventory's stacks until they merge.

### Task 2: Record the dialogs' quads before anything changes (`claude/dlg-t2-record`)

**Files:**
- Create: `Client/tests/support/DialogScenes.h`, `.cpp`; modify `Client/tests/support/CMakeLists.txt`
- Create: `Client/tests/data/dialogs/quads.txt`, `handoff.txt`, `after.txt`, `items.txt`
- Create: `Client/tests/scenes/test_dialog_scenes.cpp` (its recorded-quads half); modify
  `Client/tests/scenes/CMakeLists.txt`

**Interfaces:**
- Consumes: S3 (`RecordedCase`, `WriteRecordedCases`, `HandOffOf`, `RecordingGuiData`), S4 (`GuiScene`, `FrameLine`).
- Produces, in `Client::Tests`:
  - `struct DialogState { std::string name; std::function<void(GuiScene&)> open; };` and
    `std::span<const DialogState> DialogStates();`: each state opened with the game's own openers
    (`OpenMessageBox`, `OpenTextDialog`, `OpenTheMoneyTextDialog`, `OpenTheChaosCastleDialog`,
    `OpenTheAnswersDialog`, `PushDialog`, `PopUpThePanelDialog`, M for /move) and the state they read
    (`TradeState::warningKind`, the dialog item, the event object, the jewel mix's state, the typed fields).
  - `std::string DialogProbe(const GuiScene&)`: 0x7d3a10c and 0x7d3a110, the buttons' states, the page,
    `0x6c932e`, the panels' dialog's handle and `elapsedSeconds`, the EDITs' lengths and focus, `overlayMode`, the
    measure in 0x77f31b8, and `hud.dcFont` and `textColors` after the stage.

- [ ] **Step 1: Write the states.** For each state, at 1024 × 768 and 1920 × 1080, record: the quads of its stage
  (dialogs, the HUD's panels' dialog, overlays, dialog item); the batch's hand-off after the stage; the next ported
  piece's first quad and state (`after.txt`); the `rand()` and DC counters; and the 3D item's box (`items.txt`).
  Start every state from a real frame's hand-off, not from the harness's leftover (lesson 3).
  - Menu: closed; each of the five rows hovered.
  - Notices: each of the 17 generic OKs, OK hovered and not; 0x90's Korean bytes; 0x77 with "Ñandú" inviting,
    0x78 with a 10-byte partner in the big bold font, and 0x7f with and without the war type, yes and no hovered;
    0x7d and 0x95 empty, typed "1234567" with the caret on and off, a held arrow lighting the caret (as
    `AHeldArrowLightsTheDialogCaretAtOnce`); 0x73 with 0x78abacc at 0, 1 and 2, typed "500000" (UTF-8, lesson 4).
  - Boxes: 0x8a with 1 to 7 rows, a row that spills into the next; 0x8c on its first, a middle and its last page,
    each arrow hovered and pressed; 0x8d with 0, 3 and 10 answers, one hovered, an empty answer, and the 4 to 9
    frame rows; 0x8b, 0x97 and 0x9b with each event object (Devil Square, Blood Castle, Chaos Castle) and without one.
  - Questions: each warning id with `warningKind` 0 to 6 where it moves the rows, the mix title for each kind of
    0x7d2dc98, 0x9a with and without the item, 0xa8's three buttons, 0xa9's rows, 0xaa's box rows, buttons in
    states 1 to 4; 0x91 in title and price modes, typed and hovered; 0x9c with one button, two, none, 1 and 5 rows.
    The dialog item for 0x94, 0x96, 0x98, 0x99 and 0xa8 with `warningKind` 1 and 5.
  - Mix: 0x8e with each button hovered; 0xa1, 0xa2 with each jewel chosen and each bundle hovered; 0xa4 without a
    jewel, with one and 0, 3 and 12 bundles scrolled, the OK grey without a choice; 0xa5; 0xa6 combining and
    splitting.
  - Panels' dialog: OK, Yes/No, Confirm/Cancel, each hovered and pressed; 10 lines; the field typed "Maná"; the
    timer at 0, 2.5 and 5 s; placed at the top (+0xa24).
  - /move: 640, 800, 1024 and 1280 design widths; a hovered allowed row, a hovered denied row, the close row; a
    Magic Gladiator's 2/3 levels; zen short; PK 6.
- [ ] **Step 2: Record** with the code at Task 1's head and `MU_RECORD_GUI_DATA=1`. Any later re-recording runs on a
  scratch worktree whose `Client/src` is Task 1's, and the PR says so (lesson 1).
- [ ] **Step 3: Write `TheRecordedDialogQuadsAreTodays`**, which replays every state against today's code and
  passes. A recording run fails (S3).
- [ ] **Step 4: Run `test_dialog_scenes` and the `scenes` suite.** All pass.
- [ ] **Step 5: Checks and commit** (tests only). `test(client): record the dialogs' quads before they move (dialogs
  Task 2)`.

### Task 3: Record the dialogs' behaviour (`claude/dlg-t3-presses`)

**Files:**
- Modify: `Client/tests/support/DialogScenes.*` (the scripts' helpers)
- Create: `Client/tests/data/dialogs/presses-menu-avisos.txt`, `presses-cajas.txt`, `presses-preguntas.txt`,
  `presses-mezcla.txt`, `presses-paneles-mover.txt`
- Modify: `Client/tests/scenes/test_dialog_scenes.cpp` (its replay half)

**Interfaces:**
- Consumes: Task 2's states and probe; S4's `ScenePress`, `ReplayAgainst`, `Gesture::Held`, `Gesture::Text`;
  `GuiScene::EnableTheChatRooms` and `TakeTheChatRoomBytes`.
- Produces: one script per group, replayed by `TheDialogPressesReplay` (parametrized by file).

- [ ] **Step 1: Write the scripts.** Each dialog is opened from state or by the packet that opens it (the fake
  server's 50, E5, 61, AC, F3 40, the trade and party requests), answered with each button, then with Enter and
  with Esc, never only closed. Each answer is followed by one idle step, for the packet sent one step after
  (lesson 2). Each button and arrow gets a press one pixel inside and one outside each edge, at 1.6 and 2.25 pixels
  a unit.
  - Menu: each row (the logout's C3 F1 02 with its `rand()`, the server and character choices, the options panel
    opening and closing, the close).
  - Notices: each generic OK with the button and with Enter; the four that quit the game (WM_DESTROY recorded, not
    run); 0x77 yes (C1 05 41 in C3) and no; 0x78 yes (C1 04 37) and no; 0x7f yes and no (C1 04 61); 0x7d typed
    and yes (the leave); 0x95 typed and yes (the warehouse's confirmation with XOR32 and C3); 0x73 typed and Enter,
    over 100000000 (0x75 opens), with and without the trade (C1 08 3A).
  - Boxes: 0x8a OK and Enter; 0x8c each arrow pressed, held for 20 frames at each limit; 0x8d each answer clicked;
    an event box closed.
  - Questions: each warning yes and no with 0x6c932e after; 0x96 yes opening 0xa8; 0xa8 each of three; 0x9a yes
    with the item (AF 01) and without; 0xa9 yes (the bless); 0xaa yes (D0 00); 0x91 typed, OK and cancel; 0x9c each
    button.
  - Mix: 0x8e each button; 0xa1, 0xa2 (each jewel and bundle), 0xa4 (the list's rows clicked, a double click, the
    arrows held for 20 frames, the wheel, OK and cancel), 0xa6's OK.
  - Panels' dialog: each button set answered, Enter and Esc by flag, the timer running out, the field typed and
    Enter. The chat rooms' bytes are probed too.
  - /move: M opens it; a click on an allowed row (text 260's chat line), on a denied row, on the close row, and
    outside.
- [ ] **Step 2: Record** with the code at Task 1's head, as Task 2.
- [ ] **Step 3: Write `TheDialogPressesReplay`**, and check that every behaviour in Review Focus 1 and 2 has a line.
  It passes against today's code.
- [ ] **Step 4: Run `test_dialog_scenes`, the `scenes` and `protocol` suites.** All pass.
- [ ] **Step 5: Checks and commit** (tests only). `test(client): record the dialogs' presses before they move
  (dialogs Task 3)`.

### Task 4: The dialog model; the menu and the notices fill it (`claude/dlg-t4-notice-views`, no visible change)

**Files:**
- Create: `Client/src/game/Ui/DialogView.h`
- Create: `Client/src/game/Hud/Dialogs/GameDialogFill.h`, `.cpp`, `DialogViewDrawing.h`, `.cpp`; modify
  `GameDialogDrawing.cpp`, `.h`, `Client/src/game/Hud/ModuleStates.h`
- Test: `Client/tests/scenes/test_dialog_views.cpp` (new); `test_dialog_scenes.cpp` and
  `test_game_dialog_drawing.cpp` unchanged and green

**Interfaces:**
- Consumes: S6's `Ui::EditView` and `ViewOfTheEdit`; Task 2's states.
- Produces:

```cpp
namespace Client::Ui
{
// dialogo-menu, dialogo-aviso, dialogo-caja, dialogo-pregunta, dialogo-mezcla, dialogo-paneles.
enum class DialogLayer : std::uint8_t { Menu, Notice, Box, Question, Mix, Panels };

struct DialogRow                // one text the game draws, in its order
{
    std::string text;           // UTF-8
    std::int32_t x = 0;         // its left, or its centre with `centered` (0x623690)
    std::int32_t y = 0;         // its top, as the game computes it
    bool centered = false;
    std::string font;           // "normal", "bold" or "bigbold"
    std::string kind;           // call 6; "heredado" takes the three below
    Render::PackedColor color{};
    Render::PackedColor background{};
};

struct DialogButtonView
{
    std::string art;            // "caja" (0xf0 + state), "aceptar" (ok/ok2), "cancelar", "menu", "mezcla",
                                // "suerte" (0x646), "viejo" (an OldButton)
    std::string state;          // call 6
    float x = 0, y = 0, width = 0, height = 0; // exact, as drawn
    std::string label;          // UTF-8, empty without one
    DialogRow labelRow;         // its place and kind when drawn
};

struct DialogArrow { bool shown = false; std::string state; }; // 0x8c's left and right

struct DialogView
{
    bool open = false;
    std::int32_t id = 0;
    DialogLayer layer = DialogLayer::Notice;
    std::string kind;           // "menu", "aceptar", "si-no", "numero", "dinero", "mensaje", "paginas",
                                // "respuestas", "evento", "advertencia", "suerte", "tienda", "confirmar",
                                // "modo-mezcla", "joyas-menu", "joyas-eleccion", "joyas-separar", "joyas-espera",
                                // "joyas-resultado", "paneles"
    std::int32_t frameTop = 0;  // the computed frames: 0x8d's rows, 0x9c's height, the panels' box
    std::int32_t frameRows = 0;
    std::int32_t frameHeight = 0;
    std::vector<DialogRow> rows;
    std::vector<DialogButtonView> buttons;
    std::array<DialogArrow, 2> arrows{};
    bool fieldShown = false; EditView field; float fieldX = 0, fieldY = 0, fieldWidth = 0;
    bool timerShown = false; float timerWidth = 0, timerDu = 0;
    bool listShown = false; OldListFrame list; std::vector<DialogRow> listRows;
    bool itemShown = false;     // 0x633110 draws the dialog item this frame
};

struct DialogItemBox { float x = 245.0f, y = 115.0f, width = 40.0f, height = 60.0f; };

struct DialogPorts
{
    std::function<void(const DialogView& view)> show;              // at the dialog's point
    std::function<std::optional<DialogItemBox>()> itemBox;         // the zone `objeto`, as last laid out
};
} // namespace Client::Ui
```

  - `Hud::ModuleStates` gains `const Ui::DialogPorts* dialogs = nullptr;`.
  - `[[nodiscard]] Core::Expected<Ui::DialogView, std::string> Hud::Dialogs::FillTheGameDialogs(Ui::GameHudContext&,
    const ModuleStates&);` runs 0x62db60's reads and writes in order (call 5) and returns the view; with no dialog,
    `open` is false. `DrawTheGameDialogs` keeps its signature: it fills, calls `states.dialogs->show` when set, and
    otherwise draws from the view with `DrawTheDialogView` (`DialogViewDrawing.cpp`, deleted in Task 12).
  - This task fills the Menu and Notice groups. The other groups keep their ported path inside
    `DrawTheGameDialogs` until Tasks 6 and 8.

- [ ] **Step 1: Write the failing tests** in `test_dialog_views.cpp`:
  - `TheSplitDrawsTheSameNotices`: for each Menu and Notice state of `quads.txt`, both sizes, the quads of
    `DrawTheDialogView(FillTheGameDialogs(…))` equal the recorded ones, with the same `rand()` and DC counts.
  - `TheFillLeavesWhatTheDrawLeft`: `hud.dcFont`, `textColors`, `arrowsTextWidth` and `Height`, the EDIT's draw
    counter and focus equal `handoff.txt`'s.
  - `TheMenuRowsLightWithTheDrawingsEdges`: x 0x103 and 0x17c are not `encima`, 0x104 and 0x17b are.
  - `TextsComeComposedInUtf8`: "Ñandú" in 0x77 and the 0x90 Korean bytes (decoded as the game decodes them).
  - `ATooLongSprintfStillStops`: 0x77 with a name past the buffer fails with `Fits`'s message.
  - `NoViewHoldsAPasswordOrAKey`: the number box's field shows its digits only in `field`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** `DialogView.h`, `FillTheGameDialogs` for the two groups, and `DrawTheDialogView`, by
  moving `DrawTheEscapeMenu`, `DrawTheGenericBox`, `DrawTheYesNoBox`, `DrawTheNumberBox`, `DrawTheMoneyBox` and their
  texts into fills, each function under 60 lines.
- [ ] **Step 4: Run `test_dialog_views`, `test_dialog_scenes`, `test_game_dialog_drawing` and the `scenes`
  suite.** All pass; quads, presses and goldens unchanged.
- [ ] **Step 5: Checks and commit.** `refactor(client): the Esc menu and the notices fill a dialog view (dialogs
  Task 4)`.

### Task 5: The menu and the notices in season1 (`claude/dlg-t5-notice-documents`)

**Files:**
- Create: `Client/src/game/Gui/DialogWindows.h`, `.cpp`; modify `Contracts.cpp`
- Create: `Client/src/game/Scenes/GameSceneDialogs.cpp`; modify `GameScene.cpp`, `GameInterfacePass.cpp`,
  `GameFrame.h`
- Create: `Client/assets/Interface/skins/season1/dialogo-menu.rml`, `dialogo-aviso.rml`, `dialogo.rcss`; modify
  `README.md`, `Client/assets/Interface/contracts.md`
- Test: `Client/tests/gui/test_season1_dialogs.cpp`, `Client/tests/render_parity/test_dialog_pixels.cpp` (new);
  `test_dialog_scenes.cpp`, `test_skin_files.cpp`, `test_frame_parity.cpp` (a frame with a notice)

**Interfaces:**
- Consumes: Task 4's view and ports; S2's `DocumentLayers`; S1's `ZoneBox`; `mu-img`, `mu-text` with
  `align="center"`, `mu-edit`.
- Produces:

```cpp
namespace Client::GameGui
{
class GAME_API DialogWindows
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<DialogWindows>, std::string> Open(Gui::GuiHost& host);
    // The open dialog's document shown with `view` and drawn, the others hidden.
    void ShowTheDialog(const Ui::DialogView& view);
    void ShowThePanelsDialog(const Ui::DialogView& view);
    void ShowTheMoveWindow(const Hud::MoveWindowView& view);
    void Draw(Ui::DialogLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    void DrawTheMoveWindow(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    [[nodiscard]] std::optional<Ui::DialogItemBox> ItemBox() const; // zone `objeto`, OpenWindowZones' rule
    // The ports the scene hands to Hud::ModuleStates::dialogs, GuildState::dialogPorts and ModuleStates::move.
    [[nodiscard]] const Ui::DialogPorts& DialogsPort() const;
    [[nodiscard]] const Ui::DialogPorts& PanelsPort() const;
    [[nodiscard]] const Hud::MovePorts& MovePort() const;
};
} // namespace Client::GameGui
```

  - The model `dialogs` has the fields `dialog.*`, `panels.*` and `move.*` (`ViewFields`' `Each…Field` per view).
    Rows and buttons bind as records (`RecordsOf`), exact floats through `BindExact`.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_dialogs.cpp`:
    - `TheNoticeDocumentsDrawTheRecordedTexts`: for each Menu and Notice state, the texts vertex by vertex
      (`ExpectTheSameVerticesAsTheRecordedTexts`).
    - `OnlyTheOpenDialogsDocumentIsShown`: with 0x77 open, `dialogo-menu.rml` draws nothing.
    - `TheKindsColourAsTheGameDid`: each row kind of the group in `dialogo.rcss` gives the recorded colour.
    - `AMissingDocumentFallsBackToSeason1` with a test skin lacking `dialogo-aviso.rml`.
  - `test_dialog_pixels.cpp`: `TheNoticesArePixelIdentical`, parametrized over every Menu and Notice state ×
    {1024 × 768, 1920 × 1080} × {OpenGL, SDL GPU on lavapipe}: 0 px. Break `dialogo-aviso.rml` once (move the OK
    by one dp) and show the test red in the PR (lesson 5).
  - `test_dialog_scenes.cpp`:
    - `TheNoticesPressesReplayOnDocuments`: `presses-menu-avisos.txt` against the scene with the host.
    - `TheNextPortedPieceGetsTheSameState`: from real frames, the options panel and the tooltips after the dialogs.
    - `TheDialogsFollowTheInterfaceSize`: the pixel state at 150 % and after a resize to 1600 × 900.
  - `test_frame_parity.cpp`: a frame with 0x78 open matches across backends.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** `DialogWindows`, the scene wiring (the "dialogs" stage flushes the sprites, shows,
  draws and flushes the GUI, only when the dialog's layer is Menu or Notice), the two documents and `dialogo.rcss`.
  The documents carry the fixed places (the frame at (213, 60), the OK at (284, 98), the menu's rows every 30). The
  rows, the EDIT and the buttons' states come from the view. Every `src` is in the art sampling list (lesson 6).
  `contracts.md` gains the `dialogs` section with call 6's words.
- [ ] **Step 4: Run the seven test directories, `check_layers.py` and the goldens.** Any `draw`-column change has
  `/tmp/prove-golden.py`'s proof in the PR.
- [ ] **Step 5: Checks and commit.** `feat(client): season1 draws the Esc menu and the notices (dialogs Task 5)`.
- [ ] **Step 6: Captures** (the capture agent, lesson 11): the Esc menu, a generic OK, the trade and party requests
  through the fake server, and 0x73 from the warehouse, as «Antes», «Después» and a control, on OpenGL and SDL GPU
  at both sizes. Copy the binaries to a scratch folder first.

### Task 6: The boxes and the questions fill the view; the event rows (`claude/dlg-t6-box-views`, no visible change)

**Files:**
- Modify: `Client/src/game/Hud/Dialogs/GameDialogFill.*`, `DialogViewDrawing.*`, `GameDialogDrawing.cpp`
- Modify: `Client/src/game/Events/EventDrawing.h`, `.cpp` (`FillTheEventBoxRows`)
- Modify: `Client/src/game/Hud/GameInventoryHud.h`, `.cpp` (`DrawTheDialogItem` takes its box from
  `states.dialogs->itemBox`, or the original's)
- Test: `test_dialog_views.cpp`; `test_event_drawing.cpp` (its box-text cases move onto rows),
  `test_game_inventory_hud.cpp` unchanged and green

**Interfaces:**
- Consumes: Task 4's model.
- Produces:
  - `[[nodiscard]] GAME_API Core::Expected<void, std::string> Events::FillTheEventBoxRows(Ui::GameHudContext&, const
    EventMapObject&, std::vector<Ui::DialogRow>& rows);` (call 9).
  - The Box and Question groups in `FillTheGameDialogs`: `DialogTextTop`'s rows, 0x8d's answers with their kinds,
    0x8c's arrows (the click spent in the fill), the warnings' x and y by `warningKind`, the mix title first, 0x9a's
    yes, 0xa8's three buttons, the shop's EDIT and the confirm box's rows and height. Each fill sets `itemShown` as
    `DialogItemOf` decides.
  - `Hud::DrawTheDialogItem(Ui::GameHudContext&, const Items::ItemsState&, float farPlane, const Ui::DialogPorts*
    ports)`.

- [ ] **Step 1: Write the failing tests:**
  - `TheSplitDrawsTheSameBoxesAndQuestions` (as Task 4's, over these groups' states);
  - `TheArrowSpendsTheClickInTheFill`: a pressed arrow in a middle page leaves `pendingClick` false and the page
    unchanged until the step;
  - `TheAnswersBoxGrowsFromFourToNineRows`;
  - `ARowThatSpillsReadsOnAsToday`;
  - `TheEventRowsAreTheEventObjects` (three events, and none);
  - `TheItemShowsForTheDialogsThatDrawIt` (`DialogItemOf`'s table);
  - `TheItemBoxIsTheOriginalsWithoutPorts`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the fills, by moving `DrawTheBox`, `DrawTheBoxText`, `DrawTheWarningBox`,
  `DrawTheWarningRows`, `DrawTheBlessRows`, `DrawTheShopBox`, `DrawTheConfirmBox` and the event box text.
- [ ] **Step 4: Run** `test_dialog_views`, `test_dialog_scenes`, `test_event_drawing`, `test_game_inventory_hud`,
  `test_game_dialog_drawing` and the `scenes` suite. All pass, with the data unchanged.
- [ ] **Step 5: Checks and commit.** `refactor(client): the boxes and the questions fill the dialog view (dialogs
  Task 6)`.

### Task 7: The boxes and the questions in season1; the item from its zone (`claude/dlg-t7-box-documents`)

**Files:**
- Create: `Client/assets/Interface/skins/season1/dialogo-caja.rml`, `dialogo-pregunta.rml`, `marco-caja.rml`
  (the template `s1-marco-caja`); modify `dialogo.rcss`, `README.md`, `contracts.md`
- Modify: `Client/src/game/Gui/DialogWindows.*`, `Client/src/game/Scenes/GameSceneDialogs.cpp`,
  `GameInterfacePass.cpp` (the "dialog item" stage passes the ports)
- Test: `test_season1_dialogs.cpp`, `test_dialog_pixels.cpp`, `test_dialog_scenes.cpp`

**Interfaces:**
- Consumes: Task 6's fills; `Ui::OpenWindowZones` (`Opened()` when 0x7d3a10c changes to a Question dialog,
  `Drawn()` at its document's draw).
- Produces: `DialogWindows::ItemBox()` from `dialogo-pregunta.rml`'s zone `objeto`.

- [ ] **Step 1: Write the failing tests:**
  - `TheBoxesAndQuestionsArePixelIdentical`: every Box and Question state, both sizes, both backends; red once;
  - `TheBoxesAndQuestionsDrawTheRecordedTexts`;
  - `TheArrowsSampleLinear`: the arrow's art is drawn with `LinearClamp`;
  - `TheItemStandsInTheOriginalBoxUntilTheFirstDraw`: 0x96 opened by a packet, then a step, then a frame: the box
    is (245, 115, 40, 60), then the zone's;
  - `AMovedItemZoneMovesTheThreeD`: a test skin moving `objeto` by (10, 5) moves `items.txt`'s box by the same;
  - `TheItemZoneIsTheOriginalsAtEveryPixel`: at both sizes, after a resize and at 150 %;
  - `TheBoxesAndQuestionsPressesReplayOnDocuments`: `presses-cajas.txt`, `presses-preguntas.txt`, with the held
    arrows;
  - `TheNextPortedPieceGetsTheSameState`;
  - `test_frame_parity.cpp`: a frame with 0x8d open and one with 0x96 and its item match across backends.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the two documents, the template, the zone and the item stage. The scene shows these
  layers at the "dialogs" stage like Task 5's.
- [ ] **Step 4: Run the seven test directories, `check_layers.py` and the goldens** (proof for any `draw` change).
- [ ] **Step 5: Checks and commit.** `feat(client): season1 draws the boxes and the questions (dialogs Task 7)`.
- [ ] **Step 6: Captures:** an NPC's answers, a paged box, a warning with its item (selling to a shop), 0xa8 with a
  fruit, and the personal shop's title box, as in Task 5.

### Task 8: The chaos box and the jewel mix fill the view (`claude/dlg-t8-mix-views`, no visible change)

**Files:**
- Modify: `Client/src/game/Hud/Dialogs/GameDialogFill.*`, `DialogViewDrawing.*`, `GameDialogDrawing.cpp`
- Modify: `Client/src/game/ChaosMix/JewelBundleList.h`, `.cpp` (`FillTheBundleList`)
- Test: `test_dialog_views.cpp`; `test_jewel_bundle_list.cpp` (if present) unchanged and green

**Interfaces:**
- Produces: `[[nodiscard]] GAME_API Core::Expected<void, std::string> ChaosMix::FillTheBundleList(Ui::GameHudContext&,
  JewelMixState&, std::int32_t x, std::int32_t y, Ui::DialogView& view);` (call 8). It sets `list` with
  `Ui::FrameOfTheList`, keeps 0x46ebe0's frame for the step, and gives up to 8 `listRows` with `RowKindOf`'s kinds.
  The Mix group in `FillTheGameDialogs`, with Q-C950's leftovers as `heredado` rows.

- [ ] **Step 1: Write the failing tests:**
  - `TheSplitDrawsTheSameMix`;
  - `TheChosenJewelLeavesItsFontToTheNext` (Q-C950);
  - `TheBundlesScrollAsToday` (12 bundles, first visible 4);
  - `TheBundleListKeepsItsFrameForTheStep`;
  - `TheResultTextStillStopsWhenLong`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement**, by moving `DrawTheMixModes`, `DrawTheJewel*` and `DrawTheHeadTitle` into fills.
- [ ] **Step 4: Run** `test_dialog_views`, `test_dialog_scenes`, `test_game_dialog_drawing` and the `scenes` suite.
- [ ] **Step 5: Checks and commit.** `refactor(client): the chaos box and the jewel mix fill the dialog view
  (dialogs Task 8)`.

### Task 9: The chaos box and the jewel mix in season1 (`claude/dlg-t9-mix-documents`)

**Files:**
- Create: `Client/assets/Interface/skins/season1/dialogo-mezcla.rml`; modify `dialogo.rcss`, `README.md`,
  `contracts.md`; modify `DialogWindows.*`, `GameSceneDialogs.cpp`
- Test: `test_season1_dialogs.cpp`, `test_dialog_pixels.cpp`, `test_dialog_scenes.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `TheMixIsPixelIdentical` over every Mix state (red once);
  - `TheMixDrawsTheRecordedTexts`;
  - `TheBundleListUsesTheOldListTemplate`: `s1-barra-lista` (`lista-vieja.rml`), no copy of its RCSS;
  - `TheMixPressesReplayOnDocuments` (`presses-mezcla.txt`, the held list arrows and the wheel);
  - `TheNextPortedPieceGetsTheSameState`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the document.
- [ ] **Step 4: Run the seven test directories and the goldens.**
- [ ] **Step 5: Checks and commit.** `feat(client): season1 draws the chaos box and the jewel mix (dialogs Task 9)`.
- [ ] **Step 6: Captures:** the chaos box's mode, the jewel menu, a choice, unmixing with a list.

### Task 10: The panels' dialog and the /move window fill views (`claude/dlg-t10-panels-move-views`, no visible change)

**Files:**
- Modify: `Client/src/game/Guild/GuildDrawing.h`, `.cpp` (`FillThePanelDialog`), `GuildPanels.cpp`, `GuildState.h`
  (`dialogPorts`)
- Create: `Client/src/game/Hud/MoveWindowView.h`; modify `GameMoveWindow.h`, `.cpp`, `GameHud.cpp`,
  `ModuleStates.h` (`move`)
- Modify: `DialogViewDrawing.*` (the panels' dialog and /move from their views)
- Test: `test_dialog_views.cpp`; `test_guild_drawing.cpp`, `test_castle_windows.cpp`, `test_guild_window.cpp`,
  `test_game_move_window.cpp` unchanged and green

**Interfaces:**
- Produces:

```cpp
namespace Client::Hud
{
struct MoveRow { std::string name, level, zen; std::string nameKind, levelKind, zenKind; bool highlighted = false; };
struct MoveWindowView
{
    bool open = false;
    std::int32_t width = 0, height = 0, rowHeight = 0;     // ColumnsOf and RowOf, as the game computes them
    std::int32_t nameX = 0, levelX = 0, zenX = 0, middle = 0, firstRowY = 0, closeTop = 0;
    std::string title, nameColumn, levelColumn, zenColumn, close;
    std::vector<MoveRow> rows;
};
struct MovePorts { std::function<void(const MoveWindowView& view)> show; };
} // namespace Client::Hud
```

  - `[[nodiscard]] Core::Expected<Ui::DialogView, std::string> Guild::FillThePanelDialog(Ui::GameHudContext&,
    Ui::PanelDialogState&, GuildState&);` (kind "paneles"; the hook still goes to `DrawTheGuildPositions`).
  - `[[nodiscard]] Core::Expected<MoveWindowView, std::string> Hud::FillTheMoveWindow(Ui::GameHudContext&, const
    Tables::TablesState&);`

- [ ] **Step 1: Write the failing tests:**
  - `TheSplitDrawsTheSamePanelsDialog` and `TheSplitDrawsTheSameMoveWindow`;
  - `ThePanelsDialogPlacesAndLabelsItsButtonsInTheFill`;
  - `TheTimerWritesItsSecondsInTheFill`;
  - `TheMoveRowsTakeTheOwnRecordsRandoms` (3848 per destination per close);
  - `TheMoveColumnsFollowTheDesignWidth` (640, 800, 1024, 1280).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the two fills. The button views use `Ui::ViewOfTheButton`, and the field uses
  `ViewOfTheEdit`.
- [ ] **Step 4: Run** the listed tests and the `scenes` and `ui` suites.
- [ ] **Step 5: Checks and commit.** `refactor(client): the panels' dialog and the /move window fill views (dialogs
  Task 10)`.

### Task 11: The panels' dialog and the /move window in season1 (`claude/dlg-t11-panels-move-documents`)

**Files:**
- Create: `Client/assets/Interface/skins/season1/dialogo-paneles.rml`, `mover.rml`; modify `dialogo.rcss`,
  `README.md`, `contracts.md`; modify `DialogWindows.*`, `GameSceneDialogs.cpp` (the panels' port is set on
  `GuildState::dialogPorts`; the /move port on `ModuleStates::move`)
- Test: `test_season1_dialogs.cpp`, `test_dialog_pixels.cpp`, `test_dialog_scenes.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `ThePanelsDialogAndMoveArePixelIdentical` (every state, red once);
  - `ThePanelsDialogUsesTheOldButtonTemplate` (`s1-boton`);
  - `TheMoveWindowStandsOnTheLeftCanvas`;
  - `ThePanelsAndMovePressesReplayOnDocuments` (`presses-paneles-mover.txt`, chat rooms included);
  - `TheNextPortedPieceGetsTheSameState`: the event time after the panels' dialog, the set label after /move.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the documents. The panels' dialog is drawn at the end of `PanelRegistry::
  DrawTheWindows`, by flushing around it, on the Hud canvas.
- [ ] **Step 4: Run the seven test directories and the goldens.**
- [ ] **Step 5: Checks and commit.** `feat(client): season1 draws the panels' dialog and the /move window (dialogs
  Task 11)`.
- [ ] **Step 6: Captures:** a guild join request (the 50), a castle question with its timer if the fake server
  opens one, the /move window at both sizes.

### Task 12: The tests onto data; the ported drawing deleted (`claude/dlg-t12-delete`)

**Files:**
- Delete: `Client/src/game/Hud/Dialogs/DialogViewDrawing.*`; the drawing left in `GameDialogDrawing.cpp` (it keeps
  only `DrawTheGameDialogs` as fill and show), `Guild/GuildDrawing.cpp`'s panels' quads, `GameMoveWindow.cpp`'s draw,
  `JewelBundleList`'s draw, `Events::DrawTheEventBoxText`, and `Ui::DrawTheOldButton` if no caller is left (§ Lanes)
- Modify: `docs/adr/0036-rmlui.md` (lesson 5's sentence), `Client/docs/research/coverage/module-map.tsv`,
  `canvas-sites.tsv`
- Test, per file (lesson 8). Every check the deleted quads held comes back as a view or scene assertion:
  - `test_game_dialog_drawing.cpp` (2160 lines, 46 tests) becomes `test_dialog_views.cpp` assertions. Kept:
    - the cut ids' errors (`TheOtherDialogsAreCut`);
    - `TheMixTitleCutsWhatTheOriginalCannotWrite`;
    - `TheJewelResultCutsALongText`;
    - the arrows' click (`ThePagedArrowsTakeTheClick`);
    - `AHeldArrowLightsTheDialogCaretAtOnce`;
    - `TheCursorChoiceMovesAndPaintsTheYesNoRows`, as rows' places and kinds;
    - the buttons' states 1 to 4;
    - `WithoutADialogItOnlyLeavesTheState`;
    - each test's colours as kinds.
  - `test_game_move_window.cpp`: its draw cases become `MoveWindowView` assertions (columns, kinds, highlight, the
    `rand()` count).
  - `test_guild_drawing.cpp`, `test_castle_windows.cpp`, `test_guild_window.cpp`, `GuildScenes.h`: the panels'
    dialog's quads become view assertions (lines, places, buttons, timer width, `elapsedSeconds`).
  - `test_event_drawing.cpp`: the box text cases become row assertions.
  - `test_game_inventory_hud.cpp`: the dialog item cases keep their 3D assertions with the box from the ports.
  - `test_game_hud.cpp`, `test_game_helps.cpp`, `test_game_item_help.cpp`: any quad count that included /move is
    rebaselined with the breakdown in the PR.

- [ ] **Step 1: Move the assertions**, one test file at a time, and run each.
- [ ] **Step 2: Delete the ported drawing**, and break each moved assertion once to see it fail.
- [ ] **Step 3: Run the seven test directories, `check_layers.py`, the goldens and the audit mode** (only RmlUi draws
  the dialogs).
- [ ] **Step 4: Checks and commit.** `refactor(client): the dialogs' tests stand on data; the ported drawing goes
  (dialogs Task 12)`.

## Execution

Subagent-driven, one reviewer per task. Waves, with overlap rulings as the other families had (the later task merges
the earlier task's fixes up):

| Wave | Tasks | Why they can overlap |
| --- | --- | --- |
| 1 | 1 | everything starts from it |
| 2 | 2, then 3 once Task 2's `DialogScenes` commit exists | both touch only tests; different data files |
| 3 | 4, then 10 from Task 4's first commit (`DialogView.h`, the `DialogViewDrawing` skeleton) | different files after that: `Guild` and `GameMoveWindow` against `GameDialogFill`; `ModuleStates.h` merged up |
| 4 | 5 ∥ 6 | 5 touches `Gui`, `Scenes` and the skin; 6 the fills |
| 5 | 7 ∥ 8 | as above |
| 6 | 9 ∥ 11 | different documents; `DialogWindows` merged up |
| 7 | 12 | last; it needs every group on documents |

At most three stacks open at once (overview); this family is one of them.
