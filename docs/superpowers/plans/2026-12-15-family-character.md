# The character, the pet and the quests in season1 (interface step 6, family 2, lane A) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The character window (0x5ee2e0 and its close button), the pet window with the raven's label (0x424160) and
the quest window with its button (0x41ca40) are drawn by season1 documents filled from views, pixel-identical to
today. Their clicks, their helps and the quest's asked items in 3D find their places in those documents, and the
ported drawing is deleted.

**Architecture:** Each window's module fills a plain view at its turn in `PanelRegistry::DrawTheWindows`, with the
ported reads, `rand()` and writes in their order, and hands it to its documents through a port. The documents' zones
come back as a layout (`Kernel::LayoutBox`, S5) that the module keeps in its state: the steps, the draw-time mouse
tests and the quest's 3D items read it, as they read the original's constants today. `game/Gui` binds each view
through `GameGui::DocumentLayers` (S2) and draws each document by flushing the sprites and the GUI, as the inventory
does. This plan stacks on `claude/lanes-meet`, the one branch where the three lanes meet (controller ruling R1,
2026-12-15): lane B's last branch (`claude/fe-t8-loading-documents`, `12c760b4`), lane C's
(`claude/social-t8-old-documents`, `2b82d899`) and lane A's (`claude/inv-t5-potions`, `bc34dbc1`), each with its later
fixes merged up. That base already holds `Gesture::Held` and `ScenePress::frames`, `Ui::OpenWindowZones`,
`Assets::ArtSamplingSets` and `Tests::ExpectTheSameVerticesAsTheRecordedTexts`, so this plan copies nothing between
lanes. Its first task, `claude/shared-t1-text-modes`, is shared with the chat family (5) and the dialogs family (7),
which stack after it (ruling R2).

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of work
step 6, § Testing). The roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md` (family 2, lane A after
family 1). The shape and the shared machinery's names are the inventory's, `2026-12-14-family-inventory.md` (S1 to S5,
S8); the record-first task and the sizing are the later families' (`2026-12-14-family-front-end.md`,
`2026-12-14-family-social.md`) and `/tmp/plan-reports/lessons.md`. The research is
`Client/docs/research/06-render-escenas-y-ui.md` § La ventana del personaje, § Las mascotas, § El A9 de las mascotas
and § Las misiones, and `07-quirks-y-bugs.md` (Q-C670, Q-C676, Q-C677, Q-C845, Q-C870 to Q-C874). The copy
(`7645886`, `Client/assets/Spike/identical/character.rml`, `pet.rml`, `quest.rml`; layers 7, 19 and 20 of
`RmlSpike.cpp`) is read for technique, never merged.

## Calls this plan makes (Claude's, for Emanuel to check)

Each call has a number so that it can be vetoed by its number.

1. **Ten PRs, stacked in this order, on `claude/lanes-meet`** (ruling R1). Task 1 is the shared `mu-text` modes
   (`claude/shared-t1-text-modes`, ruling R2). It is built once, here, because lane A goes first, and this family,
   the chat family and the dialogs family consume it; none of them adds a mode again. Task 2 records everything
   before any change (tests only). Task 3 adds what the three windows share: text colours in RCSS, the three layouts
   and the help view. Tasks 4, 5 and 6 split each window into a view (no visible change). Tasks 7, 8 and 9 add each
   window's documents and delete its ported drawing. Task 10 is the real-client captures and the family's docs. The
   spec's "two PRs per family" becomes two per window: the three windows have nothing in common but the character
   panel.
2. **Four documents, not three**: `personaje.rml`, `mascota.rml`, `mascota-cuervo.rml` and `misiones.rml`. The
   raven's label (name, gauge, order icon) lies on the screen's top edge (the RightTop canvas, ADR 0031 decision 10)
   and is drawn even with the pet window closed, so it is a document of its own. It shares the model `pet` with the
   window. `DocumentLayers` lays every document out on one canvas, so the pet's windows hold two `DocumentLayers`, one
   per canvas, on that one model.
3. **The character's corner comes from its document, written at the draw as today.** The draw writes
   `hud.characterX` and `Y` (0x78aba14) from `characterLayout.window`, which is 450, 0 by default. The step and the
   close button read the corner as today. Before the first draw the corner is still (0, 0) (.bss), so the first
   opening keeps its stale frame.
4. **The pet's and the quest's corners stay the game's rule; the document says where each corner is.** The quest's
   step picks 450 alone or 260 beside the character (0x41b5a0), as today. The value comes from `QuestLayout::alone` or
   `beside`. The document writes only the corner of the state it was shown in. The pet window only steps and draws
   with the character open, so it has one corner (260). The original's branch to 450 cannot be reached, and it goes.
5. **Places the original fixes on the screen stay screen places, not offsets**: the pet button (535, 395), the quest
   button (505, 395), the asked items' 3D column (480, 235, then 25 lower each) and their names (510). If a skin moves
   the character window, these do not follow it. They also stay where the original puts them while the quest window
   stands at 260.
6. **The pet and quest buttons stay in their own documents, at their own turn.** They sit on the character window,
   but the original draws them after the inventory (quest at 0x5f75db, pet at 0x5f75e7). `mascota.rml` and
   `misiones.rml` draw them at those points, so the draw order and the batch's hand-off do not change.
7. **One pass per window.** A fill's mouse tests (the helps, the pressed stat buttons, the answer in red, the finish
   button that spends the click at the draw) read the layout the documents wrote at their last draw. Before the first
   draw they read the original's layout. The inventory needed two passes because its corner moves in the frame its
   neighbour opens. No corner of this family moves by the document within a frame. In season1 the layout never
   changes, so the frames are the same. The base's `Ui::OpenWindowZones` (lesson 7) is not needed here: the layouts
   are in the game's units and kept in each module's state, and no opening, kind or screen size changes these
   windows' zones, so the last draw's layout is the next opening's.
8. **The quest's answers keep the game's rows and columns** (Q-C870, Q-C871). The view gives each answer's top. The
   step still clicks the screen column `|0x236 − x| ≤ 0x6a`, and the draw's red row still uses `quest.x + 0x6a`. A skin
   restyles the answers but cannot move their click. The dialog family (7) owns dialog rows.
9. **`mu-text`'s new modes come from the shared Task 1** (ruling R2), which adds four: `left-box="<columns>"`
   (0x467060's mode 1: a box from its left, its background whole, and a wider text shows its end), `align="end"`
   (mode 4 of 0x554180, which 0x5542f0 passes on: the text ends at its left, `Render::Text::EndingAt`), `clip-left`
   (mode 6) and `boxed` (the bubbles' and signs' lines). This family uses the first two: the character's lines and
   the pet's columns use `left-box`, and the raven's name uses `align="end"`. The other two are the chat family's.
10. **Text kinds are coloured in RCSS.** `mu-text` gains two RCSS properties, `mu-text-color` and `mu-background`.
    When set, they win over the attributes `text-color` and `background`, as `mu-tint` does for art. This family has
    about twenty coloured text kinds. The inventory's zen picks its colour in the RML (a departure Emanuel has not
    ruled on yet). Moving the zen onto the property is a one-line change, left out of this plan.
11. **Kinds are Spanish words** (`contracts.md` holds the lists):
    - The name's colour by the hero's PK level (0x555a70): `nivel-0` to `nivel-5`, and `nivel-otro`. The research does
      not name the levels, so these are numbers in words.
    - Stats: `base` and `sumado`. The damage line: `normal` and `resaltado`. Stat buttons: `normal` and `apretado`.
    - Pet tabs: `elegida` and `otra`. The leadership line: `normal` and `falta`.
    - Quest answers: `normal` and `encima`. Asked items: `tiene` and `falta`. The finish button: `normal`, `faltan`
      and `apretado`. Quest tabs: `elegida` and `otra`.
    - The required zen uses the inventory's zen kinds.
12. **Clock-driven alphas go as exact floats.** The class and server lines cross-fade with `a = sin(T · 0.001f) + 1`
    on the x87 (0x5ee6a1): `2 − a` and `a`, which can pass 1 (Q-C677). The fill computes them, and the document's
    `tint` takes them exact (`BindExact`). Above 1, `mu-text` clamps them where the ported batch does.
13. **The pet window's close click stays 5 units left of its art**: the step tests x + 20 (0x424759), and the art is
    drawn at x + 25 (0x424cc8). `PetLayout::close` is the click's box; season1 draws the art 5 units inside it.
14. **Recordings and goldens stay unchanged.** No characterization golden opens these windows, so every golden column
    stays the same. The bar's and the inventory's recordings (C opened from the bar, the inventory at 260) stay the
    same byte for byte: their frame lines read the documents' texts in the same order.
15. **Pictures.** Before Task 4, the controller sends Emanuel the family's picture (dark, 1920 × 1080). Its labels:
    «Personaje», «Mascota», «Cartel del cuervo», «Misiones», «Botones de mascota y misiones», and «Objetos pedidos en
    3D: siguen en 3D, la piel dice dónde van». It carries one line: «Se ve igual; después se puede cambiar desde la
    piel.». After Task 10 he gets the «Antes», «Después» and «Diferencia» sheets.
16. **Parallel waves**: wave 1 is Tasks 1 and 2, wave 2 is Task 3, wave 3 is Tasks 4, 5 and 6, wave 4 is Tasks 7, 8
    and 9, and wave 5 is Task 10. The rulings are in § Execution waves. The stack's order does not change; branches
    merge up.

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window". "What the server sees does not change: packets,
  their bytes and their timing."
- "The model is filled at the point of the frame where the window is drawn today." Each fill keeps today's reads and
  writes in order:
  - every own-record access with its 3848 `rand()` per close at 0 (12 to 18 per character frame, Q-C673), the skill's
    60 (0x5513d0) and the horse's skill damage;
  - the world width's two calls in the raven's label, each with its `rand()`;
  - `hud.textColors`, `hud.dcFont` and the measures in 0x77f31b8 (`hud.arrowsTextWidth`, `Height`) that
    `WindowDrawing::DrawText`, `DrawInBox` and `DrawClipped` leave;
  - the character's corner;
  - `delegated.pet` at 0 with the character closed (0x4249a0);
  - the quest finish button's `pendingClick` and `leftHeld` spent on release (0x41bb03).
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- The quest's asked items stay 3D (`Items::DrawUiItem`, its `rand()`, the UI pass at stage 27). Only their column
  comes from the layout.
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations (`Kernel` 7, `Ui` 8, `Hud`, `Pets` and `Quests`
  9, `Gui` and `Session` 10, `Scenes` 11). `Pets` and `Quests` cannot include `Hud` (the same layer): what they share
  with it lives in `Ui` or `Kernel`.
- "The intent runs at the point of the game's step where the click fires today, so packets and their order are the
  same." Every document of this plan takes no input (`pointer-events: none` on its body).
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it." Every
  behaviour check that a deleted quad test held comes back as a view or scene assertion (lesson 8; each documents task
  lists them by test).
- The pixel claim, word for word in ADR 0036 and each documents PR: the art pixel for pixel offscreen, 0 pixels on
  OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state. The texts are compared
  vertex by vertex (`ExpectTheSameVerticesAsTheRecordedTexts`, on the base): the fake letters' quads in `quads.txt`,
  as the inventory's. Each pixel test is shown red once, with a document broken on purpose.
- Recorded states start from what a real frame hands over (lesson 3). Typed or table texts in test states are
  Windows-1252 in the tables and UTF-8 in the views (lesson 4).
- Any re-recording runs on a scratch worktree whose `Client/src` is Task 3's head (the code before any split), never
  with the new code, and the PR says so (lesson 1).
- Every art a document names is in a set `Assets::ArtSamplingSets()` lists (on the base), so `GuiServices::artSampling`
  samples it as the game's texture sets do (`Level_box`, `level_01` and `02`, `exit_01`, `Item_Back01` and `02`,
  `Trading_line`, `win_button`, `pet1`, `pet2`, `command`, `Quest1`, `Quest2`, `Message_box`, `Item_Money`: all
  `NearestClamp`). A set missing from that list is added there and nowhere else (lesson 6).
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`) and its test fails when it differs.
  After a merge it is generated again, never merged by hand.
- MuMain has no license: its behavior only, never its code or RCSS. RmlUi facts here were looked up with Context7:
  `StyleSheetSpecification::RegisterProperty(name, default, inherited, forces_layout)` with `AddParser("color")` for
  call 10; `data-attr-*`, `data-class-*`, `data-style-*` and `data-for` (with `it_index`); data expressions with
  `+ - * /`, string concatenation and `a ? b : c`. Look up any other before using it.
- Gates (lesson 10): ctest has no labels, so run each directory a task touches: `gui`, `ui`, `scenes`,
  `render_parity`, `protocol`, `characterization` and `app`. CI's Debug build is `-Werror`. On every changed `.cpp`
  run `/tmp/gui-kit/werror-full<suffix>.py`. On every changed `.cpp` and `.h` (tests' headers too) run
  `clang-tidy-18 -p <build> -quiet -checks='-*,misc-include-cleaner'`. Also run `/tmp/gui-kit/checks.sh` (functions
  of at most 60 lines) and `clang-format-18 -i`. `git diff --cached | grep -c local-stub` prints 0.
- One PR per task, each based on the previous task's branch; commits end with the session's two trailer lines.

## Review Focus

1. **The first opening of the character**: the step reads the corner the last draw left, which is (0, 0) before any
   draw. The mouse at (0..190, 0..433) belongs to the UI that frame, and a press on (450 + 125, 115) does not spend
   points, as today. Covered by Task 4's and Task 7's `TheFirstOpeningKeepsTheStaleCorner`.
2. **The quest's answers with the character open** (Q-C870, Q-C871): the answers are drawn at 260 and clicked over the
   character window, and a press 1 to 17 pixels above the first answer spends the click. All of this stays as it is
   today. Covered by `presses-answers.txt` in Task 2 (replayed in Tasks 6 and 9) and Task 9's
   `TheAnswersKeepTheirQuirks`.
3. **The class line's alpha above 1** (Q-C677): `2 − a` up to 2 clamps where the ported batch clamps, at every clock
   phase recorded. Covered by Task 3's `ATintAboveOneDrawsAsTheBatch` and the states `fundido-*` in Task 7's
   `EachStateDrawsAsThePortedWindow`.
4. **The ported piece after each document** gets the `SpriteBatch` colour, blend, alpha test and texture the deleted
   code left: the inventory after the character, the pet after the quest, and panel 0x2000 and the commands after the
   pet (and after its raven label). Covered by `TheNextPortedPieceGetsTheSameState` in Tasks 7, 8 and 9.
5. **A press one pixel inside and outside each edge, at 1.6 and 2.25 pixels a unit, after a resize and at an interface
   size of 150 %**: the stat buttons, the close buttons, the pet tabs (float edges, both included), the pet's close at
   x + 20, the quest tabs, the finish button, and the quest and pet buttons. Each picks what the ported rectangle
   picked. Covered by the edge presses in each `presses*.txt` and each documents task's
   `TheDocumentsLayoutIsTheOriginals`.

## Files

| Where | What |
| --- | --- |
| `engine/Gui/Season1/MuText.*` | `align="end"`, `left-box`, `clip-left`, `boxed` (shared Task 1, for families 2, 5 and 7) |
| `Client/tests/gui/test_season1_text_modes.cpp`, `data/skins/season1/textos-modos.rml` (new); `Client/tests/support/GuiParity.*` | the modes' tests (Task 1); `ExpectTheSameVerticesAsTheRecordedTexts`, if Task 1 moves it |
| `engine/Gui/Season1/MuText.*`, `Season1Elements.cpp` | `mu-text-color`, `mu-background` (Task 3) |
| `game/Kernel/WindowLayouts.h`, `HudState.h` | `CharacterLayout`, `PetLayout`, `QuestLayout`; `hud.characterLayout` |
| `game/Ui/HelpView.h` (new) | a help as a view, shared by the three modules |
| `game/Hud/CharacterView.h` (new), `CharacterDrawing.*` (new, deleted in Task 7), `GameCharacterHud.*`, `HudPanels.cpp`, `ModuleStates.h`, `GameUi.cpp` (`StepTheCharacterWindow`) | the character's view, fill, ports and step |
| `game/Pets/PetView.h` (new), `PetDrawing.*` (new, deleted in Task 8), `GamePetWindow.*`, `PetWindowState.h`; `game/Hud/GameUi.cpp` (`StepThePetWindow`, `StepThePetButton`) | the pet's view, fill, ports and steps |
| `game/Quests/QuestView.h` (new), `QuestDrawing.*` (new, deleted in Task 9), `QuestWindowDrawing.cpp`, `QuestWindowStep.cpp`, `QuestState.h`, `QuestWindow.h` | the quest's view, fill, ports, step and 3D items |
| `game/Session/RuntimeStates.h` | `characterPorts` |
| `game/Gui/CharacterWindows.*`, `PetWindows.*`, `QuestWindows.*` (new), `Contracts.cpp` | the bindings |
| `game/Scenes/GameSceneCharacter.cpp`, `GameScenePet.cpp`, `GameSceneQuest.cpp` (new), `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h` | opening the documents, the ports |
| `Client/assets/Interface/skins/season1/personaje.rml`, `mascota.rml`, `mascota-cuervo.rml`, `misiones.rml`, `personaje.rcss`, `mascota.rcss`, `misiones.rcss` (new) | season1's documents |
| `Client/tests/support/CharacterScenes.*` (new) | the family's recorder (`Gesture::Held` and `ScenePress::frames` come with the base) |
| `Client/tests/data/character/`, `pet/`, `quest/` (new) | the data that outlives the ported drawing |

---

### Task 1: The shared `mu-text` modes (families 2, 5 and 7)

**Branch:** `claude/shared-t1-text-modes`, from `claude/lanes-meet`. One task for three families (ruling R2): this plan
runs it because lane A goes first; the chat plan (family 5) and the dialogs plan (family 7) stack after it, consume it
and add no mode of their own. Engine and tests only: no document uses a new mode yet, so nothing drawn changes.

**Files:**
- Modify: `Client/src/engine/Gui/Season1/MuText.h` (its header comment lists the modes), `.cpp`
- Create: `Client/tests/gui/data/skins/season1/textos-modos.rml` (one `mu-text` per mode, bound to a test model)
- Create: `Client/tests/gui/test_season1_text_modes.cpp`; modify `Client/tests/gui/CMakeLists.txt`
- Move, unless `claude/lanes-meet` already did: `Tests::ExpectTheSameVerticesAsTheRecordedTexts` from
  `Client/tests/support/FrontEndScenes.h` and `FrontEndStates.cpp` to `GuiParity.h` and `.cpp`, in a commit of its
  own. Its callers keep their calls. The three families compare their texts with it.
- Modify: `Client/assets/Interface/skins/season1/README.md` (the `mu-text` section)

**Interfaces:**
- Consumes: S3 (`VerticesOf`, `ExpectTheSameVertices`), `Render::Frame::TextCacheDrawer`, `Render::Text::EndingAt`,
  the drawer's `DrawColumns` (as `box` and `columns` draw), `ITextDrawer::DrawClippedAtLeft` and `DrawBoxed`,
  `Render::Text::BoxShape`, and `WindowDrawing::DrawClipped` as mode 1's reference.
- Produces: four `mu-text` attributes. They combine with `font`, `text-color`, `background`, `mode`, `canvas` and the
  window's units as the existing ones do. Where an element sets more than one, one wins, in this order: `boxed`,
  `clip-left`, `columns`, `box`, `left-box`, `align`. So every new mode wins over `align`, the chat's two win over
  `box` as `columns` does, and `box` wins over `left-box`.
  - `align="end"`: mode 4 of 0x554180 (0x5542f0 passes it on). The text ends at the element's left,
    `Render::Text::EndingAt` with the drawer's measure on the canvas's area. An empty text draws nothing. Family 2's
    raven name; family 5's helper and summon names.
  - `left-box="<columns>"`: 0x467060's mode 1, as `WindowDrawing::DrawClipped` and the character's `DrawFromLeft`
    draw it. The box is that many reference columns from the element's left (`PixelsFromReferenceX`), with the
    background over the whole box; a wider text shows from column `cx − box`. An empty text measures 0 (0x4670ba).
    Family 2's character lines and pet columns.
  - `clip-left="<x>"`: 0x467060's mode 6, as `DrawClippedAtLeft(x, top, …)`. With a negative x, the text shifts −x
    DIB columns and draws from the element's left with `cx + x` columns. With x ≥ 0 it draws as without it. x is the
    game's number, in the units `DrawClippedAtLeft` takes (Q-C519). Family 5's slide banner.
  - `boxed="<width> <rows>"`, with `prefix-columns="<n>"`, `prefix-color="aabbggrr"` and `clamp-y="0|1"`: one bubble
    or sign line (0x553e50 and 0x554000), as `DrawBoxed(left, top, text, style, BoxShape{width, rows, n,
    prefix-color}, clamp-y)`. Left and top are in the window's units: area pixels in an area-pixel window, as the
    balloons are. An empty text draws only the background. Family 5's bubbles and shop signs.

- [ ] **Step 1: Write the failing tests** in `test_season1_text_modes.cpp`, parametrized over {1024 × 768,
  1920 × 1080} × {100 %, 150 %} and a grown canvas. Each compares `textos-modos.rml`'s vertices with the ported
  call's quads from the fake letters (`TextCacheDrawer`), vertex by vertex:
  - `AnEndAlignedTextEndsWhereTheDrawerEndsIt`: "Ángel guardián" (the helper's name), the raven's name at
    `_ftol(x) + 50`, and an empty text, which draws nothing, against the draw at `EndingAt(x, …)`.
  - `ALeftBoxShowsTheEndOfAWideText`: `DrawClipped(x, y, text, BoxWidth(145))`, with a text narrower than the box
    and one wider.
  - `AnEmptyTextInALeftBoxMeasuresZero`: as 0x4670ba.
  - `AClippedTextDrawsAsDrawClippedAtLeft`: x at −37, 0 and 12, in the normal and bold fonts.
  - `ABoxedLineDrawsAsDrawBoxed`, four cases:
    - a 118-column line of two rows with a 40-column prefix in 0xff00ffc8;
    - the same with `clamp-y`;
    - an empty line (background only);
    - a 1280-column box (Q-C521).
  - `TheModesWinInTheirOrder`: an element with two modes set draws as the winner alone, for each neighbouring pair
    of the order.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement the four modes in `MuText`** (`DrawPlaced` and `ColumnsAt`), drawing through the services'
  drawer as `box` and `columns` do. Each function stays within 60 lines. Move the helper (Files) if `GuiParity` does
  not hold it yet.
- [ ] **Step 4: Run `test_season1_text_modes` and the `gui` suite.** All pass. The options, bar, inventory, front end
  and social tests do not change: no document uses a new mode yet.
- [ ] **Step 5: Docs, checks and commit.** `MuText.h`'s header comment gets the four modes and their order. The season1
  README lists them with the family that uses each. `feat(client): mu-text ends, boxes from the left, clips and boxes
  texts as the original's text modes draw them (shared Task 1)`.

### Task 2: Record the three windows before anything changes

**Branch:** `claude/char-t2-record`, from `claude/lanes-meet`, beside Task 1 (§ Execution waves); it merges Task 1 up
before its PR. Tests only.

**Files:**
- Create: `Client/tests/support/CharacterScenes.h`, `.cpp`; modify `Client/tests/support/CMakeLists.txt`
- Create: `Client/tests/data/character/quads.txt`, `handoff.txt`, `after.txt`, `presses.txt`,
  `presses-dark-lord.txt`; `Client/tests/data/pet/quads.txt`, `handoff.txt`, `after.txt`, `presses.txt`;
  `Client/tests/data/quest/quads.txt`, `handoff.txt`, `after.txt`, `items.txt`, `presses.txt`, `presses-answers.txt`
- Create: `Client/tests/scenes/test_character_family_scenes.cpp`; modify `Client/tests/scenes/CMakeLists.txt`

**Interfaces:**
- Consumes: S3 (`RecordedCase`, `CompareOrRecord`, `HandOffOf`, `RecordingGuiData`), S4 (`GuiScene`, `ScenePress`,
  `FrameLine`, `PlayTheScript`, and lane C's `Gesture::Held` with `ScenePress::frames`, all on `claude/lanes-meet`),
  the inventory's `InventoryScene` as the model for a HUD frame's world.
- Produces, in `Client::Tests`:
  - `CharacterScene(Core::PixelSize screen)`: a HUD frame's world, its `rand()` and its 2D, fresh per state, with the
    texts drawn into the batch by the fake letters. Its member `DrawTheWindow(FamilyWindow, const FamilyState&)`
    returns the window's quads, the batch's hand-off and the `after` line.
    `enum class FamilyWindow : std::uint8_t { Character, Pet, Quest };`
  - `std::string CharacterProbe(const GuiScene&)`, added to S4's frame line: `hud.characterX` and `Y`, `mouseOnUi`,
    `pendingClick`, `releasedClick`, `leftHeld`, `delegated.pet`, `petWindow.tab`, `delegated.quest`, `quest.tab`,
    `quest.x`, `quest.y`, `quest.currentState`, the own record's `levelUpPoints` and the open panels.

- [ ] **Step 1: Write the states, the scripts and the probe.**
  - States for `quads.txt`, `handoff.txt` and `after.txt`. Each has its quads at 1024 × 768 and 1920 × 1080, the
    batch after the window, and the `after` line: `rand()` since the window's start, `textColors`, `dcFont`, the
    corner, `arrowsTextWidth` and `Height`, `delegated.pet`, and the mouse's `pendingClick`, `releasedClick` and
    `leftHeld`.
    - Character:
      - one state per class (`mago`, `caballero`, `elfa`, `gladiador`, `senor`), at level 50;
      - each stat with something added (`sumado`) and without;
      - the damage line highlighted, with the agility flag and a party of 3, and with the level flag;
      - a full set and none, each with and without a defense rate (texts 206 to 209);
      - a staff in the right hand (text 215);
      - level 9 (the points line at 0);
      - the letters at 70, 60, 50 and 40;
      - points to spend, with each button pressed (left down over it), five with the Dark Lord;
      - PK levels 0 to 6;
      - `fundido-0`, `fundido-1` and `fundido-2`: the clock where `a` is below 1, exactly 1 and above 1;
      - `textos-anchos`: a server line and an experience line wider than their boxes;
      - the close help;
      - an accented name and class (Windows-1252 in Text.bmd).
    - Pet:
      - the character closed (nothing drawn, `delegated.pet` to 0);
      - the button, closed and open, and its help;
      - the horse tab with the horse: no scepter and a scepter; the leadership enough and lacking; durability 0, 128,
        255 and 300;
      - the horse tab without the horse;
      - the raven tab with the raven, and each of its four commands' helps;
      - the raven tab without the raven;
      - the close help;
      - the raven's label without the window: with and without a party; with a pet 0x1c12 to 0x1c16 and with Fenrir;
        world widths 640, 450 and 260; its gauge at 0, 102 and 255; orders 0 to 7, each with its help hovered;
      - the label at an interface size of 75 % (it stays on the screen's top).
    - Quest:
      - The dialog, alone and beside the character:
        - in progress with every asked item, with one missing, with the finish button pressed (pending click), and
          pressed with the release (the click spent);
        - available, with each zen kind;
        - not started, and the condition failed (5);
        - the special NPC (class 3 or 4 with `byte6eeda8`);
        - one to four answers with one to three lines, each answer hovered, and the mouse 10 pixels above the first;
        - the close help.
      - The list on tab 0 in each state (930 to 932), and tabs 1 and 2 set directly (drawn as the original), with the
        close help.
      - The quest button closed and open with the character, and its help.
  - `items.txt`: the asked items' 3D origins (as `TheUi3DPassDrawsTheAskedItems` reads them) in the dialog with one to
    four items, alone and beside the character, at both sizes.
  - Behaviour scripts (lesson 2) at 1920 × 1080 on the Right canvas, each ending with an idle frame after its last
    press:
    - `character/presses.txt`:
      - C, which opens it (4 + 3 + 3848 `rand()`), with the first frame's stale corner;
      - a hover over the window;
      - each stat's point with points to spend (F3 06 0 to 3), then without points (nothing sent);
      - a stat button held for 3 frames (`Gesture::Held`, the pressed look);
      - the close help, then the close button;
      - C again (the corner now 450, 0);
      - one pixel inside and outside each edge of each stat button and of the close button;
      - the pet button's A9 (C1 06 A9 01 00 08), once per opening, in the step after it.
    - `character/presses-dark-lord.txt`: the fifth button (F3 06 4) and the command.
    - `pet/presses.txt` (a Dark Lord with the horse and the raven):
      - C, then the pet button, which opens panel 0x400 with both A9 requests;
      - the raven tab, the chosen tab pressed again (the click eaten), the horse tab;
      - each command's help hovered;
      - the close at x + 20 (and a press at x + 44, which only the art covers);
      - the pet button again, which closes it;
      - the label's order icon hovered;
      - the edge presses of the tabs, the close and the pet button.
    - `quest/presses.txt`:
      - T alone (the list at 450, C1 03 31 on close);
      - C, then the quest button (the list at 260), tab 0, then tabs 1 and 2 (the click goes on to the world);
      - the close button;
      - the quest button again;
      - the edge presses of the tabs, the close and the quest button.
    - `quest/presses-answers.txt`, with the dialog opened from state (an NPC's quest):
      - each answer's action: 1 with too little zen (the failed dialog), 1 with enough (C3 A2 with its `rand()`), 3
        (C3 A2), 2 (C1 03 31);
      - the finish button with every item (C3 A2) and with one missing (nothing);
      - the finish button held 3 frames;
      - a press 10 pixels above the first answer;
      - the answers' column at 0x236 ± 0x6a, alone and with the character open (Q-C871);
      - the dialog's close.
- [ ] **Step 2: Record**, with the code at this branch's base (`claude/lanes-meet`; Task 1 changes no drawing) and
  `MU_RECORD_GUI_DATA=1`.
- [ ] **Step 3: Write the tests** in `test_character_family_scenes.cpp`. Each replays against today's code and passes,
  and a recording run fails (S3):
  - `TheCharacterPressesReplay`, `TheDarkLordPressesReplay`, `ThePetPressesReplay`, `TheQuestPressesReplay` and
    `TheAnswerPressesReplay`;
  - `TheRecordedQuadsAreTodays`: every state of the three `quads.txt` at both sizes;
  - `TheAskedItemsStandWhereTheyStood`: `items.txt`;
  - `TheRecordedStatesStartFromARealFrame` (lesson 3): in a `GuiScene` frame with C, T and the pet window open, the
    batch's state entering the character, the quest and the pet window equals the state `CharacterScene` starts each
    window from.
- [ ] **Step 4: Run `test_character_family_scenes` and the `scenes` suite.** All pass. `git diff --stat
  Client/tests/data/bar Client/tests/data/inventory` is empty.
- [ ] **Step 5: Checks and commit.** `test(client): record the character, pet and quest windows before they move
  (character Task 2)`.

### Task 3: What the three windows share: text kinds in RCSS, the layouts, the help view

**Branch:** `claude/char-t3-shared`, on Task 2's (with Task 1 merged up). The `mu-text` modes are Task 1's; this task
adds none.

**Files:**
- Modify: `Client/src/engine/Gui/Season1/MuText.h`, `.cpp`, and where `mu-letter-size` and `mu-tint` are registered
- Create: `Client/tests/gui/data/skins/season1/textos.rml` (one `mu-text` per kind and tint)
- Modify: `Client/src/game/Kernel/WindowLayouts.h`
- Create: `Client/src/game/Ui/HelpView.h`
- Test: `Client/tests/gui/test_season1_elements.cpp`, `Client/tests/scenes/test_window_layouts.cpp` (new)

**Interfaces:**
- Consumes: Task 1 (the modes the windows' documents use from Task 7 on).
- Produces:
  - `mu-text-color: <colour>` and `mu-background: <colour>`: RCSS properties, not inherited, registered with the
    `color` parser. When set, they win over `text-color` and `background`. A change re-rasterizes the text, as an
    attribute change does.
  - In `Kernel/WindowLayouts.h`, with these defaults (the ported constants, which the test writes as numbers):

```cpp
// The character window (0x5ee2e0, its step 0x5e4510): `window` in screen units (the corner its draw writes, and the
// UI's box), the rest from its corner.
struct CharacterLayout
{
    LayoutBox window{450, 0, 190, 433};
    std::array<LayoutBox, 5> points{{{125, 115, 24, 24}, {125, 175, 24, 24}, {125, 235, 24, 24},
                                     {125, 295, 24, 24}, {125, 355, 24, 24}}}; // the fifth, the Dark Lord's
    LayoutBox close{25, 395, 24, 24};
};

// The pet window (0x424160, its step 0x424759): `window` and `button` in screen units, the rest from the corner.
struct PetLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox button{535, 395, 24, 24};
    std::array<LayoutBox, 2> tabs{{{15, 67, 49, 16}, {60, 67, 49, 16}}};       // the one not chosen
    std::array<LayoutBox, 2> chosenTabs{{{15, 63, 49, 20}, {60, 63, 49, 20}}};
    LayoutBox close{20, 395, 24, 24};                                          // the click; the art is 5 to its right
    std::array<LayoutBox, 4> commands{{{24, 260, 22, 26}, {24, 288, 22, 26}, {24, 316, 22, 26}, {24, 344, 22, 26}}};
};

// The quest window (0x41ca40, its step 0x41b5a0): its corner alone or beside the character, `button` and `items` in
// screen units, the rest from the corner.
struct QuestLayout
{
    LayoutBox alone{450, 0, 190, 433};
    LayoutBox beside{260, 0, 190, 433};
    LayoutBox button{505, 395, 24, 24};
    LayoutBox close{25, 395, 24, 24};
    LayoutBox finish{35, 355, 120, 24};
    std::array<LayoutBox, 3> tabs{{{20, 237, 49, 14}, {71, 237, 49, 14}, {122, 237, 49, 14}}};
    std::array<LayoutBox, 3> chosenTabs{{{20, 235, 49, 16}, {71, 235, 49, 16}, {122, 235, 49, 16}}};
    LayoutBox items{480, 235, 20, 20}; // the first asked item's 3D box; each next one 25 lower (the game's)
};
```

  - `Ui::HelpView { bool shown = false; std::string text; }` in `game/Ui/HelpView.h` (UTF-8).

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_elements.cpp`, each comparing `textos.rml`'s vertices with the ported call's quads from the fake
    letters:
    - `TheTextColourPropertyWinsOverTheAttribute`: with `[kind=sumado] { mu-text-color: #ff9664ff; }`.
    - `ATextKindThatChangesRecoloursIt`: after the next update.
    - `ATintAboveOneDrawsAsTheBatch`: `tint="1 1 1 1.5"` gives the ported batch's colour for `SetColor(1, 1, 1,
      1.5f)`.
  - `test_window_layouts.cpp`: `TheDefaultLayoutsAreTheOriginals`, checking each default against the steps' and the
    draws' constants written as numbers.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.** The properties are registered where `mu-tint` is, and `MuText` reads them where it reads
  `text-color` and `background`.
- [ ] **Step 4: Run the new tests and the `gui` suite.** All pass; the options, bar and inventory tests do not change.
- [ ] **Step 5: Checks and commit.** `feat(client): text kinds in RCSS and the character family's layouts (character
  Task 3)`.

### Task 4: The character window fills a view and reads its layout (no visible change)

**Branch:** `claude/char-t4-character-view`, on Task 3's.

**Files:**
- Create: `Client/src/game/Hud/CharacterView.h`, `Client/src/game/Hud/CharacterDrawing.h`, `.cpp`
- Modify: `Client/src/game/Hud/GameCharacterHud.h`, `.cpp`, `HudPanels.cpp`, `ModuleStates.h`, `GameUi.cpp`
  (`StepTheCharacterWindow`), `Client/src/game/Kernel/HudState.h`, `Client/src/game/Session/RuntimeStates.h`
- Test: `Client/tests/scenes/test_character_view.cpp` (new), `test_character_family_scenes.cpp`. These stay unchanged
  and green: `test_game_character_hud.cpp`, `test_game_character_window.cpp` and `test_bar_scenes.cpp`.

**Interfaces:**
- Consumes: Task 2's data, Task 3's `CharacterLayout` and `Ui::HelpView`.
- Produces:

```cpp
namespace Client::Hud
{
enum class StatKind : std::uint8_t { Base, Added };  // base, sumado: 0x6c8e5c by whether something is added
struct CharacterStat { std::string text; StatKind kind{}; };

struct CharacterView
{
    std::uint8_t pkLevel = 0;          // 0x555a70's: 0 to 5, 6 for any other (nivel-otro)
    std::string name, className, server;
    float classAlpha = 1.0f;           // 2 − a, exact; may pass 1 (Q-C677)
    float serverAlpha = 1.0f;          // a
    bool darkLord = false;             // five stat rows and buttons, the command
    std::string level, experience, pointsLine, letters;
    std::array<CharacterStat, 5> stats{}; // strength, agility, vitality, energy, command
    std::string damage; bool damageHighlighted = false;
    std::string defense, speed, life, mana;
    std::string magic;                 // classes 0 and 3; empty otherwise
    std::string skillDamage; bool skillDamageLower = false; // class 3's, at y + 0x15e
    bool pointsShown = false; std::string points; std::array<bool, 5> pressed{};
    Ui::HelpView closeHelp;
};

// What the HUD asks of the character's document.
struct CharacterPorts
{
    // The document shown and drawn with `view` at the window's turn; the layout its zones give, none without them.
    std::function<std::optional<Kernel::CharacterLayout>(const CharacterView& view)> show;
};
} // namespace Client::Hud
```

- `HudState` gains `Kernel::CharacterLayout characterLayout;`, `RuntimeStates` gains `Hud::CharacterPorts
  characterPorts{};`, and `ModuleStates` gains `const CharacterPorts* character = nullptr;`, as the inventory's.
- `DrawTheCharacterWindow(Ui::GameHudContext&, const CharacterPorts*)` runs, in order:
  1. The corner, `hud.characterX` and `Y`, from `characterLayout.window`.
  2. The fill (`Fill…`, each at most 60 lines), with today's reads, writes and errors in their order. Its mouse tests
     (the pressed buttons, the close help) use `characterLayout`.
  3. `show`, and `characterLayout` from what it returns. Without ports it calls `CharacterDrawing`, and the layout
     stays as it was.
- `StepTheCharacterWindow` reads `characterLayout` for the UI's box, the buttons and the close button. The corner
  stays `hud.characterX` and `Y`.
- `CharacterDrawing.h` (`GAME_API`, deleted in Task 7) declares `DrawTheCharacterWindowFrom(const CharacterView&,
  std::int32_t x, std::int32_t y, Render::SpriteBatch&, Render::Frame::ITextDrawer&)`: today's quads and texts, with no
  write to `HudState`.

- [ ] **Step 1: Write the failing tests.**
  - `test_character_view.cpp`, driving the draw as `test_game_character_hud.cpp` does:
    - `TheViewHoldsWhatTheWindowDraws`: in each class's state, the texts, kinds, `darkLord`, `pressed`, `magic`,
      `skillDamage` and `skillDamageLower` hold today's values.
    - `TheSplitDrawsTheSameCharacter`: for every character state at both sizes, the quads and the hand-off equal
      `quads.txt` and `handoff.txt`, and the `after` line equals `after.txt`.
    - `TextsComeComposedInUtf8`: the accented state.
    - `EachPkLevelHasItsKind`: levels 0 to 7.
    - `TheFadeAlphasAreTheOriginals`: at the `fundido-*` clocks, bit for bit.
    - `AMovedLayoutMovesTheClicksAndThePressedLook`: a layout with button 0 ten units lower moves the press that
      sends F3 06 0 and the pressed look.
  - `test_character_family_scenes.cpp`: `TheFirstOpeningKeepsTheStaleCorner` (Review Focus 1).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the view, the fill, the ports, the step on the layout and `CharacterDrawing`, moving the
  draw's body onto the view. Nothing fills `characterPorts` yet.
- [ ] **Step 4: Run the new tests, `test_character_family_scenes`, then the `scenes`, `protocol` and
  `characterization` suites.** All pass with Task 2's data and unchanged goldens.
- [ ] **Step 5: Checks and commit.** `refactor(client): the character window fills a view and reads its layout
  (character Task 4)`.

### Task 5: The pet window and the raven's label fill a view and read their layout (no visible change)

**Branch:** `claude/char-t5-pet-view`, on Task 4's.

**Files:**
- Create: `Client/src/game/Pets/PetView.h`, `PetDrawing.h`, `.cpp`
- Modify: `Client/src/game/Pets/GamePetWindow.h`, `.cpp`, `PetWindowState.h`; `Client/src/game/Hud/GameUi.cpp`
  (`StepThePetWindow`, `StepThePetButton`)
- Test: `Client/tests/scenes/test_pet_view.cpp` (new), `test_character_family_scenes.cpp`. These stay unchanged and
  green: `test_game_pet_window.cpp`, `test_game_character_window.cpp` and `test_game_hud.cpp`.

**Interfaces:**
- Consumes: Task 2's data, Task 3's `PetLayout` and `Ui::HelpView`.
- Produces:

```cpp
namespace Client::Pets
{
enum class PetLayer : std::uint8_t { Window, Raven }; // mascota.rml on Right; mascota-cuervo.rml on RightTop
enum class PetContent : std::uint8_t { None, Horse, NoHorse, Raven, NoRaven };
struct PetLine { std::string text; std::int32_t top = 0; bool lacking = false; }; // falta: the leadership short

struct PetView
{
    bool characterOpen = false; bool windowOpen = false;  // 0x723911 at 2
    Ui::HelpView buttonHelp;
    std::uint8_t tab = 0; std::string title, horseName; Ui::HelpView closeHelp;
    PetContent content{}; std::string name, missing;    // the tab's pet name, or the missing text
    std::string level; std::vector<PetLine> lines;       // the column as 0x4149b0 steps it
    float durabilityTop = 0.0f, durabilityWidth = 0.0f; // exact
    bool commandsShown = false; std::string commandsTitle; std::array<std::string, 4> commands{};
    std::int32_t commandHelp = -1; std::string commandHelpText; // the first command under the mouse
    // The raven's label (0x418460), drawn with or without the window.
    bool ravenShown = false; std::string ravenName; std::int32_t ravenNameEnd = 0;
    float ravenLeft = 0.0f, orderLeft = 0.0f, orderU = 0.0f, orderV = 0.0f; // exact
    std::int32_t gaugeFill = 0; Ui::HelpView orderHelp;
};

struct PetPorts
{
    // The layer's documents shown and drawn with `view`; the window's layout from its zones, none without them (and
    // always none for Raven).
    std::function<std::optional<Kernel::PetLayout>(PetLayer layer, const PetView& view)> show;
};
} // namespace Client::Pets
```

- `PetWindowState` gains `Kernel::PetLayout layout;` and `PetPorts ports;`. `DrawThePetWindow` runs:
  1. The fill, with its reads and writes in their order: `delegated.pet` at 0, the two world widths with their
     `rand()`, and the accesses.
  2. `show(Window)`, then `show(Raven)` on its RightTop scope.
  3. Without ports, `PetDrawing`.
- The steps read `layout`. The pet window's corner is `layout.window`, since the step and the draw only run with the
  character open (call 4). The tabs keep their float, edges-included tests, and the close tests `layout.close`
  (call 13).
- `PetDrawing.h` (`GAME_API`, deleted in Task 8) declares `DrawThePetWindowFrom(const PetView&,
  Render::SpriteBatch&, Render::Frame::ITextDrawer&)` and `DrawTheRavenLabelFrom(const PetView&,
  Render::SpriteBatch&, Render::Frame::ITextDrawer&)`.

- [ ] **Step 1: Write the failing tests** (`test_pet_view.cpp`).
  - `TheViewHoldsWhatTheWindowDraws`: in each pet state, the lines with their tops, `lacking`, the durability's exact
    width, the commands and the label's places and uvs.
  - `TheSplitDrawsTheSamePet`: for every pet state at both sizes, the quads and the hand-off equal `quads.txt` and
    `handoff.txt`, and the `after` line equals `after.txt` (with `delegated.pet` and the world widths' `rand()`).
  - `TextsComeComposedInUtf8`.
  - `TheLabelStaysOnTheScreensTopAt75Percent`.
  - `AMovedCloseMovesItsClick`: a layout with `close` 10 units right; a press at x + 20 no longer closes, one at
    x + 30 does.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the view, the fill (each part at most 60 lines), the ports, the steps on the layout and
  `PetDrawing`.
- [ ] **Step 4: Run the new tests, `test_character_family_scenes`, then the `scenes`, `protocol` and
  `characterization` suites.** All pass.
- [ ] **Step 5: Checks and commit.** `refactor(client): the pet window and the raven's label fill a view (character
  Task 5)`.

### Task 6: The quest window fills a view; its step and its 3D items read its layout (no visible change)

**Branch:** `claude/char-t6-quest-view`, on Task 5's.

**Files:**
- Create: `Client/src/game/Quests/QuestView.h`, `QuestDrawing.h`, `.cpp`
- Modify: `Client/src/game/Quests/QuestWindow.h`, `QuestWindowDrawing.cpp`, `QuestWindowStep.cpp`, `QuestState.h`,
  `Quests.cpp` (`QuestPanels::Draw`)
- Test: `Client/tests/scenes/test_quest_view.cpp` (new), `test_character_family_scenes.cpp`. These stay unchanged and
  green: `test_quest_window.cpp`, `test_quest_replies.cpp` and `test_npc_talk.cpp`.

**Interfaces:**
- Consumes: Task 2's data, Task 3's `QuestLayout` and `Ui::HelpView`, and `Ui::ZenKind` from the inventory.
- Produces:

```cpp
namespace Client::Quests
{
enum class FinishKind : std::uint8_t { Normal, Missing, Pressed };  // normal, faltan, apretado
struct QuestRow { std::string text; std::int32_t top = 0; bool hovered = false; }; // an answer: encima
struct AskedItem { std::string text; bool missing = false; };      // "%s x %d": tiene, falta

struct QuestView
{
    std::uint8_t window = 0;           // 0 none, 1 the dialog, 2 the list
    bool beside = false;               // the corner the step chose
    Ui::HelpView closeHelp;
    std::string title, questName;      // the NPC (or none) and the quest; the list: "Quest" and the highest
    bool questNameShown = true;        // not for the special NPC
    std::vector<std::string> lines; std::int32_t linesTop = 0; bool linesBold = false; // the DC's font then
    std::vector<QuestRow> answers;     // tops as 0x41b680 steps them
    bool finishShown = false; FinishKind finish{}; std::vector<AskedItem> askedItems;
    bool finishLabelMissing = false;   // the label's colour: the last item's when one is missing
    bool zenShown = false; std::string zenLabel, zenAmount; Ui::ZenKind zenKind{};
    std::uint8_t tab = 0; std::array<std::string, 3> tabNames{}; std::string state; // 930 to 932, empty for none
    std::vector<std::string> thirdTabLines; std::string thirdTabCount;
    bool buttonShown = false; bool buttonOpen = false; Ui::HelpView buttonHelp; // with the character open
};

struct QuestPorts
{
    // The document shown and drawn with `view`; the layout from its zones, none without them.
    std::function<std::optional<Kernel::QuestLayout>(const QuestView& view)> show;
};
} // namespace Client::Quests
```

- `QuestState` gains `Kernel::QuestLayout layout;` and `QuestPorts ports;` (MuRet's, outside the original's object,
  as `byte6eeda8`).
- `StepTheQuestWindow` sets `quest.x` and `y` from `layout.beside` or `layout.alone` (call 4). It clicks the quest
  button, the tabs, the finish and the close on the layout. The answers stay at 0x236 (call 8).
- `DrawTheQuestWindow` runs the fill: the mouse writes of the finish button, the answer in red, the helps and the
  asked items' names, in order. Then `show`, or without ports `QuestDrawing`.
- `DrawTheQuestItems` places item `i` at `layout.items` plus `25 · i` in y. The arithmetic is today's (`F32` sums).
- `QuestDrawing.h` (`GAME_API`, deleted in Task 9) declares `DrawTheQuestWindowFrom(const QuestView&, std::int32_t
  x, std::int32_t y, Render::SpriteBatch&, Render::Frame::ITextDrawer&)`.

- [ ] **Step 1: Write the failing tests** (`test_quest_view.cpp`).
  - `TheViewHoldsWhatTheWindowDraws`: in each quest state, the rows' tops, the hovered answer, the asked items, the
    finish kind, the zen kind and the tab texts.
  - `TheSplitDrawsTheSameQuest`: for every quest state at both sizes, the quads and the hand-off equal `quads.txt` and
    `handoff.txt`, and the `after` line equals `after.txt` (the finish button's spent click).
  - `TheFinishLabelTakesTheLastItemsColour`.
  - `TextsComeComposedInUtf8`.
  - `AMovedItemsColumnMovesThe3DItems`: `layout.items` 10 units down; the 3D origins move 10 down.
  - `AMovedFinishMovesItsClick`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement** the view, the fill (each part at most 60 lines), the ports, the step and the 3D items on
  the layout, and `QuestDrawing`.
- [ ] **Step 4: Run the new tests, `test_character_family_scenes` (`TheQuestPressesReplay`,
  `TheAnswerPressesReplay`, `TheAskedItemsStandWhereTheyStood`), then the `scenes`, `protocol` and `characterization`
  suites.** All pass.
- [ ] **Step 5: Checks and commit.** `refactor(client): the quest window fills a view; its step and 3D items read its
  layout (character Task 6)`.

### Task 7: season1's character document; its ported drawing goes

**Branch:** `claude/char-t7-character-documents`, on Task 6's.

**Files:**
- Create: `Client/assets/Interface/skins/season1/personaje.rml`, `personaje.rcss`
- Create: `Client/src/game/Gui/CharacterWindows.h`, `.cpp`; modify `Contracts.cpp`,
  `Client/assets/Interface/contracts.md`
- Create: `Client/src/game/Scenes/GameSceneCharacter.cpp`; modify `GameScene.cpp`, `GameInterfacePass.cpp`,
  `GameFrame.h` (a line each)
- Delete: `Client/src/game/Hud/CharacterDrawing.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/movida/personaje.rml` (stat button 0 ten units lower)
- Modify: `Client/tests/scenes/test_game_character_hud.cpp` (below), `Client/assets/Interface/skins/season1/README.md`
- Test: `Client/tests/gui/test_season1_character.cpp` (new), `Client/tests/render_parity/test_character_pixels.cpp`
  (new), `test_frame_parity.cpp`, `test_character_family_scenes.cpp`, `test_character_view.cpp`, the skins test, the
  contracts test

**Interfaces:**
- Consumes: Tasks 1 (`left-box`), 3 and 4; `ExpectTheSameVerticesAsTheRecordedTexts` (on the base).
- Produces:

```cpp
namespace Client::GameGui
{
inline constexpr std::string_view CharacterModelName = "character";
inline constexpr std::array<std::string_view, 1> CharacterDocuments{"personaje"};

class GAME_API CharacterWindows
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<CharacterWindows>, std::string> Open(Gui::GuiHost& host);
    ~CharacterWindows();
    // The view's fields (Changed for what differs), the document laid out on `canvas` and updated; the layout from its
    // zones (the original's box for one it lacks or hides), whole units by truncation. None without `personaje`.
    [[nodiscard]] std::optional<Kernel::CharacterLayout> Show(const Hud::CharacterView& view,
                                                              const Render::CanvasTransform& canvas);
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
};
} // namespace Client::GameGui
```

- The model `character` binds the view's fields under their names, as the inventory's do: `stats[i]` becomes
  `stat<i>` and `stat<i>Kind`, and `closeHelp.shown` becomes `closeHelpShown`. `classAlpha` and `serverAlpha` are
  exact. Kinds are words (call 11).
- Zones (in the contract): `personaje` is the window (screen), `punto` (index 0 to 4) are the buttons, and `cerrar`
  is the close button. Each is a wrapper that is always shown (inventory call 4).
- `GameSceneCharacter.cpp` opens `CharacterWindows` with the game scene and fills `RuntimeStates::characterPorts`.
  Its `show` is: `Show` on the Right canvas, `flushSprites`, `Draw`, `flushGui`, then the batch left as the deleted
  code left it. It clears the ports before the windows go.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_character.cpp`:
    - `EachStateDrawsAsThePortedWindow`: every character state of `quads.txt` at both sizes, vertex by vertex, the
      texts with `ExpectTheSameVerticesAsTheRecordedTexts`.
    - `TheDocumentsLayoutIsTheOriginals`: in each state, at both sizes, after `Resize` to 1600 × 900 and at 150 %.
    - `ASkinWithoutAZoneKeepsTheOriginalBox`.
  - `test_character_pixels.cpp`: `TheDocumentDrawsTheCharacterOfThePortedGameAt1024x768` and `…At1920x1080`, for every
    recorded state on OpenGL and SDL GPU, 0 pixels. Show it red once with a broken `personaje.rml`.
  - `test_character_family_scenes.cpp`, with the documents:
    - `ThePressesDoWhatTheyDid`: `presses.txt` and `presses-dark-lord.txt`.
    - `TheFirstOpeningKeepsTheStaleCorner`.
    - `AMovedButtonMovesItsClick`: with the skin `movida`.
    - `TheNextPortedPieceGetsTheSameState`: the inventory after it, in each state of `handoff.txt`.
    - `TheCharacterIsDrawnAtItsTurn`: after the party and before the inventory.
  - `test_frame_parity.cpp`: `TheCharacterMatchesAcrossBackends`.
  - The contracts test: the `character` section with its zones and kinds.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write `personaje.rml` and `personaje.rcss`.** Take the technique from the copy's `character.rml`, with
  the view's fields, kinds coloured in RCSS (Task 3) and zones on wrappers instead of recorded lines.
- [ ] **Step 4: Wire the scene and delete `CharacterDrawing`. Move `test_game_character_hud.cpp` onto data** (lesson 8).
  Each deleted quad check comes back as follows:
  - `TheKnightWindowDraws…`: its `rand()`, record depth, corner and 17 texts (content, font, kind, box) become
    `test_character_view.cpp` assertions; its quads are the state `caballero`.
  - `TheDarkLordAdds…`: `darkLord`, `pressed[1]`, the command and its `rand()` go to the view; the quads are the state
    `senor-puntos-1`.
  - `TheWizardShowsTheMagicOfItsSkill`, `TheGladiatorSet…`, `TheKnightSet…`, `TheDamageLine…` and `ThePointsLine…`:
    view assertions, each with its texts and kinds.
  - `TheCloseButtonShowsItsHelp`: `closeHelp` and the state `ayuda-cerrar`.
  - `TheClassAndTheServerFadeIntoEachOther`: the exact alphas in the view.
  - `ATextWiderThanItsBoxIsClipped`: Task 1's `ALeftBoxShowsTheEndOfAWideText` and the state `textos-anchos`.
  - `WhatMuRetDoesNotHaveStopsWithItsAddress` and `TheHudWithTheCharacterOpenSpends…` stay as they are.
- [ ] **Step 5: Run the new tests and the `gui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass. The goldens do not change in any column, and neither do `Client/tests/data/bar` and
  `inventory` (call 14).
- [ ] **Step 6: Docs, checks and commit.** The README gets `personaje.rml`, its zones and its kinds. Commit
  `feat(client): season1's document draws the character window (character Task 7)`.

### Task 8: season1's pet documents; the pet's ported drawing goes

**Branch:** `claude/char-t8-pet-documents`, on Task 7's.

**Files:**
- Create: `Client/assets/Interface/skins/season1/mascota.rml`, `mascota-cuervo.rml`, `mascota.rcss`
- Create: `Client/src/game/Gui/PetWindows.h`, `.cpp`; modify `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameScenePet.cpp`; modify `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h`
- Delete: `Client/src/game/Pets/PetDrawing.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/movida/mascota.rml` (the close 10 units right)
- Modify: `Client/tests/scenes/test_game_pet_window.cpp` (below), the season1 README
- Test: `Client/tests/gui/test_season1_pet.cpp` (new), `Client/tests/render_parity/test_pet_pixels.cpp` (new),
  `test_frame_parity.cpp`, `test_character_family_scenes.cpp`, `test_pet_view.cpp`, the skins test, the contracts test

**Interfaces:**
- Consumes: Tasks 1 (`left-box`, `align="end"`), 3 and 5; `ExpectTheSameVerticesAsTheRecordedTexts`.
- Produces: `GameGui::PetWindows`, with the model `pet`, `PetDocuments{"mascota", "mascota-cuervo"}`,
  `Show(Pets::PetLayer, const Pets::PetView&, const Render::CanvasTransform&) -> std::optional<Kernel::PetLayout>`
  and `Draw(Pets::PetLayer, canvas, list)`. It holds two `DocumentLayers` on the one model, one per canvas (call 2):
  Right for `mascota`, RightTop for `mascota-cuervo`.
- The fields bind as in Task 7. `lines` and `commands` are record lists (`item.text`, `item.top`, `item.lacking`).
  `durabilityTop`, `durabilityWidth`, `ravenLeft`, `orderLeft`, `orderU` and `orderV` are exact.
- Zones (in `mascota.rml` only): `mascota` (the window, screen), `boton` (screen), `pestana` and `pestana-elegida`
  (index 0 and 1), `cerrar` (the click box, call 13) and `orden` (index 0 to 3). The label has none: its hover is the
  fill's, on its data.
- `GameScenePet.cpp` fills `petWindow.ports` and clears them before the windows go.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_pet.cpp`: `EachStateDrawsAsThePortedWindow` (both layers, every pet state, both sizes),
    `TheDocumentsLayoutIsTheOriginals` (both sizes, resize, 150 %), `ASkinWithoutAZoneKeepsTheOriginalBox`, and
    `TheLabelIsLaidOutOnRightTop`. After the label's `Show`, the window's zones still answer on Right.
  - `test_pet_pixels.cpp`: every recorded state, OpenGL and SDL GPU, both sizes, 0 pixels. Show it red once.
  - `test_character_family_scenes.cpp`:
    - `ThePetPressesDoWhatTheyDid`;
    - `AMovedCloseMovesItsClick` (skin `movida`);
    - `TheNextPortedPieceGetsTheSameState` (panel 0x2000 and the commands after it);
    - `ThePetIsDrawnAtItsTurn` (after the quest, before panel 0x2000).
  - `test_frame_parity.cpp`: `ThePetMatchesAcrossBackends`. The contracts test: the `pet` section.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the two documents and `PetWindows`**, with the copy's `pet.rml` as the technique.
- [ ] **Step 4: Wire the scene and delete `PetDrawing`. Move `test_game_pet_window.cpp` onto data.** Each deleted quad
  check comes back as follows:
  - `WithTheCharacterClosedItOnlyClearsTheWindow`: `delegated.pet` in the scene, no layer drawn.
  - `TheButtonAndItsHelp`: `buttonHelp` and the button states.
  - `TheHorseTab…`, `TheScepterLine…` and `TheRavenTab…`: `lines`, `lacking`, the exact durability width and the
    `rand()` in the view.
  - `TheRavenCommandsShowTheirHelp`: `commandHelp`.
  - `TheRavenHudWithoutTheWindow` and `TheRavenHudOrderHelpAndTheWorldWidth`: the label's fields, `orderU` and
    `orderV`, and the world widths' `rand()`.
  - `TheCloseButtonShowsItsHelp`: `closeHelp`.
  - `At75PercentTheRavenHudStaysOnTheScreensTop`: the state at 75 %.
  - `MissingTablesCut`: stays as it is.
- [ ] **Step 5: Run the new tests and the `gui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass. The goldens and the bar's and inventory's data do not change.
- [ ] **Step 6: Docs, checks and commit.** The README gets the two documents. Commit `feat(client): season1's
  documents draw the pet window and the raven's label (character Task 8)`.

### Task 9: season1's quest document; the quest's ported drawing goes

**Branch:** `claude/char-t9-quest-documents`, on Task 8's.

**Files:**
- Create: `Client/assets/Interface/skins/season1/misiones.rml`, `misiones.rcss`
- Create: `Client/src/game/Gui/QuestWindows.h`, `.cpp`; modify `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameSceneQuest.cpp`; modify `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h`
- Delete: `Client/src/game/Quests/QuestDrawing.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/movida/misiones.rml` (the items' column and the finish button 10 units lower)
- Modify: `Client/tests/scenes/test_quest_window.cpp` (below), the season1 README
- Test: `Client/tests/gui/test_season1_quest.cpp` (new), `Client/tests/render_parity/test_quest_pixels.cpp` (new),
  `test_frame_parity.cpp`, `test_character_family_scenes.cpp`, `test_quest_view.cpp`, the skins test, the contracts
  test

**Interfaces:**
- Consumes: Tasks 1, 3 and 6; `ExpectTheSameVerticesAsTheRecordedTexts`.
- Produces: `GameGui::QuestWindows`, with the model `quest`, `QuestDocuments{"misiones"}`, `Show(const
  Quests::QuestView&, canvas) -> std::optional<Kernel::QuestLayout>` and `Draw(canvas, list)`.
- `lines`, `answers`, `askedItems` and `thirdTabLines` are record lists. A row's top is the view's, and an asked
  item's row is its index (`data-style-top="(240 + 25 * it_index) + 'dp'"`, call 5). The zen's kind is the
  inventory's word.
- Zones: `ventana` (the corner of the state shown: the layout's `alone` or `beside`), `boton` (screen), `cerrar`,
  `terminar`, `pestana` and `pestana-elegida` (index 0 to 2), and `objetos` (screen, the first item's 3D box).
- `GameSceneQuest.cpp` fills `quest.ports`. The document is Shown at the quest's turn, before stage 27's 3D items read
  the layout, and Drawn there (lesson 7).

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_quest.cpp`: `EachStateDrawsAsThePortedWindow` (every quest state, both sizes),
    `TheDocumentsLayoutIsTheOriginals` (alone and beside, both sizes, resize, 150 %), and
    `ASkinWithoutAZoneKeepsTheOriginalBox`.
  - `test_quest_pixels.cpp`: every recorded state, OpenGL and SDL GPU, both sizes, 0 pixels. Show it red once.
  - `test_character_family_scenes.cpp`:
    - `TheQuestPressesDoWhatTheyDid` and `TheAnswersKeepTheirQuirks` (`presses-answers.txt`);
    - `TheAskedItemsStandInTheDocumentsColumn` (`items.txt`);
    - `AMovedColumnMovesTheItemsAndTheFinish` (skin `movida`);
    - `TheNextPortedPieceGetsTheSameState` (the pet after it);
    - `TheQuestIsDrawnAtItsTurn` (after the event NPC windows, before the pet).
  - `test_frame_parity.cpp`: `TheQuestMatchesAcrossBackends`. The contracts test: the `quest` section.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write `misiones.rml` and `QuestWindows`**, with the copy's `quest.rml` as the technique, but bound to
  the view instead of placed texts.
- [ ] **Step 4: Wire the scene and delete `QuestDrawing`. Move `test_quest_window.cpp`'s drawing tests onto data**; its
  step tests stay as they are. Each deleted check comes back as follows:
  - `TheDialogInProgressDrawsTheItemsAndTheFinishButton`, `TheAskedItemNamesFollowTheLevel` and
    `WithoutTheItemsTheFinishButtonIsGrey`: `askedItems`, `finish` and `finishLabelMissing` in the view, and their
    states.
  - `ThePressedFinishButtonSpendsTheReleasedClick`: the scene's probe (`pendingClick`, `leftHeld`) and `after.txt`.
  - `TheAvailableQuestShowsItsZen`: `zenKind`.
  - `TheAnswerUnderTheMouseIsRed`: `answers[i].hovered`.
  - `TheTitleIsTheNameOfTheNpc`: `title` and `questNameShown`.
  - `TheListDrawsItsTabsAndTheState`: the tabs and `state`.
  - `TheCharacterWindowHasTheQuestButton`: `buttonShown`, `buttonOpen` and `buttonHelp`.
  - `TheAnswerRowsAreMeasuredLikeTheOriginal` and `TheUi3DPassDrawsTheAskedItems`: they stay, the second reading the
    layout.
- [ ] **Step 5: Run the new tests and the `gui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass. The goldens and the bar's and inventory's data do not change.
- [ ] **Step 6: Docs, checks and commit.** The README gets `misiones.rml`. Commit `feat(client): season1's document
  draws the quest window (character Task 9)`.

Sizing (lesson 9): if a documents task passes about 3,000 changed lines without data, or its implementer runs short,
step 4's test move goes to its own follow-up PR on the same branch (`…-tests`). That PR includes the deletion, and it
lands before the next documents task merges up.

### Task 10: Real-client captures and the family's docs

**Branch:** `claude/char-t10-captures`, on Task 9's. Run by the capture agent (one capture at a time on the machine).

**Files:**
- Modify: `docs/adr/0036-rmlui.md` (one line: the character family in season1, the screen places and the layouts),
  `Client/assets/Interface/skins/season1/README.md` (the family's summary)

- [ ] **Step 1: Copy the binaries** (main and its `.so`) of Task 3's head ("Antes": `claude/lanes-meet` with the
  shared modes and the layouts, the code before any split) and of Task 9's head ("Después") to a scratch folder.
- [ ] **Step 2: Capture** with the copy's capture scripts, the world in black, on OpenGL and SDL GPU, at 1024 × 768
  and 1920 × 1080. Capture the character of each class the fake server gives (points to spend, the close help), the
  quest list beside the character and alone, the dialog if the fake server reaches an NPC's quest, and the pet window
  with the raven's label if it gives a Dark Lord with pets. Capture each binary against itself as the control.
  - Every 2D pair differs by 0 pixels. The 3D items differ no more than the control.
  - A state the fake server cannot reach is named in the PR, with the offscreen pixel test that stands for it.
- [ ] **Step 3: `--stats`** on both backends, before and after, goes in the PR body.
- [ ] **Step 4: The sheets** «Antes», «Después» and «Diferencia» go to the controller for Emanuel (call 15).
- [ ] **Step 5: Docs and commit.** `docs(client): the character family in season1, captured (character Task 10)`.

---

## Execution waves (rulings for the controller)

Each wave's tasks run in parallel, one implementer and one reviewer each. Branches merge up the stack with `git merge
--no-edit` and never rebase. After each merge, `contracts.md` is generated again and the merge's suites run.

| Wave | Tasks | From | Overlap and its cost |
| --- | --- | --- | --- |
| 1 | 1, 2 | both from `claude/lanes-meet` | None: Task 1 is `engine/Gui`'s `MuText` and its tests (and the helper's move in `tests/support/GuiParity.*`), Task 2 is the family's tests and data (`CharacterScenes.*`, `tests/data/character`, `pet`, `quest`). The only shared files are the tests' CMake lists, a line each. Task 1 merges into Task 2 before Task 2's PR. The chat and dialogs families wait for Task 1's branch before their first task. |
| 2 | 3 | Task 2's head (Task 1 merged) | Alone: it registers two RCSS properties beside `MuText` (Task 1's file) and adds `Kernel/WindowLayouts.h` and `Ui/HelpView.h`, which Tasks 4, 5 and 6 read. It is short. |
| 3 | 4, 5, 6 | Task 3's head | Each adds members to its own state and readers in its own module. The overlaps are the CMake lists, `ModuleStates.h` (Task 4 only), `GameUi.cpp` (Task 4's `StepTheCharacterWindow` and Task 5's two pet steps, which are different functions) and `test_character_family_scenes.cpp` (one test each). Merge 4 into 5, then 5 into 6. |
| 4 | 7, 8, 9 | Task 6's head | Each has its own `GameScene<Window>.cpp`, `*Windows.*`, documents and tests. The overlaps are `Contracts.cpp` (one section each), `contracts.md` (generated again), `GameFrame.h`, `GameScene.cpp` and `GameInterfacePass.cpp` (a line each), the README and the CMake lists. Merge 7 into 8, then 8 into 9. |
| 5 | 10 | Task 9's head | none |

Other families on `claude/lanes-meet`: the chat family (5) and the dialogs family (7) start from Task 1's branch,
`claude/shared-t1-text-modes`, and meet this family only in shared files (`Contracts.cpp`, `contracts.md`, the season1
README, `GameFrame.h`, `GameScene.cpp`, `GameInterfacePass.cpp`, `Hud/ModuleStates.h`, the tests' CMake lists),
each change additive. Whichever lands second merges the other up and generates `contracts.md` again.

The machine has 4 cores. If other lanes are building, the controller may run waves 3 and 4 two tasks at a time, in
the stack's order. A re-recording (lesson 1) runs on a scratch worktree with `Client/src` from Task 3's head.

## After this family

Lane A goes on with family 3 (shop, vault, trade and chaos), which adds the NPC, trade and personal-shop layouts to
`Kernel/WindowLayouts.h` beside this family's.
