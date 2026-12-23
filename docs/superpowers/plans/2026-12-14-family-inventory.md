# The inventory and its grids in season1 (interface step 6, family 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The inventory window (0x5f2340) and its grid's numbers are drawn by season1 documents filled from a view
model, pixel-identical to today. Its clicks, its helps, its 3D items and its numbers find their places in those
documents. The quick slots' potions stand on the bar's zones. The ported drawing is deleted. Before that, the machinery
every later family uses lands: zone boxes, kinds' colours, a family's document set, the parity harness and the
behavior recorder.

**Architecture:** `game/Hud` fills a plain `Hud::InventoryView` at stage 18 (the window) and stage 28 (the numbers),
with the ported reads in their order. The inventory's corner (0x78a5a14) is shared with the event chips and window
0x2000, so the window's places are a `Kernel::InventoryLayout` of offsets from that corner. The document writes them at
stage 18, and the steps, the 3D items, the numbers and `Items` add them to whatever corner the frame holds, as the
original does. `game/Gui`'s `InventoryWindows` binds the view to two season1 documents (`inventario.rml`,
`inventario-numeros.rml`) through a `GameGui::DocumentLayers`, reads the corner and the layout back from their zones,
and draws each at its point by flushing the sprites and the GUI, as the bar does.

**Tech Stack:** C++20, RmlUi 6.3 (inside `engine/Gui` only), SDL3 with the OpenGL and SDL GPU backends, GoogleTest,
CMake and Ninja.

**Spec:** `docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md` (§ The design 1 to 4, § Order of
work step 6, § Testing). The roadmap is `docs/superpowers/plans/2026-12-14-families-overview.md` (shared machinery S1
to S4 and S8 land here, S5 starts here). The template is step 4's plan, `2026-12-14-season1-bar.md`. This plan starts
when step 4 (Tasks 1 to 8) is merged. The copy's inventory (`7645886`, `Client/assets/Spike/identical/inventory.rml`
and `grid-numbers.rml`, layers 6 and 48 of `RmlSpike.cpp`) is read for technique, never merged.

## Calls this plan makes (Claude's, for Emanuel to check)

1. **Shared machinery first, each in its own PR**: Task 1 (zone boxes, kinds' colours, a family's document set) and
   Task 2 (the parity harness and the behavior recorder) come before the inventory's two PRs (Tasks 3 and 4). The bar
   moves onto them with its data and assertions unchanged. Task 5 is a small third PR.
2. **The inventory's places are offsets from a shared corner** (overview call 3). The game keeps
   `HudState::inventoryX` and `inventoryY` as today. Its places (the window's size, the grid, the twelve slots, the
   three foot buttons, the set label) become `Kernel::InventoryLayout`, with the original's numbers as defaults. Only
   the corner is shared: when the event chips or window 0x2000 hold it, the inventory's clicks, 3D items and numbers
   land where the ported code put them. The inventory asks no `InZone`: its steps read the layout.
3. **Two passes at stage 18.** The fill first lays out the document with everything but the helps. It writes the
   corner and the layout, then fills the helps (whose hover depends on where the window stands this frame) and shows.
   The frame the character or the party opens, the window, its helps and its 3D items are at 260 that same frame, as
   today.
4. **The original's box stands in for a zone the document lacks or hides.** In season1, zones sit on wrappers that are
   always shown, with the art inside them. A Magic Gladiator's missing helmet slot and the repair and shop buttons
   below their level keep the places the ported steps test. A skin cannot take a click away yet; step 5's guide
   settles that.
5. **Cells stay 20 units, 8 × 8** (overview call 4). The `grid` zone gives the grid's top left. A size other than
   160 × 160 warns once and is ignored.
6. **The numbers are a second document placed by the game's corner.** `inventario-numeros.rml` is drawn at stage 28,
   after the 3D items and before the other grids' ported numbers. Its grid's top left (`gridLeft`, `gridTop`) comes as
   data: in the original, a corner another window has overwritten moves the numbers too.
7. **Kinds as Spanish words, coloured in RCSS.** An item's mark is `normal`, `gris`, `encima`, `rechazada`, `joya`,
   `gastada` or `muy-gastada`, and the zen's kind is `poco`, `cien-mil`, `millon` or `diez-millones`. Each word is
   SetWarningColor's or `Ui::ZenColor`'s choice. A mark that SetWarningColor leaves alone (7, 8 and the rest) takes
   the kind in effect. The words reach the document as attributes (`data-attr-mark`). A new RCSS property, `mu-tint`,
   colours them (`[mark=rechazada] { mu-tint: … }`), as `mu-letter-size` sizes letters (S8). A skin recolours a kind
   in its RCSS.
8. **The game keeps a 3D model's offset from its box** (overview call 5): the armor's 10 units of lift and the
   equipment's drawing order stay in `GameInventoryHud.cpp`. The quick slots' potions are drawn 2 units below their
   bar zone `quickSlot`.
9. **Record before anything changes.** Task 3's first step records, with the code at Task 2's head, the inventory's
   ported quads and the batch's hand-off state at 1024 × 768 and 1920 × 1080, its 3D items' placements, and a behavior
   script's frames. It uses the formats of bar Task 7 and Task 2. Task 4 checks the documents against that data and
   deletes the ported drawing.
10. **The characterization goldens keep their `sent`, `rand` and `state` columns.** The window may now be drawn
    through the GUI list, and then `InventoryShopAndChat`'s `draw` column changes. Task 4 writes that column again
    the way bar Task 7 settled, and says so in its PR, with the captures' 0 pixels as the proof.
11. **Pictures before Task 3**: the controller sends Emanuel the family's picture (overview § Pictures: "Inventario",
    "Números de la grilla", "Objetos en 3D: siguen en 3D, la piel dice dónde van", "Pociones de la barra"). After
    Task 4, he gets the before, after and difference sheet.

## Global Constraints

- season1 stays identical: "0 pixels of difference" at 1024 × 768 and 1920 × 1080 with the world in black, and "packets,
  state and `rand()` equal to those recorded with the ported window".
- "The model is filled at the point of the frame where the window is drawn today." Stage 18 keeps its reads in order:
  the own record's accesses (3848 `rand()` per close that leaves it with none), one `rand()` per trade and shop query,
  and the writes that are not drawing (`hud.textColors`, `hud.dcFont`, the corner). Stage 28 keeps its order: the
  inventory's counts, then the shop's, trade's, vault's, chaos box's, personal shop's and trainer's.
- View model: "a plain struct the window's module fills each frame, with no RmlUi type in it"; texts "composed as the
  game composes them", "converted from Windows-1252 to UTF-8 (`Core::DecodeWindows1252`)"; "a **kind**, not a color".
- The 3D items stay 3D: Item.bmd's sizes in 20-unit cells, their `rand()`, their pass (`Items/UiItemDrawing.h`). Only
  their boxes come from the layout.
- RmlUi is private to `engine/Gui`; `game/Gui` binds through `GuiModel`. `python3 -I
  Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv --map
  Client/docs/research/coverage/module-map.tsv` reports 0 violations (`Kernel` 7, `Ui` 8, `Hud` and `Items` 9, `Gui`
  10, `Scenes` 11).
- "The intent runs at the point of the game's step where the click fires today, so packets and their order are the
  same." The inventory's documents take no input (`pointer-events: none` on their bodies).
- "Before a family's ported drawing is deleted, its vertices are kept as test data, so the check outlives it."
- `Client/assets/Interface/contracts.md` is generated (`GameGui::ContractsText`) and its test fails when it differs.
- MuMain has no license: its behavior only, never its code or RCSS. Look up RmlUi and SDL APIs with Context7 (RCSS
  attribute selectors and `data-attr-*` were checked for call 7).
- CI's Debug build is `-Werror`: run `/tmp/gui-kit/werror-full.py` and `clang-tidy-18 -p /tmp/build-main -quiet
  -checks='-*,misc-include-cleaner'` on every changed `.cpp` and `.h` (tests' headers too), `/tmp/gui-kit/checks.sh`
  (functions of at most 60 lines) and `clang-format-18 -i`. `git diff --cached | grep -c local-stub` prints 0.
- One PR per task, each based on the previous task's branch; commits end with the session's two trailer lines.

## Review Focus

1. **The window moves to 260 the frame the character or party opens**: its helps and 3D items are at 260 that same
   frame and its clicks from the next, as today: Task 4's `TheWindowMovesTheFrameItsNeighborOpens`.
2. **Another window holds the shared corner** (the event chips, window 0x2000): the inventory's clicks, 3D items and
   numbers land at that corner plus the offsets, as today: Task 3's and Task 4's
   `AnotherWindowsCornerMovesTheInventorysPlaces`.
3. **A press on a cell's or a slot's edge at 1.6 and 2.25 pixels a unit, after a resize and at an interface size of
   150 %**, picks what the ported rectangle picked: the edge presses of Task 4's `ThePressesDoWhatTheyDid` and its
   `TheDocumentsLayoutIsTheOriginals`.
4. **The ported piece after each inventory layer** (the trade window after stage 18's inventory, the shop's numbers
   after the inventory's) gets the `SpriteBatch` color, blend, alpha test and texture the deleted code left: Task 4's
   `TheNextPortedPieceGetsTheSameState`.
5. **Texts and kinds**: an accented title or label reaches the screen in the same letters, the zen's kind changes at
   100,000, 1,000,000 and 10,000,000 exactly where `Ui::ZenColor` does, and a warning 7 after a 3 stays `rechazada`:
   Task 3's `TextsComeComposedInUtf8`, `TheZenKindFollowsTheAmount` and `AnUnknownMarkKeepsTheKindInEffect`.

## Files

| Where | What |
| --- | --- |
| `engine/Gui/GuiHost.*`, `GuiZones.*` | `GuiBox`, `ZoneBox` (S1) |
| `engine/Gui/Season1/MuImage.*`, `MuRect.*`, `MuText.*` | the `mu-tint` property (S8) |
| `game/Gui/DocumentLayers.*`, `ViewFields.h` (new), `BarWindows.*` | a family's document set and its field visitors (S2); the bar on them |
| `Client/tests/support/GuiParity.*`, `SkinDocuments.h`, `GuiScenes.*` (new), `BarDocuments.h` (deleted), `BarScenes.h` | the parity harness and the behavior recorder (S3, S4) |
| `game/Kernel/WindowLayouts.h` (new), `game/Kernel/HudState.h` | `LayoutBox`, `InventoryLayout` (S5) |
| `game/Ui/ItemMarks.*` (new), `game/Ui/ZenText.*` | marks and the zen's kind |
| `game/Hud/InventoryView.h` (new), `game/Hud/InventoryDrawing.*` (new, deleted in Task 4), `GameInventoryHud.*`, `ModuleStates.h`, `GameUi.cpp` | the view, its fills, the steps on the layout |
| `game/Items/InventoryMoves.cpp`, `GridItemUse.cpp` | the corner's readers on the layout |
| `game/Gui/InventoryWindows.*` (new), `game/Gui/Contracts.cpp` | the binding, the place, the two windows |
| `game/Scenes/GameSceneInventory.cpp` (new), `GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h` | opening the windows, the ports |
| `Client/assets/Interface/skins/season1/inventario.rml`, `inventario-numeros.rml`, `inventario.rcss` (new) | season1's documents |
| `Client/tests/data/inventory/` (new), `Client/tests/gui/test_season1_inventory.cpp`, `Client/tests/scenes/test_inventory_view.cpp`, `test_inventory_scenes.cpp` (new) | the data and the tests that outlive the ported window |

---

### Task 1: Zone boxes, kinds' colours and a family's document set (S1, S2, S8)

**Files:**
- Modify: `Client/src/engine/Gui/GuiHost.h`, `.cpp`, `GuiZones.h`, `.cpp`
- Modify: `Client/src/engine/Gui/Season1/MuImage.*`, `MuRect.*`, `MuText.*` (and where `mu-letter-size` is
  registered)
- Create: `Client/src/game/Gui/DocumentLayers.h`, `.cpp`, `Client/src/game/Gui/ViewFields.h`
- Modify: `Client/src/game/Gui/BarWindows.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/season1/capa-uno.rml`, `capa-dos.rml`, `marcas.rml`
- Test: `Client/tests/gui/test_gui_host.cpp`, `test_season1_elements.cpp`, `test_document_layers.cpp` (new);
  `test_season1_bar.cpp`, `Client/tests/scenes/test_bar_zones.cpp`, `test_bar_scenes.cpp` and `test_bar_view.cpp`
  unchanged and green

**Interfaces:**
- Produces:
  - `struct Gui::GuiBox { float left = 0; float top = 0; float right = 0; float bottom = 0; };` in `GuiHost.h`.
  - `[[nodiscard]] std::optional<GuiBox> GuiHost::ZoneBox(WindowId window, std::string_view zone, int index = -1)
    const;`: the box `InZone` tests for that zone (the first with that name for `index` -1), in the canvas's
    reference units, as last laid out. None for a zone the document lacks or does not show.
  - `mu-tint: <colour>`: an RCSS property, not inherited, read by `mu-img`, `mu-rect` and `mu-text`. When set it is
    the element's tint, over its `tint` attribute. `[mark=rechazada] { mu-tint: #ff3319ff; }` with
    `data-attr-mark="item.mark"` colours a kind.
  - In `game/Gui/DocumentLayers.h`:

```cpp
namespace Client::GameGui
{
// A family's documents bound to one model, each drawn at its own point of the frame. The skin's, or season1's where it
// lacks one. The model outlives them.
class GAME_API DocumentLayers
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<DocumentLayers>, std::string>
    Open(Gui::GuiHost& host, Gui::GuiModel& model, std::span<const std::string_view> documents);
    ~DocumentLayers(); // closes them
    // Every document laid out on `canvas` (GuiHost::Place) and `layer`'s updated (GuiHost::Update(window)).
    void Show(std::size_t layer, const Render::CanvasTransform& canvas);
    void Place(const Render::CanvasTransform& canvas);
    void Draw(std::size_t layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // Any of them answers; a box is the first that has the zone.
    [[nodiscard]] bool InZone(std::string_view zone, int index = -1) const;
    [[nodiscard]] std::optional<Gui::GuiBox> ZoneBox(std::string_view zone, int index = -1) const;
};
} // namespace Client::GameGui
```

  - In `game/Gui/ViewFields.h`: `GameGui::FieldBinder` and `GameGui::FieldFiller`, the two visitors `BarWindows.cpp`
    has today (`Binder`, `Filler`), and `RecordsOf(items, eachItemField)`. A family writes one
    `Each<Layer>Field(shown, view, visit)` per layer and gets its binding and its `Changed` marks from them. Exact
    floats go through `BindExact`. `std::array` members bind as `<name><index>`, as `quickSlotCount<i>` does.
  - `BarWindows` keeps its interface and holds a `DocumentLayers`. It gains `ZoneBox` (Task 5 uses it).

- [ ] **Step 1: Write the failing tests.**
  - `test_gui_host.cpp`:
    - `AZoneBoxIsItsReferenceBox`: a zone at 304, 444, 32 × 36 dp on 1024 × 768 gives exactly that box.
    - `AZoneBoxFollowsPlaceAndResize`: the same box after `Place` on another canvas, after `Resize` to 1600 × 900 and
      at an interface size of 150 %.
    - `AHiddenOrUnknownZoneHasNoBox`.
    - `AZoneBoxOfAListItemByIndex`: in a `data-for` list with `mu-zone-index`, index 2 gives the third item's box.
  - `test_season1_elements.cpp`:
    - `ATintPropertyColoursTheElement`: `marcas.rml` gives the vertices of `tint="ff3319ff"` with the attribute
      `mark="rechazada"` and its RCSS.
    - `TheTintFollowsTheKind`: a `data-attr-mark` that changes recolours the element after the next update.
    - `NoTintPropertyDrawsAsToday`: the options panel's tests stay as they are.
  - `test_document_layers.cpp`:
    - `LayersShareOneModel`: `capa-uno.rml` and `capa-dos.rml` on one model show a changed field after each one's
      `Show`.
    - `ZonesAnswerAcrossTheLayers`: `InZone` and `ZoneBox` find a zone of either document.
    - `AMissingDocumentFallsBackToSeason1`: the skin `ajena` lacks `capa-dos.rml`, and season1's opens.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.** `ZoneBox` reads the box `GuiZones` already keeps. Register `mu-tint` where `mu-letter-size`
  is registered. Move `BarWindows`' visitors and window list onto `ViewFields` and `DocumentLayers`.
- [ ] **Step 4: Run the new tests, the `gui` suite and the bar's tests in `scenes`.** All pass, and the bar's data files
  do not change.
- [ ] **Step 5: Checks and commit.** `feat(client): zone boxes, kinds' colours and a family's documents (inventory
  Task 1)`.

### Task 2: The parity harness and the behavior recorder (S3, S4)

**Files:**
- Create: `Client/tests/support/GuiParity.h`, `.cpp`, `SkinDocuments.h`, `GuiScenes.h`, `.cpp`
- Delete: `Client/tests/support/BarDocuments.h` (its host goes to `SkinDocuments.h`)
- Modify: `Client/tests/support/BarScenes.h` (only what is the bar's: its states and recording ports),
  `Client/tests/support/CMakeLists.txt`
- Modify: `Client/tests/gui/test_season1_bar.cpp`, `Client/tests/scenes/test_bar_scenes.cpp`, `test_bar_view.cpp`,
  `Client/tests/scenes/CMakeLists.txt` (`MU_CLIENT_TEST_DATA_DIR` for `Client/tests/data`, in place of
  `MU_CLIENT_BAR_DATA_DIR`)
- Test: `Client/tests/gui/test_gui_parity.cpp` (new); the bar's tests on the harness

**Interfaces:**
- Consumes: bar Task 7's recorded quads and hand-off state (their reader and writer move here as they are).
- Produces, in `Client::Tests`:
  - `GuiParity.h`:
    - `DrawnVertex` (position, uv, color, the art's file, the blend), moved from `test_season1_bar.cpp`.
    - `VerticesOf` for a `SpriteBatch`'s quads (y from the top, slots to their files) and for a `GuiDrawList`.
    - `ExpectTheSameVertices` and `ExpectNoWarning`.
    - `struct BatchHandOff { color; blend; alphaTest; texture; }` and `BatchHandOff HandOffOf(const
      Render::SpriteBatch&)`.
    - `struct RecordedCase { std::string name; Core::PixelSize screen; std::vector<DrawnVertex> vertices;
      BatchHandOff handOff; };` with `ReadRecordedCases(path)` and `WriteRecordedCases(path, cases)`. These are bar
      Task 7's text format, floats bit for bit, CRLF-safe.
    - `[[nodiscard]] bool RecordingGuiData();`: true with `MU_RECORD_GUI_DATA=1`. The parity and scene tests then
      write their data instead of comparing, and fail, so that a recording never passes by mistake.
  - `SkinDocuments.h`: `SkinDocuments(Core::PixelSize screen)` is a `GuiHost` over the repository's skins with fake
    letters. `template <typename Windows> std::unique_ptr<Windows> OpenWindows()` opens a family's windows on it.
  - `GuiScenes.h`:
    - `GuiScene(Core::PixelSize screen)`: a game scene as Main makes it, with the host and the season1 documents. It
      takes one step and one draw a frame.
    - `enum class Gesture { Hover, Left, Right, Key, CtrlKey };` and `struct ScenePress { Gesture gesture;
      Render::Canvas canvas; Ui::Point reference; Input::Key key{}; std::string note; };`. A press at a reference point
      on a canvas becomes the screen pixel that point maps to.
    - `std::string FrameLine(const GuiScene&, const Probe&)`: `test_bar_scenes`' line (`rand()` since the last frame,
      open panels, `mouseOnUi`, sounds, packets sent) plus the family's probe.
    - `ReadLines` and `WriteLines`, CRLF-safe; `ReplayAgainst(path, script, probe)` returns the frames that differ.

- [ ] **Step 1: Write the failing tests** (`test_gui_parity.cpp`).
  - `ARecordedCaseReadsBackBitForBit`: NaN, -0.0f and `std::nextafter(0.1f, 1.0f)` in a case come back with the same
    bits.
  - `ACrlfRecordingReadsTheSame`: the same file with CRLF line ends gives the same cases and lines.
  - `TheHandOffIsTheBatchsState`: after `SetColor`, `SetBlend(Alpha)` and a texture, `HandOffOf` holds them.
  - `ARecordingRunFails`: with `MU_RECORD_GUI_DATA=1`, a comparison writes and fails.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement**, moving `test_season1_bar.cpp`'s and `test_bar_scenes.cpp`'s helpers rather than writing
  new ones. Then point the bar's tests at the harness.
- [ ] **Step 4: Run `test_gui_parity`, the `gui` and `scenes` suites.** All pass. `git diff --stat
  Client/tests/data/bar` is empty.
- [ ] **Step 5: Checks and commit.** `test(client): a parity harness and a behavior recorder for every family
  (inventory Task 2)`.

### Task 3: The inventory fills a view and a layout and draws it (no visible change)

**Files:**
- Create: `Client/src/game/Kernel/WindowLayouts.h`, `Client/src/game/Ui/ItemMarks.h`, `.cpp`,
  `Client/src/game/Hud/InventoryView.h`, `Client/src/game/Hud/InventoryDrawing.h`, `.cpp`
- Modify: `Client/src/game/Kernel/HudState.h`, `Client/src/game/Ui/ZenText.h`, `.cpp`
- Modify: `Client/src/game/Hud/GameInventoryHud.h`, `.cpp`, `ModuleStates.h`, `GameUi.cpp` (`StepAnEquipmentSlot`,
  `StepTheInventoryGrid`, `StepTheFootButtons`, `StepTheSetLabel`, `NoteTheMouseOverTheWindows`,
  `StepTheInventoryWindow`, `StepTheCursorItem`'s drop)
- Modify: `Client/src/game/Items/InventoryMoves.cpp` (the window keeps the item), `GridItemUse.cpp` (the automatic
  move's inventory side)
- Create: `Client/tests/data/inventory/quads.txt`, `handoff.txt`, `items.txt`, `presses.txt`
- Test: `Client/tests/scenes/test_inventory_view.cpp`, `test_inventory_scenes.cpp` (new). These stay unchanged and
  green: `test_game_inventory_hud.cpp`, `test_game_inventory_step.cpp`, `test_cursor_item.cpp`,
  `test_grid_item_use.cpp`, `Client/tests/protocol/test_inventory_moves.cpp` and the characterization goldens.

**Interfaces:**
- Consumes: Task 2's harness and recorder.
- Produces:

```cpp
namespace Client::Kernel
{
// A place of a window, in reference units from its corner.
struct LayoutBox
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
};

// The inventory's places from its corner (HudState::inventoryX, inventoryY), the original's by default. Stage 18 writes
// them; the steps, the 3D items, the numbers and Items read them a frame later, as they read the corner.
struct InventoryLayout
{
    std::int32_t width = 190;  // NoteTheMouseOverTheWindows
    std::int32_t height = 433;
    LayoutBox grid{15, 200, 160, 160}; // 8 × 8 cells of 20; StepTheInventoryWindow splits at its top
    // By slot: 0 {15, 89, 40, 60}, 1 {134, 89, 40, 60}, 2 {75, 46, 40, 40}, 3 {75, 89, 40, 60}, 4 {75, 152, 40, 40},
    // 5 {15, 152, 40, 40}, 6 {134, 152, 40, 40}, 7 {115, 46, 60, 40}, 8 {15, 46, 40, 40}, 9 {55, 89, 20, 20},
    // 10 {55, 152, 20, 20}, 11 {115, 152, 20, 20}.
    std::array<LayoutBox, OwnEquipmentSlotCount> equipment;
    LayoutBox close{20, 395, 24, 24};
    LayoutBox repair{48, 395, 24, 24};
    LayoutBox shop{76, 395, 24, 24};
    LayoutBox setLabel{14, 22, 162, 20};
};
} // namespace Client::Kernel

namespace Client::Ui
{
// SetWarningColor's colours as kinds: 0 Normal, 1 Grey, 2 Over, 3 and 99 Refused, 4 Jewel, 5 Worn, 6 VeryWorn.
enum class ItemMark : std::uint8_t { Normal, Grey, Over, Refused, Jewel, Worn, VeryWorn };
// The item's mark, or `inEffect` for a warning SetWarningColor leaves alone (7, 8 and the rest).
[[nodiscard]] GAME_API ItemMark ItemMarkOf(const Kernel::ItemState& item, ItemMark inEffect);
// ZenColor's thresholds as kinds: below 100,000; below 1,000,000; below 10,000,000; from 10,000,000.
enum class ZenKind : std::uint8_t { Little, HundredThousand, Million, TenMillion };
[[nodiscard]] GAME_API ZenKind ZenKindOf(std::uint32_t zen);
} // namespace Client::Ui

namespace Client::Hud
{
struct InventoryHelp
{
    bool shown = false;
    std::string text;
};

struct InventoryCell
{
    bool filled = false;        // InventoryBox2, or Item_box when empty
    Ui::ItemMark mark{};        // the kind in effect when DrawTheGridBoxes draws it
};

struct InventoryCount
{
    int column = 0;
    int row = 0;
    int value = 0;              // a potion's durability, or a bundle's (level × 5 + 5) × 2
    bool bundle = false;        // 7 × 8 at +14, else 9 × 10 at +13
};

struct InventoryView
{
    bool neighborOpen = false;                          // 18: the character or party open (season1: corner at 260)
    std::array<Ui::ItemMark, Kernel::OwnEquipmentSlotCount> equipment{}; // by slot, as the drawing's order leaves them
    bool helmetShown = true;                            // not for a Magic Gladiator
    std::array<InventoryCell, Kernel::InventoryCellCount> cells{};
    std::string title; std::string zenLabel; std::string zenAmount; Ui::ZenKind zenKind{}; // UTF-8, "%d,%03d"
    bool repairShown = false; bool repairOn = false; bool shopShown = false; bool shopOpen = false;
    InventoryHelp closeHelp; InventoryHelp repairHelp; InventoryHelp shopHelp; // filled after the place (call 3)
    std::string setLabel; bool setLit = false;
    float gridLeft = 0.0f; float gridTop = 0.0f;        // 28: the corner the frame holds plus the grid (call 6)
    std::vector<InventoryCount> counts;
};

enum class InventoryLayer : std::uint8_t
{
    Window,  // 18: inventario.rml
    Numbers, // 28, before the other grids' numbers: inventario-numeros.rml
};

struct InventoryPlace
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    Kernel::InventoryLayout layout;
};

// What the HUD asks of the inventory's documents. Without them (nullptr in ModuleStates, or an empty place), the
// corner is today's (450, or 260 with a neighbor) and the layout the default.
struct InventoryPorts
{
    // The window laid out with `view` (no helps yet): its corner and its places.
    std::function<std::optional<InventoryPlace>(const InventoryView& view)> place;
    // The layer's part of the view, at its point of the frame.
    std::function<void(InventoryLayer layer, const InventoryView& view)> show;
};
} // namespace Client::Hud
```

- `HudState` gains `Kernel::InventoryLayout inventoryLayout;`. `ModuleStates` gains `const InventoryPorts* inventory =
  nullptr;`.
- Stage 18 runs, in order:
  1. The fill, with today's reads in their order.
  2. `place`, or today's corner.
  3. `hud.inventoryX`, `inventoryY` and `inventoryLayout` written.
  4. The helps' fill (`MouseIn` at the corner plus `close`, `repair` and `shop`).
  5. `show(Window)`.
  Stage 28 fills `gridLeft`, `gridTop` and `counts` from the corner the frame holds, calls `show(Numbers)`, then
  draws the other grids' numbers as today.
- Every reader in the file list adds the layout to the corner, with the same arithmetic as today (`F32` of the
  doubles for the 3D items and the numbers, whole numbers for the steps).
- `InventoryDrawing.h` (`GAME_API`, deleted in Task 4) declares `DrawTheInventoryWindow(const InventoryView&,
  std::int32_t x, std::int32_t y, Render::SpriteBatch&, Render::Frame::ITextDrawer&)` and `DrawTheInventoryNumbers(const
  InventoryView&, Render::SpriteBatch&)`: today's quads.

- [ ] **Step 1: Record the data before any change**, with the code at Task 2's head and the harness's record mode,
  under `Client/tests/data/inventory/`.
  - The states:
    - empty, at level 1 with no zen;
    - busy: every slot worn, items of each size in the grid, 12,345,678 zen, level 60;
    - beside the character, at 260;
    - a Magic Gladiator;
    - each warning, 0 to 8 and 99, on a slot and on a cell, with a 7 after a 3;
    - each help in turn;
    - repair mode on, and the own personal shop open;
    - the set label lit;
    - potions with durability 1, 2 and 255, and bundles of levels 0 to 2;
    - the event chips holding the corner.
  - `quads.txt` and `handoff.txt`: each state's quads of stages 18 and 28 at 1024 × 768 and 1920 × 1080, and the
    batch's state after each.
  - `items.txt`: each state's 3D placements, the triangles' origins as
    `TheGridItemsDrawInTheUiPassInTwoMapsAndTwoResolutions` reads them.
  - `presses.txt`: the behavior script at 1920 × 1080 on the Right canvas, with the probe:
    - a hover over the world, then I;
    - a hover over the window;
    - pick a cell and drop it elsewhere (C1 0E 24);
    - from the grid to the right hand and back;
    - a right-click on a potion, and Ctrl+Q;
    - a hover over the close button's help;
    - repair toggled at level 50, and the shop toggled at level 6;
    - a hover over the set label;
    - a drop on the ground;
    - presses one pixel inside and one outside each edge of a cell and of a slot;
    - with C open, the pick and drop again at 260;
    - the vault open with one item, and a right-click that moves it automatically;
    - the close button.
  - The probe: the cursor item (count, id, slot), a digest of the cells, the equipment's ids, the hovered item,
    `skillTooltipX` and `Y`, `field78abb28` and `2c`, `repairMode`, `byte9304`, the quick slots and `hud.inventoryX`.
- [ ] **Step 2: Write the failing tests.**
  - `test_inventory_view.cpp`, driving `DrawTheHud` as `test_game_inventory_hud.cpp` does:
    - `TheViewHoldsWhatTheWindowDraws`: in the busy state, the view's fields hold its values (marks, cells, zen
      "12,345,678" and `TenMillion`, the buttons, the set label).
    - `TheSplitDrawsTheSameInventory`: for every recorded state at both sizes, `InventoryDrawing`'s quads and hand-off
      equal `quads.txt` and `handoff.txt`, with the same `rand()` count.
    - `TextsComeComposedInUtf8`: a title and a label with "Maná" in Windows-1252 arrive in UTF-8.
    - `TheZenKindFollowsTheAmount`: for 0, 99,999, 100,000, 999,999, 1,000,000, 9,999,999 and 10,000,000, `ZenKindOf`
      changes where `ZenColor` changes colour.
    - `EachWarningHasItsMark` and `AnUnknownMarkKeepsTheKindInEffect` (a 7 after a 3 is `Refused`).
    - `TheDefaultLayoutIsTheOriginals`: `InventoryLayout{}` equals the steps' rectangles and `EquipmentBoxes`' boxes
      (the lift aside), written in the test as numbers.
  - `test_inventory_scenes.cpp`, on Task 2's recorder:
    - `ThePressesDoWhatTheyDid`: `presses.txt` replays with no ports.
    - `TheItemsStandWhereTheyStood`: `items.txt`.
    - `AnotherWindowsCornerMovesTheInventorysPlaces`: with the event chips drawn after the inventory, the next frame's
      press at the chips' corner plus the grid picks what the recording picked. The 3D items and the numbers stand at
      that corner plus the offsets.
    - `AMovedLayoutMovesTheClicksAndTheItems`: a test `place` moves the grid 10 units down. A press on the old top row
      misses, one 10 lower picks, and the 3D origins and the counts move 10 down.
- [ ] **Step 3: Run them and watch them fail.**
- [ ] **Step 4: Implement.** Write the layout, the marks and the zen's kind, the view and its fills (`Fill…`, each
  within 60 lines), stage 18's order and stage 28's, the readers on the layout, and `InventoryDrawing`. Nothing fills
  `ModuleStates::inventory` yet.
- [ ] **Step 5: Run the new tests, then the `scenes`, `protocol` and `characterization` suites.** All pass with the
  recorded data and unchanged goldens.
- [ ] **Step 6: Checks and commit.** `refactor(client): the inventory fills a view and a layout and draws it
  (inventory Task 3)`.

### Task 4: season1's inventory documents; the ported drawing goes

**Files:**
- Create: `Client/assets/Interface/skins/season1/inventario.rml`, `inventario-numeros.rml`, `inventario.rcss`
- Create: `Client/src/game/Gui/InventoryWindows.h`, `.cpp`
- Modify: `Client/src/game/Gui/Contracts.cpp`, `Client/assets/Interface/contracts.md`
- Create: `Client/src/game/Scenes/GameSceneInventory.cpp` (and its header if the scene needs one)
- Modify: `Client/src/game/Scenes/GameScene.cpp`, `GameInterfacePass.cpp`, `GameFrame.h` (a line each)
- Modify: `Client/src/game/Hud/GameInventoryHud.cpp`
- Delete: `Client/src/game/Hud/InventoryDrawing.h`, `.cpp`
- Create: `Client/tests/gui/data/skins/movida/inventario.rml` (the grid 10 units lower)
- Modify: `Client/tests/scenes/test_game_inventory_hud.cpp` (its window-quad assertions read the recorded data; its
  `rand()`, state and 3D assertions stay), `Client/assets/Interface/skins/README.md`, `docs/adr/0036-rmlui.md`
- Test: `Client/tests/gui/test_season1_inventory.cpp` (new), `Client/tests/scenes/test_inventory_scenes.cpp`,
  `Client/tests/render_parity/test_frame_parity.cpp`, `test_skin_files.cpp`, the contracts test in
  `test_options_panel.cpp`

**Interfaces:**
- Consumes: Tasks 1 to 3.
- Produces:

```cpp
namespace Client::GameGui
{
inline constexpr std::string_view InventoryModelName = "inventory";
inline constexpr std::array<std::string_view, 2> InventoryDocuments{"inventario", "inventario-numeros"};

class GAME_API InventoryWindows
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<InventoryWindows>, std::string> Open(Gui::GuiHost& host);
    ~InventoryWindows();
    // The window's fields but the helps from `view`, laid out on `canvas`: the corner from the zone `inventory`, the
    // layout from the others (the original's box for a zone it lacks or hides). None without the zone `inventory`.
    [[nodiscard]] std::optional<Hud::InventoryPlace> Place(const Hud::InventoryView& view,
                                                           const Render::CanvasTransform& canvas);
    void Show(Hud::InventoryLayer layer, const Hud::InventoryView& view, const Render::CanvasTransform& canvas);
    void Draw(Hud::InventoryLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
};
} // namespace Client::GameGui
```

- The model `inventory` binds `InventoryView`'s fields under the same names, joined in camel case as the bar's are
  (`closeHelp.shown` is `closeHelpShown`, `equipment[i]` is `equipment<i>`). Marks and the zen's kind are Spanish
  words (call 7, `GameGui::KindOf`). `cells` and `counts` are record lists (`item.filled`, `item.mark`;
  `item.column`, `item.row`, `item.value`, `item.bundle`). `gridLeft` and `gridTop` are exact.
- Zones (in the contract; each is a wrapper always shown in season1, call 4):

| Zone | Layout | season1, from the corner |
| --- | --- | --- |
| `inventory` | the corner, `width`, `height` | at 450, 0, or 260, 0 with `neighborOpen`; 190 × 433 |
| `grid` | `grid` | 15, 200, 160 × 160 |
| `equipment` (index: slot) | `equipment[slot]` | Task 3's table |
| `close`, `repair`, `shop` | `close`, `repair`, `shop` | 20, 48 and 76, 395, 24 × 24 |
| `setLabel` | `setLabel` | 14, 22, 162 × 20 |

- A box's sides become whole units by truncation (season1's are whole). The layout is the box minus the corner.
- `GameSceneInventory.cpp` opens `InventoryWindows` when the game scene enters and closes it when the scene leaves. It
  fills `ModuleStates::inventory`:
  - `place` is `InventoryWindows::Place` on the Right canvas.
  - `show` is `Show`, `canvas.flushSprites()`, `Draw` and `canvas.flushGui()`, leaving the batch as the deleted code
    left it.

- [ ] **Step 1: Write the failing tests.**
  - `test_season1_inventory.cpp`:
    - `EachLayerDrawsAsThePortedInventory`: for every case of `quads.txt` at both sizes, each layer's `GuiDrawList`
      vertices after `Show` and `Draw` (positions, uvs, colours, art file, blend) equal the recorded quads.
    - `TheDocumentsLayoutIsTheOriginals`: for each state, `Place` gives the corner (450 or 260, 0) and
      `InventoryLayout{}`. It holds at 1024 × 768 and 1920 × 1080, after `GuiHost::Resize` to 1600 × 900, and at an
      interface size of 150 %.
    - `ASkinWithoutAZoneKeepsTheOriginalBox`: a test document without `setLabel` gives the default `setLabel`.
  - `test_inventory_scenes.cpp`, now with the documents:
    - `ThePressesDoWhatTheyDid`: `presses.txt`, edge presses included.
    - `TheItemsStandInTheDocumentsCells`: `items.txt`.
    - `AnotherWindowsCornerMovesTheInventorysPlaces`: as in Task 3.
    - `TheWindowMovesTheFrameItsNeighborOpens`: in the frame C is pressed, the window's quads, its close help and its
      3D items are at 260. A press in the next frame at 260 plus the grid picks.
    - `AMovedGridMovesItsClicksAndItsItems`: with the skin `movida`, the press, the 3D origins and the counts move 10
      units down.
    - `TheNextPortedPieceGetsTheSameState`: after stages 18 and 28, the batch equals `handoff.txt`.
    - `TheInventoryIsDrawnAtItsTwoPoints`: with a recording port, Window comes after the windows before it in
      `WindowsInDrawOrder` and before the trade window, and Numbers after the 3D items and before the shop's numbers.
  - `test_frame_parity.cpp`: `TheInventoryMatchesAcrossBackends`. A game frame with the busy inventory on OpenGL and
    SDL GPU stays within the file's GUI tolerance.
  - The contracts test: `contracts.md`'s new `inventory` section with its zones and kinds.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Write the documents and `InventoryWindows`.** Take the technique from the copy's `inventory.rml` and
  `grid-numbers.rml`, and change three things: kinds instead of colours, the view's field names, and zones on
  wrappers.
- [ ] **Step 4: Wire the scene, delete `InventoryDrawing`**, and move `test_game_inventory_hud.cpp`'s window-quad
  checks onto the recorded data.
- [ ] **Step 5: Run the new tests and the `gui`, `scenes`, `render_parity`, `protocol` and `characterization`
  suites.** All pass. In the goldens only `draw` may differ (call 10).
- [ ] **Step 6: Capture and measure.**
  - Captures: with the copy's capture scripts and the world in black, capture Task 3's head and this head at
    1024 × 768 and 1920 × 1080. Capture the busy state, each help, beside the character and the numbers. Every pair
    differs by 0 pixels.
  - The audit mode: with only RmlUi drawing, the window and its numbers are whole.
  - The real client against the fake server: pick and drop, equip, the potion's right-click, repair, close.
  - `--stats` on OpenGL and SDL GPU (lavapipe), before and after, goes in the PR body.
- [ ] **Step 7: Docs, checks and commit.**
  - The README gets the two documents, the zones and the kinds. ADR 0036 gets one line: the inventory in season1, the
    layout of offsets.
  - `feat(client): season1's documents draw the inventory (inventory Task 4)`.

### Task 5: The quick slots' potions stand on the bar's zones

**Files:**
- Modify: `Client/src/game/Hud/BarView.h`, `Client/src/game/Hud/GameHud.cpp` (`DrawTheUi3DItems`' quick slots)
- Modify: `Client/src/game/Scenes/` (where `ModuleStates::bar` is filled), `Client/src/game/Gui/BarWindows.*`
- Create: `Client/tests/gui/data/skins/movida/barra.rml` (quick slot 1 moved 40 units right)
- Test: `Client/tests/scenes/test_bar_scenes.cpp`

**Interfaces:**
- Consumes: Task 1's `BarWindows::ZoneBox`.
- Produces: `Hud::BarPorts` gains `std::function<std::optional<Kernel::LayoutBox>(std::string_view zone, int index)>
  box;` (whole units, from `BarWindows::ZoneBox`). Each quick slot's potion is drawn at the zone `quickSlot`'s left,
  its top plus 2, 20 × 20. Without a port or a zone, it stays at today's `208 + 31 × slot`, 454.

- [ ] **Step 1: Write the failing tests.**
  - `TheQuickSlotItemsStandOnTheBarsZones`: with season1, the three potions' origins equal today's.
  - `AMovedQuickSlotMovesItsPotion`: with the skin `movida`, slot 1's potion and its click both move 40 units right.
- [ ] **Step 2: Run them and watch them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `test_bar_scenes` and the `scenes` suite.** All pass.
- [ ] **Step 5: Checks and commit.** `feat(client): the quick slots' potions stand on the bar's zones (inventory Task
  5)`.

---

After this plan the next family in lane A is the character (with the pet and quest windows). Lanes B (the front end)
and C (party, guild, friends, chat) can start once this plan's Task 4 is merged and `mu-edit` (S6) has its PR
(overview § Parallel lanes).
