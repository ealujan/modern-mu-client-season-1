# Over the world in season1 (interface step 6, family 10) and the end of step 6 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** What the game draws over the world is drawn by season1 documents filled from view models, identical to today,
and its ported drawing is deleted: the life bars, the world texts, the name at the top, the floor items' names, the
damage numbers, the cursor (in the game, the login and the selection) and the map banner. Then step 6 is closed: a
check in every recorded script, a check in CI and the compiler say that nothing of the interface is ported drawing.

**Architecture:** Each piece's module fills a plain view at the point of the frame where it draws today, with the
ported reads, `rand()` and writes in their order, and hands it to its document through a port. `game/Gui` binds the
views to three small models (`worldLabels`, `cursor`, `mapBanner`) and to the damage numbers' (`damage`). Labels are
lists of records on the Projected canvas, placed by the game: the technique of the chat family's bubbles (its Tasks 10
and 11) and of `grupo-vida.rml`. The cursor's document is drawn twice, around the dialog's 3D item. The damage
numbers' document is drawn inside the world pass, at the tail's last stage, where they are drawn today.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
Python 3 for the CI check, CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4; § Order of work,
row 6: "What is drawn over the world (names, health bars, damage numbers, world texts, the cursor, the map banner)
comes last"; § Testing: "The audit mode (only RmlUi draws) shows nothing ported is left"). The roadmap is
`docs/superpowers/plans/2026-12-14-families-overview.md` (§ 10, call 6, S1 to S8, § What every family plan carries).
Technique only, never merged: the copy (`7645886`, `Client/assets/Spike/identical/world-labels.rml`, `world-texts.rml`,
`hover.rml`, `health-bars.rml`, `cursor.rml`, `map-banner.rml`). The copy recorded pieces; this plan binds views.

**Base:** `claude/char-t3-shared` (`e79d035f`): `claude/lanes-meet` (`a51c5240`) with the shared `mu-text` modes, the
RCSS text kinds and `Ui/HelpView.h`. Lane A also merges `claude/chat-t2-record-hud` (`765d4e87`) up in Task 1, for
`CrowdScene` and `HudScene`; the only conflict is `Client/tests/scenes/CMakeLists.txt` (keep both lists' lines).
**Measured on:** `a51c5240`. Every `file:line` below is that commit's, under `Client/src/game` unless it says other.

## What is drawn today

| Piece | Draws | Stage and canvas | Reads and writes while it draws |
| --- | --- | --- | --- |
| World texts (the Kalima gates' names) | `Hud/WorldTexts.cpp:42-76` | 2D stage 1, 0x63764b, Projected (`Scenes/GameInterfacePass.cpp:489`) | takes every entry off the queue, drawn or not; `dcFont` = Bold, `textColors`, `arrowsTextWidth/Height`; colour white; keeps the blend it finds, the one the last frame's second cursor left (Q-C75) |
| Name of the picked monster | `Hud/GameHover.cpp:56-76` | stage 2, 0x637650; its own HudTop scope, y 10 | `textColors`; the world width's queries (`rand()`); the DC's font, whatever it is; the measures |
| Names of a picked NPC or player | `Hud/GameHover.cpp:46-53` | stage 2 | nothing drawn: it writes a chat bubble, which stage 12 of the HUD draws (chat family) |
| Floor items' names | `Hud/GameHover.cpp:80-110`, `Tooltips/FloorItemNames.cpp:457-483` | stage 2, Projected | `durabilityWarning` = 1; Alt's latch and `altNames`; `dcFont`, `textColors`, the measures; the batch's colour, which some names inherit; the scroll's name reads its skill (60 `rand()`) |
| Life bars (the siege's life stone) | `Hud/HealthBars.cpp:55-79`, `Ui/HudPrimitives.cpp:40-76` | the HUD's stage 5 (`Hud/GameHud.cpp:1738-1743`), Projected | takes half of the queue, rounded up; leaves the fill's colour and Opaque |
| Map banner | `Hud/GameHud.cpp:285-314` | the HUD's stage 19 (`:1855`), Hud, in pixels | steps the fade while it draws; the world width (`rand()`); white and Opaque after |
| Cursor in the game | `Hud/GameHud.cpp:1963-2086` | stages 13 and 15, 0x6376d7 and 0x6376e1, Projected; the dialog's 3D item between them | the panels' queries and `Combat::IsAttackable` (`rand()`), twice a frame; Alpha and white after |
| Cursor in the login and the selection | `Ui/GameCursor.cpp:104-110` | last: `Scenes/LoginScene.cpp:2008`, `Scenes/CharacterSelectScene.cpp:2071` | the mouse and its left button |
| Damage numbers | `Combat/DamageNumberDrawing.cpp:80-168` | the world pass's tail, always last (`Scenes/GameTailPasses.cpp:64-100`), before the scene ends | the model batch's state: Alpha, no depth test, texture 1, Eye |

Nothing of this has a corner, a drag or a click of its own. The steps that belong to it are not drawing:
`Hud::PickInTheFrame` (the targets), `Combat::StepDamage`, `Monsters::QueueTheGateName`, `Hud::QueueTheHealthBar`.

**What the chat family already moves** (its plan, Tasks 10 and 11): the bubbles with the names over the heads, and the
personal shops' signs (`globos.rml`, `carteles.rml`). It says that "Family 10 keeps `Hud/WorldTexts`, `GameHover` and
the health bars". This plan touches neither `Chat/` nor `PersonalShop/`.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **The names over the heads are the chat family's.** A picked NPC's or player's name is a bubble. `nombres.rml` holds
   what is left: the picked monster's name at the top and the floor items' names. The floor items' names are this
   family's, not the tooltips' (family 6), although their code is `Tooltips/FloorItemNames.*`: they are world labels.
2. **Four models, six documents.** `worldLabels` (`textos-del-mundo.rml`, `nombres.rml`, `barras-de-vida.rml`),
   `cursor` (`cursor.rml`), `mapBanner` (`cartel-del-mapa.rml`), `damage` (`danio.rml`).
3. **The game places everything.** Labels, bars, banner and cursor go where the projection, the mouse and the world's
   width say. A skin restyles them and may shift the art inside; there is no zone, so no click moves. Step 5's guide
   says so.
4. **The order between 3D and labels does not change.** The scene ends (`EndTheScene`) before the 2D pass
   (`Scenes/GameDrawStages.cpp:209-219`), so every label is over all of the world's 3D. The damage numbers stay inside
   the scene, after its last 3D.
5. **The cursor is one document, filled twice and drawn twice**, with the dialog's 3D item between, as today: both
   fills keep their `rand()`. It is the last thing drawn in the three scenes. It takes no input
   (`pointer-events: none`), so what is under it still gets the mouse. Its square width stays `Ui::CursorWidthScale`,
   given to the document as exact floats.
6. **The game says which kind of name it is, the document says the colour** (the rule of the earlier families). Some
   floor names have no colour of their own and take the last one used (Heart, some boxes, Ale, others: they never call
   `Paint`). The game resolves that: the record carries the kind in force, so a skin sees no "inherited" kind.
7. **The numbers of the floor names are the game's**: `left` comes from the measured width with the original's integer
   division, which is one unit away from `align="center"` at some widths (at 1024 px with a 7-pixel text).
8. **The banner's image is a path, not a slot.** The game still checks that the image loads, with the same two errors,
   and keeps the last image that did (Q-C14); the document draws `Data/Interface/<map>.tga` itself.
9. **The selection's damage call goes.** `FrontEnd/SelectionWorld.cpp:561` draws an array that is always empty there:
   the return from the game clears it (`Session/ReturnToSelection.cpp:73`, `Session/MapLoad.cpp:276-287`) and nothing
   creates a number in the selection. Task 8 proves it with a test before Task 9 deletes the call.
10. **Two kinds of ported 2D stay for good, named, because they are the world and not the interface**: the sands and the
    smoke of the HUD's stage 1 (`Hud/GameHud.cpp:330-392`, Tarkan, Crywolf and the siege) and the login's and the
    selection's backgrounds and sands (Scene canvas, before the scene ends). The closing check knows them by name.
11. **The family runs beside families 3, 6 and 8, not last.** It shares only additive lines with them (§ Lanes). Only
    the three closing tasks (11 to 13) wait for every family.
12. **The frame-time gate compares both drawings in the same run.** The chat's baseline has a median of 15 ms and a
    95th percentile of 24 ms on OpenGL (`tests/data/heads/crowd-ported.txt`): two runs on two days differ more than the
    1 ms the gate looks for. Here the ported and the document's frames alternate in one process, before the ported
    drawing is deleted.
13. **More than 256 different names on the floor.** Today the text cache draws the first 256 and refuses the rest, with
    one line in the log. A document would instead overwrite letters still in use (wrong letters). Task 2 fixes the
    engine so it behaves as today. In the game a document may draw a few more names than today, because its 256 places
    are not shared with the other texts of the frame.
14. **A stage that stops with an error shows nothing of itself.** Today the names before the bad one are already in the
    batch. The frame ends the run in both cases.

## Choices for Emanuel

1. **Do the damage numbers move to a document?**
   - **A (my pick): yes.** The approved spec names them, and a skin could then change the digits' art. They go in the
     last lane, alone, and only with 0 pixels of difference; if they cannot reach it, B is ready and nothing else waits.
   - B: they stay as they are, a named exception like the sands: digits placed in 3D, inside the scene.
   - Later, only if he wants it: drawing them after the scene, so they stay sharp with a low render scale. That
     changes how they look.
2. **What to do if the names with Alt cost too much** (asked only if Task 4's gate fails):
   - **A (my pick): one element that draws the whole list of names**, with the colours still in the skin. The same way
     out as the chat's bubbles, so one element serves both.
   - B: the names with Alt stay ported, a named exception, and the skin cannot change them.
   - C: accept the cost.

## The frame-time budget

**Where the risk is.** Life bars: one or a few, only in the siege. World texts: one a gate. The cursor and the banner:
one document each, drawn at most twice. Only Alt is a crowd: up to 1000 floor items (`GameDrawTailState::floorItems`),
every name moving with the camera, so every record changes each frame. `ViewFields`' `FieldFiller` compares and
rebuilds the whole list when one record differs, and each `data-for` record with a new place is laid out again. The
only number known is a small document's: 0.41 µs idle and 1.9 µs with a hover (ADR 0036). A record's cost was never
measured.

**How to measure it.**
- Early, in Task 2: a test document with 60 and 300 moving records, before any document of the family is written.
- The gate, in Task 4: `test_label_frame_time.cpp`, with `MU_MEASURE_CROWD=1`, at 1920 × 1080, on OpenGL and on SDL GPU.
  A scene with N named floor items of every colour, zen piles with different amounts included, and all of them moving
  by one unit each frame. 600 pairs of frames, the ported one and the document's in turns. It writes, for each backend
  and N: the median and the 95th percentile of the whole frame (with `Present`), and the median of the CPU part alone
  (the fill, the show, the draw and the flush, without `Present`).
- In the real client, Task 4: `Client/tools/crowd/crowd_stats.sh` with Alt held, before and after, both backends. The
  crowd server sends no floor items today; Task 4 adds an option for them. `--stats` prints the eight longest stages
  with 0.1 ms steps (`Client/src/app/Main/SceneRuns.cpp:73-135`), so it shows whether "hover" became one of them. It is
  a check, not the gate.

**The rule.** With documents minus ported, on each backend, both medians (the whole frame's and the CPU's):
- 60 names: at most +1.0 ms (the chat's limit, for a floor full after a boss);
- 300 names: at most +3.0 ms (a stress case).

If both hold, the names are `data-for` records, as designed. If one fails, Task 4 stops before deleting anything and
reports its file; the controller asks Emanuel choice 2. When the whole frame's difference is smaller than the
difference between the two halves of the ported frames of the same run, the CPU's median decides.

## Global Constraints

- season1 stays identical. The pixel claim, word for word in ADR 0036 and each documents PR: "every recorded state, art
  pixel for pixel offscreen, 0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex
  by vertex (`ExpectTheSameVerticesAsTheRecordedTexts`)". Each pixel test is seen RED once, with a document broken on
  purpose.
- "What the server sees does not change: packets, their bytes and their timing." Nothing here sends a packet; the
  presses prove it.
- Each fill keeps today's reads and writes in order: every `rand()`, `dcFont`, `textColors`, `arrowsTextWidth` and
  `Height`, `durabilityWarning`, the queues' counts, and the batch's colour and blend at its end.
- View model: a plain struct with no RmlUi type; texts composed by the game and converted with
  `Core::DecodeWindows1252`; a kind, not a colour; floats that a draw used go exact (`BindExact`).
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `check_layers.py` reports 0 violations
  (`Kernel` 7, `Ui` 8, `Hud`, `Tooltips` and `Combat` 9, `Gui` 10, `Scenes` 11).
- Every document has `pointer-events: none` on its body.
- Record first, from the code before the split (lesson 1). A re-recording runs on a scratch worktree with the base's
  `Client/src`, and the PR says so. States start from what a real frame hands over: a packet, an opener or a queue's
  own writer, never a field set by hand when a writer exists (lesson 3).
- Hand-offs are recorded "in" and "out" at the seams of a real frame. `after.txt` has the texts' bytes in hex. No line
  of a replayed recording has a hash of the ported drawing. A state that draws the same as another says so (`twin`,
  `sameAs`). Mouse points are computed from edges. Each script ends with an idle step.
- When ported drawing goes, each behaviour check its tests held comes back over the view or the scene; each documents
  task lists them by test (lesson 8). The constants only it used go with it.
- Every art a document names is in a set `Assets::ArtSamplingSets()` lists, with the sampling its slot has today.
- `contracts.md` is generated (`GameGui::ContractsText`), never merged by hand.
- Gates: run by directory `gui`, `render`, `ui`, `scenes`, `render_parity`, `protocol`, `characterization` and `app`, on
  a build with asserts. `/tmp/gui-kit/checks.sh`; `/tmp/gui-kit/werror-full.py` on each changed `.cpp`; `clang-tidy-18`
  with `misc-include-cleaner`, `--extra-arg=-Werror --extra-arg=-ferror-limit=0`, on each changed `.cpp` and `.h`;
  `clang-format-18`; functions of at most 60 lines; `git diff --cached | grep -c local-stub` prints 0. A golden's draw
  column changes only with `/tmp/prove-golden.py`'s proof.
- MSVC: `const auto` for `std::array` iterators; `if constexpr` for constant conditions (C4127);
  `Core::ReadEnvironmentVariable` for the environment; recordings read with CRLF or LF.
- One branch and one PR a task. Branches merge up, never rebase; never `git stash`. Commits end with the session's two
  trailer lines. One real-client capture at a time on the machine.
- MuMain (sven-n/MuMain) has no license: its behavior only, never its code or RCSS.
- Pictures for Emanuel are dark 1920 × 1080 PNGs with Spanish labels. Before the family's first documents PR: the
  pieces marked with «Texto del mundo», «Nombre del monstruo», «Nombres del piso», «Barra de vida», «Cursor», «Cartel
  del mapa» and «Números de daño», and the line «Se ve igual; después se puede cambiar desde la piel.» After Task 10:
  the sheets «Antes», «Después» and «Diferencia».

## Review Focus

1. **Alt over a floor with more than 256 different names.** The letters of the first 256 are right, the rest are not
   drawn, the log says it once, and nothing on the next frame is wrong. Task 2: `ATextStillInTheListKeepsItsSlot`,
   `PastTheSlotsTheRestIsNotDrawn`. Task 4: state `piso-300-nombres` in `EachStateDrawsAsThePortedLabels`.
2. **The pointer over a window, and a broken skin.** With the cursor's document on top, a press on the options panel and
   on the inventory still reaches it. A skin whose `cursor.rml` does not open gets season1's: the system's pointer is
   hidden, so no cursor means no pointer at all. Task 7: `APressUnderTheCursorReachesTheOptionsPanel`,
   `ASkinWithABrokenCursorGetsSeason1s`.
3. **What one piece leaves to the next.** The world texts use the blend the last frame's cursor left; the monster's name
   uses whatever font the DC has (bold after a gate's text); a floor name without a colour takes the last one's; the
   dialog's item is drawn between two cursors. Task 3: `TheHandOffsAreThePortedOnes`, `ANameWithoutAColourTakesTheLast`.
   Task 7: `TheDialogItemIsBetweenTheTwoCursors`, `TheNextFrameStartsAsItDid`.
4. **Edges and sizes.** A name at the left edge, on the last row, behind the camera and off the screen; a life bar
   clamped at 640 and at 433; a cursor at (0, 0) and at the last pixel; 1920 × 1080, an interface size of 75 and 150 %,
   and a resize between two frames. Tasks 4 and 7: `EachStateDrawsAs…` over the edge states and
   `AResizeBetweenTwoFramesPlacesItAgain`.
5. **A damage number that is not a plain one**: a light above 1 or below 0 (a double hit subtracts from it), an alpha
   above 1 at its start, fog in the siege, a number behind the camera, a render scale of 50 %, and Kalima's second
   pass. Task 8: `TheTintIsWhatTheShaderDraws`, `ANumberBehindTheCameraHasNoGlyph`. Task 9:
   `EachNumberHasThePortedPixels` over those states.

## Lanes and shared files

Lane A (labels): Tasks 1, 2, 3, 4. Lane B (cursor and banner): Tasks 5, 6, 7. Lane C (damage): Tasks 8, 9. Then 10, and
11 to 13 when every family is in. Task 8's recording is worth having with either answer to choice 1; its view, and
Task 9, go only with A.

| Wave | Tasks in parallel | From | What they fight over |
| --- | --- | --- | --- |
| 1 | 1, 2, 5, 8 | the base, each (Task 1 with `claude/chat-t2-record-hud` merged) | The tests' CMake lists, a line each. Task 2 is `engine/` and its tests. Tasks 1 and 5 touch only tests and data. Task 8 touches `Combat/` and one call in `GameSceneTail.cpp`. |
| 2 | 3 (on 1), 6 (on 5), 9 (on 8) | their lane's head | `Hud/GameHud.cpp`: Task 3 stage 5, Task 6 stage 19 and the block at the end. `Hud/ModuleStates.h`, `Scenes/GameFrame.h`, `GameScene.cpp`, `Gui/Contracts.cpp`, `contracts.md`, the season1 README: a line or a section each. |
| 3 | 4 (on 3, with 2 merged), 7 (on 6) | their lane's head | The same files as wave 2, and `canvas-sites.tsv` (rows that go), `module-map.tsv` and ADR 0036. |
| 4 | 10 | Task 7's head with 4 and then 9 merged up | None. |
| 5 | 11, then 12, then 13 | the head where every family of step 6 meets | 12 touches most of the HUD: nothing else of the interface runs beside it. |

With 4 cores and other families building, the controller may give each lane one agent (three at once): the lanes do not
wait for each other before Task 10.

**With the families that run now**, every shared change is an added line, and `contracts.md` is generated again after a
merge:
- `Hud/GameHud.cpp`: chat has stages 6 to 10, 12, 13, 15, 17 and 22; family 8 has 4, 11, 16, 21, 25, 26 and 31. This
  family has 5, 19 and the cursor's block at the file's end.
- `Scenes/GameInterfacePass.cpp`: this family changes `DrawTheWorldTexts`, `DrawTheHover`, `DrawTheCursor` and
  `UploadTheMapBanner`; the others change their own stages' functions.
- `LoginSceneGui.cpp` and `CharacterSelectSceneGui.cpp`: chat's Task 7 (messages) and Task 7 here (cursor), a window
  each.
- Family 6 leaves `Tooltips/FloorItemNames.*` alone (its call 11). Its tooltips write `Panels().repairMode` while they
  draw, and the cursor reads it later in the same frame: both keep that. Family 8 leaves the sands ported (its call 13).
  Family 3 shares nothing but the lists above.

## Files

| Where | What |
| --- | --- |
| `engine/Render/Text/TextCache.*`, `engine/Gui/Season1/Season1Services.cpp`, `engine/Render/GuiDrawList.*` | a text's slot is kept while the list still draws it (Task 2) |
| `game/Hud/WorldLabelsView.h` (new), `WorldLabelsDrawing.*` (new, deleted in Task 4), `WorldTexts.*`, `GameHover.*`, `HealthBars.*`; `game/Tooltips/FloorItemNames.*` | the labels' views and fills |
| `game/Gui/WorldLabelWindows.*`, `game/Scenes/GameSceneWorldLabels.cpp` (new) | the labels' binding and wiring |
| `game/Ui/CursorView.h` (new), `Ui/GameCursor.*`, `CursorDrawing.*` (new, deleted in Task 7), `game/Hud/GameHud.*` | the cursor's view and its two fills |
| `game/Hud/MapBannerView.h` (new), `Hud/MapBanner.*` | the banner's view, fill and image check |
| `game/Gui/CursorWindow.*`, `MapBannerWindow.*`, `game/Scenes/GameSceneCursor.cpp` (new); `LoginSceneGui.cpp`, `CharacterSelectSceneGui.cpp` | the cursor's and the banner's binding and wiring |
| `game/Combat/DamageView.h` (new), `DamageNumberDrawing.*`; `game/Gui/DamageWindow.*`, `game/Scenes/GameSceneDamage.cpp` (new) | the damage numbers |
| `Client/assets/Interface/skins/season1/`: `textos-del-mundo.rml`, `nombres.rml`, `barras-de-vida.rml`, `etiquetas.rcss`, `cursor.rml`, `cartel-del-mapa.rml`, `danio.rml` (new) | season1's documents |
| `Client/tests/support/WorldLabelScenes.*`, `CursorScenes.*`, `DamageScenes.*` (new, one a lane); `Client/tests/data/world-labels/`, `cursor/`, `map-banner/`, `damage/` (new) | the recorders and the data that outlive the ported drawing |
| `Client/tests/support/GuiAudit.*` (new), `GuiScenes.cpp`; `Client/src/app/App/AuditFrameTarget.*` (new), `CommandLine*` | the audit (Task 11) |
| `game/Ui/GameHudContext.h`, `UiCanvas.*` and what still draws or writes to the batch | the context without drawing (Task 12) |
| `Client/tools/architecture/check_ported_drawing.py`, `ported-drawing.tsv` (new), `.github/workflows/ci.yml` | the check that keeps it so (Task 13) |

---

## Lane A: the labels

### Task 1: Record the labels before the split (tests only)

**Branch:** `claude/world-t1-record-labels`, from the base with `claude/chat-t2-record-hud` merged up.

**Files:**
- Create: `Client/tests/support/WorldLabelScenes.h`, `.cpp`; `Client/tests/scenes/test_world_label_scenes.cpp`
- Create: `Client/tests/data/world-labels/quads.txt`, `handoff.txt`, `after.txt`, `presses.txt`
- Modify: the CMake lists of `tests/support` and `tests/scenes`

**Interfaces:**
- Consumes: S3 (`RecordedCase`, `CompareOrRecord`, `HandOffOf`, `RecordingGuiData`), S4 (`GuiScene`, `ScenePress`,
  `Gesture`, `ReplayAgainst`), the chat branch's `HudScene` and `TextTap`.
- Produces, in `Client::Tests`:
  - `enum class LabelLayer : std::uint8_t { Texts, Names, LifeBars };`
  - `struct LabelState`: `name`, `layer`, `twin` and `differsFrom` (names of other states, or empty); and
    `std::span<const LabelState> LabelStates();`
  - `DrawnLabels DrawnLabelState(const LabelState&, Core::PixelSize screen, const Tables::GameData&)`: the layer's
    quads, the hand-off "in" and "out", and the `after` line.
  - `void DropFloorItems(HudWorld& world, std::span<const DroppedItem> items);` with `struct DroppedItem { std::uint16_t
    item; std::uint8_t level; std::uint32_t zen; int x; int y; };`, through the floor items' own reader
    (`Items/In/FloorItemPackets.cpp`); `x` and `y` are cells. `seen` and the place on the screen come from the floor
    items' own pass.
  - `std::string LabelProbe(const GuiScene&)`: the five targets, `altNames`, Alt's latch, `durabilityWarning`, the two
    queues' counts, `rand()` since the frame's start.

**The states**, each at 1024 × 768 and 1920 × 1080:
- Texts: `texto-uno` (a Kalima gate's name, through `Monsters::QueueTheGateName`), `texto-tres`, `texto-64-letras` (a
  full entry), `texto-acentos` (á, ñ), `texto-borde` (projected at x 0, at y 0 and at the last pixel), `texto-fuera` (a
  negative coordinate: taken off the queue, not drawn), `texto-nada`.
- Names, the monster: `monstruo` with the world 640 wide, `monstruo-450` and `monstruo-260` (windows open),
  `monstruo-negrita` (right after a gate's text: the DC's font is bold), `monstruo-acentos`.
- Names, the floor (Alt down unless it says other):
  - one per rule of colour: `piso-zen`, `piso-joya` (gold and bold), `piso-arcangel`, `piso-excelente`,
    `piso-conjunto` (green on red, bold), `piso-nivel-0`, `piso-nivel-bajo`, `piso-nivel-medio`, `piso-nivel-alto`,
    `piso-blanco`;
  - one per name without a colour, after a gold one, and one of them first of all (white): `piso-hereda-*` for Heart,
    the boxes 13:02 and 13:05 to 13:08, Ale, the summoning orb, the transformation ring, the siege potion, the summon
    contract, the guardian order and the life stone. `after` holds the colour in force;
  - `piso-pergamino` (60 `rand()`), `piso-mouse` (picked, at the mouse, without Alt), `piso-alt-con-elegido`,
    `piso-encimados` (two names on one place), `piso-borde-izquierdo`, `piso-borde-abajo`, `piso-300-nombres` (300
    different names);
  - `piso-sin-nombre`: the unwritten name's error (Q-C1242), with what was written before it.
- Life bars: `barra-0` to `barra-4`, `barras-tres` (two drawn, one left for the next frame), `barra-derecha`,
  `barra-abajo` and `barra-negativa` (the clamps at 640, 433 and 0).

**The press script** (`presses.txt`, a `GuiScene` at 1920 × 1080): hover a monster, an NPC, a player and a floor item;
Alt down and up twice; Alt held over the item; the inventory open with the monster under the mouse; an NPC picked in
Chaos Castle; an idle step. The mouse points come from the actor's and the item's own projected bounds, on and off each
edge.

- [ ] **Step 1: Write the states, the probe and the script**, with the tests `TheRecordedLabelsAreThePortedOnes`,
  `EachStateDiffersFromItsNeighbour` (lesson 13), `TheHandOffsAreARealFrames` (the "in" of stage 1 is the previous
  frame's second cursor's "out": Alpha and white) and `ThePressesDoWhatTheyDid`.
- [ ] **Step 2: Run them and watch them fail** for want of the data files.
- [ ] **Step 3: Record** with `MU_RECORD_GUI_DATA=1`, read each file, and run again without it. All pass, twice.
- [ ] **Step 4: Run `scenes`; checks; commit.** `test(client): record the labels over the world before they move (over
  the world Task 1)`.

### Task 2: A text's letters stay while the list still draws them, and what a record costs

**Branch:** `claude/world-t2-text-slots`, from the base. Engine only; no document changes.

**Files:**
- Modify: `Client/src/engine/Render/Text/TextCache.h`, `.cpp`; `Client/src/engine/Render/GuiDrawList.h`, `.cpp`;
  `Client/src/engine/Gui/GuiRenderInterface.*`, `Client/src/engine/Gui/Season1/Season1Services.*`
- Create: `Client/tests/gui/data/skins/season1/registros.rml` (300 `data-for` records of one `mu-text` each)
- Test: `Client/tests/render/test_text_cache.cpp`, `Client/tests/gui/test_season1_text_slots.cpp` (new),
  `Client/tests/gui/test_record_cost.cpp` (new)

**Why.** `TextCache::FreeSlotsFor` (`TextCache.cpp:248-263`) keeps a slot only if the batch it is given draws it. Each
`mu-text` has a batch of its own (`MuText.cpp:155`), so with more than 256 different boxes in one `GuiDrawList` the
cache takes back letters that the list has not drawn yet.

**Interfaces:**
- Produces:
  - `void TextCache::KeepWhile(std::function<bool(TextureSlot)> stillDrawn);` asked beside the batch before an entry is
    evicted. Without it, as today.
  - `[[nodiscard]] bool GuiDrawList::Uses(TextureSlot slot) const;` over the commands since its last clear.
  - `Season1Services` gives its two caches a function over the list that `GuiRenderInterface` is filling.
- With every slot in use, a new text is refused with today's error, and the log says it once (`TextCacheDrawer`).

- [ ] **Step 1: Write the failing tests.**
  - `test_text_cache.cpp`: `ATextStillInTheListKeepsItsSlot`, `WithoutTheQuestionTheCacheEvictsAsBefore`.
  - `test_season1_text_slots.cpp`: `PastTheSlotsTheRestIsNotDrawn` (300 different texts in one document: 256 with
    their own letters, 44 without a command, one warning), `TheNextFrameDrawsAgain`,
    `TwoDocumentsInAFrameEachHaveTheSlots`.
  - `test_record_cost.cpp`: `RecordsThatMoveCostThis`, only with `MU_MEASURE_CROWD=1`: 60 and 300 records, every
    `left` and `top` changed each frame, 600 frames, no screen. It prints the median of the fill, the update and the
    draw, each apart.
- [ ] **Step 2: Run them.** The first four fail; the measure is skipped.
- [ ] **Step 3: Implement**, and run `render`, `gui`, `render_gl` and `render_parity`. All pass; no recording changes.
- [ ] **Step 4: Measure** and put the numbers in the PR. More than 3 ms for 300 records means that Task 4's gate will
  fail: tell the controller at once, so that he can ask Emanuel choice 2 while Task 3 goes on (it is needed either way).
- [ ] **Step 5: Checks and commit.** `fix(client): a document keeps the letters it still has to draw (over the world
  Task 2)`.

### Task 3: The labels fill views (no visible change)

**Branch:** `claude/world-t3-label-views`, from Task 1.

**Files:**
- Create: `Client/src/game/Hud/WorldLabelsView.h`, `WorldLabelsDrawing.h`, `.cpp` (the ported drawing from the views;
  Task 4 deletes it)
- Modify: `Hud/WorldTexts.*`, `Hud/GameHover.*`, `Hud/HealthBars.*`, `Tooltips/FloorItemNames.*`, `Hud/ModuleStates.h`,
  `Hud/GameHud.cpp` (stage 5), `Scenes/GameInterfacePass.cpp` (`DrawTheWorldTexts`, `DrawTheHover`); `module-map.tsv`,
  `canvas-sites.tsv`
- Test: `Client/tests/scenes/test_world_label_views.cpp` (new), `test_world_label_scenes.cpp`. `test_world_texts.cpp`,
  `test_game_hover.cpp`, `test_health_bars.cpp` and `test_floor_items_scene.cpp` stay green with only their calls
  renamed.

**Interfaces:**
- Consumes: Task 1's data.
- Produces:

```cpp
// Tooltips/FloorItemNames.h
enum class FloorNameKind : std::uint8_t
{
    White, Gold, Archangel, Excellent, LevelZero, LowLevel, MiddleLevel, HighLevel, SetItem
};
struct FloorNameView
{
    std::string text; // UTF-8
    FloorNameKind kind = FloorNameKind::White;
    bool bold = false;
    std::int32_t left = 0; // the original's division of the width, already taken
    std::int32_t top = 0;
    friend bool operator==(const FloorNameView&, const FloorNameView&) = default;
};
// 0x5ba790 without its drawing. `inForce` is the kind of the last name that set a colour; a name without one takes it.
[[nodiscard]] GAME_API Core::Expected<FloorNameView, std::string>
FloorItemNameOf(Ui::GameHudContext& context, const Kernel::FloorItemState& item, bool atTheItem,
                FloorNameKind& inForce);

// Hud/WorldLabelsView.h
struct WorldTextView { std::string text; std::int32_t x = 0; std::int32_t y = 0; /* == */ };
struct WorldTextsView { std::vector<WorldTextView> texts; };
struct MonsterNameView { bool shown = false; std::string text; std::int32_t center = 0; bool bold = false; };
struct WorldNamesView { MonsterNameView monster; std::vector<Tooltips::FloorNameView> floor; };
struct LifeBarView { float left = 0.0f; float top = 0.0f; std::int32_t fill = 0; /* == */ };
struct LifeBarsView { std::vector<LifeBarView> bars; };
struct WorldLabelPorts
{
    std::function<void(const WorldTextsView&)> showTheTexts;
    std::function<void(const WorldNamesView&)> showTheNames;
    std::function<void(const LifeBarsView&)> showTheLifeBars;
};
```

- `Hud::ShowTheWorldTexts(WorldTextContext&, const WorldLabelPorts*)`, `Hud::ShowTheHover(GameHoverContext&, const
  WorldLabelPorts*)` and `Hud::ShowTheHealthBars(queue, projection, sprites, const WorldLabelPorts*)` replace the three
  `DrawThe…`, with the same errors. `ModuleStates` gains `const WorldLabelPorts* worldLabels = nullptr;`. Without
  ports, everything is read and written and nothing is shown.
- `WorldLabelPorts PortedWorldLabels(Render::SpriteBatch&, Render::Frame::ITextDrawer&)` in `WorldLabelsDrawing.h`.
- The kinds' words, in `contracts.md` with Task 4: `blanco`, `dorado`, `arcangel`, `excelente`, `nivel-cero`,
  `nivel-bajo`, `nivel-medio`, `nivel-alto`, `conjunto`.
- `LifeBarView`'s place is after `DrawGauge`'s clamps. `fill` is the lit width: 0, 10, 20, 30 or 40 units of the bar's
  50, so the fullest bar here is four fifths, as today.

What each fill keeps writing, at the same point: `dcFont`, `textColors`, the measures (`arrowsTextWidth`, `Height`),
`durabilityWarning`, `altLatch`, `altNames`, both queues; and in the batch, the colour that `Paint` sets, the hover's
white and Opaque, and the last bar's colour and Opaque.

- [ ] **Step 1: Write the failing tests** in `test_world_label_views.cpp`:
  - `TheViewsHoldWhatTheLabelsDraw`: every state's texts, places and kinds, against the recorded quads;
  - `TheSplitDrawsTheSameLabels`: every state, both sizes: quads, `after`, `rand()`;
  - `TheHandOffsAreThePortedOnes`: "in" and "out" of the three layers;
  - `EachColourIsOneKindAndBack`;
  - `ANameWithoutAColourTakesTheLast`: each `piso-hereda-*`, and the first one in white;
  - `ANameOfAFullEntryIsUtf8`: 64 bytes with ñ in the last one;
  - `AnErrorShowsNothingAndKeepsItsWrites` (call 14);
  - `WithoutPortsTheQueuesStillEmpty`.

  And `test_world_label_scenes.cpp`'s `ThePressesDoWhatTheyDid`, unchanged.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.** Each function stays within 60 lines.
- [ ] **Step 4: Run every directory of the gates.** All pass; the goldens do not change.
- [ ] **Step 5: Checks and commit.** `refactor(client): the labels over the world fill views (over the world Task 3)`.

### Task 4: season1's label documents; the frame-time gate; their ported drawing goes

**Branch:** `claude/world-t4-label-documents`, from Task 3 with Task 2 merged up. Three commits: the documents with the
ported drawing still there; the measure; the ported drawing deleted.

**Files:**
- Create: `textos-del-mundo.rml`, `nombres.rml`, `barras-de-vida.rml`, `etiquetas.rcss` in season1;
  `Client/src/game/Gui/WorldLabelWindows.h`, `.cpp`; `Client/src/game/Scenes/GameSceneWorldLabels.cpp`
- Modify: `Gui/Contracts.cpp`, `contracts.md`, `Scenes/GameFrame.h`, `GameScene.cpp`, `GameStages.h`,
  `GameInterfacePass.cpp`; `Client/tools/crowd/CrowdServer.cpp`, `README.md`; season1's README, ADR 0036
- Delete: `Hud/WorldLabelsDrawing.*`; the rows it leaves stale in `canvas-sites.tsv`
- Test: `Client/tests/gui/test_season1_world_labels.cpp`, `Client/tests/render_parity/test_world_label_pixels.cpp`,
  `Client/tests/render_parity/test_label_frame_time.cpp` (new); `test_world_label_scenes.cpp`, `test_skin_files.cpp`,
  the contracts test, and those of Step 5
- Create: `Client/tests/data/world-labels/crowd.txt`

**Interfaces:**
- Consumes: Tasks 1 to 3; S2's `DocumentLayers` and `ViewFields`.
- Produces:

```cpp
class GAME_API WorldLabelWindows // model `worldLabels`; the three documents on the Projected canvas
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<WorldLabelWindows>, std::string> Open(Gui::GuiHost& host);
    void ShowTheTexts(const Hud::WorldTextsView& view, const Render::CanvasTransform& projected);
    void ShowTheNames(const Hud::WorldNamesView& view, const Render::CanvasTransform& projected);
    void ShowTheLifeBars(const Hud::LifeBarsView& view, const Render::CanvasTransform& projected);
    void Draw(WorldLabelLayer layer, const Render::CanvasTransform& projected, Render::GuiDrawList& list);
    [[nodiscard]] const Gui::GuiModel& Model() const;
};
enum class WorldLabelLayer : std::uint8_t { Texts, Names, LifeBars };
```

- The model's fields: `texts` (`text`, `x`, `y`); `monsterShown`, `monsterText`, `monsterCenter`, `monsterFont`;
  `floorNames` (`text`, `kind`, `font`, `left`, `top`); `lifeBars` (`left`, `top`, exact, and `fill`).
- `textos-del-mundo.rml`: a `mu-text` a record, `align="center"`, bold, `mode="alpha"`. `nombres.rml`: the monster's
  `mu-text` first, with `canvas="hud-top"`, `align="center"`, top 10, `mode="opaque"`; then the floor's, in the same
  mode.
  `barras-de-vida.rml`: the shadow, the frame, the back and the fill of `DrawGauge` in its green colours, as
  `grupo-vida.rml` has them in red. The elements read a record one level below its `data-for`, as there.
- `etiquetas.rcss` gives each kind its colour, as `.nombre-piso[kind="dorado"] { mu-tint: 1 0.8 0.1; }`; `conjunto` with
  `mu-text-color` and `mu-background`.
- An empty view neither fills, nor flushes, nor draws: a frame without labels costs nothing.
- `GameSceneWorldLabels.cpp`: `OpenTheWorldLabels(GameFrame&)`, `CloseTheWorldLabels(GameFrame&)`, and the ports, which
  show, flush the sprites, draw into `canvas.gui` and flush the GUI.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_world_labels.cpp`: `EachStateDrawsAsThePortedLabels` (every recorded state, both sizes; for
    `piso-300-nombres` the first 256 names), `AResizeBetweenTwoFramesPlacesItAgain` (1024 × 768 to 1600 × 900, then
    75 % and 150 %), `AnEmptyViewDrawsNothing`, `AnUnchangedViewMarksNothing`, `ASkinMayMoveTheNamesInsideTheirPlace`.
  - `test_world_label_pixels.cpp`: `EachStateHasThePortedPixels`, both backends, both sizes, 0 px.
  - `test_world_label_scenes.cpp`: `ThePressesDoWhatTheyDid`, with the documents open;
    `TheLabelsAreDrawnBetweenTheSceneAndTheHud` (after `sceneEnd`, in the order texts, names, HUD);
    `TheNextPortedPieceGetsTheSameState`.
  - `test_label_frame_time.cpp`: `TheNamesCostWhatTheGateAllows` (§ The frame-time budget).
- [ ] **Step 2: Run them and watch them fail.** Break one document on purpose and see the pixel test RED.
- [ ] **Step 3: Write the documents, the binding and the wiring.** Run the tests and every directory of the gates.
  Commit.
- [ ] **Step 4: Measure and decide.** `MU_MEASURE_CROWD=1`, both backends, on a quiet machine; it writes `crowd.txt`.
  Give the crowd server `--floor-items <n>` (it drops n items of different kinds around the hero) and run
  `crowd_stats.sh` with Alt held, once with the ported ports and once with the documents, on both backends. Over the
  rule: stop here, report the file, delete nothing (choice 2). Commit the numbers.
- [ ] **Step 5: Delete the ported drawing and move the tests onto the views** (lesson 8). What each must still say:
  - `test_health_bars.cpp`: `OnlyTheLifeStoneUnderFiveIsQueued` as it is; `EachFrameDrawsTheFirstHalfRoundedUp`: the
    view's count and what stays in the queue; `TheBarHangsUnderThePoint`: the view's place and the three clamps;
    `WithoutTheProjectionAQueuedBarStops` as it is.
  - `test_world_texts.cpp`: `EachEntryIsDrawnAboveItsPositionAndTheQueueEmpties` and
    `AnEntryOffTheScreenIsDroppedWithoutDrawing`: the records; the other two as they are.
  - `test_game_hover.cpp`: the bubbles' tests as they are; `AMonsterGetsItsNameAtTheTop` and
    `At1080pTheMonsterNameStaysOnTheScreensTop`: the monster's view and, in `EachStateHasThePortedPixels`, its canvas;
    the Alt ones: the records' order.
  - `test_floor_items_scene.cpp`: the colours become kinds, one by one; the places and the fonts stay.
  - `test_game_hud.cpp`'s `TheFifthChildDrawsHalfTheHealthBars`: the port is called at stage 5 with half the bars.
- [ ] **Step 6: Run every directory again.** The goldens' `draw` column moves only with `/tmp/prove-golden.py`'s proof.
- [ ] **Step 7: Docs, checks and commit.** `feat(client): season1's documents draw the names, the texts and the life
  bars over the world (over the world Task 4)`.

## Lane B: the cursor and the banner

### Task 5: Record the cursor and the banner before the split (tests only)

**Branch:** `claude/world-t5-record-cursor`, from the base.

**Files:**
- Create: `Client/tests/support/CursorScenes.h`, `.cpp`; `Client/tests/scenes/test_cursor_scenes.cpp`
- Create: `Client/tests/data/cursor/quads.txt`, `handoff.txt`, `after.txt`, `presses.txt`, `presses-login.txt`,
  `presses-selection.txt`; `Client/tests/data/map-banner/quads.txt`, `handoff.txt`, `after.txt`
- Modify: the CMake lists of `tests/support` and `tests/scenes`

**Interfaces:**
- Consumes: S3, S4; the front end's scripts for the login and the selection (`tests/support` on the base).
- Produces: `struct CursorState { std::string_view name; std::string_view twin; };`, `CursorStates()`,
  `DrawnCursorState(state, screen, tables)`; `BannerStates()`, `DrawnBannerState(…)`; `std::string CursorProbe(const
  GuiScene&)`: the five targets, `repairMode`, `pushCursor`, `mouseOnUi`, the dialog, the panels, `rand()`.

**The states**, at 1024 × 768 and 1920 × 1080:
- The game's cursor: `normal`, `apretado`, `no-mover`, `recoger`, `hablar-0` to `hablar-5`, `apoyarse`, `sentarse`,
  `atacar`, `atacar-asedio` (map 30), `elegido-no-atacable`, `elegido-sobre-la-ui`, `elegido-en-zona-segura`,
  `comandos`, `comandos-con-elegido`, `reparar`, `reparar-girado`, `reparar-derecho`, `dialogo-sobre-un-item` (a dialog
  wins over a picked item), `esquina` (0, 0) and `ultimo-pixel`. Each is reached as the game reaches it: the mouse on
  an actor, an item or an object, a button of the inventory, a key.
- The front end's: `entrada-normal`, `entrada-apretado`, `seleccion-normal`, `seleccion-apretado`.
- Both cursors of a frame are recorded, with the "in" and the "out" of each: the second one's "out" is what the next
  frame's stage 1 gets.
- The banner, through `ShowTheMapBanner` and the frame's own clock: `cartel-primer-paso`, `cartel-apareciendo`,
  `cartel-fijo`, `cartel-yendose`, `cartel-apagado`, `cartel-450` (the inventory open), `cartel-otro-mapa` (a change
  while it shows), `cartel-ilegible` (the previous image stays, Q-C14), `cartel-sin-imagen` (the error, Q-C23).

**The scripts:** in the game, move over the ground, press, a monster, an NPC, a floor item, a chair, the inventory, the
repair button, the commands window, a dialog with an item, an idle step. In the login and the selection, move and press.

- [ ] **Step 1: Write the states, the probe, the scripts** and the tests `TheRecordedCursorsAreThePortedOnes`,
  `TheRecordedBannersAreThePortedOnes`, `EachStateDiffersFromItsNeighbour`, `TheTwoCursorsOfAFrameAreTheSame`,
  `ThePressesDoWhatTheyDid` (three files).
- [ ] **Step 2: Run them and watch them fail; record; run again twice.** All pass.
- [ ] **Step 3: Run `scenes`; checks; commit.** `test(client): record the cursor and the map banner before they move
  (over the world Task 5)`.

### Task 6: The cursor and the banner fill views (no visible change)

**Branch:** `claude/world-t6-cursor-views`, from Task 5.

**Files:**
- Create: `Client/src/game/Ui/CursorView.h`, `CursorDrawing.h`, `.cpp` (deleted in Task 7);
  `Client/src/game/Hud/MapBannerView.h`
- Modify: `Ui/GameCursor.*`, `Hud/GameHud.h`, `.cpp` (stage 19 and the block from `:1963`), `Hud/MapBanner.*`,
  `Hud/ModuleStates.h`, `Scenes/GameInterfacePass.cpp` (`DrawTheCursor`, `UploadTheMapBanner`), `LoginScene.cpp`,
  `CharacterSelectScene.cpp`; `module-map.tsv`, `canvas-sites.tsv`
- Test: `Client/tests/scenes/test_cursor_views.cpp` (new), `test_cursor_scenes.cpp`. `ui/test_game_cursor.cpp`,
  `test_game_hud.cpp` and `test_map_banner.cpp` stay green.

**Interfaces:**
- Produces:

```cpp
// Ui/CursorView.h
enum class CursorKind : std::uint8_t
{
    Normal, Pressed, DoNotMove, PickUp, Talk, Lean, Sit, Attack, SiegeAttack, Commands, Repair, RepairTurned,
    RepairUpright
};
struct CursorView
{
    CursorKind kind = CursorKind::Normal;
    // The quad's corner on the Projected canvas; the centre, with RepairTurned and RepairUpright.
    float left = 0.0f;
    float top = 0.0f;
    float width = 24.0f;        // 24 times Ui::CursorWidthScale; the height is always 24
    std::int32_t talkFrame = 0; // 0 to 5, with Talk
    friend bool operator==(const CursorView&, const CursorView&) = default;
};
struct CursorPorts { std::function<void(const CursorView&)> show; };
// 0x5ac7da in the login and the selection.
[[nodiscard]] GAME_API CursorView FrontEndCursorOf(const Input::InputState& input, Core::PixelSize screen);

// Hud/GameHud.h: 0x5ac2d0 without its drawing.
[[nodiscard]] GAME_API Core::Expected<Ui::CursorView, std::string>
FillTheGameCursor(Ui::GameHudContext& context, const ModuleStates& states);

// Hud/MapBannerView.h
struct MapBannerView
{
    bool shown = false;
    std::string image;    // "Data/Interface/loren.tga"
    float opacity = 0.0f;
    float left = 0.0f;    // pixels of the Hud canvas's area
    float top = 0.0f;
    friend bool operator==(const MapBannerView&, const MapBannerView&) = default;
};
struct MapBannerPorts { std::function<void(const MapBannerView&)> show; };
```

- `ModuleStates` gains `const Ui::CursorPorts* cursor = nullptr;` and `const MapBannerPorts* mapBanner = nullptr;`.
  `Hud::ShowTheGameCursor(context, states)` fills, leaves Alpha and white, and shows. Stage 19 steps the fade, reads the
  world's width only while the banner is on, shows, and leaves white and Opaque, as today.
- `MapBanner` gains `std::string image`: the last one that loaded. `UploadTheMapBanner` sets it when the upload works.
- The words: `normal`, `apretado`, `no-mover`, `recoger`, `hablar`, `apoyarse`, `sentarse`, `atacar`,
  `atacar-asedio`, `comandos`, `reparar`, `reparar-girado`, `reparar-derecho`.

- [ ] **Step 1: Write the failing tests** in `test_cursor_views.cpp`: `TheViewsHoldWhatTheCursorDraws`,
  `TheSplitDrawsTheSameCursor` (every state, both sizes: quads, `after`, `rand()` of both cursors),
  `TheHandOffsAreThePortedOnes`, `EachSlotIsOneKindAndBack`, `TheWidthIsExactlyTheScaledOne` (18 at 1920 × 1080, 24 at
  1024 × 768), `TheTalkFrameWalksItsSixPlaces`, `TheBannerHoldsItsFadeAndPlace`, `TheBannerKeepsTheLastImageThatLoaded`,
  `ABannerThatIsOffDoesNotReadTheWorldsWidth`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.** `Ui/CursorDrawing` draws a `CursorView` as today, for the three scenes.
- [ ] **Step 4: Run every directory of the gates.** All pass; the goldens do not change.
- [ ] **Step 5: Checks and commit.** `refactor(client): the cursor and the map banner fill views (over the world
  Task 6)`.

### Task 7: season1's cursor and banner, in three scenes; their ported drawing goes

**Branch:** `claude/world-t7-cursor-documents`, from Task 6.

**Files:**
- Create: `cursor.rml`, `cartel-del-mapa.rml` in season1; `Client/src/game/Gui/CursorWindow.h`, `.cpp`,
  `MapBannerWindow.h`, `.cpp`; `Client/src/game/Scenes/GameSceneCursor.cpp`;
  `Client/tests/gui/data/skins/rota/cursor.rml`
- Modify: `Gui/Contracts.cpp`, `contracts.md`, `Scenes/GameFrame.h`, `GameScene.cpp`, `GameStages.h`,
  `GameInterfacePass.cpp`, `LoginSceneGui.cpp`, `CharacterSelectSceneGui.cpp`, their scenes' headers; season1's README,
  ADR 0036
- Delete: `Ui/CursorDrawing.*`; `Ui::DrawGameCursor`, `Ui::CursorQuad`; the banner's slot 0x66a and its upload
  (`Hud::UploadTheMapBanner` becomes `Hud::CheckTheMapBanner(MapBanner&, const std::filesystem::path& dataRoot)`, with
  the same two errors); `DrawTheTurningRepairCursor`; the stale rows of `canvas-sites.tsv`
- Test: `Client/tests/gui/test_season1_cursor.cpp`, `Client/tests/render_parity/test_cursor_pixels.cpp` (new);
  `test_cursor_scenes.cpp`, `test_skin_files.cpp`, the contracts test, and those of Step 4

**Interfaces:**
- Consumes: Task 6; `GameGui::FrontEndWindow<View>` with `FrontEndFields` for each view.
- Produces: `using CursorWindow = FrontEndWindow<Ui::CursorView>;` (document `cursor`, model `cursor`, Reference units,
  Projected canvas) and `using MapBannerWindow = FrontEndWindow<Hud::MapBannerView>;` (document `cartel-del-mapa`, model
  `mapBanner`, area pixels, Hud canvas).
- The model `cursor`: `kind` (word), `left`, `top`, `width` (exact), `talkFrame`. `mapBanner`: `shown`, `image`,
  `opacity`, `left`, `top` (exact).
- `cursor.rml`: one `mu-img` for each kind with `data-if`, 24 units high; six for `hablar` with the quarters (0, 0),
  (.5, 0), (0, .5), (.5, .5), (0, .5), (.5, 0); the two turned ones with `shape="rotated 45"` and `"rotated 0"`, whose
  left and top are the centre. Body with `pointer-events: none`.
- `cartel-del-mapa.rml`: one `mu-img shape="pixels"`, `rect="0 0 166 90"`, `mode="alpha"`, white with `opacity` as its
  alpha.
- `GameSceneCursor.cpp`: `OpenTheCursor(GameFrame&)`, `CloseTheCursor(GameFrame&)` for both windows. The login and the
  selection open the cursor with their own documents.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_cursor.cpp`: `EachStateDrawsAsThePortedCursor`, `EachBannerDrawsAsThePortedOne`,
    `EveryCursorSamplesAsItsSlot` (linear for Cursor to CursorDontMove, nearest for CursorID and CursorAttack2) and
    `EveryBannerSamplesAsItsUpload` (nearest, clamped), `AResizeBetweenTwoFramesPlacesItAgain`,
    `ASkinWithABrokenCursorGetsSeason1s` (the skin `rota`).
  - `test_cursor_pixels.cpp`: `EachStateHasThePortedPixels`, both backends, both sizes, 0 px, seen RED once.
  - `test_cursor_scenes.cpp`: `ThePressesDoWhatTheyDid` (three files), `TheCursorIsTheLastThingDrawn` (in each of the
    three scenes), `TheDialogItemIsBetweenTheTwoCursors`, `TheNextFrameStartsAsItDid` (the next stage 1's "in"),
    `APressUnderTheCursorReachesTheOptionsPanel` (and one on the inventory), `EachSceneOpensAndClosesItsCursor`,
    `AMapChangeShowsItsBanner` (through the packet, two maps in a row).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents, the bindings and the wiring.** The cursor's document is shown and drawn at stages
  13 and 15, each after `canvas.flushSprites()`.
- [ ] **Step 4: Delete the ported drawing and move the tests onto the views** (lesson 8):
  - `test_game_hud.cpp`: `TheCursorPicksItsSlot` (kinds), `TheTalkCursorWalksItsQuarters` (`talkFrame`, and the
    quarters in `EachStateDrawsAs…`), `TheRepairCursorTurnsWithTheClock`, `OnAWideScreenTheCursorsStaySquare`,
    `TheChosenObjectDrawsTheLeanOrTheSitCursor`, `TheAttackCursorFollowsWhetherTheChosenCanBeAttacked`: the view.
    `AnEntryWithoutItsObjectCuts` as it is. `TheNineteenthChildDrawsTheMapBannerWhileItFades`: the port at stage 19.
  - `ui/test_game_cursor.cpp`: the mouse's tests and `TheWidthScaleIsOneOnlyAt4By3` as they are; the four of the quad
    over `FrontEndCursorOf`.
  - `test_login_scene.cpp`'s `DrawsTheGameCursorLast`, `test_character_select_scene.cpp`'s
    `DrawsTheGameCursorAfterTheUi` and `TheNoticeBeforeTheListHasTheGameCursor`: the document is the last GUI flush.
  - `test_map_banner.cpp`'s `TheImageGoesToItsSlotAndAMissingOneCuts`: the view's image, and the two errors.
  - `test_world_entry.cpp` and `test_world_transitions.cpp`: as they are.
- [ ] **Step 5: Run every directory of the gates.** Goldens as in Task 4.
- [ ] **Step 6: Docs, checks and commit.** `feat(client): season1's documents draw the cursor and the map banner (over
  the world Task 7)`.

## Lane C: the damage numbers

### Task 8: Record the damage numbers, and a view for them (no visible change)

**Branch:** `claude/world-t8-damage-view`, from the base. Two commits: the recording, then the view.

**Files:**
- Create: `Client/tests/support/DamageScenes.h`, `.cpp`; `Client/tests/scenes/test_damage_view.cpp`;
  `Client/tests/data/damage/quads.txt`, `handoff.txt`; `Client/src/game/Combat/DamageView.h`
- Modify: `Combat/DamageNumberDrawing.*`; `module-map.tsv`; the tests' CMake lists

**Why a document can draw them.** Each digit is a square in front of the camera whose four corners have one depth
(`engine/Render/Billboard.cpp:40-61`), so on the screen it is an upright rectangle, and so is its texture. The fog's
colour is black (`Scenes/GameWorldPass.cpp:71`), so fog only darkens the tint, by one factor for the whole digit. The
depth test is off. What can still differ is a rounding at a pixel's edge, because the graphics card projects today and
the game would tomorrow: 0 pixels must be proved, not assumed.

**Interfaces:**
- Produces:

```cpp
// Combat/DamageView.h
struct DamageGlyphView
{
    float left = 0.0f; // area pixels of the screen, exact
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::int32_t digit = 0; // 0 to 9; MissGlyph for the word of a miss
    Render::Color tint{};   // between 0 and 1, with the fog already on it
    friend bool operator==(const DamageGlyphView&, const DamageGlyphView&) = default;
};
inline constexpr std::int32_t MissGlyph = -1;
struct DamageView { std::vector<DamageGlyphView> glyphs; };

// Combat/DamageNumberDrawing.h: 0x548eb0 without its drawing. `batch` keeps the state the ported drawing leaves it
// (Alpha, no depth test, texture 1, Eye), and its fog is read.
[[nodiscard]] GAME_API DamageView
FillTheDamage(Render::ModelBatch& batch, std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
              const Math::OriginalMatrix& view, const Render::Pass3D& pass, Core::PixelSize screen);
```

- `DrawDamage` stays, over the same glyphs' geometry, until Task 9.
- `quads.txt` holds each digit's four model vertices (place, uv, colour, as float bits) with its pass, so the pixel
  test can draw them again after `DrawDamage` is gone.

**The states**, made by the packets that make the numbers in the game (`Actors/In/MovementReplies.cpp:200-233`,
`Combat/In/CombatReplies.cpp:197`, `Combat/In/MagicAttackCount.cpp:103`), at 1024 × 768 and 1920 × 1080: `golpe` (each
type 0 to 6, on the hero and on another), `fallo` (white and grey), `doble` (three numbers, with lights below 0),
`critico`, `matar`, `cinco-cifras`, `recien-nacido` (alpha 4), `por-morir`, `tamano-15` (the smallest), `niebla-poca`
and `niebla-toda` (the siege), `kalima` (mode 2, and mode 1's limit at 350), `detras-de-la-camara`,
`cortado-por-el-borde` and `cien` (the pool full).

- [ ] **Step 1: Record** `quads.txt` and `handoff.txt` from today's drawing, with
  `TheRecordedNumbersAreThePortedOnes`. Commit.
- [ ] **Step 2: Write the failing tests** in `test_damage_view.cpp`: `EachGlyphIsWhereTheCardPutsIt` (against the
  recorded vertices through the pass's matrices, within half of 1/256 of a pixel), `TheTintIsWhatTheShaderDraws`
  (clamped to 0 and 1, then the fog), `ANumberBehindTheCameraHasNoGlyph`, `TheModesKeepTheirBands` (350 and 300),
  `TheBatchKeepsThePortedState`, `TheSelectionNeverHasANumber` (enter the game, hit, go back to the selection: the pool
  is empty in every frame it draws).
- [ ] **Step 3: Run them, watch them fail, implement, run `scenes`, `render` and `render_parity`.** All pass.
- [ ] **Step 4: Checks and commit.** `refactor(client): the damage numbers have a view (over the world Task 8)`.

### Task 9: season1's damage numbers; their ported drawing goes

**Branch:** `claude/world-t9-damage-document`, from Task 8. Starts only with Emanuel's choice 1 at A.

**Files:**
- Create: `danio.rml` in season1; `Client/src/game/Gui/DamageWindow.h`, `.cpp`;
  `Client/src/game/Scenes/GameSceneDamage.cpp`
- Modify: `Scenes/GameSceneTail.cpp` (`:266-267`), `GameFrame.h`, `GameScene.cpp`, `GameStages.h`, `Gui/Contracts.cpp`,
  `contracts.md`; `FrontEnd/SelectionWorld.*`, `CharacterSelectScene.cpp` (`:1930`); the README, ADR 0036
- Delete: both `DrawDamage`, `DamageGlyph` and `DamageDigits`. The atlas stays in slot 1: the HUD's digits use it
- Test: `Client/tests/gui/test_season1_damage.cpp`, `Client/tests/render_parity/test_damage_pixels.cpp` (new);
  `test_damage_view.cpp`, the contracts test, and those of Step 4

**Interfaces:**
- Produces: `class DamageWindow` with `Open(Gui::GuiHost&)`, `Show(const Combat::DamageView&, const
  Render::CanvasTransform&)`, `Draw(const Render::CanvasTransform&, Render::GuiDrawList&)`, `Model()`; model `damage`,
  `glyphs` (`left`, `top`, `width`, `height`, exact; `digit`; `miss`; `tint`, exact).
- `danio.rml`: in area pixels over the whole screen; a digit is `mu-img src="Data/Interface/FontTest.tga"` with
  `rect="<digit × 16> 0 16 16"`, a miss `rect="0 17 32 15"`; `mode="alpha"`.
- At `GameTailStage::Damage`: fill; with glyphs, `canvas.flushModels()`, `canvas.flushSprites()`, draw and
  `canvas.flushGui()`. The scene has not ended there, so the document is drawn at the render scale, like today's digits.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_damage.cpp`: `EachGlyphIsItsRectangleOfTheAtlas`, `AnEmptyViewDrawsNothing`.
  - `test_damage_pixels.cpp`: `EachNumberHasThePortedPixels`: every state, both backends, both sizes, at a render scale
    of 100, 75 and 50 %, over a lit background and over black, 0 px, seen RED once.
  - `test_damage_view.cpp`: `TheNumbersAreTheLastOfTheScene` (after the last model, before `sceneEnd`),
    `KalimaDrawsThemOnceAfterTheWater`, `TheNextModelGetsTheSameState`.
- [ ] **Step 2: Run them and watch them fail; write the document, the binding and the wiring.**
- [ ] **Step 3: If any state differs by a pixel**, look for the cause first (the order of the projection's operations,
  the clamp, the fog's rounding). If it cannot reach 0, stop, leave `DrawDamage` as it is and report: choice 1's B.
- [ ] **Step 4: Delete the ported drawing and move the tests onto the view** (lesson 8):
  - `test_game_draw_tail.cpp`: `DamageKeepsItsUnconditionalStateAndReportsItsLiveFrontier` (the state; the frontier goes
    with the version without an atlas), `DamageDigitsUseTheAtlasAndKeepTheirSlotsAlive` (the digits and their places);
    the three of `StepDamage` as they are.
  - `test_game_tail_textures.cpp`: `DamageGlyphBindingsResolveToTheUploadedNativeFontTestAtlas` becomes
    `test_season1_damage`'s first; `ARejectedDamageAtlasNeverPublishesAHandleOrMetadata` as it is (the HUD's digits).
  - `test_game_scene_kalima_tail.cpp`: the order of the stages, with the document's flush where the digits' run was.
  - `SelectionWorld`: the call and its parameter go; `TheSelectionNeverHasANumber` stays.
- [ ] **Step 5: Run every directory of the gates**, docs, checks and commit. `feat(client): season1's document draws the
  damage numbers (over the world Task 9)`.

## Together

### Task 10: Real-client captures and the family's docs

**Branch:** `claude/world-t10-captures`, from Task 7's with Task 4's and then Task 9's merged up. Run by the capture
agent, one capture at a time.

**Files:**
- Modify: ADR 0036 (the family's line, with the claim of § Global Constraints), season1's README (the six documents, and
  that these places are the game's)

- [ ] **Step 1: Merge the lanes**, generate `contracts.md` again, run every directory.
- [ ] **Step 2: Copy the binaries** of the base («Antes») and of this head («Después») to a scratch folder.
- [ ] **Step 3: Capture** both, with the world in black, on OpenGL and SDL GPU, at 1024 × 768 and 1920 × 1080: each
  cursor the fake server can reach, the login's and the selection's, a monster's name, Alt over floor items, a hit's
  numbers and a miss, the banner in a map change. Each binary against itself is the control. 2D pairs differ by 0
  pixels. A state the server cannot reach (the siege's life stone, a Kalima gate) is named in the PR with its offscreen
  test.
- [ ] **Step 4: `--stats`** before and after on both backends, in the crowd with Alt held, in the PR.
- [ ] **Step 5: The sheets** «Antes», «Después», «Diferencia» go to the controller for Emanuel.
- [ ] **Step 6: Commit.** `docs(client): what is drawn over the world in season1, captured (over the world Task 10)`.

---

## The end of step 6

Tasks 11 to 13 start from the head where every family of step 6 has met. They are the last tasks of the step.

**What must be true to say that nothing of the interface is ported drawing:**

1. In every recorded script of every family, once the scene has ended, a frame has only documents' flushes and 3D items.
   The one exception is the sands' and the smoke's quads, known by their textures.
2. In the real client, with the ported 2D switched off after the scene (the audit), each capture equals the capture with
   it on: 0 pixels.
3. `Ui::GameHudContext` has no sprite batch and no text drawer, so no window can draw by itself: it does not compile.
4. CI fails if a file of `game/` outside a short list names `Render::SpriteBatch` or `Render::Frame::ITextDrawer`.
5. The list, `ported-drawing.tsv`, has only the exceptions that Emanuel has seen: the sands and the smoke, the login's
   and the selection's backgrounds, and what choices 1 and 2 left (none, with this plan's picks).
6. season1's README names every document with its piece, `contracts.md` every model, and ADR 0036 says "step 6 done".

### Task 11: The audit: only documents draw

**Branch:** `claude/step6-t1-audit`.

**Files:**
- Create: `Client/tests/support/GuiAudit.h`, `.cpp`; `Client/tests/scenes/test_gui_audit.cpp`;
  `Client/src/app/App/AuditFrameTarget.h`, `.cpp`
- Modify: `Client/tests/support/GuiScenes.cpp` (every frame of a script is audited); `Client/src/app/App/CommandLine*`,
  `CommandLineValues.h` (beside `--skin`, `:32`), `Client/README.md`; what the audit finds

**Interfaces:**
- Produces:
  - `std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name);`: a
    line for each `Quad` or `Text` event after `RecordedFrame::sceneEnd` whose texture is not in
    `Assets::SandTextureSet`. Empty is right.
  - `--audit-gui`, in development builds only (`SkinFolderBuild`, `app/App/SkinBuild.h:11`): `AuditFrameTarget` wraps
    the real frame target and, after `endScene`, drops the sprite batch's commands that are not the sands'. It logs each
    dropped texture once.
- The two leftovers known today, settled here unless their family did it first:
  - `Messenger/LetterPortrait.cpp:832` (`DrawTheBlankPortrait`, the letter's empty frame): it goes to the letter's
    document (family 4c), with its quad recorded first;
  - `Ui/Widget.cpp:54` (`DarkenTheWholeScreen`), called at `CharacterSelectSceneGui.cpp:66` only for the state it leaves
    in the batch: the call and the function go once nothing reads that state.

- [ ] **Step 1: Write the failing tests** in `test_gui_audit.cpp`: `APortedQuadAfterTheSceneIsFound`,
  `APortedTextAfterTheSceneIsFound`, `TheSandsAreNotFound`, `WhatIsBeforeTheSceneEndIsNotFound`,
  `TheUiItemsAreNotFound` (3D), `TheAuditTargetDropsThemAndLogsOnce`, `AReleaseBuildHasNoAuditOption`.
- [ ] **Step 2: Implement, and turn the check on in `GuiScene`.** Every family's `ThePressesDoWhatTheyDid` now audits
  its frames. Fix what appears, each leftover recorded before it moves.
- [ ] **Step 3: Give each document an audited frame.** The PR lists every document of season1 with a script that draws
  it; one without gets a script. Two more: Tarkan's sands with the inventory open, and the login's credits.
- [ ] **Step 4: Capture** with and without `--audit-gui` on both backends at 1920 × 1080: the login, the selection, and
  in the game the bar with the inventory, the shop, a dialog, the chat, a tooltip, the guild, the options and Alt. 0 px.
- [ ] **Step 5: Run every directory, checks, commit.** `test(client): the audit finds no ported interface drawing (step
  6, closing 1)`.

### Task 12: The HUD's context cannot draw

**Branch:** `claude/step6-t2-context`, from Task 11. No visible change. Alone: it touches most of the HUD.

**Files:**
- Modify: `Client/src/game/Ui/GameHudContext.h`, `UiCanvas.*` (`HudCanvasScope`), every module that writes a colour or a
  blend for the next ported piece, `Scenes/GameInterfacePass.cpp`, `Items/` (the 3D items' flush)
- Delete: `Ui/HudText.*`'s and `Ui/HudPrimitives.*`'s drawing, `Ui/GameWindowDrawing.*`, `Ui/OldWindowDraw.*`,
  `Ui/Button.cpp`'s label, `Ui/Widget.cpp`'s drawing, and each helper nobody calls
- Test: the existing suites; `Client/tests/ui/test_hud_canvas_scope.cpp`

**Interfaces:**
- `Ui::GameHudContext`: `sprites` and `text` go. In their place, `Render::Text::ITextMeasure& measure;`,
  `Core::PixelSize screen;` and `Render::Canvas canvas;`. `HudCanvasScope` changes the canvas and the mouse only.
- `Hud::DrawTheSands(Render::SpriteBatch& sprites, …)`: stage 1, called with the frame's batch by its stage alone.
- The writes that other code reads stay (`dcFont`, `textColors`, the measures: they decide sizes and `after` lines). The
  writes to the batch go: nothing ported follows them any more.
- `handoff.txt` of each family goes with its tests: they pinned a state that nobody reads now. The PR lists them.

- [ ] **Step 1: Take `text` out**, module by module, one commit each (`Hud`, `Items`, `Chat`, `CastleSiege` and
  `Events`, the rest). After each: build and run `scenes` and `ui`.
- [ ] **Step 2: Take `sprites` out**, the same way. A build error is a leftover: it gets its view, not a cast.
- [ ] **Step 3: Delete what has no caller**, constants included. `canvas-sites.tsv` keeps only the exceptions' rows.
- [ ] **Step 4: Run every directory.** Every `quads`, `presses` and pixel test passes unchanged; the goldens do not move
  except by `/tmp/prove-golden.py`'s proof.
- [ ] **Step 5: Checks and commit.** `refactor(client): the HUD measures and shows, and cannot draw (step 6, closing
  2)`.

### Task 13: CI keeps it so, and step 6 is done (the last task)

**Branch:** `claude/step6-t3-done`, from Task 12.

**Files:**
- Create: `Client/tools/architecture/check_ported_drawing.py`, `ported-drawing.tsv`, `test_check_ported_drawing.py`
- Modify: `.github/workflows/ci.yml` (beside `check_canvas_sites.py`, `:271`); `docs/adr/0036-rmlui.md`; season1's
  `README.md`; `contracts.md` if it changed; `docs/CODING_RULES.md` (one line: the interface is drawn by documents)

**Interfaces:**
- `ported-drawing.tsv`: `file`, `what`, `address`, `why`. Its rows: the HUD's sands and smoke; the login's and the
  selection's backgrounds and sands; the canvas's own plumbing (the scenes' files that hand the batch over); and what
  choices 1 and 2 left, if anything.
- `check_ported_drawing.py --src Client/src --table …`: a file under `game/` whose code (comments out, as
  `check_rounded_math.code_of` does) names `SpriteBatch` or `ITextDrawer` and has no row is `UNLISTED`; a row whose file
  names neither is `STALE`; a row without `address` or `why` is `BAD`. It exits 1 with any.

- [ ] **Step 1: Write the failing tests** in `test_check_ported_drawing.py`: an unlisted file, a stale row, a bad row, a
  name only in a comment, `ITextMeasure` alone (allowed), a clean tree.
- [ ] **Step 2: Implement it, add it to CI, and see it red once** over a scratch copy where a window uses a batch.
- [ ] **Step 3: The docs.** ADR 0036: "Step 6 done", with the six points above, each with the test or the check that
  holds it, the exceptions by name, and the frame time of Tasks 4 and 10. The README's table of documents: file, piece,
  canvas, model, and whether its places are the skin's or the game's. The roadmap's rows are marked done.
- [ ] **Step 4: Read the six points once more against the head** and write the evidence of each in the PR. If one is not
  true, the step is not done: say which and stop.
- [ ] **Step 5: Checks and commit.** `docs(client): nothing of the interface is ported drawing: step 6 is done (closing
  3)`.

## Open questions

- Whether OpenGL and SDL GPU round a digit's projected edge as the game's own arithmetic does is not known until Task
  9's `EachNumberHasThePortedPixels` runs. That is why the lane is alone and may be dropped.
- After Task 12, many textures of the original are still uploaded to slots that nobody draws. Taking them out of the
  loading lists is a follow-up, not part of step 6: it needs its own measure of the loading time and memory.

## Self-review (2026-12-23)

- **Coverage.** The roadmap's six documents are Tasks 4, 7 and 9. Its needs: record lists on the Projected canvas (Task
  4), exact floats for the numbers (Task 8), the cursor's square width (Task 6). Its risks: the crowd's frame time
  (Tasks 2 and 4), the order of 3D and labels (`TheLabelsAreDrawnBetweenTheSceneAndTheHud`,
  `TheNumbersAreTheLastOfTheScene`), the cursor last (`TheCursorIsTheLastThingDrawn`). Its behaviour (a target's
  cursors, a hit's numbers, a map change's banner) is in the scripts of Tasks 1, 5 and 8 and the captures of Task 10.
  The spec's audit mode is Task 11.
- **Names.** `ShowTheWorldTexts`, `ShowTheHover`, `ShowTheHealthBars` (Task 3), `FillTheGameCursor`, `FrontEndCursorOf`
  (Task 6) and `FillTheDamage` (Task 8) are the ones the later tasks use. Each lane has its own recorder, so the four
  tasks of wave 1 create no file twice.
- **Review Focus.** Each of the five has its tests in the task that owns the code.
- **Not measured, only read:** nothing was built or run for this plan. The cost of a record, the 0 pixels of the damage
  numbers and the hand-offs' values are what Tasks 2, 9, 1 and 5 find out.
