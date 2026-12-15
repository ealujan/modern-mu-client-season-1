# Chat, notices and balloons in season1 (interface step 6, family 5, lane C) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The chat log, the chat input, the message area and the centred notices (in the game, the login and the
selection), the HUD's notices (status icons, the hero's warnings, the macro time, the Slide.bmd banner) and what is
drawn over the heads (chat bubbles with their names, personal shop signs) are drawn by season1 documents filled from
view models, pixel-identical to today, and their ported drawing is deleted. Then one planned visible change: the chat
log stops cutting words (overview call 11), shown to Emanuel in pictures before the chat's documents task.

**Architecture:** Each piece's module fills a plain view at the point where it is drawn today, with the ported reads,
`rand()` and writes in their order (the measures in 0x77f31b8, the DC's font, the text colours, the blink counters,
the boxes the clicks read), and hands it to its documents through ports kept in its runtime state. The chat log's
clicks read a layout of offsets (`Kernel::ChatLogLayout`, S5) written at its draw point from the documents' zones; the
input's two EDITs take their rectangles from its document, with `Ui::OpenWindowZones` because the input opens and
closes with Enter. Bubbles, signs, message rows and notices stay placed by the game: their documents draw where the
data says. `game/Gui` binds the views through `GameGui::DocumentLayers` (S2) and draws each document by flushing the
sprites and the GUI, as the bar does.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ Non-goals: "the 180-pixel chat
window that cuts words (fixed when its family moves)"; § The design 1 to 4; § Order of work step 6; § Testing). The
roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md` (§ 5, calls 6 and 11, lane C, S1 to S8, § Pictures,
§ What every family plan carries). The starting outline is the last section of
`docs/superpowers/plans/2026-12-14-family-social.md`. The shape is the social plan's and the front end's
(`claude/family-front-end-plan:docs/superpowers/plans/2026-12-14-family-front-end.md`). The copy (`7645886`,
`Client/assets/Spike/identical/messages.rml`, `notices.rml`, `chat-log.rml`, `chat-input.rml`, `world-labels.rml`,
`hero-warnings.rml`, `status-icons.rml`, `macro-time.rml`, `slides.rml`; layers 31 to 36, 60, 61 and 65 of
`RmlSpike.cpp`) is read for technique, never merged. Where the copy recorded pieces, this plan binds views.

**Measured on:** lane C's head `b81c9f70` (social Task 8, part 2) and lane B's head `12c760b4`
(`claude/fe-t8-loading-documents`).

## Calls this plan makes (Claude's, for Emanuel to check)

1. **`Ui/Notices.cpp` and `Ui/NoticeWindow.cpp` are not this family's.** They are the login's and the selection's
   notice box, which the front end (lane B, Task 4) already moved to `aviso.rml`. The roadmap's row for family 5 is
   corrected here. This family moves `Ui/MessageArea.cpp`'s two pieces: the message area (0x5554e0) and the centred
   notices (0x554810), in the three scenes that draw them (game, login, selection).
2. **The two lanes meet in Task 1.** The message area at the login and the selection, and the front end's shared
   machinery (`Ui::OpenWindowZones`, `Assets::SamplingOfArt`, area-pixel windows, `ExpectTheSameVerticesAsTheRecordedTexts`),
   are on lane B only. Task 1 merges `main` if lane B has merged by then, otherwise `claude/fe-t8-loading-documents`
   at its head; until lane B merges, Task 1's PR shows lane B's diff, and its body says so.
3. **Four groups, each split, then documents** (spec § Order of work: two PRs per family; social call 11's split by
   window group): the chat (log and input), the messages (area and centred notices), the HUD's notices (status icons,
   the hero's warnings, the macro time, the slide banner) and over the heads (bubbles and shop signs). Two
   recording tasks come first, touching only tests (lesson 1). The word-cut fix is the last task.
4. **Documents and models.** `chat.rml` (model `chatLog`), `chat-entrada.rml` (`chatInput`), `mensajes.rml` and
   `avisos-centro.rml` (`messages`), `estados.rml`, `avisos-heroe.rml` and `macro.rml` (`heroNotices`),
   `marquesina.rml` (`slides`), `globos.rml` (`bubbles`), `carteles.rml` (`shopSigns`). The centred notices are
   `avisos-centro.rml`, not the outline's `avisos.rml`, so they do not sit beside the login's `aviso.rml` with a
   one-letter difference. Each canvas gets its own document: the status icons are on LeftTop, the warnings on
   RightTop, the macro and the banner on Hud.
5. **Three new `mu-text` modes, no new RCSS property** (Task 1):
   - `align="end"`: `Render::Text::EndingAt`, 0x554180's mode 4, for the helper's and the summon's names. Family 2
     (lane A) reuses it.
   - `clip-left`: 0x467060's mode 6, for the slide banner.
   - `boxed`: 0x553e50 and 0x554000, for the bubbles' and signs' lines, with prefix columns, a prefix colour and the
     y clamp.

   Kinds map to colours in the RML with data expressions, as the front end's balloons do (`item.nameKind == 'ctl01' ?
   … : …`). So the skin decides the colours and the game gives words.
6. **The chat log's clicks take a layout.** `Kernel::ChatLogLayout` holds each box 0x45d760, 0x45d990 and 0x479960
   test, as an offset from the edge it hangs from today. It is written at the log's draw point from `chat.rml`'s
   zones. The corner stays the step's (the placement round, 0x637036..0x637056), so a frame never sees a stale corner.
   The input's two EDIT rectangles (`OldEdit::base`) are written at stage 22 from `chat-entrada.rml`'s zones, through
   `Ui::OpenWindowZones` (lesson 7): after each Enter that opens the input, the original's boxes until its first draw.
7. **The game places what it computes.** Bubbles, signs, message rows and notices stay placed by the game. The
   documents draw them where the data says, and their clicks keep reading what the fills write: a bubble's
   +0x278..+0x284, a sign's +0x48..+0x54, the message rows' widths. A skin restyles these; it does not move them. Step
   5's guide says so.
8. **The status icon's help stays the tooltip family's.** Family 6 owns `Tooltips::DrawTheTooltipBox`. Its reads (the
   own record's and the skill's accesses, with their `rand()`) stay in the fill's loop at the icon's turn. Its box is
   drawn right after `estados.rml`. The box starts at y 0x1d and the icons end at 25, so the order between them
   changes no pixel.
9. **The word-cut fix** (overview call 11) is the last task (Task 13), so the chat documents' parity stays exact. Its
   pictures are made in Task 5 from the ported drawing and reach Emanuel before Task 6. The fix itself is in § The
   word-cut fix below.
10. **The fix covers the game's chat log only.** The other callers of `Ui::WrapByWidth` keep the original's cut. They
    are a friend's chat (`charla.rml`), a letter's body, the old message boxes, the guild's notice and the window
    list. The message area, the centred notices and the bubbles already cut at a space (`Ui::SplitInHalf`, Emanuel
    2026-12-11). Emanuel can ask for the rest by name.
11. **No text is lost.** A message takes as many log lines as it needs; today it is cut to two and the rest is dropped.
    The log's scroll keeps today's arithmetic (one step per message, not per line): see § Open questions.
12. **Where the ports live** (overview call 8). The chat's, the messages' and the bubbles' ports go in
    `Chat::ChatRuntime`, by value (social ruling T2-1). The HUD's notices', the banner's and the signs' go in
    `Hud::ModuleStates` as pointers set per frame, as `friendIcons` does: the signs' module (`PersonalShop`) has no
    runtime state the HUD holds, and `Kernel` cannot hold a view type from layer 9.
13. **Kinds are Spanish words** (lesson 12), each named for what decides it. `contracts.md` gets the full lists:
    - chat types 0 to 6: `susurro`, `sistema`, `error`, `charla`, `grupo`, `gremio`, `aviso-gremio`;
    - the log's controls: `normal`, `encima`, `apretado`, `arrastrado`, `apagado`;
    - notices: `resaltado`, `encendido`, `apagado`;
    - durability: `rota`, `casi-rota`, `muy-gastada`, `gastada`;
    - a bubble's name colour by +0x64: `npc`, `heroe`, `heroe-menor`, `comun`, `aviso-pk`, `asesino`,
      `asesino-mayor`;
    - a bubble's relation by +0x370 (0x513270, 0x5132a0): `propio`, `aliado`, `rival`, `otro`. Task 11 checks the
      names against the values and renames any that do not fit, in its PR.
    - A text's colour that comes as content stays data, as the inventory's zen does: the slide banner's queued colour,
      and the colours a type-6 row inherits.
14. **A frame-time gate for the crowd** (lesson 9). With 40 talking characters and 8 shop signs at 1920 × 1080, the
    documents' median frame time may exceed Task 3's ported baseline by at most 1.0 ms, on OpenGL and on SDL GPU. Past
    that, Task 12 stops and reports with its numbers. The fallback is one element that draws every bubble from the
    record list, and Emanuel chooses.
15. **Pictures.**
    - Before Task 4, the family's dark picture (overview § Pictures), with the labels «Chat», «Entrada del chat»,
      «Mensajes», «Avisos del centro», «Íconos de estado», «Avisos del héroe», «Tiempo de macro», «Marquesina»,
      «Globos» and «Carteles de tiendas», and the line "Se ve igual; después se puede cambiar desde la piel."
    - Before Task 6, the word-cut before and after (Task 5).
    - After Tasks 6, 8, 10 and 12, the before, after and difference sheet.
    - After Task 13, the real client's before and after of a long line.

## The word-cut fix

**What the original does.** 0x555190 adds every message to the log through 0x45bb20. With 20 bytes or more between the
name and the text, 0x45bb20 calls `0x459c70(text, 2 × 0x100, 0xb4, 2, 0x100, 0, 0)` (`Ui::WrapByWidth(text, …,
ChatWrapWidth, 2, 0)`).

- It finds each line's length in bytes by halving jumps, until the line measures within 4 of 180 reference columns
  (`TheCountThatFits`). It cuts there, whatever byte that is, so a word is split between two lines.
- It keeps two lines. A text that needs a third loses the rest silently: `WrappedText::result` says so, and nobody
  reads it.
- The name goes on the first line only and is not part of the 180.

**The fix** (Task 13; the other callers of `WrapByWidth` keep it as it is, call 10). `Ui::WrapAtWords` cuts the same
way and stops at the same measure, then moves the cut back to a space:

1. Today's count `n` for the line comes from `TheCountThatFits`, unchanged: no line measures more than it does today.
2. The cut moves back to the last space at an index `s` in `[1, n]` of what is left of the text. The line is
   `rest[0, s)` and the next one starts at `s + 1`: one space goes in neither line, as in `SplitInHalf`. Index `n` is
   the first byte that did not fit; if it is a space, the line keeps all `n` bytes.
3. With no space in `[1, n]` (one word longer than a line), the cut stays at `n`, as today.
4. The text takes as many lines as it needs (call 11), all 180 wide with no indentation, as the second line is today.
   Bytes are Windows-1252 letters, one each (Q-C67).
5. What does not change:
   - the 20-byte threshold;
   - a text that fits in one line stays one entry;
   - the name on the first line only;
   - each line pushed to the front in order, so the last line is the newest row, at the bottom;
   - an empty line is not added;
   - `TrimTheLog`;
   - the selection reset;
   - the scroll's one step per message;
   - the measure on the Left canvas's area at the moment the message arrives (`MessageSinkOf`).

## Global Constraints

- season1 stays identical until Task 13: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in
  black, and "packets, state and `rand()` equal to those recorded with the ported window". Task 13 changes the chat
  log's lines only, and no packet.
- "The model is filled at the point of the frame where the window is drawn today." Each fill keeps today's reads and
  writes, in order. These include:
  - the text measures in 0x77f31b8 and 0x77f31bc (`HudState::arrowsTextWidth`, `arrowsTextHeight`). The writers are
    the message area, the notices, the ammo texts, the macro, the whisper names (empty ones too) and the bubbles
    (`boxWidth`, `boxHeight`).
  - `hud.dcFont` and `hud.textColors` as each piece leaves them;
  - the blink counters (`ChatLogFrame::blink`, `MessageFrameState::areaBlink` and `noticeBlink`, each once per drawn
    frame);
  - `ChatLogFrame`'s height, bar, buttons' alpha and Crywolf y;
  - the rows' widths (`MessageFrameState::widths`);
  - a bubble's +0x278..+0x284 and `clampBoxes` (0x77f3b66, which is `hud.durabilityWarning`);
  - a sign's +0x48..+0x60 and the map's +0x10 count;
  - `ItemState::warning` and `hud.durabilityWarning`;
  - the slide queues' opacity, scroll and dropped chunks;
  - every `rand()`: the world width's queries (the macro, the arrows, the helper, the durability and the signs), the
    own record's accesses (the status help, the arrows' counts, the helper's fill) and `PickASlide`.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations (`Kernel` 7, `Ui` 8, `Chat`, `PersonalShop` and
  `Hud` 9, `Gui` 10, `Scenes` 11).
- "The intent runs at the point of the game's step where the click fires today, so packets and their order are the
  same." Every document of this plan takes no input (`pointer-events: none` on its body); the keys stay the game's.
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it."
- The pixel claim, word for word in ADR 0036 and each documents PR: "every recorded state, art pixel for pixel
  offscreen, 0 px on OpenGL and on SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080; the texts vertex by vertex
  (`ExpectTheSameVerticesAsTheRecordedTexts`)". Each pixel test is shown RED once by breaking a document on purpose
  (lesson 5).
- Art read through `straight:` is in `Assets/ArtSampling.h`'s sets (lesson 6).
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`) and its test fails when it differs.
- MuMain has no license: its behavior only, never its code or RCSS. Look RmlUi and SDL APIs up with Context7. The
  attribute selectors this plan names (`[kind=susurro]`) and `data-attr-*` were checked for 6.3.
- CI's Debug build is `-Werror`. On every changed file: `clang-format-18 -i`; `/tmp/gui-kit/werror-full<suffix>.py` on
  every `.cpp`; `clang-tidy-18 -p <build> -quiet -checks='-*,misc-include-cleaner'` on every `.cpp` and `.h` (tests'
  too, with the extra arguments in `/tmp/gui-kit/agent-rules.md`); `bash /tmp/gui-kit/checks.sh <worktree>` (functions
  of at most 60 lines). `git diff --cached | grep -c local-stub` prints 0.
- Suites by directory (lesson 10): `gui`, `ui`, `scenes`, `render_parity`, `protocol`, `characterization`, `app`.
  Goldens' `draw` column changes only with `/tmp/prove-golden.py`'s proof.
- One PR per task, each on the previous task's branch (`claude/chat-t<N>-<topic>`); commits end with the session's
  two trailer lines; merges between task branches go up (`git merge --no-edit`), never rebase.

## Review Focus

1. **The chat opened with Enter and clicked in the same breath.** The first step after Enter reads the message field's
   original box (193, 422, 180 × 14) until the input's first draw. After that it reads the document's box. A skin
   that moves the field moves its click from the next frame on. Tests: Task 4's `AChatJustOpenedUsesTheOriginalBoxes`
   and Task 6's scene run of it.
2. **Accented letters in chat lines, whisper names, notices and bubbles.** Examples: "Ñandú" as a name, "¿Vamos a
   Devias mañana?" as a line. They reach the screen in the same letters. The word wrap counts Windows-1252 bytes, not
   UTF-8, so "mañana" is six letters wide. Tests: each views task's `TextsComeComposedInUtf8`, and Task 13's
   `AnAccentedLetterIsOneByteOfTheCut`.
3. **A crowd over the heads.** Forty bubbles that overlap and press against the screen's edges, plus eight signs: each
   lands where the ported code put it. A right click on a bubble that the overlap pass moved still reaches its
   whisper, and the frame time stays within call 14. Tests: Task 11's `TheBoxesTheClicksReadAreWritten`, Task 12's
   `ARightClickOnAMovedBubbleWhispers` and `TheCrowdStaysWithinItsFrameTime`.
4. **The ported piece after each document** gets the `SpriteBatch` colour, blend, alpha test and texture the deleted
   code left. In the game:
   - the event object (stage 11) after `macro.rml`;
   - the duel score after `carteles.rml`;
   - the battle clock (16) after `marquesina.rml`;
   - the windows (18) after `chat.rml`;
   - the meters' document after `chat-entrada.rml`;
   - the overlays after the messages.

   At the selection, the balloons need Alpha coming in after the messages (front end final review, Minor 1). Tests:
   each documents task's `TheNextPortedPieceGetsTheSameState`, and Task 8's `TheSelectionBalloonsGetAlphaAfterTheMessages`
   over the selection's real frames, including one with no message.
5. **The chat log on both canvases.** Out of its window it is on LeftTop, in its window on Left (F3 30, F4). Check it
   at an interface size of 75 % and 150 % and after a resize: its rows, bar and buttons stay where the ported log put
   them, and a press one pixel inside and one outside each arrow, the thumb, the top edge and each button picks what
   the ported rectangle picked. Tests: Task 6's `TheLogsLayoutIsTheOriginals` at every pixel of its band, and the edge
   pairs in `presses.txt`.

## Where this plan meets other work

- **Lane C, social Task 8** (in progress when this plan was written; the family starts from its final head):
  - `Ui::OldDraw::DrawTheOldEdit` and `ViewOfTheEdit` stay: Task 8 keeps them, and families 7, 8 and 3 still call them.
    This plan's chat input stops calling them in Task 6.
  - Shared files, each change additive: `GameInterfacePass.cpp` (the old windows' stage beside the messages' stage),
    `Contracts.cpp` and `contracts.md` (generated again on a merge), `skins/season1/README.md`, `GameScene.cpp`,
    `GameFrame.h` and `Client/tests/support/GuiScenes.*`.
  - The harness's `Gesture::Held`, `ScenePress::frames`, `GuiScene::EnableTheChatRooms`, `TakeTheChatRoomBytes` and
    `PressStep::sent` come with social Task 7's fix round (9fc9ce2d), merged into Task 8.
- **Lane B, the front end**: Task 1's merge (call 2). Task 8 wires the messages into `LoginSceneGui.cpp` and
  `CharacterSelectSceneGui.cpp`.
- **Lane A**: `PersonalShop/ShopSigns.cpp` (Tasks 11 and 12) shares the `PersonalShop` module with family 3's personal
  shop window, but no file. `mu-text`'s `align="end"` (Task 1) is the one family 2 needs: whichever lands first, the
  other uses it.
- **Families 6, 8 and 10**:
  - Family 6 keeps the status help's box (call 8).
  - Family 8 keeps stage 11 (the event countdown) and 16 (the battle clock), between this plan's documents.
  - Family 10 keeps `Hud/WorldTexts`, `GameHover` and the health bars (stage 5). The names over the heads that
    0x5a9050 draws (name-only bubbles) are this plan's.

## Files

| Where | What |
| --- | --- |
| `engine/Gui/Season1/MuText.*` | `align="end"`, `clip-left`, `boxed` (Task 1) |
| `Client/tests/support/GuiParity.*` | `ExpectTheSameVerticesAsTheRecordedTexts`, moved from the front end's support (Task 1) |
| `Client/tests/support/ChatScenes.*`, `HudNoticeScenes.*` (new) | the states, probes and scripts of Tasks 2 and 3 |
| `game/Kernel/WindowLayouts.h`, `HudState.h` | `ChatLogLayout`; `HudState::chatLogLayout` |
| `game/Chat/ChatViews.h` (new), `ChatDrawing.*` (new, deleted in Task 6), `ChatLogDraw.*`, `ChatRuntime.h` | the chat's views, fills, ports |
| `game/Ui/ChatLogWindow.*`, `ChatInput.h` | the steps read the layout; the input's zones |
| `game/Ui/ChatLog.*` | `WrapAtWords` (Task 5), wired in `AddToTheLog` (Task 13) |
| `game/Ui/MessageViews.h` (new), `MessageDrawing.*` (new, deleted in Task 8), `MessageArea.*`, `game/Chat/GameMessages.*` | the messages' views and fills |
| `game/Hud/HeroNoticesView.h` (new), `HeroNoticesDrawing.*` (new, deleted in Task 10), `GameHud.cpp`, `ModuleStates.h` | the HUD's notices |
| `game/Ui/SlideBanner.*`, `SlidesView.h` (new), `SlidesDrawing.*` (new, deleted in Task 10) | the banner's view and fill |
| `game/Chat/BubblesView.h` (new), `ChatBubbleDraw.*`, `BubblesDrawing.*` (new, deleted in Task 12) | the bubbles |
| `game/PersonalShop/ShopSignsView.h` (new), `ShopSigns.*`, `ShopSignsDrawing.*` (new, deleted in Task 12) | the signs |
| `game/Gui/ChatWindows.*`, `MessageWindows.*`, `HeroNoticeWindows.*`, `BubbleWindows.*` (new), `Contracts.cpp` | the bindings |
| `game/Scenes/GameSceneChat.cpp`, `GameSceneMessages.cpp`, `GameSceneHudNotices.cpp`, `GameSceneBubbles.cpp` (new), `LoginSceneGui.cpp`, `CharacterSelectSceneGui.cpp`, `GameScene.cpp`, `GameFrame.h` | opening the documents, the ports |
| `Client/assets/Interface/skins/season1/`: the ten documents of call 4, `chat.rcss`, `avisos.rcss`, `globos.rcss` | season1 |
| `Client/tests/data/chat/`, `messages/`, `hud-notices/`, `heads/` (new) | the data that outlives the ported drawing |
| `Client/docs/research/07-quirks-y-bugs.md` | the original's cut and MuRet's fix (Task 13) |

## Execution: waves and overlap rulings

The PRs stack in task order. Execution runs in waves where files do not meet:

| Wave | Tasks | Overlap ruling |
| --- | --- | --- |
| 1 | 1 | — |
| 2 | 2 ∥ 3 | Both touch only tests, at Task 1's head. Task 2 owns `ChatScenes.*` and any change to `GuiScenes.*`; Task 3 owns `HudNoticeScenes.*` and merges Task 2 up if it needs a `GuiScenes` change. |
| 3 | 4 ∥ 5 ∥ 7 | Task 5 touches `Ui/ChatLog.*` and one picture test. Task 7 touches the messages' files. Task 4 touches the chat log and input. Each meets the others in `Chat/ChatRuntime.h` (each adds one ports field), so they merge up. |
| 4 | 6 ∥ 8 ∥ 9 | Task 9 meets Task 6 in `Hud/GameHud.cpp` (stages 6 to 10 and 15 against 17 and 22) and `ModuleStates.h`. Task 8 needs lane B (Task 1). |
| 5 | 10 ∥ 11 | They meet in `GameHud.cpp` (stages 12 and 13 against 6 to 10 and 15) and `ModuleStates.h`. |
| 6 | 12, then 13 | Task 13 waits for Task 6 (the chat documents) and Emanuel's answer to Task 5's pictures. |

At most one real-client capture runs on the machine at a time (lesson 11), on a copy of the binaries (main and its
`.so`) in a scratch folder.

---

### Task 1: The lanes meet; `mu-text` gains three modes

**Branch:** `claude/chat-t1-machinery`, from `claude/social-t8-old-documents`'s final head.

**Files:**
- Merge: `main` if lane B has merged, otherwise `claude/fe-t8-loading-documents` (call 2), in its own merge commit.
- Move: `Tests::ExpectTheSameVerticesAsTheRecordedTexts` from `Client/tests/support/FrontEndScenes.h` and
  `FrontEndStates.cpp` to `GuiParity.h` and `.cpp`. Its callers keep their calls.
- Modify: `Client/src/engine/Gui/Season1/MuText.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/season1/textos-modos.rml` (one `mu-text` per mode, bound to a test model)
- Test: `Client/tests/gui/test_season1_text_modes.cpp` (new)

**Interfaces:**
- Consumes: S3 (`VerticesOf`, `ExpectTheSameVertices`), `Render::Frame::TextCacheDrawer`, `Render::Text::EndingAt`,
  `ITextDrawer::DrawClippedAtLeft` and `DrawBoxed`, `Render::Text::BoxShape`.
- Produces: `mu-text` attributes. They combine with `font`, `text-color`, `background`, `mode`, `canvas` and the
  window's units as the existing ones do:
  - `align="end"`: the text ends at the element's left, `Render::Text::EndingAt` on the canvas's area (0x554180's
    mode 4).
  - `clip-left="<x>"`: 0x467060's mode 6, as `DrawClippedAtLeft(x, top, …)`. With a negative x, the text shifts −x
    DIB columns and draws from the element's left with `cx + x` columns. With x ≥ 0 it draws as without it. x is the
    game's number, in the units `DrawClippedAtLeft` takes (Q-C519).
  - `boxed="<width> <rows>"`, with `prefix-columns="<n>"`, `prefix-color="aabbggrr"` and `clamp-y="0|1"`: one bubble
    or sign line, as `DrawBoxed(left, top, text, style, BoxShape{width, rows, n, prefix-color}, clamp-y)`. Left and
    top are in the window's units: area pixels in an area-pixel window, as the balloons are. With empty text, only
    the background.
  - Each wins over `align` and `box`, as `columns` does. `boxed` wins over `clip-left`.

- [ ] **Step 1: Merge the other lane.** Resolve conflicts:
  - `contracts.md`: generated again;
  - `README.md` and `GameScene.cpp`: both sides' lines kept;
  - `GuiParity` and `GuiScenes`: the union of both;
  - `MuText`: both lanes' modes, `columns` and `align="label"`.

  Build everything. Run every suite by directory: all pass. Commit the merge alone (`git merge --no-edit`), then move
  the helper in a second commit.
- [ ] **Step 2: Write the failing tests** in `test_season1_text_modes.cpp`, parametrized over {1024 × 768, 1920 × 1080}
  × {100 %, 150 %} and a grown canvas:
  - `AnEndAlignedTextEndsWhereTheDrawerEndsIt`: "Ángel guardián" and an empty text, against `TextCacheDrawer`'s draw
    at `EndingAt(x, …)`, vertex by vertex.
  - `AClippedTextDrawsAsDrawClippedAtLeft`: x at −37, 0 and 12, in the normal and bold fonts.
  - `ABoxedLineDrawsAsDrawBoxed`: four cases:
    - a 118-column line of two rows with a 40-column prefix in 0xff00ffc8;
    - the same with `clamp-y`;
    - an empty line (background only);
    - a 1280-column box (Q-C521).
  - `TheModesWinOverAlign`.
- [ ] **Step 3: Run them and watch them fail.**
- [ ] **Step 4: Implement the three modes in `MuText`.** Draw through the services' drawer, as `columns` does. Keep
  each function within 60 lines.
- [ ] **Step 5: Run `test_season1_text_modes` and the `gui` suite.** All pass.
- [ ] **Step 6: Docs, checks and commit.** `MuText.h`'s header comment gets the three modes. The season1 README lists
  them. `feat(client): mu-text ends, clips and boxes texts as the bubbles and banners draw them (chat Task 1)`.

### Task 2: Record the chat and the messages before the split (tests only)

**Branch:** `claude/chat-t2-record-chat`, from Task 1. The source is Task 1's, before any split.

**Files:**
- Create: `Client/tests/support/ChatScenes.h`, `.cpp` (states, probe, scripts)
- Create: `Client/tests/data/chat/quads.txt`, `handoff.txt`, `presses.txt`; `Client/tests/data/messages/quads.txt`,
  `handoff.txt`, `presses-game.txt`, `presses-login.txt`, `presses-selection.txt`
- Test: `Client/tests/scenes/test_chat_record.cpp` (new): in compare mode it replays and compares; with
  `MU_RECORD_GUI_DATA=1` it writes.

**Interfaces:**
- Consumes: S3 (`CompareOrRecord`, `HandOffOf`, `VerticesOf`), S4 (`GuiScene`, `ScenePress`, `Gesture::Text`, `Held`,
  `Drag`, `Wheel`, `ReplayAgainst`, `EnableTheChatRooms`, `TakeTheChatRoomBytes`).
- Produces:
  - `Tests::ChatStates()` and `Tests::MessageStates()`: named states, each a function that sets the world.
  - `Tests::ChatProbe` and `Tests::ChatScript()`.
  - The data files below. Tasks 4, 6, 7, 8 and 13 read them.

The rules for every state:
- **Built from the log's entries, not through `AddToTheLog`.** Each state sets `ChatLogState::entries` (and the area's
  rows) to the pieces as stored, so Task 13's change leaves every recorded state as it is.
- **Real hand-offs** (lesson 3). Each layer's incoming batch state is taken from real scene frames: GameScene's frames
  for stages 17 and 22 and the messages' stage, and the LoginScene's and the CharacterSelectScene's frames for theirs.
  It is recorded beside the quads, as `handoff.txt`'s `in` lines. At the selection, the state after the messages and
  before the balloons is recorded too, over every frame of the selection's script.
- **Typed text in UTF-8** (lesson 4): the field states type through `Gesture::Text`. Text that arrives from the server
  comes as the packets' Windows-1252 bytes.

- [ ] **Step 1: Write the states.**
  - The log out of its window (placement 0), at 6 rows:
    - aged rows, and an age that ends the draw;
    - scrolled by 3;
    - one row of each type 0 to 6, plus a type-6 row with no name after a type-3 row (the carried colours);
    - an 11-byte name that runs into its text;
    - the selected name in both halves of its blink;
    - the filter title with five words;
    - F2 off, with chat rows hidden.
  - The log in its window (placement 1):
    - rows 3, 6 and 30;
    - background alpha 0.2 and 0.8;
    - not scrolling;
    - scrolled with the thumb under the mouse, and with the thumb dragged (state 2);
    - each arrow under the mouse, and pressed;
    - the top edge grabbed (state 1);
    - the filter title.
  - The buttons, with the mouse in their area: alpha 0.2, 0.6 and 1.0; each one under the mouse with its help; each
    one pressed; F2's off look; the chat field open (none drawn).
  - Crywolf stages 3 and 4, with the log at x 0xba and at 0.
  - Names "Ñandú" and "Maná", and a text with "¿" and "ñ".
  - The input:
    - closed;
    - open and empty;
    - "hola Ñandú" typed, with the caret in both halves;
    - a selection over 2..5;
    - a 50-byte message scrolled to its end;
    - the whisper field chosen, with five names (two empty) at slots 2 and 4;
    - the whisper mode on and off;
    - `otherInput`.
  - The message area (in the game with placement 1, at the login and at the selection): 6 rows of each type; a hover
    swap on another's row with the chat open in the safe zone, in both halves; Crywolf stage 3.
  - The centred notices: six notices, highlighted and blinking in both halves, with placement 0 and 1 (the rise); one
    of 256 bytes.
- [ ] **Step 2: Record `quads.txt` and `handoff.txt`.**
  - Each state's quads per layer at 1024 × 768 and 1920 × 1080: the log, the input, the area, the notices. The texts'
    vertices are recorded too.
  - With each layer: its `rand()` count, `dcFont`, `textColors`, 0x77f31b8/0x77f31bc, the blink counters and the
    frame's writes.
  - The batch's state after each layer.
- [ ] **Step 3: Record the behavior scripts** at 1920 × 1080, with the probe, room sockets on (lesson 2). Each press
  that should send is followed by an idle step, and the script ends with one.
  - `presses.txt`, in the game:
    - Enter opens the input. "hola" is typed and Enter sends the C1 00. Again with "~hola" (party), "@hola" (guild)
      and "/filtro hola chau" (the filter, its notice, its sound).
    - Tab to the whisper field. "Ñandú" is typed, then Tab and "hola", then Enter sends the C1 02.
    - The history: up and down. The whisper names: PageUp and PageDown.
    - A click on the message field, a click on the whisper field, and a click on its right edge (the 0x19 of Q-C1009).
    - The frame Enter opens the input, a click at the field's original box.
    - F2 twice, F4 through the four sizes. The server's F3 30 with the log in its window.
    - In its window:
      - the wheel both ways;
      - each arrow held for 20 frames (`Gesture::Held`);
      - a click on the track above and below the thumb;
      - the thumb dragged;
      - the top edge dragged up two steps;
      - the mouse into the buttons' area and out;
      - each button pressed;
      - a right click on a row's name with the chat open in the safe zone (the whisper name put).
    - Messages arriving: a C1 00 from another, a C1 02, a 0D type 0 (a notice), a 0D type 1, and a system text, with
      the log scrolled and not.
    - The stretch `mensaje-largo`: three long messages (one of 150 bytes with spaces, one 60-letter word, one "Ñandú"
      line of 50 bytes), each through its packet. Task 13 changes only this stretch.
    - Presses one pixel inside and one outside each arrow, the thumb, the top edge, each button and each field.
  - `presses-game.txt`, `presses-login.txt`, `presses-selection.txt`: a message and a notice arriving in each scene,
    the clocks running out (`StepTheMessageClocks`), and the hover swap.
  - The probe:
    - the log's size and front entry, `selection`, `scroll`, `rows`, `state`, `alpha`, `buttonsShown`;
    - `chatFrame`'s blink and buttons' alpha, and `chatModes`;
    - the input's `focus`, `field`, lengths, buffers, `whisperNameAt`, `whisperMode`, `brake` and the two EDITs'
      `base`;
    - the area's `count` and `noticeCount`, and `messageFrame`'s widths and blinks;
    - `mouseOnUi`;
    - the packets to the GameServer and to the chat rooms (none expected from these presses).
- [ ] **Step 4: Run `test_chat_record` in compare mode twice.** It passes, and the files do not change.
- [ ] **Step 5: Checks and commit.** Only `Client/tests` changes.
  `test(client): record the chat log, the chat input and the messages before their split (chat Task 2)`.

### Task 3: Record the HUD's notices and what is over the heads before the split (tests only)

**Branch:** `claude/chat-t3-record-hud`, from Task 2. It runs beside Task 2 at Task 1's source (§ Execution) and
merges Task 2 up before its PR.

**Files:**
- Create: `Client/tests/support/HudNoticeScenes.h`, `.cpp`
- Create: `Client/tests/data/hud-notices/quads.txt`, `handoff.txt`, `presses.txt`; `Client/tests/data/heads/quads.txt`,
  `handoff.txt`, `presses.txt`, `crowd-ported.txt`
- Test: `Client/tests/scenes/test_hud_notices_record.cpp`, `Client/tests/render_parity/test_crowd_frame_time.cpp`
  (new; it measures only with `MU_MEASURE_CROWD=1`, and is skipped otherwise)

**Interfaces:**
- Consumes: as Task 2.
- Produces: `Tests::HudNoticeStates()`, `Tests::HeadStates()`, `Tests::CrowdScene(int talkers, int signs)`, the data
  files, and `Tests::MeasureTheCrowd(Backend, Core::PixelSize, int frames) -> CrowdTimes{medianMs, p95Ms}`.

- [ ] **Step 1: Write the states.**
  - Status icons:
    - each of the eight bits alone, and all eight;
    - each icon under the mouse with its help (0xcc's three lines, and an icon without text: Q-C597);
    - at 75 %.
  - The hero's warnings:
    - arrows and bolts with their counts;
    - with a party, with its window open (10) and closed (60);
    - at 1024 and at a wide screen (the count's offset);
    - each pet the helper shows: the Guardian Angel and the others through `DarkRaven`, and Fenrir;
    - the helper with arrows shown (y 24) and without;
    - the summon at 100 and 37;
    - the durability, each warning level per slot: broken (8), ≤ 20 %, ≤ 30 %, ≤ 50 %, missing the requirements (3),
      the transformation ring at 200;
    - with the trade open (none drawn).
  - The macro time at 100, 51 and 1.
  - The slide banner:
    - the normal queue fading in and scrolling;
    - the bold queue waiting for the normal one to fade;
    - the mouse over the band;
    - a text clipped at the left in both fonts;
    - a chunk dropped;
    - slides off.
  - Bubbles:
    - one;
    - a name only;
    - a guild and a post, and an alliance;
    - a shop owner's title;
    - the upper and lower lines, one of them fading (time < 10);
    - the hover swap with the chat open in the safe zone;
    - each colour of +0x64, each relation of +0x370;
    - an overlapping pair;
    - each edge;
    - the siege sides hiding one;
    - a 1280-column clamp;
    - "Ñandú".
  - Signs:
    - one;
    - two overlapping;
    - each edge;
    - the chosen one blinking with the commands window's command 2;
    - a hidden one that still pushes;
    - each PK colour;
    - the row stopping at the bar's line (Q-C976).
  - `CrowdScene(40, 8)`: 40 players saying two-line messages in Lorencia, all in view, and 8 shop signs.
- [ ] **Step 2: Record `quads.txt` and `handoff.txt`** as Task 2 does.
  - Layers: icons, warnings, macro, banner, bubbles, signs.
  - The status help's box is recorded as its own layer (call 8).
  - The incoming hand-off of stages 6, 12, 13 and 15 comes from real GameScene frames.
- [ ] **Step 3: Record `presses.txt`**, with an idle step after each press:
  - the mouse over each status icon;
  - the mouse over the banner's band (it slows);
  - a right click on a bubble with the chat open in the safe zone (the whisper name), and on one the overlap moved;
  - a click on a shop sign (its packet, C1 … 3F 05, as the step sends it);
  - the macro brake running out.

  The probe:
  - each bubble's +0x278..+0x284;
  - each sign's +0x48..+0x60 and the map's +0x10;
  - `hud.durabilityWarning` and each item's `warning`;
  - the slide queues' opacity and scroll;
  - the whisper buffer;
  - the packets.
- [ ] **Step 4: Measure the ported crowd.** With `MU_MEASURE_CROWD=1`, `test_crowd_frame_time` times 600 frames of the
  game scene's 2D in `CrowdScene(40, 8)` at 1920 × 1080, on OpenGL and on SDL GPU (lavapipe). It writes
  `crowd-ported.txt` (median and p95 per backend). In the real client, `--stats` in Lorencia with the NPCs talking
  goes in the PR body.
- [ ] **Step 5: Run both record tests in compare mode twice.** They pass and nothing changes.
- [ ] **Step 6: Checks and commit.** Only `Client/tests` changes.
  `test(client): record the HUD's notices, the bubbles and the shop signs before their split (chat Task 3)`.

### Task 4: The chat log and the chat input fill views (no visible change)

**Branch:** `claude/chat-t4-chat-views`, from Task 3.

**Files:**
- Create: `Client/src/game/Chat/ChatViews.h`, `ChatDrawing.h`, `.cpp`
- Modify: `Client/src/game/Chat/ChatLogDraw.*` (`DrawTheChatLog` becomes `FillTheChatLog`); `ChatRuntime.h` (ports);
  `Client/src/game/Hud/GameHud.cpp` (stages 17 and 22); `Client/src/game/Kernel/WindowLayouts.h`, `HudState.h`;
  `Client/src/game/Ui/ChatLogWindow.*` (the steps read the layout); `Ui/ChatInput.h`
- Test: `Client/tests/scenes/test_chat_views.cpp`, `test_chat_scenes.cpp` (new). These stay unchanged and green:
  `test_chat_log_draw.cpp`, `test_chat_log_window.cpp`, `test_chat_log.cpp`, `test_chat_input.cpp`,
  `test_game_chat.cpp`, `test_game_hud.cpp`, `test_chat_record.cpp`, and the characterization goldens.

**Interfaces:**
- Consumes: Task 2's data and `ChatScenes`; S5 (`Kernel::LayoutBox`); `Ui::EditView` and `ViewOfTheEdit` (S6);
  `Ui::OpenWindowZones` (lane B).
- Produces:

```cpp
namespace Client::Kernel
{
// The chat log's boxes, each from the edge it hangs from today (0x45d760, 0x45d990, 0x479960). The corner is the
// step's (ChatLogFrame::x, y); width and height are the frame's. Defaults: Ui/ChatLogWindow.cpp's constants.
struct ChatLogLayout
{
    LayoutBox upArrow;     // from the top-right corner (x + width, y − height)
    LayoutBox downArrow;   // from the bottom-right corner (x + width, y)
    std::int32_t barLeft;  // the thumb's and the track's column, from the right edge (−0x13)
    LayoutBox topEdge;     // from the top-left corner; its width follows the frame's (0 here: the whole width)
    LayoutBox resize;      // the bottom-left rectangle of mode 2 (0x45d760's 0x459f00 call)
    LayoutBox buttonsArea; // fixed, on the log's canvas (0xa0, 0x1b4, 0x140 × 0x32)
    std::array<LayoutBox, 3> buttons; // fixed: (295 + 18 · i, 417, 16 × 16)
};
} // namespace Client::Kernel

namespace Client::Chat
{
struct ChatLogRow                     // 0x45cbb0, one drawn row
{
    std::int32_t top = 0;             // rowY, after the age and Crywolf
    std::string name;                 // NameOf + ": ", UTF-8; empty without a name
    std::string text;                 // UTF-8
    std::int32_t nameWidth = 0;       // DesignX of the name's measure: the text starts at x + 10 + nameWidth
    std::string nameKind, textKind;   // call 13; a type-6 text without a name inherits (`heredado`) …
    std::uint32_t inheritedText = 0;  // … with the colours carried in, as data
    std::uint32_t inheritedBackground = 0;
    bool blinking = false;            // the selected name's swap
};

struct ChatLogView
{
    std::int32_t x = 0, y = 0;        // the corner after this draw's writes (Crywolf's 0x12f)
    bool framed = false;              // placement 1: frame, arrows, bar; black backgrounds are cleared
    std::int32_t width = 0, height = 0, sides = 0;
    float backgroundAlpha = 0.0f;     // 1 − log.alpha, exact
    std::string upArrow, downArrow, thumb; // `normal`, `encima`, `apretado`, `arrastrado`
    float barTop = 0, barBottom = 0, thumbY = 0, thumbWidth = 0, thumbHeight = 0; // exact
    bool scrolls = false;             // fewer visible than rows: the thumb fills the track
    bool gripPressed = false;
    std::string filterTitle;          // "754: words", empty without a filter
    std::vector<ChatLogRow> rows;
    float buttonsAlpha = 0.0f;        // after this draw's ±0.2
    bool buttonsShown = false;        // alpha > 0 and the chat field closed
    std::array<std::string, 3> buttons; // `normal`, `encima`, `apretado`, `apagado` (F2 off)
    std::optional<std::size_t> help;  // the button whose help shows
    std::string helpText;
};

struct ChatInputView                  // 0x5aa9a0
{
    bool boxShown = false;            // the chat open or otherInput
    bool fieldsShown = false;
    Ui::EditView message, whisper;    // ViewOfTheEdit's, in its order
    std::vector<std::pair<std::int32_t, std::string>> whisperNames; // top and name, the empty ones too
    bool whisperMode = false;
};

struct ChatViews { ChatLogView log; ChatInputView input; };
enum class ChatLayer : std::uint8_t { Log, Input };           // chat.rml, chat-entrada.rml
struct ChatPlace { Kernel::ChatLogLayout log; Ui::Rect message, whisper; };

struct ChatPorts
{
    std::function<std::optional<ChatPlace>(const ChatViews& views, ChatLayer layer)> place;
    std::function<void(ChatLayer layer, const ChatViews& views)> show;
};
} // namespace Client::Chat
```

- `ChatRuntime` gains `ChatPorts ports;` and `Ui::OpenWindowZones inputZones;`. `Opened()` is called where
  `ShowTheChatFields` shows the fields; `Drawn()` is called at stage 22's view.
- `HudState` gains `Kernel::ChatLogLayout chatLogLayout;`. The steps (0x45d760, 0x45d990, 0x479960) add it to the
  corner with today's arithmetic and today's sides and modes. Its default boxes are today's constants exactly.
- The fills and their order:
  - At 17: `FillTheChatLog`, which keeps `DrawTheFrame`'s and `DrawTheButtons`' writes in their order. Then `place`
    (or the default layout), the layout written, then `show(Log)`.
  - At 22: the colour and the DC font as today, then the input's fill: `ViewOfTheEdit` for the two EDITs in their
    order and the whisper names' measures. Then `place`; the EDITs' `base` is written from it (or the original's
    boxes while `inputZones` is not drawn since opening). Then `show(Input)`.
- `ChatDrawing.h` (`GAME_API`, deleted in Task 6) draws each layer's view as today's quads, for the tests and for a
  frame without ports.

- [ ] **Step 1: Write the failing tests.**
  - `test_chat_views.cpp`:
    - `TheViewsHoldWhatTheChatDraws`: in each of Task 2's states, the views' rows, tops, kinds, bar and buttons.
    - `TheSplitDrawsTheSameChat`: every recorded state at both sizes through `ChatDrawing` equals `quads.txt` and
      `handoff.txt`, with the same `rand()` count, writes and counters.
    - `TheTypeSixTextInheritsItsColours`.
    - `TextsComeComposedInUtf8`.
    - `TheDefaultLayoutIsTheOriginals`: `ChatLogLayout{}` against the constants.
    - `AChatJustOpenedUsesTheOriginalBoxes`.
  - `test_chat_scenes.cpp`: `ThePressesDoWhatTheyDid` (`presses.txt` replayed, the `mensaje-largo` stretch included).
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.** Move the drawing out of `ChatLogDraw.cpp` into `ChatDrawing.cpp`, leaving the fills.
  Then the layout and the steps' reads, then the input's fill and zones. Each function stays within 60 lines.
- [ ] **Step 4: Run the new tests, then the `ui`, `scenes`, `app`, `protocol` and `characterization` suites.** All
  pass, and the goldens do not change.
- [ ] **Step 5: Checks and commit.** `refactor(client): the chat log and the chat input fill views (chat Task 4)`.

### Task 5: The word-cut pictures, from the ported drawing

**Branch:** `claude/chat-t5-word-pictures`, from Task 4. It runs beside Task 4 (§ Execution).

**Files:**
- Modify: `Client/src/game/Ui/ChatLog.h`, `.cpp` (`WrapAtWords`, not called by the game yet)
- Test: `Client/tests/ui/test_chat_log.cpp` (new tests), `Client/tests/render_parity/test_chat_wrap_pictures.cpp`
  (new; it writes only with `MU_CHAT_WRAP_PICTURES=<dir>`, and is skipped otherwise)

**Interfaces:**
- Produces:

```cpp
namespace Client::Ui
{
// The chat log's lines with the word-cut fix (§ The word-cut fix): each line's count as WrapByWidth finds it
// (TheCountThatFits, `width` reference columns, ±4), moved back to the last space in [1, count]; that space goes in
// neither line; with none, the cut stays. As many lines as the text needs. The error is WrapByWidth's (0x459d21).
[[nodiscard]] GAME_API Core::Expected<std::vector<std::string>, std::string>
WrapAtWords(std::string_view text, const Render::Text::ITextMeasure& measure, Render::Text::FontKind font,
            Core::PixelSize screen, int width);
} // namespace Client::Ui
```

- [ ] **Step 1: Write the failing tests** in `test_chat_log.cpp`, with a measure of fixed letters:
  - `WrapAtWordsCutsAtTheLastSpaceThatFits`;
  - `TheSpaceAtTheCutGoesInNeitherLine`;
  - `AWordWiderThanALineIsCutWhereWrapByWidthCutsIt`;
  - `ALeadingSpaceIsNotACut`;
  - `NothingIsLost`: a 256-byte text with spaces gives lines that, joined with one space at each cut, are the text;
  - `ATextThatFitsIsOneLine`;
  - `NoLineMeasuresMoreThanWrapByWidthsCut`;
  - `AnAccentedLetterIsOneByteOfTheCut`: "mañana" in Windows-1252 is six bytes;
  - `TheErrorIsWrapByWidths`: 300 letters narrower than a point.
- [ ] **Step 2: Run them and watch them fail.** Then implement `WrapAtWords` on the same `TheCountThatFits` as
  `WrapByWidth`; one copy of the halving. Run them: all pass.
- [ ] **Step 3: Make the pictures.**
  - `test_chat_wrap_pictures` draws the ported chat log offscreen at 1920 × 1080 (world in black), out of its window
    and in its window.
  - The messages, as the server sends them: Task 2's `mensaje-largo` texts, a whisper and a 150-byte system notice.
  - "Hoy" builds the log through `WrapByWidth`'s two lines; "Con el arreglo" builds it through `WrapAtWords`.
  - It writes `hoy-fuera.png`, `arreglo-fuera.png`, `hoy-ventana.png`, `arreglo-ventana.png` and a side-by-side
    sheet, zoomed ×2 on the log. Use the `ParityPictures` support.
  - The controller labels the sheet «Hoy: corta palabras y pierde lo que no entra en dos líneas» and «Con el arreglo:
    corta en el último espacio que entra; no se pierde texto». It sends the sheet to Emanuel before Task 6. The PNGs
    go to the controller's scratch folder, not the repository.
- [ ] **Step 4: Run the `ui` suite.** All pass; the game's behavior is unchanged (`AddToTheLog` still calls
  `WrapByWidth`).
- [ ] **Step 5: Checks and commit.** `feat(client): the chat log's word wrap, not used yet, and its pictures (chat Task 5)`.

### Task 6: season1's chat documents; the chat's ported drawing goes

**Branch:** `claude/chat-t6-chat-documents`, from Task 5.

**Files:**
- Create: `Client/assets/Interface/skins/season1/chat.rml`, `chat-entrada.rml`, `chat.rcss`
- Create: `Client/src/game/Gui/ChatWindows.h`, `.cpp`; modify `Contracts.cpp`, `Client/assets/Interface/contracts.md`
- Create: `Client/src/game/Scenes/GameSceneChat.cpp`; modify `GameScene.cpp`, `GameFrame.h` (a line each)
- Modify: `Client/src/game/Assets/ArtSampling.h`, `.cpp` (the chat's art: Message_box2, the `nis_*` sets, the chat
  box, the whisper-mode icon), if not already in its sets
- Delete: `Client/src/game/Chat/ChatDrawing.*`; what `ChatLogDraw.*` and `DrawTheChatInput` still draw
- Create: `Client/tests/gui/data/skins/movida/chat.rml` (the up arrow 10 units lower), `chat-entrada.rml` (the message
  field 20 units right)
- Modify: the tests below; `skins/season1/README.md`; ADR 0036's pixel-claim line
- Test: `Client/tests/gui/test_season1_chat.cpp`, `Client/tests/render_parity/test_chat_pixels.cpp` (new),
  `test_chat_scenes.cpp`, `test_frame_parity.cpp`, `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Tasks 1, 2 and 4; S1 (`ZoneBox`), S2 (`DocumentLayers`, `ViewFields`), `BindExact`.
- Produces: `GameGui::ChatWindows` (model `chatLog` with `chat.rml`, `chatInput` with `chat-entrada.rml`), shaped as
  `PartyWindows`:
  - `Open(GuiHost&)`;
  - `Place(const Chat::ChatViews&, Chat::ChatLayer, const Render::CanvasTransform&) -> std::optional<Chat::ChatPlace>`;
  - `Show(Chat::ChatLayer, const Chat::ChatViews&, const Render::CanvasTransform&)`;
  - `Draw(Chat::ChatLayer, const Render::CanvasTransform&, Render::GuiDrawList&)`.

  The log's canvas is the one stage 17 picks each frame (Left in its window, LeftTop out of it).
- Zones (each on a wrapper always shown):

| Document | Zone | Layout |
| --- | --- | --- |
| `chat.rml` | `chatLog` (the frame's box) | the corner check only (the corner stays the step's: call 6) |
| | `upArrow`, `downArrow`, `topEdge`, `resize` | `ChatLogLayout`'s same-named boxes, from their edges |
| | `track` | `barLeft` |
| | `buttonsArea`, `button` (index 0 to 2) | `buttonsArea`, `buttons[i]` |
| `chat-entrada.rml` | `messageField`, `whisperField` | the two EDITs' `base` |

- `chat.rml` binds the rows with `data-for` and maps kinds to colours with expressions. A row with
  `textKind == 'heredado'` takes `inheritedText` and `inheritedBackground`. In `framed`, a kind whose background is
  black draws none (0x45cbb0's clear).
- `GameSceneChat.cpp` opens `ChatWindows` with the game scene and sets `ChatRuntime::ports`. `show` is `Show`,
  `canvas.flushSprites()`, `Draw` and `canvas.flushGui()`, leaving the batch as the deleted code left it.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_chat.cpp`:
    - `EachLayerDrawsAsThePortedChat`: every case of `quads.txt` at both sizes, vertex by vertex, the texts with
      `ExpectTheSameVerticesAsTheRecordedTexts`.
    - `TheLogsLayoutIsTheOriginals`: every reference point of the log's band, at both sizes, after
      `GuiHost::Resize` to 1600 × 900 and at 75 % and 150 %, is in each zone exactly where today's step puts it.
    - `TheFieldsZonesAreTheOriginalBoxes`.
  - `test_chat_pixels.cpp`: `EveryChatStateIsTheArtPixelForPixel` — every recorded state offscreen, OpenGL and SDL GPU,
    both sizes, 0 px. Break `chat.rml` once to see it RED and put that output in the PR.
  - `test_chat_scenes.cpp`, now with the documents:
    - `ThePressesDoWhatTheyDid` (edge pairs included);
    - `AChatJustOpenedUsesTheOriginalBoxes`;
    - `AMovedArrowMovesItsClick` and `AMovedFieldMovesItsClick` (skin `movida`);
    - `TheNextPortedPieceGetsTheSameState`: after `chat.rml`, the windows at 18; after `chat-entrada.rml`, the
      meters;
    - `TheChatIsDrawnAtItsPoints`: the log between the battle clock and the windows; the input between the Crywolf
      interface and the meters.
  - `test_frame_parity.cpp`: `TheChatMatchesAcrossBackends`, with the log in its window, a filter, the input open.
  - The contracts test: the `chatLog` and `chatInput` sections, with zones and kinds.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents and `ChatWindows`.** Take the technique from the copy's `chat-log.rml` and
  `chat-input.rml`, with three changes: kinds instead of colours, the views' names, and zones on wrappers. The EDITs
  are `mu-edit` with `ChatFieldEdit`'s colours in the document.
- [ ] **Step 4: Wire the scene, delete the ported drawing, and move the tests onto data** (lesson 8). Each check below
  comes back as a view or scene assertion before its quad assertion goes.
  - `test_chat_log_draw.cpp`:
    - `RowsGoUpFromTheBottomWithTheNameBeforeTheText`: rows' `top`, `nameWidth`.
    - `NormalChatHasALighterName`: the kinds.
    - `AgeLiftsTheRowAndTooMuchAgeEndsTheDrawing`: tops, row count.
    - `HiddenRowsTakeNoPlace`.
    - `TheSelectedNameBlinks`: `blinking` in both halves.
    - `InItsWindowTheFrameSizesToTheRowsWithATranslucentBackground`: `height`, `sides`, `backgroundAlpha`, and the
      frame's `height` write.
    - `TheFilterTitleIsDrawnInBold`: `filterTitle`, with `dcFont` Normal after.
    - `TheButtonsFadeInAndOut`: `buttonsAlpha` per draw.
    - `InCrywolfTheListMovesAndRowsHangBelow`: the y write and the tops.
    - `OnlyTheCrywolfStagesThreeAndFourMoveTheList`.
  - `test_game_hud.cpp`:
    - `TheMacroTimeAndTheChatBoxAreDrawn`: the chat box half moves to the input's view (`boxShown`); the macro half
      stays until Task 10.
    - `At75PercentTheChatLogOutsideItsWindowStaysOnTheScreensTop`: the document's canvas and the zones' boxes.
    - `TheLorenciaFrameDrawsTheQuadsOfTheTrace`: its counts re-baselined with each layer's quads named, as social
      Task 6 did.
- [ ] **Step 5: Run the new tests and the `gui`, `ui`, `scenes`, `app`, `render_parity`, `protocol` and
  `characterization` suites.** All pass. In the goldens only `draw` may differ, with `/tmp/prove-golden.py`'s proof.
- [ ] **Step 6: Capture and measure** (lesson 11), on a copy of the binaries.
  - With the capture scripts and the world in black, at 1024 × 768 and 1920 × 1080, OpenGL and SDL GPU, capture Task
    5's head (Antes), this head (Después) and a second Antes (control):
    - the log out of its window with six lines;
    - the log in its window at 30 rows, scrolled, with a filter;
    - the buttons with a help;
    - the input open with whisper names.
  - Every pair differs by 0 pixels (the control too). The audit mode shows both layers whole.
  - The real client against the fake server: send a line, a whisper, F2, F4, F3 30.
  - `--stats` on both backends, before and after, goes in the PR body.
- [ ] **Step 7: Docs, checks and commit.** The README gets the two documents, their zones, kinds and the layout.
  `feat(client): season1's documents draw the chat log and the chat input (chat Task 6)`.

### Task 7: The messages fill views, in the game, the login and the selection (no visible change)

**Branch:** `claude/chat-t7-messages-views`, from Task 6. It runs beside Task 4 (§ Execution).

**Files:**
- Create: `Client/src/game/Ui/MessageViews.h`, `MessageDrawing.h`, `.cpp`
- Modify: `Client/src/game/Ui/MessageArea.*` (`FillTheMessageArea`, `FillTheNotices`), `Client/src/game/Chat/GameMessages.*`,
  `ChatRuntime.h`
- Test: `Client/tests/ui/test_message_views.cpp`, `Client/tests/scenes/test_message_scenes.cpp` (new). These stay
  unchanged and green: `test_message_area.cpp`, `test_message_area_draw.cpp`, `test_game_messages.cpp`, and the front
  end's scene tests.

**Interfaces:**
- Consumes: Task 2's `messages/` data.
- Produces:

```cpp
namespace Client::Ui
{
struct MessageLine { std::int32_t top = 0; std::string text; std::string kind; bool swapped = false; }; // 0x5554e0
struct NoticeLine { std::int32_t top = 0; std::string text; std::string kind; };                      // 0x554810
struct MessagesView
{
    std::vector<NoticeLine> notices;  // centred on 320 by mu-text's align="center", bold
    bool areaShown = false;           // the front end, or the game with the log in its window
    std::vector<MessageLine> area;    // "name: text" as LineOf composes it
};
enum class MessageLayer : std::uint8_t { Notices, Area }; // avisos-centro.rml, mensajes.rml
struct MessagePorts { std::function<void(MessageLayer layer, const MessagesView& view, bool inTheGame)> show; };
} // namespace Client::Ui
```

- The fills keep `DrawTheNotices`' and `DrawTheMessageArea`'s reads and writes, in order: the font, the colours, the
  widths, the sizes and the blinks.
- `Chat::DrawTheMessages` keeps its canvases: the notices on Hud in the game and Center at the front end; the area on
  the stage's canvas. It shows each layer through `ChatRuntime::messagePorts` or, without one, `MessageDrawing`
  (deleted in Task 8).

- [ ] **Step 1: Write the failing tests.**
  - `test_message_views.cpp`:
    - `TheViewsHoldWhatTheMessagesDraw`;
    - `TheSplitDrawsTheSameMessages`: every state of `messages/quads.txt`, at both sizes and in the three scenes;
    - `TheWidthsTheRightClickReadsAreWritten`;
    - `TextsComeComposedInUtf8`.
  - `test_message_scenes.cpp`: `ThePressesDoWhatTheyDid`, for each of the three scripts.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement**, within 60 lines a function.
- [ ] **Step 4: Run the new tests, then `ui`, `scenes`, `app` and `characterization`.** All pass.
- [ ] **Step 5: Checks and commit.**
  `refactor(client): the message area and the centred notices fill views (chat Task 7)`.

### Task 8: season1's message documents in three scenes; their ported drawing goes

**Branch:** `claude/chat-t8-messages-documents`, from Task 7.

**Files:**
- Create: `Client/assets/Interface/skins/season1/mensajes.rml`, `avisos-centro.rml`, `avisos.rcss`
- Create: `Client/src/game/Gui/MessageWindows.h`, `.cpp`; modify `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameSceneMessages.cpp`; modify `LoginSceneGui.cpp`, `CharacterSelectSceneGui.cpp`,
  `GameScene.cpp`
- Delete: `Client/src/game/Ui/MessageDrawing.*`; `DrawTheMessageArea` and `DrawTheNotices`' drawing
- Modify: `test_message_area_draw.cpp` (`OnlyTheCrywolfStagesThreeAndFourLowerTheRows` reads the view's tops);
  README; ADR 0036
- Test: `Client/tests/gui/test_season1_messages.cpp`, `Client/tests/render_parity/test_message_pixels.cpp` (new),
  `test_message_scenes.cpp`, the front end's `test_front_end_scenes.cpp`, `test_frame_parity.cpp`,
  `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Task 7; lane B's scene GUI files.
- Produces: `GameGui::MessageWindows` (model `messages`): `Open`, `Show(Ui::MessageLayer, const Ui::MessagesView&,
  const Render::CanvasTransform&)` and `Draw(Ui::MessageLayer, …)`. One instance per scene that draws messages.
  These documents have no zones (call 7).

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_messages.cpp`: `EachLayerDrawsAsThePortedMessages`.
  - `test_message_pixels.cpp`: `EveryMessageStateIsTheArtPixelForPixel`, both backends, both sizes, all three scenes,
    seen RED once.
  - `test_message_scenes.cpp`:
    - `ThePressesDoWhatTheyDid`;
    - `TheNextPortedPieceGetsTheSameState`: in the game the overlays, at the login the next stage, at the selection
      the balloons;
    - `TheSelectionBalloonsGetAlphaAfterTheMessages`: over every frame of the selection's script, one with no
      message included, the batch reaches `DrawTheBalloons` with Alpha (front end final review, Minor 1).
  - `test_frame_parity.cpp`: `TheMessagesMatchAcrossBackends`.
  - The contracts test: the `messages` section.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents and `MessageWindows`.** Notice kinds map to colours by expression. The area's rows
  are `data-for` with `swapped` swapping the two colours.
- [ ] **Step 4: Wire the three scenes and delete the drawing.** Move the quad checks onto the views.
- [ ] **Step 5: Run the new tests and every suite by directory.** All pass; goldens as in Task 6.
- [ ] **Step 6: Capture and measure**, as in Task 6:
  - a notice and a message at the login;
  - a message at the selection, beside the balloons;
  - six notices and the area with the log in its window in the game.

  Then `--stats` on both backends.
- [ ] **Step 7: Docs, checks and commit.**
  `feat(client): season1's documents draw the messages and the centred notices (chat Task 8)`.

### Task 9: The HUD's notices fill views: status icons, the hero's warnings, the macro time, the slide banner (no visible change)

**Branch:** `claude/chat-t9-hud-views`, from Task 8.

**Files:**
- Create: `Client/src/game/Hud/HeroNoticesView.h`, `HeroNoticesDrawing.h`, `.cpp`; `Client/src/game/Ui/SlidesView.h`,
  `SlidesDrawing.h`, `.cpp`
- Modify: `Client/src/game/Hud/GameHud.cpp` (stages 6 to 10 and 15), `ModuleStates.h`; `Client/src/game/Ui/SlideBanner.*`
  (`FillTheSlides`)
- Test: `Client/tests/scenes/test_hud_notice_views.cpp`, `test_hud_notice_scenes.cpp` (new). These stay unchanged and
  green: `test_game_hud.cpp`, `test_slide_banner.cpp`, `test_slides.cpp`, `test_hud_items.cpp`,
  `test_hud_notices_record.cpp`.

**Interfaces:**
- Consumes: Task 3's `hud-notices/` data.
- Produces:
  - `Hud::HeroNoticesView`:
    - `icons`: each with `left`, `atlas` (`habilidad`, `habilidad2`, `comando`, `estado`), `cell` (for `mu-img`'s
      `cell`) and `hovered`;
    - `help`: the hovered icon's `x`, `y` and line count. Its lines are in `hud.tooltip`, as today.
    - `ammo`: `left`, `top` and `text` for each count shown;
    - `helper` and `summon`: `shown`, `end` (the text ends there), `top`, `text`, the gauge's `left` and `top`
      (exact), and `fill` out of 50;
    - `durability`: `left` and rows (`top`, `text`, `kind` per call 13);
    - `macro`: `shown`, `left` (exact), `fill`.
  - `Hud::HeroNoticeLayer {Icons, Warnings, Macro}` (`estados.rml`, `avisos-heroe.rml`, `macro.rml`) and
    `Hud::HeroNoticesPorts {show(layer, view)}`.
  - `Ui::SlidesView`, one per queue in the order 0x46b090 draws them: `opacity`, the three strips' boxes, `text`,
    `clipLeft`, `top`, `bold`, `textColor` (data, call 13). `Ui::SlidesPorts {show(view)}`.
  - `ModuleStates` gains `const Hud::HeroNoticesPorts* heroNotices = nullptr;` and
    `const Ui::SlidesPorts* slides = nullptr;`.
- The fills and their order:
  - Stage 6: the icons' loop with each hovered help's reads at its turn. Then `show(Icons)`. Then
    `Tooltips::DrawTheTooltipBox` for the help, if any (call 8).
  - Stages 7 to 9: the arrows' and the helper's world-width calls, own accesses and measures, then the durability's
    writes, then `show(Warnings)`.
  - Stage 10: the macro's world width and measure, then `show(Macro)`.
  - Stage 15: `FillTheSlides`, which keeps `DrawTheSlides`' writes and its error (Q-C518), then `show`.

- [ ] **Step 1: Write the failing tests.**
  - `test_hud_notice_views.cpp`:
    - `TheViewsHoldWhatTheHudDraws`;
    - `TheSplitDrawsTheSameNotices`: every state at both sizes, quads, hand-off, `rand()` count;
    - `TheStatusHelpKeepsItsReadsInTheLoop`: the `rand()` stream equals the recording's, with the help on the third
      icon;
    - `TheDurabilityWritesItsWarnings`;
    - `TheMeasuresStayIn0x77f31b8`;
    - `TextsComeComposedInUtf8`: a pet name with an accent.
  - `test_hud_notice_scenes.cpp`: `ThePressesDoWhatTheyDid`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement**, within 60 lines a function.
- [ ] **Step 4: Run the new tests, then `ui`, `scenes`, `app`, `protocol` and `characterization`.** All pass.
- [ ] **Step 5: Checks and commit.** `refactor(client): the HUD's notices and the slide banner fill views (chat Task 9)`.

### Task 10: season1's HUD notice documents; their ported drawing goes

**Branch:** `claude/chat-t10-hud-documents`, from Task 9.

**Files:**
- Create: `Client/assets/Interface/skins/season1/estados.rml`, `avisos-heroe.rml`, `macro.rml`, `marquesina.rml` (on
  `avisos.rcss`)
- Create: `Client/src/game/Gui/HeroNoticeWindows.h`, `.cpp` (the `heroNotices` and `slides` models); modify
  `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameSceneHudNotices.cpp`
- Modify: `ArtSampling.*` (the status atlases: Skill, Skill2, command, StatusIcon), if needed
- Delete: `HeroNoticesDrawing.*`, `SlidesDrawing.*`, and what stages 6 to 10 and 15 still draw
- Modify: the tests below; README; ADR 0036
- Test: `Client/tests/gui/test_season1_hud_notices.cpp`, `Client/tests/render_parity/test_hud_notice_pixels.cpp`
  (new), `test_hud_notice_scenes.cpp`, `test_frame_parity.cpp`, `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Tasks 1 and 9; `mu-img`'s `cell`, `mu-text`'s `align="end"` and `clip-left`.
- Produces: `GameGui::HeroNoticeWindows`: `Open`, `Show(Hud::HeroNoticeLayer, const Hud::HeroNoticesView&, canvas)`,
  `ShowTheSlides(const Ui::SlidesView&, canvas)`, and `Draw…` for each. The canvases: LeftTop, RightTop and Hud as
  today. `estados.rml` has the zone `icon` (index: the slot shown), which the next frame's hover asks with
  `InZone`. The other documents have no zones.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_hud_notices.cpp`: `EachLayerDrawsAsThePortedNotices`; `TheIconZonesAreTheHoverRectangles` (every
    point of the band, with the step's strict sides).
  - `test_hud_notice_pixels.cpp`: every state, both backends, both sizes, 0 px, seen RED once. The status help's box
    is drawn by its ported code in the same frame.
  - `test_hud_notice_scenes.cpp`:
    - `ThePressesDoWhatTheyDid`;
    - `AMovedIconMovesItsHelp` (skin `movida`, `estados.rml`);
    - `TheNextPortedPieceGetsTheSameState`: the event object after `macro.rml`; the battle clock after
      `marquesina.rml`; the help's box after `estados.rml`;
    - `TheNoticesAreDrawnAtTheirPoints`.
  - `test_frame_parity.cpp`: `TheHudNoticesMatchAcrossBackends`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the four documents and the binding.**
- [ ] **Step 4: Wire the scene, delete the drawing, and move the tests onto data** (lesson 8).
  - `test_game_hud.cpp`:
    - `AWornItemShowsItsWarningAndMarksIt`: the warning bytes and `durabilityWarning` stay; the rows' kinds and tops
      replace the quads.
    - `TheArrowsShowTheirCountAndPushTheHelperDown`: the view's tops.
    - `FromTheThirdWidthOnTheArrowsKeepTheOffsetOf1024` and `OnAWideScreenTheArrowsCountIsPlacedAsAt1024`: the view's
      `left`.
    - `TheMacroTimeAndTheChatBoxAreDrawn`: the macro half becomes the view's.
    - `TheMouseOverAStatusIconShowsItsHelp` and `AStatusIconWithoutTextKeepsTheThirdLine`: the help's lines stay as
      they are.
    - `At75PercentTheStatusIconsStayOnTheScreensTop` and `At75PercentTheArrowsCountStaysOnTheScreensTop`: the
      document's canvas.
  - `test_slide_banner.cpp`: `DrawingFadesInAndScrolls`, `OnAWideScreenTheBandIsAsWideAsTheBar`,
    `AtSixtyTheTextScrollsAsFarInTheSameTime`, `AtSixtyTheBandFadesInInTheSameTime`, `ThePassedChunkIsDropped`,
    `TheMouseOverTheBandSlowsIt`, `TheBoldQueueWaitsForTheNormalToFade`, `SlidesOffDrawNothing` and
    `DroppingMoreThanIsLeftIsCut` assert the view's opacity, strips, scroll, `clipLeft` and the error.
- [ ] **Step 5: Run the new tests and every suite by directory.** All pass; goldens as in Task 6.
- [ ] **Step 6: Capture and measure**, as in Task 6:
  - the status icons with a help;
  - arrows, the helper and two durability warnings;
  - the macro time;
  - the banner scrolling.

  Then `--stats`.
- [ ] **Step 7: Docs, checks and commit.**
  `feat(client): season1's documents draw the status icons, the hero's warnings, the macro and the banner (chat Task 10)`.

### Task 11: The bubbles and the shop signs fill views (no visible change)

**Branch:** `claude/chat-t11-heads-views`, from Task 10.

**Files:**
- Create: `Client/src/game/Chat/BubblesView.h`, `BubblesDrawing.h`, `.cpp`; `Client/src/game/PersonalShop/ShopSignsView.h`,
  `ShopSignsDrawing.h`, `.cpp`
- Modify: `Client/src/game/Chat/ChatBubbleDraw.*` (`FillTheChatBubbles`), `ChatRuntime.h`;
  `Client/src/game/PersonalShop/ShopSigns.*` (`FillTheShopSigns`); `Client/src/game/Hud/GameHud.cpp` (stages 12 and
  13), `ModuleStates.h`
- Test: `Client/tests/scenes/test_head_views.cpp`, `test_head_scenes.cpp` (new). These stay unchanged and green:
  `test_chat_bubble_draw.cpp`, `test_shop_signs.cpp`, `test_chat_bubbles.cpp`, `test_npc_chatter.cpp`,
  `test_game_hud.cpp`.

**Interfaces:**
- Consumes: Task 3's `heads/` data.
- Produces:
  - `Chat::BubblesView`: one `BubbleView` per drawn bubble, in 0x5a9050's order.
    - Each has `left` and `top` (area pixels, after the overlap and the edges) and `width` (the box columns, ≤ 1280).
    - Then its lines, in 0x555b00's order. A line has `top`, `text`, `rows`, `textKind` and `backgroundKind`, and
      `prefixColumns` and `prefixKind` (the guild and the post), and `clampY`.
    - A shop owner's header (text 1104 and the short title in bold, their colours as the sign's kinds).
    - `hovered` (the swap).
  - `Chat::BubblePorts {show(const BubblesView&)}` in `ChatRuntime::bubblePorts`.
  - `PersonalShop::ShopSignsView`: one per sign drawn, in the map's order, each with its rows (`left`, `top`, `width`,
    `rows`, `text`, bold or not, `kind`) and `chosen`. `PersonalShop::ShopSignsPorts {show(view)}`, and
    `ModuleStates` gains `const PersonalShop::ShopSignsPorts* shopSigns = nullptr;`.
  - The kinds of call 13; this task checks the names against +0x64's and +0x370's values (call 13).
- The fills keep every write: +0x278..+0x284, `clampBoxes`, `boxWidth` and `boxHeight`, `dcFont`, `textColors`, the
  signs' +0x48..+0x60, the +0x10 count, and the world width's `rand()`. They keep the errors too: a bubble without an
  owner, a live one without the projection.

- [ ] **Step 1: Write the failing tests.**
  - `test_head_views.cpp`:
    - `TheViewsHoldWhatTheHeadsDraw`;
    - `TheSplitDrawsTheSameHeads`: every state, both sizes, quads, hand-off, `rand()`;
    - `TheBoxesTheClicksReadAreWritten`: +0x278..+0x284 and +0x48..+0x54 equal the recording's, the moved pair
      included;
    - `TheKindsNameEveryColour`: each recorded colour maps to one kind and back;
    - `TextsComeComposedInUtf8`.
  - `test_head_scenes.cpp`: `ThePressesDoWhatTheyDid`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement**, within 60 lines a function.
- [ ] **Step 4: Run the new tests, then `scenes`, `ui`, `app`, `protocol` and `characterization`.** All pass.
- [ ] **Step 5: Checks and commit.** `refactor(client): the bubbles and the shop signs fill views (chat Task 11)`.

### Task 12: season1's bubbles and signs; their ported drawing goes; the crowd's frame time

**Branch:** `claude/chat-t12-heads-documents`, from Task 11.

**Files:**
- Create: `Client/assets/Interface/skins/season1/globos.rml`, `carteles.rml`, `globos.rcss`
- Create: `Client/src/game/Gui/BubbleWindows.h`, `.cpp` (the `bubbles` and `shopSigns` models, area-pixel windows on
  the Projected canvas); modify `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameSceneBubbles.cpp`
- Delete: `BubblesDrawing.*`, `ShopSignsDrawing.*`, and what stages 12 and 13 still draw
- Create: `Client/tests/data/heads/crowd-documents.txt`
- Modify: the tests below; README; ADR 0036
- Test: `Client/tests/gui/test_season1_heads.cpp`, `Client/tests/render_parity/test_head_pixels.cpp` (new),
  `test_head_scenes.cpp`, `test_crowd_frame_time.cpp`, `test_frame_parity.cpp`, `test_skin_files.cpp`, the
  contracts test

**Interfaces:**
- Consumes: Tasks 1 and 11 (`boxed`).
- Produces: `GameGui::BubbleWindows`: `Open`, `ShowTheBubbles`, `ShowTheSigns` and `Draw…`. They have no zones
  (call 7). Each frame calls `Changed` only for the records that differ, as the old windows do.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_heads.cpp`: `EachLayerDrawsAsThePortedHeads`.
  - `test_head_pixels.cpp`: every state, both backends, both sizes, 0 px, seen RED once.
  - `test_head_scenes.cpp`:
    - `ThePressesDoWhatTheyDid`;
    - `ARightClickOnAMovedBubbleWhispers`;
    - `TheNextPortedPieceGetsTheSameState`: the duel score after `carteles.rml`;
    - `TheHeadsAreDrawnAtTheirPoints`: after the event object, before the duel score.
  - `test_crowd_frame_time.cpp`: `TheCrowdStaysWithinItsFrameTime`. With `MU_MEASURE_CROWD=1`, the documents' median
    ≤ `crowd-ported.txt`'s median + 1.0 ms on each backend; it writes `crowd-documents.txt`.
  - `test_frame_parity.cpp`: `TheHeadsMatchAcrossBackends`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents and the binding.** Each bubble is a `data-for` record placed with
  `data-style-left` and `data-style-top`; its lines are `mu-text boxed`.
- [ ] **Step 4: Wire the scene, delete the drawing, and move the tests onto data** (lesson 8).
  - `test_chat_bubble_draw.cpp`'s 17 tests: the measures, places, overlap, edges and boxes stay as they are; the
    colours become kinds; the quads become the view's lines and tops.
    - `OnAWiderScreenItIsDrawnInPixels` and `TheEdgeComparesDesignXWithPixels`: the view's area pixels.
    - `TheRightClickOnADrawnBubbleReachesTheWhisper`: as it is.
  - `test_shop_signs.cpp`: `ASignGoesAboveItsOwnerWithItsRows`, `OnAWiderScreenTheSignIsInPixels`,
    `TheRowStopsAtTheBarLine`, `TheChosenSignBlinksWithTheShopCommand`, `ThePkColorsTheSign` and
    `TheBubbleColorsFollowTheSign` read the view. `TheWorldWidthDrawsItsQueries` and the spread tests stay.
  - `test_game_hud.cpp`: `TheTwelfthChildDrawsTheChatBubbles` and `TheThirteenthChildDrawsTheShopSigns` read the views.
- [ ] **Step 5: Run the new tests and every suite by directory.** All pass; goldens as in Task 6.
- [ ] **Step 6: Measure, then capture.**
  - `MU_MEASURE_CROWD=1` on both backends. Over the gate, stop and report with both files (call 14).
  - Real client: `--stats` in Lorencia with the NPCs talking, before and after.
  - Captures: NPC bubbles and a player's bubble with a guild, both sizes, both backends, 0 px. Other players' shops
    are reachable only through the fake server if it can spawn one. Otherwise the PR says so, and the states are
    covered offscreen.
- [ ] **Step 7: Docs, checks and commit.** `feat(client): season1's documents draw the bubbles and the shop signs (chat Task 12)`.

### Task 13: The chat log stops cutting words (the family's one visible change)

**Branch:** `claude/chat-t13-word-wrap`, from Task 12. It starts after Emanuel has seen Task 5's pictures and not
vetoed call 9, 10 or 11.

**Files:**
- Modify: `Client/src/game/Ui/ChatLog.cpp` (`AddToTheLog` calls `WrapAtWords`), `ChatLog.h`'s comment on `AddToTheLog`
- Modify: `Client/tests/data/chat/presses.txt` (the `mensaje-largo` stretch only), and the tests that add a long
  message. Find them with `git grep -n "AddToTheLog\|AddGameMessage\|ChatMessages" Client/tests`, and list each one in
  the PR.
- Modify: `Client/docs/research/07-quirks-y-bugs.md` (a new Q-C row, in Spanish: the original's cut in two and what is
  lost; MuRet's fix, its tests, "visible")
- Test: `Client/tests/ui/test_chat_log.cpp`, `test_chat_scenes.cpp`, `test_game_messages.cpp`

- [ ] **Step 1: Write the failing tests.**
  - `test_chat_log.cpp`:
    - `ALongMessageIsCutAtTheLastSpaceThatFits`;
    - `ALongWordIsCutAsBefore`;
    - `NothingOfAMessageIsLost`: 256 bytes with spaces give every byte but the cut spaces;
    - `TheNameGoesOnTheFirstLineOnly`;
    - `ATextUnderTwentyBytesIsStillOneEntry`;
    - `TheLastLineIsTheNewestRow`;
    - `TheScrollMovesOnceAMessage` (today's, call 11);
    - `SaidRecentlyStillLooksAtTheNewestLine`;
    - `AnAccentedLetterIsOneByteOfTheCut`.
  - `test_chat_scenes.cpp`: `OnlyTheLongMessagesStretchChanges`. `presses.txt` is replayed, and every line outside
    `mensaje-largo` equals the recording byte for byte.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Call `WrapAtWords` in `AddToTheLog`** and push each line in order. Update `mensaje-largo`'s lines, and
  the long-message tests' expectations to the rule, one by one.
- [ ] **Step 4: Run `ui`, `scenes`, `app`, `protocol` and `characterization`.** All pass. No packet changes: the
  protocol suite and the goldens' `sent` column are unchanged.
- [ ] **Step 5: Capture.**
  - In the real client against the fake server, at 1920 × 1080 on both backends: the three long messages out of the
    log's window and in it, before (Task 12's head) and after.
  - The controller sends the pair to Emanuel with «Antes» and «Después».
- [ ] **Step 6: Docs, checks and commit.** The season1 README's chat section says the log wraps at words.
  `feat(client): the chat log wraps at words and loses no text (chat Task 13)`.

## Open questions

1. **The scroll with a long message.** With the log scrolled up, today's 0x45bb20 adds one to the scroll per message,
   even when it adds two lines, so the view drifts one line. With the fix a message can add more lines, and the drift
   grows with them. This plan keeps today's step (call 11). The alternative is one step per line, so a scrolled-up log
   stays still: Emanuel's choice.
2. **Wider second lines.** The lines after the first have no name, so they could use the name's width too (180 plus
   the name's columns). This plan keeps 180 for all of them, as the second line is today.
3. **Other players' shops and the crowd in the real client.** The fake server's chat commands may not spawn other
   players. If they cannot, the crowd is measured offscreen (Task 3's `CrowdScene`) and in Lorencia with the NPCs.

## Self-review (2026-12-15)

- **Spec coverage.** Every window of § 5 has a views task and a documents task: chat log and input (4, 6), message
  area and centred notices in three scenes (7, 8), status icons, warnings, macro and banner (9, 10), bubbles with
  names and shop signs (11, 12). The word-cut non-goal is fixed in 13, with pictures (5) before the chat documents
  (6). `Notices.cpp` and `NoticeWindow.cpp` are accounted for (call 1). Contracts, the skins test, frame parity on
  both backends, captures and the audit mode are in each documents task.
- **Lessons.**
  - Lesson 1: recording comes first, tests only, in Tasks 2 and 3. A re-recording only in Task 13, for one named
    stretch.
  - Lesson 2: the scripts cover every control, packets one step after the last press, held arrows, the boxes, and the
    room sockets.
  - Lesson 3: the incoming hand-offs come from real frames, and the selection balloons' Alpha is pinned.
  - Lesson 4: the typed states use UTF-8.
  - Lesson 5: the pixel claim is word for word, every state, seen RED once.
  - Lessons 6 and 7: `ArtSampling`, and `OpenWindowZones` for the input.
  - Lesson 8: the per-test lists in Tasks 6, 8, 10 and 12.
  - Lesson 9: four groups, recording split in two tasks, the crowd measured and gated.
  - Lesson 10: suites by directory, `-Werror`, 60 lines, the layers and the golden proof.
  - Lesson 11: captures after each documents task.
  - Lesson 12: Spanish kinds in `contracts.md`.
- **Names.** `ChatLogLayout`, `ChatViews`, `ChatPorts`, `MessagesView`, `HeroNoticesView`, `SlidesView`,
  `BubblesView` and `ShopSignsView` are used with the same names in every task that consumes them.
