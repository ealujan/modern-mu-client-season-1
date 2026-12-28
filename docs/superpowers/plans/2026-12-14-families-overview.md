# Interface step 6, the rest by family: roadmap

**Goal:** every window and screen still drawn by ported code moves to season1 RmlUi documents, identical to today,
one family at a time, until nothing of the interface is ported drawing.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of work
step 6, § Testing). The template is step 4's plan, `docs/superpowers/plans/2026-12-14-season1-bar.md`: a plain view
filled at the draw point, documents, the places from the documents, the ported quads and behavior kept as test data,
the ported drawing deleted. The copy (`7645886`, `Client/assets/Spike/identical/*.rml`, `Client/src/app/Spike/*`) is
read for technique and its layer list, never merged.

**This file** is the roadmap: the families, what each needs, the machinery they share, what can run in parallel and
the pictures. Each family gets its own detailed plan when it starts; the first one is
`2026-12-14-family-inventory.md`. Step 6 starts when step 4 (the bar, Tasks 1 to 8) is merged. Step 5 (the guide and
the example skin) can run beside it: the two share only `skins/season1/README.md`.

## Calls this roadmap makes (Claude's, for Emanuel to check)

1. **Ten families**: the spec's nine in its order, and what is drawn over the world last, as the spec says. Windows
   the spec does not name go where they fit (the table below): the pet and quest windows with the character, the
   commands and the duel with the party, the personal shop and the trainer with the shop, the HUD's notices with the
   chat, the help overlays with the tooltips, the /move window with the dialogs.
2. **Two PRs per family**, as the spec says: one splits the view from the drawing (no visible change), one adds the
   documents and deletes the ported drawing. Machinery several families share goes in its own PRs before its first
   user; the first family (inventory) carries most of it.
3. **Places that hang from a shared corner are offsets in the game's state.** The original keeps some windows' corners
   in globals that several windows write (the inventory's 0x78a5a14 is also written by the event chips and window
   0x2000; the NPC window's 0x78aba28 by the shop, the vault, the chaos box and the event NPCs). Such a window's
   places (its grid, its slots, its buttons) become a layout of offsets from that corner in `Kernel` state, with the
   original's values as defaults, which its document writes at its draw point. Steps, 3D items and other modules add
   the offsets to whatever corner the frame holds, as the original does, so its quirks stay. A window without a
   shared corner asks the documents' zones as the bar does (`InZone`).
4. **A skin moves or hides a grid; it does not resize its cells.** Cells stay 20 units and 8 columns: the 3D items'
   boxes are Item.bmd's sizes in those cells, and the server's slots are those cells.
5. **A 3D model keeps its offset from its zone in the game**: the armor's model 10 units above its slot, the quick
   slots' potions 2 below their click zone. The document says where the slot is; the game says how the model sits.
6. **What the game computes from content goes as data**: dialog rows and their tops, chat lines as the game wraps
   them, tooltip lines and the box width the game measures, positions over the world from the 3D projection. season1
   places them where the data says; a new skin may lay them out its own way. No season1 element repeats a layout the
   game already computes.
7. **Kinds are Spanish words in the documents** (the spec's `excelente`), because Emanuel edits them; field and zone
   names stay English, as the bar's.
8. **A family's `show` port lives with its view**, in the module that fills it (the bar's `Hud::BarPorts` pattern):
   `Hud::ModuleStates` for the HUD's families, `Npc::NpcWindowStates` for the NPC windows, and so on.
9. **Three lanes after the inventory** (§ Parallel lanes): the front end and the social windows can run beside the
   in-game windows in their own worktrees, which bends the spec's order. Each lane keeps its own order; the merges
   follow the review.
10. **The party, guild and friends family splits in three** (4a party, commands and duel; 4b guild; 4c friends,
    letters and the old windows), each with its two PRs: together they are about a third of the ported interface.
11. **The chat window that cuts words** (a spec non-goal, "fixed when its family moves") is the chat family's one
    visible change, shown to Emanuel in pictures before its documents PR.

## Shared machinery

| # | What | Where | Lands with |
| --- | --- | --- | --- |
| S1 | A zone's box read back: `GuiHost::ZoneBox(window, zone, index)`, the box in reference units as `GuiZones` keeps it | `engine/Gui` | inventory Task 1 |
| S2 | A family's documents as one set: `GameGui::DocumentLayers` (N documents on one model: open, show, place, draw, zones, boxes) and `GameGui::ViewFields` (the bind and fill visitors), both taken out of `BarWindows`, which becomes their first user | `game/Gui` | inventory Task 1 |
| S3 | The recorded-quads parity harness: drawn vertices of a `SpriteBatch` and of a `GuiDrawList` with their art's file and blend, recorded cases read and written bit for bit, the batch's hand-off state, a record mode; `Tests::SkinDocuments`, a host over the repository's skins | `Client/tests/support/GuiParity.*`, `SkinDocuments.h` | inventory Task 2 |
| S4 | The behavior recorder: a game scene with the host as Main makes it, gestures on any canvas, one line per frame (rand(), panels, mouse, sound, texts, packets) plus the family's probe, CRLF-safe recordings, a record mode | `Client/tests/support/GuiScenes.*` | inventory Task 2 |
| S5 | Window layouts: `Kernel::LayoutBox` and one layout per shared corner (call 3) | `game/Kernel/WindowLayouts.h` | inventory Task 3; character and shop families add theirs |
| S6 | `mu-edit`: an EDIT field (0x469350) drawn from the game's field state (text, caret, selection, first column, masking); keys stay the game's | `engine/Gui/Season1` | its own PR before family 4, and before lanes B and C start |
| S7 | Game textures for season1: a `game:<slot>` source for art the game makes at run time (guild marks, 0x22) | `engine/Gui/GuiTextures` | family 3 (the trade's guild mark); family 4b reuses it |
| S8 | Kinds' colours: `mu-tint`, an RCSS colour property of `mu-img`, `mu-rect` and `mu-text`, so a kind the model gives as an attribute (`data-attr-mark`) is coloured in the skin's RCSS (`[mark=rechazada] { mu-tint: … }`) | `engine/Gui/Season1` | inventory Task 1 |

S1 to S4 generalize step 4's work and come, with S8, before any family's own code; the bar's tests move onto S2 to S4 with their
data files and assertions unchanged.

## The families

**Status (2026-12-28):** the ten families below are drawn by season1's documents. Step 6 is not closed: the HUD's
context still holds the batch (ADR 0036, "Step 6, the closing").

Copy layers are the spike's (`RmlSpike.cpp`'s `Layers`, layer n at marker n + 1). "Steps" are the ported functions
that compare the mouse with rectangles; they move to layouts (call 3) or zones.

### 1. Inventory and grids

- **Today:** the window (0x5f2340) in `Hud/GameInventoryHud.cpp` (`DrawTheInventory`), drawn at HUD stage 18 on the
  Right canvas; the grids' 3D items (stage 27, `DrawTheGridItems`) and numbers (stage 28, `DrawTheGridNumbers`); its
  steps in `Hud/GameUi.cpp` (`StepTheInventoryWindow`, `StepTheEquipment`, `StepTheInventoryGrid`,
  `StepTheFootButtons`, `StepTheSetLabel`, `NoteTheMouseOverTheWindows`, `StepTheCursorItem`'s drop) and the corner's
  readers in `Items/InventoryMoves.cpp` and `Items/GridItemUse.cpp`. Copy layers 6 and 48 (its part).
- **Needs:** S1 to S5 and S8; no new season1 element (`mu-img`, `mu-text` with `box`, `mu-number`, `mu-help` exist).
- **Risks:** the shared corner (call 3); the window moving to 260 the frame the character or party opens (its helps
  and places follow that frame); the numbers drawn between the 3D items and the other grids' ported numbers; the
  quick slots' 3D items, which the bar's plan left to this family.
- **PRs:** the view, the layout and the fills (no visible change); the documents `inventario.rml` and
  `inventario-numeros.rml`, the ported drawing deleted. Then a small third one: the quick slots' potions stand on the
  bar's zones.
- **Behavior:** pick up and drop, grid to equipment and back, right-click use, Ctrl+Q, the foot buttons, the set
  label, a drop on the ground, the automatic move from the vault, beside the character.

### 2. Character (with the pet and quest windows)

- **Today:** `Hud/GameCharacterHud.cpp` (0x5ee2e0, corner 0x78aba14), its step `StepTheCharacterWindow` and the pet's
  (`StepThePetWindow`, `StepThePetButton`) in `Hud/GameUi.cpp`; `Pets/GamePetWindow.cpp`; `Quests/QuestWindowDrawing.cpp`,
  `QuestWindowStep.cpp` and the quest's requested items in 3D (`DrawTheQuestItems`). Copy layers 7, 19 and 20.
- **Needs:** a character layout (S5); right-aligned texts (`Render::Text::EndingAt`, mode 4) in `mu-text`; the
  quest's 3D items placed from its document's boxes.
- **Risks:** the Dark Lord's fifth stat and its button; the stats' points buttons that send F3 06 with the own record
  open (3848 rand() per close); the pairs that set the world's width (`PanelRegistry::WorldWidth`) stay the game's.
- **PRs:** split; documents `personaje.rml`, `mascota.rml`, `misiones.rml`.
- **Behavior:** each stat's point, close, the pet tabs, the quest window opened with T beside the character.

### 3. Shop, vault, trade and chaos (with the personal shop, the trainer and the keypad)

- **Today:** `Npc/NpcWindowDrawing.cpp` (shop 0x5f4720, vault 0x5f4e30, window 0x2000), `Npc/NpcWindowSteps.cpp`;
  `ChaosMix/ChaosBoxDrawing.cpp` and `JewelBundleList.cpp`; the trade and personal shop windows in
  `Hud/GameInventoryHud.cpp` (0x5f3b40, 0x5f3030) with `Social` and `PersonalShop` steps; `PetTrainer/PetTrainerDrawing.cpp`;
  `Warehouse/WarehouseKeypad.cpp` (stage 30); the other grids' 3D items and numbers; the grid steps in `Hud/GameUi.cpp`
  (`StepTheGrid`, `StepTheTradeGrids`, `StepTheShopGrid`, `StepTheNpcWindowGrids`, `DropOnTheOtherGrids`). Copy layers
  11 to 14, 17, 18 and 48 (the rest).
- **Needs:** layouts for the NPC corner, the trade's (0x78a5a1c) and the personal shop's (0x78aba58), and the trainer's
  fixed box (S5); S7 for the other's guild mark; clock-driven values as data (the trade's bobbing arrow,
  `sin(T · 0.01)`, and the pulsing warnings' alpha), since a document cannot do the x87's sine.
- **Risks:** the NPC shop's `IsOpen` takes a rand() (the protected byte), so the fill's reads stay in their order;
  the shop's buy on hover; the chaos mix's machine states; the vault's password keypad shuffles with rand().
- **PRs:** split; documents `tienda.rml`, `baul.rml`, `comercio.rml`, `caos.rml`, `tienda-personal.rml`,
  `entrenador.rml`, `teclado.rml` and their numbers.
- **Behavior:** buy, sell, repair and repair all, deposit and withdraw zen, the password, a trade (offer, zen, OK,
  cancel), a chaos mix, the personal shop (price, open, buy in another's), the trainer's box.

### 4. Party, guild and friends (4a, 4b, 4c; call 10)

- **4a Party, commands and duel.** `Party/GamePartyWindow.cpp` (0x5f0be0) with the party list and life bars,
  `Hud/GameCommandsWindow.cpp` (0x40a650), `Social/GameSocialDrawing.cpp` (duel request and score). Copy 8, 9, 30, 37,
  54 and 64. Risks: the commands cursor (0x65a) and the targets chosen in the world.
- **4b Guild.** `Guild/GuildWindow.cpp`, `GuildWindowTabs.cpp`, `SecondGuildWindow.cpp` (the guild master's, with its
  mark editor of 8 × 8 cells and 16 colors), `GuildDrawing.cpp` (positions, war score). Copy 10, 21, 29 and 58. Needs
  S6 (the guild's name) and S7 (marks).
- **4c Friends, letters and the old windows.** `Ui/OldWindows.cpp`, `OldWindowDraw.cpp`, `OldControls.cpp`,
  `FriendWindows*.cpp`, `LetterWindows*.cpp`, `Messenger/LetterPortrait.cpp` (a 3D character in a letter), the bar's
  friends icons (copy 50). Copy 42 to 45. Needs S6; the windows the player drags keep their place as game state,
  passed as data; scrolling lists with the old arrows (0x468d50's counter); the portrait's 3D placed from its box.
- **Risks:** the largest family by far (`LetterWindows.cpp` alone is 99 KB); the old windows dispatch by class and keep
  MSVC6 container order; the EDIT focus.
- **PRs:** two per sub-family.
- **Behavior:** invite, accept and leave a party; each command; a duel; create a guild and its mark, each tab; add a
  friend, write, send and read a letter, open a chat room.

### 5. Chat, notices and balloons (with the HUD's notices)

- **Today:** `Ui/ChatLogWindow.cpp`, `ChatInput.cpp`, `Chat/ChatLogDraw.cpp` (copy 33 and 34); `Ui/Notices.cpp`,
  `NoticeWindow.cpp`, `MessageArea.cpp`, `MessageLog.cpp` (copy 31 and 32); `Ui/SlideBanner.cpp` (copy 65);
  `Chat/ChatBubbleDraw.cpp` and `PersonalShop/ShopSigns.cpp` over heads; in `Hud/GameHud.cpp` the hero's warnings,
  status icons, macro time, arrows count and the helper's name (copy 36, 60 and 61).
- **Needs:** S6 for the chat input; lines as the game wraps them (call 6); bubbles placed by the projection (data).
- **Risks:** the word-cut fix (call 11) is a visible change; texts that store their measure in 0x77f31b8 for later
  readers; notices' fades by time; one bubble per character in a crowd (frame time).
- **PRs:** split; documents `chat.rml`, `avisos.rml`, `globos.rml`, `mensajes.rml`.
- **Behavior:** send a line, a whisper (F3), scroll the log, the Tab field, a notice and a message arriving.

### 6. Tooltips (with the help overlays)

- **Today:** `Tooltips/GameTooltips.cpp`, `ItemTooltip*.cpp`, `SkillTooltip.cpp`, `PetTooltip.cpp`, `GameHelps.cpp`;
  `Hud::DrawTheOverlays` (F1's helps, the item help); the set window and label. Copy 39 to 41, 55 and 57.
- **Needs:** lines with kinds and the measured box width as data (call 6); the anchor is already the steps' (the
  grids' layouts of families 1 and 3); tooltips on three canvases (`tooltipCanvas`).
- **Risks:** many colour kinds (excellent, set, options, requirements not met); the flip at the screen's edge stays
  the game's; the horse's tooltip writes its option while drawing.
- **PRs:** split; documents `ayuda-objeto.rml`, `ayuda-habilidad.rml`, `ayudas.rml`.
- **Behavior:** hover each grid's item, a skill, the set label; F1 cycling.

### 7. Dialogs (with the /move window and the dialog item)

- **Today:** `Hud/Dialogs/GameDialogDrawing.cpp` and `GameDialogSteps.cpp` (0x62db60: message boxes, yes and no,
  money, number and confirm boxes, invitations), `Ui/GameDialogs.cpp`, `Ui/PanelDialog.cpp`, the guild's panel dialog,
  `Hud/GameMoveWindow.cpp` (copy 56), `DrawTheDialogItem` (3D). Copy 28.
- **Needs:** one dialog model (kind, rows with their tops, buttons) instead of the copy's recorded pieces (call 6);
  S6 for the money and number boxes; the dialog item placed from its box.
- **Risks:** dozens of dialog kinds computed by code; the paged box's rotated arrows; the Esc menu's remaining rows.
- **PRs:** split; documents `dialogo.rml`, `mover.rml`.
- **Behavior:** answer each dialog kind with each button and with Enter and Esc; a /move choice.

### 8. Events and siege

- **Today:** `Events/EventNpcWindows.cpp`, `EventDrawing.cpp`, `EventChipWindow.cpp` (with its 3D chips and the serial
  entry), Devil Square and Blood Castle windows; `CastleSiege/CastleWindow*.cpp`, `CastleSenior*.cpp`,
  `CastleRegistrationDrawing.cpp`, `CastleHuntDrawing.cpp`, `SiegeBattleUi.cpp`, `SiegeControlsDrawing.cpp`,
  `SiegePanelDrawing.cpp`; `Events/Crywolf/CrywolfInterfaceDrawing.cpp` and its contract; event time, countdown,
  castle points, battle clock, switch holders. Copy 15, 16, 22 to 27, 53, 59, 62, 63, 66 and 68 to 71.
- **Needs:** S5 for windows on the shared corners (the chips write the inventory's); S6 for the serial entry; the
  siege panel's minimap positions as data.
- **Risks:** states reached only through event packets (maps 18 to 23, 30 and 34), so the behavior scenes drive the
  fake server; many one-off windows each seen rarely.
- **PRs:** split; one document per window (`plaza-del-diablo.rml`, `castillo-de-sangre.rml`, `fichas.rml`,
  `asedio-*.rml`, `crywolf*.rml`).
- **Behavior:** enter each event with its ticket window, the chips, each castle window's buttons, the siege weapon and
  gate, the Crywolf contract.

### 9. Login, selection and loading

- **Today:** `FrontEnd/LoginWindow.cpp`, `ServerListWindow.cpp`, `CreditsWindow.cpp`, `EscapeWindow.cpp`,
  `SelectionBar.cpp`, `CreateCharacterWindow.cpp` (with its 3D preview), `CharacterBalloons.cpp`; the scenes
  `LoginScene`, `CharacterSelectScene`, `LoadingScene`, `WorldLoadingScene`. Copy 72 to 77.
- **Needs:** documents on the grown Scene canvas (ADR 0031 decision 8) and the grown Center for the credits
  (`canvas="scene grown"` exists); `mu-text`'s clipped and column modes (the copy's `clip-pixels`, `columns`,
  `clip-left`); S6 with masking for the password; the create preview's 3D placed from its box; the host's windows in
  scenes other than the game's (the options panel already opens at login).
- **Risks:** the front end's windows grow with their letters (ADR 0031 decision 7); the sides MuRet finishes are 3D
  scenery and stay; the server list's groups and its scroll.
- **PRs:** split; documents `entrada.rml`, `servidores.rml`, `seleccion.rml`, `crear.rml`, `creditos.rml`,
  `cargando.rml`.
- **Behavior:** log in, choose a server, select, create and delete a character, the credits, Esc.

### 10. Over the world (last)

- **Today:** `Hud/HealthBars.cpp` (copy 38), `Hud/WorldTexts.cpp` (51), `Hud/GameHover.cpp` (52), names and world
  labels (35), `Combat/DamageNumberDrawing.cpp`, the cursor (`Hud::DrawTheGameCursor`, 46 and 47, drawn twice around
  the dialog item), `Hud/MapBanner.cpp` (67).
- **Needs:** record lists of pieces on the Projected canvas, placed by the game's projection (call 6); exact floats
  for the damage numbers' rise; the cursor's frame and its square width (`Ui::CursorWidthScale`).
- **Risks:** frame time with hundreds of labels in a crowd (measure with `--stats` on both backends before the PR);
  the order between 3D and labels; the cursor drawn last.
- **PRs:** split; documents `nombres.rml`, `barras-de-vida.rml`, `danio.rml`, `textos-del-mundo.rml`, `cursor.rml`,
  `cartel-del-mapa.rml`.
- **Behavior:** pick a target (cursors), a hit's numbers, the banner on a map change.

## Parallel lanes

Every family edits a few files in common: `game/Gui/Contracts.cpp` and the generated `contracts.md`,
`game/Scenes/GameFrame.h`, `GameScene.cpp` and `GameInterfacePass.cpp`, `skins/season1/README.md`. Each family puts
its scene wiring in its own `game/Scenes/GameScene<Family>.cpp` and adds one line to the shared ones; on a rebase the
contract file is generated again. Beyond those:

| Lane | Families, in order | Their own files | Starts after |
| --- | --- | --- | --- |
| A, in-game windows | 1 → 2 → 3 | `Hud/GameUi.cpp`, `Hud/GameInventoryHud.cpp`, `Hud/HudPanels.cpp`, `Kernel/WindowLayouts.h`, `Npc`, `Social` (trade), `PersonalShop`, `Warehouse`, `ChaosMix`, `PetTrainer`, `Pets`, `Quests` | step 4 merged |
| B, front end | 9 | `FrontEnd`, `Scenes/LoginScene*`, `CharacterSelectScene*`, `LoadingScene*` | family 1 merged (the pattern proven once) and S6 |
| C, social and chat | 4a → 4b → 4c → 5 | `Party`, `Guild`, `Messenger`, `Chat`, `Ui/Old*`, `Ui/Friend*`, `Ui/Letter*`, `Ui/Chat*`, `Ui/Notices*`, `Social` (duel) | family 1 merged and S6 |

Then 6 (tooltips) after lane A, since its anchors come from families 1 and 3's layouts; 7 (dialogs) after 4b, since
the panels' dialog is the guild's code; 8 (events and siege) after 3 and 5, since its windows share the NPC corner
and its HUD pieces share `Hud/GameHud.cpp` with the chat's notices; 10 alone, last. Families in one lane are
sequential: they edit the same functions' neighbors. At most three stacks open at once, since Emanuel reviews and
merges every PR.

## Pictures for Emanuel

- **Before each family** (before its first PR): one dark PNG (world in black, 1920 × 1080) of the family's windows as
  they are today, each labeled in Spanish with what it is ("Inventario", "Números de la grilla", "Objetos en 3D: siguen
  en 3D, la piel dice dónde van"), and one line: "Se ve igual; después se puede cambiar desde la piel." The controller
  makes them into the project files, not the repository.
- **After its second PR's captures**: the same windows from the ported drawing and from the documents side by side,
  with the difference image (all black: 0 pixels) at 1024 × 768 and 1920 × 1080, labeled "Antes", "Después",
  "Diferencia".
- **The chat family** also gets the word-cut fix before and after, before its documents PR (call 11).

## What every family plan carries

- The calls it makes, for Emanuel; Global Constraints and Review Focus as the inventory's.
- Its first PR records, before any change: the ported quads of each layer in its states at 1024 × 768 and
  1920 × 1080 (S3), the batch's hand-off state after each layer, its 3D items' boxes, and its behavior script's frames
  (S4). Its second PR's documents are checked against that data, and the ported drawing is deleted.
- Its zones or layout checked at every pixel of its band at both sizes, after a resize and at an interface size of
  150 %; a skin that moves one of its zones moves its click (and its 3D items).
- Frame parity across OpenGL and SDL GPU with its documents; the skins test loads its documents; `contracts.md`
  gains its section; captures with 0 pixels of difference and the audit mode.
