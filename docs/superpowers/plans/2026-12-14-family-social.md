# Party, guild and friends in season1 (interface step 6, family 4, lane C) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The social windows are drawn by season1 documents filled from view models, pixel-identical to today, in three
sub-families: 4a the party (window, list, life bars), the commands window and the duel (request and score); 4b the
guild window with its tabs, the guild master's window with its mark editor, the positions window and the war score;
4c the old windows (friends, add a friend, boxes, chats, letters, the window list) and the bar's friends icons. Their
clicks and the 3D letter portrait find their places as today. The ported drawing is deleted. The EDIT's drawing
(`mu-edit`, S6) lands first, for this lane and lane B.

**Architecture:** Each window's module fills a plain view at the point where it is drawn today, with the ported reads,
`rand()` and writes in their order, and hands it to its documents through ports kept in its runtime state. Windows
with a corner their draw writes and their step reads (party, commands, guild, guild master, positions) keep that
corner; their places become a layout of offsets (`Kernel::LayoutBox`, S5) written at the draw point from the
documents' zones, so the steps and the guild's old controls work as today. The duel request has fixed places and asks
`InZone`. The old windows stay placed by the game (dragged, resized, re-placed by messages): one document per kind is
shown and drawn once per open window in the manager's order, with a letter's 3D portrait drawn right after its
window. `game/Gui` binds the views through `GameGui::DocumentLayers` (S2) and draws each document by flushing the
sprites and the GUI, as the bar does.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of
work step 6, § Testing). The roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md` (family 4, lane C,
shared machinery S1 to S8). The shape and the shared machinery's names are the inventory's,
`docs/superpowers/plans/2026-12-14-family-inventory.md`: this plan starts when its Task 4 is merged. The copy
(`7645886`, `Client/assets/Spike/identical/party.rml`, `party-list.rml`, `party-life.rml`, `commands.rml`,
`duel-*.rml`, `guild.rml`, `guild-tabs.rml`, `second-guild.rml`, `war-score.rml`, `old-windows.rml`,
`bar-friends.rml`; layers 8, 9, 10, 21, 29, 30, 37, 42 to 45, 50, 54, 58 and 64 of `RmlSpike.cpp`) is read for
technique, never merged. Where the copy recorded pieces (the lists, the guild's tabs, the old windows), this plan binds
views instead.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **`mu-edit` (S6) is planned here, as Task 1**, in its own PR before lanes B and C start; lane B uses it as defined
   here. Only the EDIT's drawing moves: its keys, IME, focus, caret, selection and text stay the game's (`OldEdit`,
   `TextField`, `OldEditInput`, `OldEditFocus`). The EDIT sits in its window's document where the ported draw called
   0x468320, so it stays between the same pieces as today (the guild's name under the mark editor, the letter's three
   fields under the portrait). An EDIT's colours are its document's (each owner fixes them), not the view's.
2. **Fixed windows keep their corner** (party 0x78a7068, commands +0xc of [0x6e592c], guild and guild master
   (0x1c2, 0), positions 0x7d536d0). Their draw writes it and their step reads it a frame later; before the first draw
   it is (0, 0). Their places become a layout of offsets from that corner (overview call 3, S5), written from the
   documents' zones at the draw point. The steps add them to the corner the last draw left. So the frame a window
   opens keeps today's stale corner, and a skin that moves a button moves its click. The duel request has no corner
   and asks `InZone`, as the bar.
3. **The guild's old controls keep their steps.** Its three lists (`Ui::OldList`) and its buttons (`Ui::OldButton`)
   step on their own rectangles. The documents' zones write those rectangles at the point today's draw writes them:
   tab 0 writes the notice list's, tab 2 the union list's, page 0 the guild master's two buttons, page 1 the name
   field's. What the game computes for a place goes as data. The union list hangs from the notice list's height
   (Q-C1293), 100 before tab 0 was ever drawn: season1 places it where the data says.
4. **The old windows stay placed by the game.** The player drags and resizes them, and the game places their
   children (messages 8 and 9). Their documents draw at the places the views give, and their clicks stay the
   controls' rectangles (overview call 6). A skin restyles them; it does not move a control inside them yet (step 5's
   guide says so).
5. **One document per old window kind**: `amigos.rml`, `agregar-amigo.rml`, `caja.rml`, `charla.rml`,
   `carta-leer.rml`, `carta-escribir.rml`, `marco.rml`, `lista-ventanas.rml`. Each open window is filled, shown and
   drawn at its turn in the manager's order (0x490390's walk). A letter's portrait is drawn in 3D right after its
   window's document, so the windows above it cover it. This replaces the copy's four `old-windows` layers. Two chats
   open at once show `charla.rml` twice in a frame.
6. **season1 templates for the shared pieces** (RmlUi `<template>`, with `data-alias` for the fields): the old frame
   `s1-marco` (shadow, then the content, then the title bar, edges, title, buttons and grip, as 0x492500 draws them),
   the list's bar `s1-barra-lista` and the old button `s1-boton`. Emanuel edits each once. Template names are global
   in RmlUi: a skin names its own templates differently, and the skins test fails on a duplicate. `GuiHost` clears
   RmlUi's template cache before a reopen, so a saved template reloads.
7. **Game textures (S7, `game:<slot>`)** land in 4b's first step if family 3 has not landed them. The guild marks and
   the mark editor's colour squares stay textures the game paints (`Guild::GuildMarkTextures`), uploaded at the fill
   in today's order.
8. **Ports live in the module's runtime state** (overview call 8): a new `Party::PartyWindowState`, plus
   `Guild::GuildState::ports`, `Social::SocialState::duelPorts` and `Ui::OldWindowManager`'s walk. The panels and the
   HUD already reach these states. The commands window's go in `Hud::ModuleStates` beside `inventory` and reach
   `HudPanels::Draw` the way inventory Task 3 settled. The bar's friends icons go in `Hud::ModuleStates` beside
   `bar`.
9. **What the game computes from content goes as data** (overview call 6): the party list's places on the world's
   edge, the life bars over the heads, the commands' card at the mouse, the duel score's centre, the war score's x,
   the lists' rows and their bars' thumbs, the chat lines as wrapped, a letter's rows, measured label widths. The
   fills keep the draws' writes (the lists' bars, the blink counters, the EDIT's draw counter, the text measures in
   0x77f31b8, `manager.drawn`).
10. **Kinds are Spanish words.** Party: `lider`, and the list bar `normal`, `lejos` or `marcado`. Commands: `elegido`,
    `encima`, `normal`, and the card `listo` or `no-listo`. War: `equipo` or `otro`. Old windows: `apagada` (not on
    top), buttons `normal`, `encima`, `apretado` and `deshabilitado`, rows `elegida` and `elegida-con-teclas`, chat
    lines `sistema` and `miembro`, letters `leida` and `nueva`. `contracts.md` holds the full lists.
11. **Two PRs per sub-family**, as the spec says (Tasks 2 and 3, 5 and 6, 7 and 8), with Task 1 (S6) and Task 4 (S7,
    only if needed) on their own. 4c is the largest. If its documents PR passes 3,000 changed lines without data, it
    splits by kind (friends and boxes, then chats and letters), each with its own captures.
12. **Pictures before each sub-family** (overview § Pictures). The controller sends them before Tasks 2, 5 and 7, with
    the labels in Task 2's, 5's and 7's first step. 4c's picture adds one line: "Las ventanas viejas se arrastran
    como hoy; la piel cambia cómo se ven, no dónde van sus botones." After Tasks 3, 6 and 8 he gets the before, after
    and difference sheet.

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window".
- "The model is filled at the point of the frame where the window is drawn today." Each fill keeps today's reads and
  writes in order. These include:
  - the world width (0x5bb8d0): the party list's one call, the war score's one and the duel score's eight, each
    with its `rand()`;
  - every `IsOpen` of a protected panel;
  - the own record's accesses (tab 0's member count: 3848 `rand()` per close);
  - the texts' measures (0x77f31b8) and `hud.textColors`, `hud.dcFont`;
  - the old controls' writes (bars, blinks, the EDIT's draw counter, re-placing);
  - the guild marks' uploads.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- The 3D portrait stays 3D (`Messenger/LetterPortrait`, its `rand()` and pose): only its turn moves, right after its
  window's document.
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations (`Kernel` 7, `Ui` 8, `Party`, `Guild`,
  `Social`, `Messenger` and `Hud` 9, `Gui` and `Session` 10, `Scenes` 11).
- "The intent runs at the point of the game's step where the click fires today, so packets and their order are the
  same." Every document of this plan takes no input (`pointer-events: none` on its body).
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it."
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`) and its test fails when it differs.
- MuMain has no license: its behavior only, never its code or RCSS. Look up RmlUi and SDL APIs with Context7
  (templates, `data-alias` and `Rml::Factory::ClearTemplateCache` were checked for call 6).
- CI's Debug build is `-Werror`: run `/tmp/gui-kit/werror-full.py` and `clang-tidy-18 -p /tmp/build-main -quiet
  -checks='-*,misc-include-cleaner'` on every changed `.cpp` and `.h` (tests' headers too), `/tmp/gui-kit/checks.sh`
  (functions of at most 60 lines) and `clang-format-18 -i`. `git diff --cached | grep -c local-stub` prints 0.
- One PR per task, each based on the previous task's branch; commits end with the session's two trailer lines.

## Review Focus

1. **The frame a fixed window opens** (P, D, G, the bar's buttons, the guild master's 01): the step reads the corner
   the last draw left, (0, 0) before any draw. The mouse at (0..190, 0..433) belongs to the UI that frame, and a press
   there does not reach the world, as today: Task 2's `TheOpeningFrameKeepsTheStaleCorner`, Task 3's and Task 6's
   scene runs of it.
2. **Two old windows of one kind and a portrait between windows**: two chats show their own lines, members and
   fields. The window above a letter covers its 3D portrait, and the one below does not: Task 8's
   `TwoChatsDrawTheirOwnTexts` and `APortraitSitsBetweenItsWindowAndTheNext`.
3. **Accents in names and fields**: a friend called "Ñandú", a letter subject "Maná", a guild notice with "é". They
   reach the screen in the same letters, and an EDIT's caret after an accented letter stands one column on: Task 1's
   `AnAccentedCharacterIsOneColumn`, and each view task's `TextsComeComposedInUtf8`.
4. **A press on an edge at 1.6 and 2.25 pixels a unit, after a resize and at an interface size of 150 %**: the kick
   buttons, the commands' strict-sided buttons, the guild tabs, the mark editor's cells and palette, and the
   positions window (whose step looks at y + 0x29 where its draw paints y + 0x27). Each picks what the ported
   rectangle picked: the edge presses in each `presses.txt` and Tasks 3 and 6's `TheDocumentsLayoutIsTheOriginals`.
5. **The ported piece after each document** gets the `SpriteBatch` colour, blend, alpha test and texture the deleted
   code left: the character window after the party window, the dialogs after the old windows, the bar's
   `barra-frente.rml` after the friends icons. Each documents task's `TheNextPortedPieceGetsTheSameState`.

## Files

| Where | What |
| --- | --- |
| `engine/Gui/Season1/MuEdit.*` (new), `Season1Elements.cpp` | `mu-edit` (S6) |
| `engine/Gui/GuiTextures.*`, `GuiHost.cpp` | `game:<slot>` (S7, if needed); the template cache cleared on a reopen |
| `game/Ui/EditView.h`, `.cpp` (new) | an EDIT's view and its fill (S6's game side) |
| `game/Ui/OldControlViews.h`, `.cpp` (new) | the old list's frame and bar, the old button, the tab headers, the checkbox as views |
| `game/Ui/OldWindowViews.h`, `.cpp` (new), `OldWindowViewDrawing.*` (new, deleted in Task 8), `OldWindowDraw.*`, `FriendWindowsDraw.*`, `LetterWindowsDraw.*` | the old windows' views, the walk, the ports |
| `game/Kernel/WindowLayouts.h`, `HudState.h` | `PartyLayout`, `CommandsLayout` |
| `game/Party/PartyView.h` (new), `PartyDrawing.*` (new, deleted in Task 3), `GamePartyWindow.*` | the party's view, ports and state |
| `game/Hud/CommandsView.h` (new), `CommandsDrawing.*` (new, deleted in Task 3), `GameCommandsWindow.cpp`, `ModuleStates.h`, `GameHud.cpp` | the commands' view; the friends icons' port |
| `game/Social/DuelView.h` (new), `DuelDrawing.*` (new, deleted in Task 3), `GameSocialDrawing.*`, `GameSocialSteps.*`, `SocialState.h` | the duel's view and ports |
| `game/Guild/GuildView.h` (new), `GuildViewDrawing.*` (new, deleted in Task 6), `GuildState.h`, `GuildWindow*.cpp`, `SecondGuildWindow.cpp`, `GuildDrawing.cpp`, `GuildPanels.cpp` | the guild's views, layouts, ports |
| `game/Session/RuntimeStates.h`, `GamePanelSet.*`, `SessionContexts.cpp` | `partyWindow` |
| `game/Gui/PartyWindows.*`, `CommandsWindows.*`, `DuelWindows.*`, `GuildWindows.*`, `OldWindowDocuments.*` (new), `Contracts.cpp` | the bindings |
| `game/Scenes/GameSceneParty.cpp`, `GameSceneGuild.cpp`, `GameSceneFriends.cpp` (new), `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h` | opening the documents, the ports, the old windows' stage |
| `Client/assets/Interface/skins/season1/`: `grupo*.rml`, `comandos.rml`, `duelo*.rml`, `gremio*.rml`, `guerra.rml`, the old windows' eight, `amigos-barra.rml`, `marco-viejo.rml`, `lista-vieja.rml`, `boton-viejo.rml`, `grupo.rcss`, `gremio.rcss`, `amigos.rcss` | season1's documents and templates |
| `Client/tests/data/party/`, `guild/`, `friends/` (new) and the tests named in each task | the data and the tests that outlive the ported windows |

---

### Task 1: `mu-edit`, an EDIT drawn from the game's field (S6)

**Files:**
- Create: `Client/src/engine/Gui/Season1/MuEdit.h`, `.cpp`; modify `Season1Elements.cpp` (registration) and the
  `engine/Gui` CMake list
- Create: `Client/src/game/Ui/EditView.h`, `.cpp`
- Modify: `Client/src/game/Ui/OldWindowDraw.cpp` (`DrawTheOldEdit` takes its writes from `ViewOfTheEdit`)
- Create: `Client/tests/gui/data/skins/season1/campo.rml` (one `mu-edit` bound to an `EditView`)
- Test: `Client/tests/gui/test_season1_edit.cpp`, `Client/tests/ui/test_edit_view.cpp` (new); `test_old_controls.cpp`,
  `test_old_edit_lines.cpp`, `test_chat_input.cpp` and `test_letter_windows_draw.cpp` unchanged and green

**Interfaces:**
- Consumes: S3's `Tests::VerticesOf`, `ExpectTheSameVertices`, `SkinDocuments` (inventory Task 2).
- Produces:

```cpp
namespace Client::Ui
{
// What 0x468320 draws of an EDIT this draw. Positions count characters: the field's Windows-1252 bytes, one each.
struct EditView
{
    // UTF-8: the rows in view as the game splits them (Ui/OldEditLines for a multiline field, from its first row in
    // view; one row from `firstColumn` otherwise), '\n' between rows; one '*' per character when masked.
    std::string text;
    bool masked = false;     // measured in bold (ES_PASSWORD, TextField::Masked)
    bool multiline = false;  // +0xc4
    int firstColumn = 0;     // a single-line field's first character in view
    int caretRow = 0;
    int caretColumn = -1;    // -1: no caret this draw (no Windows focus, or the blink's off half: +0x80 % 24 >= 12)
    int selectionStart = 0;  // a single-line field with the focus; start == end, none
    int selectionEnd = 0;
    bool blackUnder = false; // +0x4c & 8
};

// 0x468320's reads and writes in its order: +0x80 counted, the caret's height measured the first time, a multiline
// field followed to its caret (followCaret, firstLine). Then what it draws.
[[nodiscard]] GAME_API EditView ViewOfTheEdit(OldEdit& edit, bool focused, const OldWindowDrawContext& context);
} // namespace Client::Ui
```

- `mu-edit`'s attributes: `text`, `masked`, `multiline`, `first-column`, `caret-row`, `caret-column`,
  `selection-start`, `selection-end` and `black-under`, as above. `text-color` and `background` are fixed by the
  document, as `mu-text`'s. Its box is the EDIT's (left, top, width and height in dp: the field's base). It draws
  `OldDraw::DrawTheOldEdit`'s quads: the box in `background`, the text 3 pixels inside in the normal font, the
  selection on 0xff969696, and the caret's column on 0xffc8c8c8 at the height of "Q". Its pixel arithmetic is the
  original's, through the canvas's transform, as `mu-text`'s. It measures with the services' fonts, as `mu-text`
  does. The multiline field's bar is not part of it (Task 7's `EditBarView`).
- `DrawTheOldEdit` keeps its signature and draws from `ViewOfTheEdit` until the last EDIT moves (families 5, 7, 8, 9
  and 3 use it). That family records its vertices before deleting it.

- [ ] **Step 1: Write the failing tests.**
  - `test_edit_view.cpp`:
    - `TheViewCountsTheDrawsAsTheDrawDid`: 24 views of a focused field raise `draws` by 24, with `caretColumn` ≥ 0 in
      the first 12 and -1 in the next 12.
    - `TheCaretHeightIsMeasuredOnce`: `caretHeight` is 0 before the first view and the height of "Q" after it.
    - `AnAccentedCharacterIsOneColumn`: "Maná" (Windows-1252) with the caret at 4 gives `text` "Maná" in UTF-8 and
      `caretColumn` 4.
    - `AMaskedFieldShowsStars`: "secret" masked gives "******" and `masked`, and no field of the view holds "secret".
    - `AMultilineFieldFollowsItsCaret`: six rows of which three fit, the caret typed in row 5, give rows 3 to 5 and
      `caretRow` 2. `firstLine` is 3 afterwards.
  - `test_season1_edit.cpp`:
    - `AnEditDrawsAsTheOldEdit`: parametrized over fields × {1024 × 768, 1920 × 1080}. The vertices `campo.rml`
      gives after `ViewOfTheEdit` equal `OldDraw::DrawTheOldEdit`'s for a copy of the same field, art file and
      blend included. The fields:
      - empty and focused;
      - "Lorencia" with the caret at 3, on and off;
      - a selection 2..5;
      - 40 characters scrolled to column 25;
      - eight masked;
      - "Maná";
      - multiline, three of six rows in view, the caret in row 2;
      - unfocused with a selection (none drawn);
      - `+0x4c & 8`.
    - `AnEditFollowsTheInterfaceSize`: the same at 150 % and after `GuiHost::Resize` to 1600 × 900.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement `ViewOfTheEdit`** by moving `DrawTheOldEdit`'s writes and measures into it. Then implement
  `MuEdit` on `mu-text`'s text drawing (its column modes), and register it.
- [ ] **Step 4: Run `test_edit_view`, `test_season1_edit`, the `ui` and `gui` suites.** All pass.
- [ ] **Step 5: Checks and commit.** `feat(client): mu-edit draws an EDIT from the game's field (social Task 1)`.

### Task 2: The party, the commands and the duel fill views (4a, no visible change)

**Files:**
- Modify: `Client/src/game/Kernel/WindowLayouts.h`, `HudState.h`
- Create: `Client/src/game/Party/PartyView.h`, `PartyDrawing.h`, `.cpp`; modify `GamePartyWindow.h`, `.cpp`
- Create: `Client/src/game/Hud/CommandsView.h`, `CommandsDrawing.h`, `.cpp`; modify `GameCommandsWindow.cpp`,
  `ModuleStates.h`, `GameHud.cpp` (stages 3 and 14)
- Create: `Client/src/game/Social/DuelView.h`, `DuelDrawing.h`, `.cpp`; modify `GameSocialDrawing.*`,
  `GameSocialSteps.*`, `SocialState.h`
- Modify: `Client/src/game/Session/RuntimeStates.h`, `GamePanelSet.*`, `SessionContexts.cpp`
- Create: `Client/tests/data/party/quads.txt`, `handoff.txt`, `presses.txt`
- Test: `Client/tests/scenes/test_party_view.cpp`, `test_party_scenes.cpp` (new). These stay unchanged and green:
  `test_game_party_window.cpp`, `test_party_life.cpp`, `test_game_commands_window.cpp`,
  `test_game_social_drawing.cpp`, `test_game_social_steps.cpp`, `test_social_requests.cpp` and the characterization
  goldens.

**Interfaces:**
- Consumes: S3, S4 (`GuiScene`, `ScenePress`, `FrameLine`, `ReplayAgainst`), S5 (`Kernel::LayoutBox`). If S4's
  `GuiScene` cannot take a server packet, this task adds `void GuiScene::Receive(std::span<const std::byte> packet)`
  through the scene's session, as `test_game_letters.cpp` routes them.
- Produces:

```cpp
namespace Client::Kernel
{
inline constexpr std::size_t CommandButtonCount = 12; // Ui::CommandCount, 0 unused (static_assert in Hud)

// The party window's places from its corner (HudState::partyX, partyY), the original's by default.
struct PartyLayout
{
    std::int32_t width = 190;  // 0x5e3cb5: the mouse over the window
    std::int32_t height = 433;
    LayoutBox close{25, 395, 24, 24};
    std::array<LayoutBox, PartySlots> kick; // {140, 55 + 35 · slot, 24, 24} (0x5e3d83)
};

// The commands window's, from HudState::commandsX, commandsY. The step keeps its strict sides (x > left, x < right).
struct CommandsLayout
{
    std::int32_t width = 190;
    std::int32_t height = 433;
    LayoutBox close{25, 395, 24, 24};
    std::array<LayoutBox, CommandButtonCount> buttons; // command c: {45, 53 + 28 · c, 108, 20}
};
} // namespace Client::Kernel

namespace Client::Party
{
struct PartyHelp { bool shown = false; std::string text; };

struct PartyMember          // 0x5f0df0, one every 35
{
    std::string name; std::string map; std::string cell; std::string numbers; // UTF-8, as composed today
    bool leader = false;    // the first: "lider", on the red background
    int life = 0;           // the bar's width of 90
    bool kickShown = false; bool kickPressed = false; PartyHelp kickHelp;
};

struct PartyListRow         // 0x5f130a, one every 19 from the world's width − 50
{
    float left = 0.0f; float top = 0.0f;  // exact
    bool backShown = true; bool hovered = false;
    int tenths = 0; std::string mark;     // "normal", "lejos" (not in view) or "marcado" (+0x20 & 8)
    std::string name;
};

struct PartyLifeBar         // 0x5a89b0, over a head, from the projection
{
    float left = 0.0f; float top = 0.0f; int tenths = 0;
    bool hovered = false; std::string text; // "HP : n0%"
};

struct PartyView
{
    // 3
    std::vector<PartyLifeBar> life;
    // 18, open
    bool open = false; std::string title; std::array<std::string, 7> emptyLines; // 191..197 without members
    std::vector<PartyMember> members; PartyHelp closeHelp;  // the helps filled after the place
    // 18, closed
    std::vector<PartyListRow> list;
};

enum class PartyLayer : std::uint8_t { Life, Window, List }; // grupo-vida.rml, grupo.rml, grupo-lista.rml
struct PartyPlace { std::int32_t x = 0; std::int32_t y = 0; Kernel::PartyLayout layout; };

struct PartyPorts
{
    std::function<std::optional<PartyPlace>(const PartyView& view)> place;
    std::function<void(PartyLayer layer, const PartyView& view)> show;
};

// In Session::RuntimeStates::partyWindow; PartyPanels and the HUD (ModuleStates::partyWindow) hold it.
struct PartyWindowState { const PartyPorts* ports = nullptr; };
} // namespace Client::Party
```

- `Hud::CommandsView` (in `Hud/CommandsView.h`):
  - `title`;
  - `buttons` (per command: `chosen`);
  - `names` (per command: `text`, `kind` "normal", "elegido" or "encima", `checked`);
  - `closeHelp`;
  - `chosenName`, the name in the title box at (x + 0x23, y + 0x2d);
  - `card`: `shown`, `left` and `top` (the mouse + 5), `name`, and `kind` "listo" or "no-listo";
  - `notice`.

  `Hud::CommandsPlace {x, y, layout}` and `Hud::CommandsPorts {place, show}`. `ModuleStates` gains
  `const CommandsPorts* commands = nullptr;` and `Party::PartyWindowState& partyWindow`.
- `Social::DuelView`:
  - `score`: `shown`; `center`, exact (the first of the eight world-width calls, all eight still made); `heroName`,
    `rivalName`, `heroScore`, `rivalScore`;
  - `request`: `shown`, `name` ("[name]"), `lines` (910 and 911), `yesHovered`, `noHovered`.

  `Social::DuelLayer {Score, Request}` (`duelo-marcador.rml` at HUD stage 14, `duelo.rml` at the duel request's
  stage) and `Social::DuelPorts {inZone(zone), show(layer, view)}` with the zones `duelo`, `si` and `no`.
  `SocialState` gains `const DuelPorts* duelPorts = nullptr;`. `StepTheDuelRequest(context, const SocialState&)` asks
  them; without ports, no zone holds the mouse.
- `HudState` gains `Kernel::PartyLayout partyLayout;` and `Kernel::CommandsLayout commandsLayout;`. Each step adds
  its layout to the corner the last draw left, with today's arithmetic and today's sides.
- The fills and their order:
  - The party at 18: the fill, then `place` (or today's corner and the default layout), then the corner and the
    layout written, then the helps' fill (kick and close: `MouseIn` at the corner plus the layout), then
    `show(Window)`.
  - The party, closed: the world width with its `rand()`, the list's fill, `show(List)`.
  - The party's life at stage 3: its fill, `show(Life)`.
  - The commands, at their turn in 18: the party's order, with the names' hover from the layout.
  - The duel score at 14: eight world-width calls in today's order, then `show(Score)`.
  - The duel request at its stage: its fill, `show(Request)`.
- `PartyDrawing.h`, `CommandsDrawing.h` and `DuelDrawing.h` (`GAME_API`, deleted in Task 3) draw each layer's view as
  today's quads, for the tests and for a frame without ports.

- [ ] **Step 1: Record the data before any change**, with the code at Task 1's head and the harness's record mode,
  under `Client/tests/data/party/`.
  - The states:
    - an empty party, open;
    - three members with the hero as leader, then as the second, the third out of view (`lejos`) and the second
      `marcado`;
    - each kick and close help in turn;
    - the party closed with the inventory open (its width's `rand()`) and closed;
    - the life bars of two members in view, one under the mouse;
    - the commands window with no choice, with command 3 chosen, and with command 11 hovered;
    - the card on a player in range (`listo`) and out of range (`no-listo`), with each notice (states 0, 0xff and
      0xfe);
    - a duel request with a ten-letter name, each button hovered;
    - the duel score at 3 to 1.
  - `quads.txt` and `handoff.txt`: each state's quads of each layer at 1024 × 768 and 1920 × 1080, and the batch's
    state after each.
  - `presses.txt`, the behavior script at 1920 × 1080, with the probe:
    - P opens the window (C1 03 42); the fake server sends the list (C1 42) with three members;
    - a hover over the window and over each kick button;
    - the leader kicks member 2 (C1 04 43);
    - the close button, then P again;
    - with the party closed, a hover over each list row;
    - D opens the commands; each command 1 to 11 chosen in turn and used with the right click on a player two cells
      away: trade 36, shop C1 10 3F 05, party 40, whisper (the focus moves), guild join 50, alliance E5 01 01,
      hostility E5 02 01, its end (C1 05 18 and E5 02 02), duel AA;
    - an invitation answered with Enter (C1 41);
    - leaving the party with the own kick (C1 04 43);
    - a duel request from the server, a hover over yes, then yes (C1 10 AC);
    - the duel score shown for 30 frames;
    - presses one pixel inside and one outside each kick, close and command button's edge;
    - the frame P opens with the mouse at (100, 100) before the first draw, and a click there.
  - The probe:
    - `partyCount` and the slots' names;
    - `hud.partyX` and `partyY`, `commandsX` and `commandsY`;
    - the commands window's `chosen`, `target` and `states`;
    - the duel's two flags (0x78abad8 and 0x78abad9);
    - `mouseOnUi` and `pendingClick`.
- [ ] **Step 2: Write the failing tests.**
  - `test_party_view.cpp`, driving `DrawTheHud` as `test_game_party_window.cpp` does:
    - `TheViewsHoldWhatTheWindowsDraw`: in the three-member state, the party, commands and duel views hold its values.
    - `TheSplitDrawsTheSameWindows`: for every recorded state at both sizes, `PartyDrawing`'s, `CommandsDrawing`'s and
      `DuelDrawing`'s quads and hand-off equal `quads.txt` and `handoff.txt`, with the same `rand()` count.
    - `TheDuelScoreTakesItsEightRands`: the score's fill draws eight `rand()`, in today's order with the bubbles and
      the slides around it.
    - `TextsComeComposedInUtf8`: a member "Ñandú" and Text.bmd's 190 with an accent arrive in UTF-8.
    - `TheDefaultLayoutsAreTheOriginals`: `PartyLayout{}` and `CommandsLayout{}` equal the steps' constants, written
      in the test as numbers.
  - `test_party_scenes.cpp`, on S4's recorder:
    - `ThePressesDoWhatTheyDid`: `presses.txt` replays with no ports.
    - `TheOpeningFrameKeepsTheStaleCorner`: before any draw, the frame P opens, a click at (100, 100) is the UI's and
      sends nothing.
    - `AMovedLayoutMovesTheClicks`: a test `place` moves the kick buttons 10 units right. A press on the old place
      misses, one 10 to the right kicks.
- [ ] **Step 3: Run them and watch them fail.**
- [ ] **Step 4: Implement.** Write the layouts, the views and their fills (`Fill…`, each within 60 lines), the orders
  above, the steps on the layouts, the duel's ports and the drawings. Nothing fills the ports yet.
- [ ] **Step 5: Run the new tests, then the `scenes`, `protocol` and `characterization` suites.** All pass with the
  recorded data and unchanged goldens.
- [ ] **Step 6: Checks and commit.** `refactor(client): the party, the commands and the duel fill views (social Task
  2)`.

### Task 3: season1's party, commands and duel documents; their ported drawing goes (4a)

**Files:**
- Create: `Client/assets/Interface/skins/season1/grupo.rml`, `grupo-lista.rml`, `grupo-vida.rml`, `comandos.rml`,
  `duelo.rml`, `duelo-marcador.rml`, `grupo.rcss`
- Create: `Client/src/game/Gui/PartyWindows.*`, `CommandsWindows.*`, `DuelWindows.*`; modify `Contracts.cpp`,
  `Client/assets/Interface/contracts.md`
- Create: `Client/src/game/Scenes/GameSceneParty.cpp`; modify `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h`
  (a line each)
- Delete: `Client/src/game/Party/PartyDrawing.*`, `Hud/CommandsDrawing.*`, `Social/DuelDrawing.*`
- Create: `Client/tests/gui/data/skins/movida/grupo.rml` (the kick buttons 10 units right), `comandos.rml` (button 3
  20 units lower)
- Modify: the window-quad assertions of `test_game_party_window.cpp`, `test_party_life.cpp`,
  `test_game_commands_window.cpp` and `test_game_social_drawing.cpp` read the recorded data; their `rand()`, state and
  packet assertions stay. `Client/assets/Interface/skins/README.md`.
- Test: `Client/tests/gui/test_season1_party.cpp` (new), `test_party_scenes.cpp`,
  `Client/tests/render_parity/test_frame_parity.cpp`, `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Task 2; S1 (`ZoneBox`), S2 (`DocumentLayers`, `ViewFields`), S8 (`mu-tint`), `GameGui::KindOf`.
- Produces:

```cpp
namespace Client::GameGui
{
inline constexpr std::array<std::string_view, 3> PartyDocuments{"grupo-vida", "grupo", "grupo-lista"};
class GAME_API PartyWindows // model "party"
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<PartyWindows>, std::string> Open(Gui::GuiHost& host);
    // The window's fields but the helps, laid out on `canvas`: the corner from the zone `party`, the layout from the
    // others (the original's box for one it lacks or hides). None without the zone `party`.
    [[nodiscard]] std::optional<Party::PartyPlace> Place(const Party::PartyView& view,
                                                         const Render::CanvasTransform& canvas);
    void Show(Party::PartyLayer layer, const Party::PartyView& view, const Render::CanvasTransform& canvas);
    void Draw(Party::PartyLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
};
// CommandsWindows (model "commands", "comandos") and DuelWindows (model "duel", "duelo-marcador" and "duelo", with
// InZone for the request's zones) have the same shape.
} // namespace Client::GameGui
```

- Zones (each on a wrapper always shown, inventory call 4):

| Document | Zone | Layout or use | season1, from the corner |
| --- | --- | --- | --- |
| `grupo.rml` | `party` | the corner, `width`, `height` | 450, 0; 190 × 433 |
| | `close` | `close` | 25, 395, 24 × 24 |
| | `kick` (index: slot) | `kick[slot]` | 140, 55 + 35 · slot, 24 × 24 |
| `comandos.rml` | `commands`, `close` | the corner, `close` | 450, 0; 25, 395 |
| | `command` (index 1 to 11) | `buttons[c]` | 45, 53 + 28 · c, 108 × 20 (the art is 100 × 25 inside it) |
| `duelo.rml` | `duelo`, `si`, `no` | `InZone` | 0xd5..0x1aa × 0x6e..0x118; 0xed..0x133 and 0x14c..0x192 × 0xfa..0x10f, on the Hud canvas, with the step's sides |

- `grupo-lista.rml` and `grupo-vida.rml` place their rows and bars where the view says. `duelo-marcador.rml` places
  them from `center`.
- `GameSceneParty.cpp` opens the three window sets when the game scene enters and closes them when it leaves. It
  points `partyWindow.ports`, `ModuleStates::commands` and `SocialState::duelPorts` at their ports. `show` is
  `Show`, `canvas.flushSprites()`, `Draw` and `canvas.flushGui()`, leaving the batch as the deleted code left it.
  The life is on the Right canvas, the window and the list on the Right one, the duel's two on the Hud one.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_party.cpp`:
    - `EachLayerDrawsAsThePortedWindows`: for every case of `quads.txt` at both sizes, each layer's `GuiDrawList`
      vertices equal the recorded quads.
    - `TheDocumentsLayoutIsTheOriginals`: `Place` gives the corner (450, 0) and `PartyLayout{}`, and the commands' its
      layout. It holds at both sizes, after `GuiHost::Resize` to 1600 × 900, and at an interface size of 150 %.
    - `TheDuelZonesAreTheSteps`: every reference point of the Hud canvas's band 200..420 × 100..290 is in `si`, `no`
      and `duelo` exactly where `StepTheDuelRequest`'s ranges put it.
  - `test_party_scenes.cpp`, now with the documents:
    - `ThePressesDoWhatTheyDid`: edge presses included.
    - `TheOpeningFrameKeepsTheStaleCorner`.
    - `AMovedKickMovesItsClick`: with the skin `movida`, the press and the art move 10 units right.
    - `AMovedCommandMovesItsClick`: with the skin `movida`, command 3 is chosen 20 units lower.
    - `TheNextPortedPieceGetsTheSameState`: after each layer, the batch equals `handoff.txt`.
    - `TheWindowsAreDrawnAtTheirPoints`: with a recording port, the order is:
      - life at stage 3, between the war score and the switch holders;
      - the party first in 18, before the character window;
      - the commands between window 0x2000 and the guild master's;
      - the score at 14, before the slides;
      - the request after the old windows and before the dialogs.
  - `test_frame_parity.cpp`: `ThePartyMatchesAcrossBackends`, a frame with the party window, the commands and the
    duel score on OpenGL and SDL GPU, within the file's GUI tolerance.
  - The contracts test: `contracts.md`'s `party`, `commands` and `duel` sections with their zones and kinds.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents and the three bindings.** Take the technique from the copy's `party.rml`,
  `commands.rml` and `duel-*.rml`, and change three things: kinds instead of colours, the views' field names, and
  zones on wrappers. The party list and the life bars are `data-for` over the view's rows, not recorded pieces.
- [ ] **Step 4: Wire the scene, delete the three drawings**, and move the tests' window-quad checks onto the recorded
  data.
- [ ] **Step 5: Run the new tests and the `gui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass. In the goldens only `draw` may differ, as inventory Task 4 settled.
- [ ] **Step 6: Capture and measure.**
  - Captures: with the copy's capture scripts and the world in black, at 1024 × 768 and 1920 × 1080, capture Task 2's
    head and this head. Capture the party open and closed, the commands with the card, the request and the score.
    Every pair differs by 0 pixels.
  - The audit mode: with only RmlUi drawing, the six layers are whole.
  - The real client against the fake server: invite, kick, leave, a duel.
  - `--stats` on OpenGL and SDL GPU (lavapipe), before and after, goes in the PR body.
- [ ] **Step 7: Docs, checks and commit.** The README gets the six documents, their zones and kinds.
  `feat(client): season1's documents draw the party, the commands and the duel (social Task 3)`.

### Task 4: Game textures in season1 (S7), only if family 3 has not landed them

Run `git log --oneline origin/main -- Client/src/engine/Gui/GuiTextures.cpp | head` and `grep -n '"game:'
Client/src/engine/Gui/GuiTextures.cpp`. If `game:` is there, skip this task and use family 3's names.

**Files:**
- Modify: `Client/src/engine/Gui/GuiTextures.h`, `.cpp`
- Test: `Client/tests/gui/test_gui_textures.cpp`, `test_season1_elements.cpp`

**Interfaces:**
- Produces: `[[nodiscard]] ENGINE_API std::string GameSource(Render::TextureSlot slot);` ("game:<n>"). `Load("game:<n>")`
  loads nothing, gives the slot with its uploaded size, is never released by the GUI, and is drawn straight (the
  game's pixels, as `straight:`). A slot outside the game's guild mark range is none, with a line in the log.

- [ ] **Step 1: Write the failing tests.**
  - `AGameSlotIsTheGamesTexture`: an 8 × 8 image uploaded at `Render::FirstGuildMarkTextureSlot` and a document's
    `<mu-img src="game:…">` give vertices on that slot, with the art named "game:<n>".
  - `AGameSlotOutsideTheRangeIsNone`.
  - `TheGuiDoesNotReleaseAGameSlot`.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the `gui` suite.** All pass.
- [ ] **Step 5: Checks and commit.** `feat(client): season1 draws textures the game paints (social Task 4)`.

### Task 5: The guild fills views; the old controls as views (4b, no visible change)

**Files:**
- Create: `Client/src/game/Ui/OldControlViews.h`, `.cpp`
- Create: `Client/src/game/Guild/GuildView.h`, `GuildViewDrawing.h`, `.cpp`
- Modify: `Client/src/game/Guild/GuildState.h`, `GuildWindow.cpp`, `GuildWindowTabs.cpp`, `SecondGuildWindow.cpp`,
  `GuildDrawing.cpp` (the war score, the positions window), `GuildPanels.cpp`
- Modify: `Client/src/game/Ui/OldWindowDraw.cpp` (`DrawTheListBar`, `DrawTheButton`, `DrawTheChosenRow` take their
  writes and reads from the views' fills)
- Create: `Client/tests/data/guild/quads.txt`, `handoff.txt`, `presses.txt`
- Test: `Client/tests/ui/test_old_control_views.cpp`, `Client/tests/scenes/test_guild_view.cpp`,
  `test_guild_scenes.cpp` (new). These stay unchanged and green: `test_guild_window.cpp`,
  `test_second_guild_window.cpp`, `test_guild_drawing.cpp`, `test_guild_marks.cpp`, `test_guild_receive.cpp`,
  `test_old_controls.cpp`.

**Interfaces:**
- Consumes: Task 1 (`EditView`, `ViewOfTheEdit`), Task 4 or family 3 (`GameSource`), S5.
- Produces, in `Ui/OldControlViews.h`:

```cpp
namespace Client::Ui
{
// A list's frame and bar as 0x47a810's draw leaves them: PlaceTheListBar runs in its fill (the write the draw does).
struct OldListFrame
{
    int left = 0; int top = 0; int width = 0; int height = 0; // from the base, rectMode 2 resolved
    float trackTop = 0.0f; float trackBottom = 0.0f;
    float thumbTop = 0.0f; float thumbHeight = 0.0f;           // the whole track with fewer than the rows
    bool upPressed = false; bool downPressed = false;          // flipped arrows: the click on them at draw time
    int firstShown = 0;
};
[[nodiscard]] GAME_API OldListFrame FrameOfTheList(OldList& list, std::size_t size, const OldWindowDrawView& view);

// 0x461cd0's band: "elegida" (alpha 0.3) or "elegida-con-teclas" (0.7, the list has the arrow keys); empty, none.
[[nodiscard]] GAME_API std::string RowKindOf(const OldList& list, std::size_t size, std::int32_t row,
                                             std::int32_t focusedList);

struct OldButtonView        // 0x45b2e0
{
    bool shown = false; int left = 0; int top = 0; int width = 0; int height = 0;
    std::string label; int labelLeft = 0;   // centred as ((side − text) + 0.5) · 0.5, measured by the game
    std::string kind;                       // "normal", "encima", "apretado" or "deshabilitado"
};
[[nodiscard]] GAME_API OldButtonView ViewOfTheButton(const OldButton& button, const OldWindowDrawContext& context,
                                                     const OldWindowDrawView& view);
} // namespace Client::Ui
```

- In `Guild/GuildView.h`:
  - `GuildWindowView`:
    - `title`; `guildLine` ("%s ( Score:%d )") or `noGuildLines` (185 to 187); `closeHelp`;
    - `tabs` (shown, current, the three labels and their measured lefts);
    - tab 0: `markSource` (the 48 mark), its rows, `notice`, `noticeFrame`, `leave`;
    - tab 1: `members` rows (name, rank text, row kind) with `membersFrame`, and the master's three buttons;
    - tab 2: `noUnionLines` (1257 to 1267, the last six `resaltada`) or `unions` rows (mark source, name, number) with
      `unionsFrame` and `unionsBottom` (Q-C1293's height, data), and its two buttons.
  - `SecondGuildView`:
    - `page`, `title`; page 0's `question` or `guildLine`, with `create` and `mark`;
    - pages 1 and 2: `nameField` (an `EditView`), the grid's 64 `cellSources`, the palette's 16 `paletteSources`,
      `chosenSource`, the two rows;
    - page 3: `name`, `newMarkSource`;
    - `back`, `next`, `closeHelp`.
  - `GuildPositionsView`: the two boxes (`chosen`), the four texts and the two buttons.
  - `WarScoreView`:
    - `shown`, `left` (exact: the world width · 0.5 − 20);
    - per side: `markSource`, `score`, `name`, `kind` "equipo" or "otro";
    - `secondScore`, the F3 23 one.
- Layouts in `GuildState.h`, written from the zones at the draw point:
  - `GuildLayout`: `width`, `height` (190 × 433), `close`, `tabs[3]` ({15, 75}, {67, 75}, {119, 75}, 52 × 16), and
    the lists' and buttons' boxes from `GuildState.h`'s constants.
  - `SecondGuildLayout`: `close`, `grid` ({50, 100}, 15 a cell), `palette` ({15, 260}, 20 a cell, 2 × 8), `create`
    and `mark` ({45, 90} and {45, 114}, 100 × 20), `next` and `back` ({97, 360} and {45, 360}, 50 × 18),
    `nameField` ({0x3f, 0x3c}, 0x46 × 0xe).
  - `GuildPositionsLayout`: `width`, `height` (0xd5 × 0xfa), `assistant` {0x14, 0x13, 0xaa, 0x14}, `battleMaster`
    {0x14, 0x29, 0xaa, 0x14} (the step's 0x29; the art stays at 0x27), `ok` {0x37, 0x75} and `cancel` {0x6e, 0x75},
    0x32 × 0x12.
  - Each old control's base is written from its layout at the point today's draw writes it (call 3). The others keep
    `GuildState.h`'s numbers.
- `GuildLayer {War, Window, Create, Positions}` (`guerra.rml` at HUD 2, `gremio.rml` and `gremio-crear.rml` at their
  turns in 18, `gremio-cargos.rml` at the panels' dialog). `GuildPlace {x, y, the layer's layout}` and
  `GuildPorts {place(layer, view), show(layer, view)}`; `GuildState` gains `const GuildPorts* ports = nullptr;`.
- Mark sources are `Render::TextureSlot`s from `GuildMarkTextures` (uploaded in the fill, in today's order,
  Q-C1290's overwrite included); `game/Gui` turns them into `GameSource`.
- `GuildViewDrawing.h` (`GAME_API`, deleted in Task 6) draws each layer's view as today's quads.

- [ ] **Step 1: Record the data before any change**, at Task 3's head (or Task 4's), under `Client/tests/data/guild/`.
  - The states:
    - no guild;
    - a guild with a notice of five rows and 25 members, on each tab;
    - the members list scrolled to the end with a row chosen, with and without the arrow keys;
    - the hero as master and not;
    - the union tab without a union, and with three guilds, before and after tab 0 was ever drawn (the union list's
      two bottoms);
    - each button hovered and pressed;
    - the guild master's four pages, with "Ñandú" typed (caret on and off), a mark of four colours and colour 0
      chosen;
    - the positions window with each choice;
    - a war as each team, and the second score.
  - `quads.txt` and `handoff.txt`: each state's quads of each layer at both sizes, and the batch's state after each.
  - `presses.txt`, the behavior script, with the probe:
    - G opens the window (C1 03 52); the server sends 52 with the members and the notice (0D type 2);
    - each tab; the union tab asks for the list once (C1 03 E9);
    - the members list moved with the wheel, its arrows, the track, the thumb dragged, PgUp and PgDn;
    - a member chosen; position, then the positions window, the battle master, OK (C1 0F E1, C1 03 52);
    - remove and kick, each answered Cancel;
    - leave (+0x42c): the dialog;
    - the Guild Master (01) opens the second window; Create (C1 04 54 01); the name typed and erased;
    - the mark painted with the left button over six cells and a palette click; Next and Back on each page;
    - confirm (C1 55); close (C1 04 54 00);
    - presses one pixel inside and outside each tab's, cell's, palette's and button's edge;
    - the frame G opens with the mouse at (100, 100).
  - The probe:
    - the tab, `unionRequested`, each list's `selection` and `scroll`;
    - the bases of the three lists and of every button;
    - `createStep`, `createKind`, `markColor` and the new mark's nibbles;
    - the name field's text and caret;
    - `positions.choice`, `chosenName`, `mouseOnUi` and `pendingClick`.
- [ ] **Step 2: Write the failing tests.**
  - `test_old_control_views.cpp`:
    - `TheFrameIsWhatTheBarDrawWrote`: `FrameOfTheList` leaves the list as `DrawTheListBar` left it, and gives its
      thumb.
    - `AClickOnAnArrowFlipsIt`.
    - `TheBandFollowsTheArrowKeys`: `elegida` and `elegida-con-teclas`.
    - `AButtonsLabelIsCentredAsToday`: for "OK", "Cancel" and an accented label, at both sizes.
    - `ADisabledButtonIsDeshabilitado`.
  - `test_guild_view.cpp`:
    - `TheViewsHoldWhatTheWindowsDraw`.
    - `TheSplitDrawsTheSameGuild`: each recorded state at both sizes, with the same `rand()` count (tab 0's own record
      included).
    - `TheMarksUploadAsTheyDid`: the same uploads in the same order, Q-C1290 included.
    - `TextsComeComposedInUtf8`: a notice row with "é" and a member "Ñandú".
    - `TheDefaultLayoutsAreTheOriginals`: the three layouts equal the constants, written as numbers.
    - `EachListIsWrittenWhereItsTabWritesIt`: before tab 0 is drawn, the union list hangs from 0x6e + 100. After it,
      from 0x6e + 0x50.
  - `test_guild_scenes.cpp`:
    - `ThePressesDoWhatTheyDid`: `presses.txt` with no ports.
    - `AMovedButtonMovesItsClick`: a test `place` moves the kick button 10 units right. Its old place misses and the
      new one opens the dialog.
- [ ] **Step 3: Run them and watch them fail.**
- [ ] **Step 4: Implement** the control views (moving the writes out of `DrawTheListBar`, `DrawTheButton` and
  `DrawTheChosenRow`, which then draw from them). Then the guild's views and fills, the layouts and the bases written
  at their points, the ports and `GuildViewDrawing`. Nothing fills the ports yet.
- [ ] **Step 5: Run the new tests, then the `ui`, `scenes`, `protocol` and `characterization` suites.** All pass.
- [ ] **Step 6: Checks and commit.** `refactor(client): the guild fills views; the old controls as views (social Task
  5)`.

### Task 6: season1's guild documents and the shared templates; the guild's ported drawing goes (4b)

**Files:**
- Create: `Client/assets/Interface/skins/season1/gremio.rml`, `gremio-crear.rml`, `gremio-cargos.rml`, `guerra.rml`,
  `gremio.rcss`, `lista-vieja.rml` (template `s1-barra-lista`), `boton-viejo.rml` (template `s1-boton`)
- Modify: `Client/src/engine/Gui/GuiHost.cpp` (`Rml::Factory::ClearTemplateCache()` before a reopen)
- Create: `Client/src/game/Gui/GuildWindows.*`; modify `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameSceneGuild.cpp`; modify `GameScene.cpp`, `GameFrame.h` (a line each)
- Delete: `Client/src/game/Guild/GuildViewDrawing.*`
- Create: `Client/tests/gui/data/skins/movida/gremio.rml` (the kick button 10 units right), `gremio-crear.rml` (the
  grid 30 units lower)
- Modify: the quad assertions of `test_guild_window.cpp`, `test_second_guild_window.cpp`, `test_guild_drawing.cpp`
  read the recorded data; README
- Test: `Client/tests/gui/test_season1_guild.cpp` (new), `test_gui_dev_tools.cpp`, `test_guild_scenes.cpp`,
  `test_frame_parity.cpp`, `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Tasks 1, 4 and 5.
- Produces: `GameGui::GuildWindows` (model `guild`, documents `guerra`, `gremio`, `gremio-crear` and `gremio-cargos`
  in `GuildLayer`'s order) with `Open`, `Place(layer, view, canvas) -> std::optional<Guild::GuildPlace>`, `Show` and
  `Draw`, as `PartyWindows`.
  - Zones, each a wrapper always shown:
    - `gremio.rml`: `guild`, `close`, `tab` (index 0 to 2), `members`, `notice`, `unions`, `memberButton` (index 0 to
      2), `leave`, `unionLeave`, `unionKick`;
    - `gremio-crear.rml`: `guildMaster` (the window), `close`, `create`, `mark`, `next`, `back`, `nameField`,
      `grid` (its top left; 8 × 8 cells of 15), `palette` (2 × 8 of 20);
    - `gremio-cargos.rml`: `positions`, `assistant`, `battleMaster`, `ok`, `cancel`.

    As in inventory call 5, a skin moves the grid and the palette but does not resize their cells: another size
    warns once and is ignored.
  - The templates: `s1-barra-lista` draws a list's arrows, track and thumb from a `bar` record (`data-for="bar :
    membersBar"`, a one-item record list per list). `s1-boton` draws an old button from a `button` record.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_guild.cpp`:
    - `EachLayerDrawsAsThePortedGuild`: each case of `quads.txt` at both sizes.
    - `TheDocumentsLayoutIsTheOriginals`: the three layouts and the corner (0x1c2, 0), at both sizes, after a resize
      and at 150 %.
    - `TheUnionListStandsWhereTheDataSays`: the two recorded bottoms.
  - `test_gui_dev_tools.cpp`: `ASavedTemplateReloadsItsWindows`. `lista-vieja.rml` changed on disk changes
    `gremio.rml`'s vertices after Ctrl+R.
  - `test_skin_files.cpp`: `ADuplicateTemplateNameFails`, a test skin that defines `s1-boton` again.
  - `test_guild_scenes.cpp`, with the documents:
    - `ThePressesDoWhatTheyDid`.
    - `TheOpeningFrameKeepsTheStaleCorner`.
    - `AMovedButtonMovesItsClick` and `AMovedGridMovesItsCells`, with the skin `movida`.
    - `TheNextPortedPieceGetsTheSameState`.
    - `TheGuildIsDrawnAtItsPoints`: the war at stage 2 before the party's life; the guild master's then the guild in
      18 after the commands; the positions at the panels' dialog.
    - `TheNameFieldTypesAsBefore`: keys, Backspace, the caret at the mouse and the eight-letter limit, with the field
      drawn by `mu-edit`.
  - `test_frame_parity.cpp`: `TheGuildMatchesAcrossBackends`.
  - The contracts test: the `guild` section.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the templates, the documents and `GuildWindows`**, and clear the template cache in `Reopen`.
  The rows are `data-for` over the views' lists. The name field is a `mu-edit` between the name box's art and the
  mark editor. The marks are `mu-img src` from `GameSource`.
- [ ] **Step 4: Wire the scene** (`GuildState::ports`), **delete `GuildViewDrawing`**, and move the tests' quad checks
  onto the data.
- [ ] **Step 5: Run the new tests and the `gui`, `ui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass.
- [ ] **Step 6: Capture and measure**, as Task 3 does, for each tab, each page, the positions window and the war score.
  In the real client: create a guild with a mark, each tab, a position.
- [ ] **Step 7: Docs, checks and commit.** The README gets the documents, the zones, the kinds and the templates (what
  they are, that names are global). ADR 0036 gets one line: templates in season1.
  `feat(client): season1's documents draw the guild (social Task 6)`.

### Task 7: The old windows fill views, one at a time in their order (4c, no visible change)

**Files:**
- Create: `Client/src/game/Ui/OldWindowViews.h`, `.cpp`, `OldWindowViewDrawing.h`, `.cpp`
- Modify: `Client/src/game/Ui/OldWindowDraw.*`, `FriendWindowsDraw.*`, `LetterWindowsDraw.*` (their writes and
  measures move into the fills; what they draw moves to `OldWindowViewDrawing`)
- Modify: `Client/src/game/Hud/ModuleStates.h`, `GameHud.cpp` (stage 29's icons),
  `Client/src/game/Scenes/GameInterfacePass.cpp` (the old windows' stage and the window list)
- Create: `Client/tests/data/friends/quads.txt`, `handoff.txt`, `portrait.txt`, `presses.txt`
- Test: `Client/tests/ui/test_old_window_views.cpp`, `Client/tests/scenes/test_friend_scenes.cpp` (new). These stay
  unchanged and green: `test_old_windows.cpp`, `test_friend_windows.cpp`, `test_friend_windows_draw.cpp`,
  `test_letter_windows.cpp`, `test_letter_windows_draw.cpp`, `test_game_friends.cpp`, `test_game_letters.cpp`,
  `test_game_scene_old_windows.cpp`, `test_letter_portrait.cpp`, `test_server_session_chat_rooms.cpp`.

**Interfaces:**
- Consumes: Tasks 1 and 5 (`EditView`, `OldListFrame`, `RowKindOf`, `OldButtonView`).
- Produces, in `Ui/OldWindowViews.h`:
  - `OldFrameView` (0x492500), the frame's part of every window:
    - `left`, `top`, `width`, `height` (the base, as the game placed it);
    - `shadow`, `border`, `titled`, `resizable` (from `flags`); `dim` (not the top one, or the friends window
      closed: kind `apagada`);
    - `title` (cut to one row of w − 0x32, by the game);
    - the three title buttons' kinds and `stretchShown`.
  - One content view per kind:
    - `MessageBoxView`: two rows with the second's top (measured), and one or two `OldButtonView`.
    - `FriendsWindowView`:
      - the headers (current, hovered), the three titles and their lefts, the state text and `checked`;
      - the friends tab: rows with name and place, its frame, its buttons;
      - the windows tab: rows with title and kind;
      - the letters tab: rows with mark, sender, subject, date and kind `leida` or `nueva`, its frame, its buttons.
    - `AddFriendBoxView`: the field (`EditView`) and two buttons.
    - `ChatWindowView`:
      - its lines as the game wraps them (speaker, text, kind `sistema` or `miembro`) with their frame;
      - the members and the invite list with their frames, their lines' places;
      - the field (`EditView`), the invite and send buttons.
    - `LetterReadView`:
      - the body's rows with their frame;
      - the sender, date and time row;
      - the five buttons;
      - `portraitShown` and the portrait's box (the game's).
    - `LetterWriteView`:
      - the 1000 and 1005 labels right-aligned in the 1000's measured width;
      - the three fields (`EditView`), the body's bar (`EditBarView`: the arrows' flips, track and thumb, which
        0x468970 writes);
      - the buttons and `portraitShown`.
    - `WindowListView` (0x637680 and the F5 list): `bottom`, `rowHeight`, the chats' rows with their stripe kinds,
      and `blink`.
  - `struct OldWindowView { OldWindowKind kind; OldFrameView frame; std::variant<…> content; };`
  - `FriendIconsView` (0x4a5120):
    - `left`, `top`, `width`, `height` (the window list's +0x50, +0x104, +0x58 and +0x108);
    - `friendsOpen`, `manLit`, `letterShown`, `letterLit`.
  - The walk:

```cpp
namespace Client::Ui
{
// 0x490390's walk, bottom to top, each window at its turn: its frame's and content's reads and writes
// (re-placing, bars, blinks, EDITs, focus as WithCurrentFocus gives it), then `show` with its view, then its
// portrait (vtable + 0x54, view.portrait). Then manager.drawn = 1.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
WalkTheOldWindows(OldWindowManager& manager, const OldWindowDrawContext& context, const OldWindowDrawView& view,
                  const std::function<void(const OldWindowView&)>& show);
// 0x637680: the window list's frame, filled and shown the same way, even when hidden.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
WalkTheWindowList(OldWindowManager& manager, const OldWindowDrawContext& context, const OldWindowDrawView& view,
                  const std::function<void(const OldWindowView&)>& show);
// 0x4a5120's reads and writes (+0x148, +0x14c, +0x144) and what it draws.
[[nodiscard]] GAME_API FriendIconsView FillTheFriendIcons(OldWindowManager& manager);
} // namespace Client::Ui
```

- `Hud::ModuleStates` gains `const FriendIconsPorts* friendIcons = nullptr;` (`show(const Ui::FriendIconsView&)`). It
  is set per frame in `DrawThe2D` beside `bar`. Stage 29 fills the icons between `ShowTheLayer(Barra)` and the over
  part, and shows them there.
- `OldWindowViewDrawing.h` (deleted in Task 8) draws a window's view, the window list's and the icons' as today's
  quads. The scene's stage passes it as `show` until Task 8.

- [ ] **Step 1: Record the data before any change**, at Task 6's head, under `Client/tests/data/friends/`.
  - The states:
    - the friends window on each tab, with 12 friends (one "Ñandú", some offline), with the state checked and not;
    - 30 window rows; letters read and new;
    - the add-a-friend box with "Ñandú" typed;
    - each message box kind, 5, 8, 9 and 10;
    - a chat with two members, the invite list open, 20 wrapped lines, "hola" typed;
    - two chats at once;
    - a letter read with its portrait, and one written with three fields and a body of eight rows scrolled;
    - a window dragged half off the screen, and one resized;
    - the window list with three chats, one waiting, blinking;
    - the bar's icons in each of their 24 frames, with a new letter and with waiting chats.
  - `quads.txt` and `handoff.txt`: each window's quads at both sizes, split at each portrait, and the batch's state
    after each.
  - `portrait.txt`: each portrait's box and its 3D origins.
  - `presses.txt`, the behavior script, with the probe:
    - the bar's friends button opens the friends window (C1 03 C0) and the server sends the list;
    - add a friend: the box, "Ñandú", OK (C1 0D C1); the answer C1 C1;
    - a friend request arrives (C1 C2) and the box's Yes answers (C1 0E C2 01);
    - delete a friend (C1 0D C3) after its question box;
    - the state checkbox; the windows tab, a row chosen;
    - the letters tab (C1 03 C9), a letter opened (C1 06 C7) with its portrait;
    - reply: the write window, Tab around its three fields, text typed in each;
    - send (the letter's C1 … C5 bytes as `WritingALetterSendsItByteByByte` has them);
    - delete a letter (C1 06 C8);
    - a chat with a friend (C1 0D CA, the room's C1 10 00), a line sent (C1 04), invite (C1 14 CB), leave (C1 03 01);
    - drag a window by its title, resize it by the grip, minimize, stretch and close it;
    - F5 and Enter on the window list;
    - the list's arrows held for 20 frames.
  - The probe:
    - `manager.order` with each window's kind and base;
    - each list's `selection` and `scroll`;
    - `focusedEdit` and each field's text and caret;
    - the window list's `cursor`, `blink`, `barBlink`, `letterBlinks` and `newLetter`;
    - `mouseOnUi`.
- [ ] **Step 2: Write the failing tests.**
  - `test_old_window_views.cpp`:
    - `TheWalkShowsTheWindowsInTheirOrder`: hidden and minimized ones skipped; `manager.drawn` at 1.
    - `APortraitComesRightAfterItsWindow`: show, portrait, next show.
    - `TheFillsWriteWhatTheDrawsWrote`: blinks, bars, re-placing on a drag, the EDITs' counters, against the recorded
      probe.
    - `TextsComeComposedInUtf8`: "Ñandú", a subject "Maná".
    - `TheIconsCountTheirFrames`: 24 frames lit 12, the six blinks of a new letter.
    - `TheSplitDrawsTheSameWindows`: each recorded state at both sizes through `OldWindowViewDrawing`, quads and
      hand-off, same `rand()` count.
  - `test_friend_scenes.cpp`: `ThePressesDoWhatTheyDid`, `presses.txt` replayed.
- [ ] **Step 3: Run them and watch them fail.**
- [ ] **Step 4: Implement** the views, the walk and the icons' fill. Move the writes out of the draws, each `Fill…`
  within 60 lines. The scene's stage calls `WalkTheOldWindows` and `WalkTheWindowList` with `OldWindowViewDrawing`
  as `show`; stage 29 does the same with the icons.
- [ ] **Step 5: Run the new tests, then the `ui`, `scenes`, `app`, `protocol` and `characterization` suites.** All
  pass.
- [ ] **Step 6: Checks and commit.** `refactor(client): the old windows fill views, one at a time in their order
  (social Task 7)`.

### Task 8: season1's old window documents; the old windows' ported drawing goes (4c)

**Files:**
- Create: `Client/assets/Interface/skins/season1/amigos.rml`, `agregar-amigo.rml`, `caja.rml`, `charla.rml`,
  `carta-leer.rml`, `carta-escribir.rml`, `marco.rml`, `lista-ventanas.rml`, `amigos-barra.rml`, `marco-viejo.rml`
  (template `s1-marco`), `amigos.rcss`
- Create: `Client/src/game/Gui/OldWindowDocuments.*`; modify `Contracts.cpp`, `contracts.md`
- Create: `Client/src/game/Scenes/GameSceneFriends.cpp`; modify `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h`
- Delete: `Client/src/game/Ui/OldWindowViewDrawing.*`; from `OldWindowDraw.*`, `FriendWindowsDraw.*` and
  `LetterWindowsDraw.*`, every draw no one calls any more (`DrawTheOldEdit` and what other families still call stay)
- Modify: the quad assertions of `test_friend_windows_draw.cpp`, `test_letter_windows_draw.cpp` and
  `test_game_scene_old_windows.cpp` read the recorded data; README
- Test: `Client/tests/gui/test_season1_friends.cpp` (new), `test_friend_scenes.cpp`, `test_frame_parity.cpp`,
  `test_skin_files.cpp`, the contracts test

**Interfaces:**
- Consumes: Tasks 1, 5, 6 (templates) and 7.
- Produces:

```cpp
namespace Client::GameGui
{
inline constexpr std::string_view OldWindowsModelName = "oldWindows";
class GAME_API OldWindowDocuments
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<OldWindowDocuments>, std::string> Open(Gui::GuiHost& host);
    // The kind's document shows `view` (Changed for what differs from what it last showed), laid out on `canvas`.
    void Show(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas);
    void Draw(Ui::OldWindowKind kind, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    void ShowTheIcons(const Ui::FriendIconsView& view, const Render::CanvasTransform& canvas);
    void DrawTheIcons(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
};
} // namespace Client::GameGui
```

- One model `oldWindows` holds the frame's fields and every kind's (each list a record list, each field an `EditView`
  joined in camel case, `chatName…` and so on). Each kind's document binds the frame's fields and its own. The kind
  `Frame` (a bare frame, case 0) is `marco.rml`. The friends tabs are one document with a `data-if` per tab.
- The old windows' documents have no zones (call 4); the icons' have none either (the bar's `friends` zone takes the
  click).
- `GameSceneFriends.cpp` opens `OldWindowDocuments` with the game scene. The old windows' stage passes `show` as `Show`,
  `flushSprites`, `Draw` and `flushGui`, on the Hud canvas; so does the window list's. `ModuleStates::friendIcons`
  does the same between `barra.rml` and `barra-frente.rml`.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_friends.cpp`:
    - `EachWindowDrawsAsThePortedOne`: each case of `quads.txt` at both sizes, window by window.
    - `TwoChatsDrawTheirOwnTexts`: the two-chat state's two runs of `charla.rml` give each one's recorded quads.
    - `ADraggedWindowDrawsWhereTheGameMovedIt`: the dragged and resized states.
    - `TheFrameTemplateIsEveryWindowsFrame`: a test skin's `marco-viejo.rml` with the title bar 2 units taller
      changes the title of each kind's document.
  - `test_friend_scenes.cpp`, with the documents:
    - `ThePressesDoWhatTheyDid`.
    - `APortraitSitsBetweenItsWindowAndTheNext`: a letter's portrait, then a chat over it. The chat's quads come after
      the portrait's 3D in the frame's order, and a window under the letter comes before it.
    - `TheNextPortedPieceGetsTheSameState`: after the old windows, after the window list and after the icons.
    - `TheFieldsTypeAsBefore`: the add box, the chat and the three letter fields, with keys, Tab, the caret at the
      mouse and the body's bar.
  - `test_frame_parity.cpp`: `TheOldWindowsMatchAcrossBackends`, a frame with the friends window, a chat and a letter
    with its portrait.
  - The contracts test: the `oldWindows` and `friendIcons` sections.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write `marco-viejo.rml`, the nine documents and `OldWindowDocuments`.** The frame is the body template
  `s1-marco`: shadow, then the content, then the title bar, edges, title, buttons and grip. Lists use
  `s1-barra-lista`, buttons `s1-boton`, fields `mu-edit`.
- [ ] **Step 4: Wire the scene and delete the ported drawing**, keeping what other families still call. Move the tests'
  quad checks onto the data.
- [ ] **Step 5: Run the new tests and the `gui`, `ui`, `scenes`, `app`, `render_parity`, `protocol` and
  `characterization` suites.** All pass.
- [ ] **Step 6: Capture and measure**, as Task 3 does, for each state of Task 7's Step 1. In the real client: add and
  remove a friend, read and write a letter with its portrait, a chat, drag a window. `--stats` with five windows
  open, two of them chats, goes in the PR body: each re-show re-lays its document out.
- [ ] **Step 7: Docs, checks and commit.** The README gets the old windows' documents, the frame template, the kinds
  and call 4's limit (a skin restyles the old windows, the game places them).
  `feat(client): season1's documents draw the friends, the letters and the old windows (social Task 8)`.

---

## After 4c: family 5, chat, notices and balloons (outline)

Its own detailed plan when Task 8 is merged. What it inherits and what it settles:

- **Windows:**
  - the chat log window (`Ui/ChatLogWindow.cpp`, `Chat/ChatLogDraw.cpp`; HUD stage 17, on the Left or LeftTop canvas
    by its placement);
  - the chat input (stage 22: its box and its two EDITs, the whisper's and the message's, as two `mu-edit` with the
    colours of `Ui/ChatInput.h` in the document);
  - the notices, the message area and the message log (`Ui/Notices.cpp`, `NoticeWindow.cpp`, `MessageArea.cpp`,
    `MessageLog.cpp`; the "messages" stage, LeftTop);
  - the slide banner (`Ui/SlideBanner.cpp`, stage 15);
  - the bubbles and names over the heads and the shop signs (stages 12 and 13, Projected);
  - the HUD's notices: the hero's warnings, the status icons, the macro time, the arrows' count and the helper's name
    (stages 6 to 10).
  - Copy layers 31 to 34, 36, 60, 61 and 65.
- **Documents:** `chat.rml`, `chat-entrada.rml`, `avisos.rml`, `mensajes.rml`, `globos.rml`, `carteles.rml`,
  `avisos-heroe.rml`.
- **Data:**
  - lines as the game wraps and fades them;
  - bubbles and signs placed by the projection, with each entry's box written back where it ended up (+0x278..+0x284,
    which the right click reads);
  - the texts that store their measure in 0x77f31b8 keep doing it in the fill;
  - the bubbles' and signs' `rand()` (the signs' world width) in order.
- **Clicks:** the chat log's resize and scroll and the Tab field take the inventory's layout route, since the log's
  corner moves with its placement. The input's keys stay the game's.
- **PRs:** the split (no visible change), then the documents with 0 pixels of difference. Then a third small PR
  fixes the chat window that cuts words (overview call 11), the family's one visible change. Its before and after
  pictures go to Emanuel before it, so the documents PR's parity stays exact.
- **Behavior:** send a line, a whisper, a party and a guild line; scroll the log; the Tab field; a notice and a
  message arriving; a crowd of 40 talking characters, with `--stats` on both backends.
