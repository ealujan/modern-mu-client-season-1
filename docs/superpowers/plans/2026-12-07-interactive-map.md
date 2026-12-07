# Interactive map implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** an opt-in map widget (corner minimap, resizable window, full overlay) whose picture our engine renders from
each map, where a click walks the hero anywhere on the map through ordinary walk packets, with gates, NPCs, party
members, markers and shared positions on it.

**Architecture:** the engine gains a top-down orthographic pass, a map view transform, a map renderer (two shaders)
and a whole-grid route planner, all free of game state. A new module, `game/WorldMap`, owns the widget, its state and
what it shows; `game/Movement` gains a route follower in the slot of `MoveHero` where the original's follow runs, and
it walks each segment through the stock path search and walk send. The widget's frame is a document of the modern
interface (the HD interface plan's Task 18: documents, a `<map-view>` element, a host "map pass" command), drawn
by this plan's renderer. Everything is behind `[Map] Enabled`, off by default, and exists only with
`Interface = modern`.

**Tech Stack:** C++20, CMake, GoogleTest, OpenGL 3.3 (GLSL 330), SDL3; RmlUi 6.3 through the HD interface's
`engine/Gui` and `game/Gui`; no new library.

**Spec:** [`2026-12-07-interactive-map-design.md`](../specs/2026-12-07-interactive-map-design.md). Read its § What
happens today and § The design before any task.

## Global Constraints

- No code before Emanuel's yes on the spec; each milestone starts with his yes. Never merge to main without his
  consent.
- `Interface = original`, or `Map` off (the default), is today's client: no `WorldMap` or `RouteFollower` code runs,
  every golden stays byte for byte, no packet differs.
- `Map` on sends only packets the original sends: a walk is produced by `Actors::FindThePath` and `SendThePath`; the
  party list request is `Protocol::Party::WritePartyListRequest()`. No new opcode.
- The lab GameServer's rules, copied from the spec: walks at least 100 ms apart; at most 13 steps a packet; each
  path's end within 14 cells per axis of the last accepted end; no walk before the `F3 12` round trip ends; the first
  walk after a warp may be cancelled once; a gate request passes with the server's cell within 5 cells of the gate;
  packets on the shared gate at least 350 ms from a party list request.
- Numbers from the spec: minimap 128 reference units (96 to 256), zoom radii 16, 24, 32, 48, 64 cells; window from
  160 × 160; wheel × 1.25; full overlay at 60 %; mode change eased over 150 ms; bake 2,048 × 2,048; distance field
  1,024 × 1,024; segment 10 cells, next one with 2 cells left; echo wait 1 s; back-off 500 ms; three failures end a
  walk; off-route 3 cells; no progress 5 s; snap radius 20 cells; party list every 5 s;
  ping every 2 s at most, shown 5 s.
- No auto-walk on Devil Square (maps 9 and 32: `DevilSquareMap`, `SecondDevilSquareMap`), Blood Castle
  (`Maps::IsBloodCastle`, 11 to 17) and Chaos Castle (`Maps::IsChaosCastle`, 18 to 23), all in `Maps/MapId.h`.
- ADR 0031: the map pass's draw site gets its row in `Client/tools/architecture/canvas-sites.tsv`; the map gets its
  row in `modern-pieces.tsv` (a document with no ported counterpart).
- English; comments only where needed; no magic numbers (name every constant, say where it comes from); new files
  get their rows in `Client/docs/research/coverage/module-map.tsv` and `game/WorldMap` its row in
  `Client/modules.tsv` (layer 9, `may_use` as `game/Hud`).
- Lint before every push (memory `lint-before-push`). One PR per milestone, stacked; pushing a branch other than the
  thread's needs his tap.
- M1 to M4 run as the HD interface plan's M10, after its M9 (`modern` offered), with its Task 18: Emanuel,
  2026-12-07 18:44Z, the map comes with the modernization of the interface. Nothing is drawn with today's kit. The
  engine-only tasks (1 to 3b, 7) may go earlier only if he asks.
- VM checks are listed in M5 and wait until he asks.

## Review Focus

1. **A click on a place that cannot be reached** (a roof, an island, a wall far from any floor): the map says so and
   the hero does not move. Pinned in Task 7 (`SnapsOnlyInsideTheHerosArea`) and Task 9
   (`AnUnreachableClickStartsNothing`).
2. **The player acts while the map walks** (clicks the world, attacks, opens a shop): the route ends at once and never
   resumes. Pinned in Task 8 (`AnyManualActionEndsTheRoute`).
3. **The map changes under a route** (a gate on the way, a `/move`, death): the route ends and no walk for the old
   map leaves. Pinned in Task 8 (`AMapChangeEndsTheRoute`).
4. **A damaged or foreign state file** (`muret-map.ini` cut short, a marker outside 0..255, a mode that does not
   exist): defaults and one Warning; the client starts. Pinned in Task 4 (`ADamagedStateFileGivesDefaults`).
5. **The widget dragged or resized off the screen, then the resolution shrinks**: on the next frame the rectangle is
   clamped inside the world's area. Pinned in Task 5 (`TheRectangleIsClampedToTheScreen`).

---

## M1: the map and its window (PR `feat/interactive-map-window`)

### Task 1: the top-down pass and the map view's transform

**Files:**
- Create: `Client/src/engine/Render/TopDownPass.h`, `TopDownPass.cpp`, `MapView.h`, `MapView.cpp`
- Test: `Client/tests/render/test_top_down_pass.cpp`, `Client/tests/render/test_map_view.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::Render {
  struct TopDownArea { glm::vec2 min; glm::vec2 max; float lowest; float highest; }; // world units
  [[nodiscard]] ENGINE_API Pass3D MakeTopDownPass(Core::PixelSize target, const TopDownArea& area);

  struct MapView {
      glm::vec2 center{};        // the cell at the rectangle's middle, fractional
      float pixelsPerCell = 1.0f;
      float turn = 0.0f;         // radians; 0 is grid-aligned: +x right, +y up
      glm::vec2 origin{};        // the rectangle's top-left pixel
      glm::vec2 size{};          // its pixel size
      [[nodiscard]] glm::vec2 ToPixel(glm::vec2 cell) const;
      [[nodiscard]] glm::vec2 ToCell(glm::vec2 pixel) const;
      [[nodiscard]] bool Contains(glm::vec2 pixel) const;
  };
  // The turn that puts the camera's ground-forward direction straight up.
  [[nodiscard]] ENGINE_API float ViewAlignedTurn(float cameraYawDegrees);
  }
  ```

- [ ] **Step 1: write the failing tests.** `TopDownPass.TheAreaFillsTheTarget`: with target 2048 × 2048 and the area
  (0, 0) to (25600, 25600), `Project({0, 0, 0})` is (0, 2048) and `Project({25600, 25600, 0})` is (2048, 0), each
  within 0.01. `TopDownPass.HeightDoesNotMoveAPoint`: `Project({12800, 12800, 0})` equals
  `Project({12800, 12800, 900})`. `MapView.RoundTrips`: for turns 0, π/4 and 1.0, `ToCell(ToPixel(c))` equals `c`
  within 1e-3 for the four corners and the center. `MapView.ViewAlignedMatchesThe3DPass`: build `MakePass3D` with the
  game camera at yaw −45 and at yaw 30; a cell the pass projects straight above the hero's (`|dx| < 0.5`,
  `dy < 0`) lies straight above it through a `MapView` with `turn = ViewAlignedTurn(yaw)`.
- [ ] **Step 2: run them; they fail to compile.** `ninja test_top_down_pass test_map_view`
- [ ] **Step 3: implement.** `glm::ortho` over the area with `lowest`/`highest` as the depth range and a view that
  looks down −z with +y up on the target. `ViewAlignedTurn` is derived from the same rotation `MakePass3D` applies,
  not from a constant.
- [ ] **Step 4: run; all pass.** `ctest -R "test_top_down_pass|test_map_view"`
- [ ] **Step 5: commit.** `feat(render): add the top-down pass and the map view transform`

### Task 2: the walkable field

**Files:**
- Create: `Client/src/engine/Pathfinding/StaticWalls.h` (header-only)
- Create: `Client/src/game/WorldMap/WalkableField.h`, `WalkableField.cpp`
- Test: `Client/tests/gamelogic/test_static_walls.cpp`, `Client/tests/world/test_walkable_field.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::Pathfinding {
  // What the stock search passes with nobody standing there: only the safe-zone bit and the three ignored bits.
  [[nodiscard]] constexpr bool IsStaticallyWalkable(std::uint16_t word) noexcept;
  }
  namespace Client::WorldMap {
  enum class CellClass : std::uint8_t { Walkable, SafeZone, Wall, Hole };
  inline constexpr int FieldSide = 1024;          // 4 texels a cell
  inline constexpr float FieldUnitsPerTexel = 4.0f; // 128 is the border; one texel of distance is 4 units
  struct WalkableField {
      std::vector<CellClass> classes;      // 65,536
      std::vector<std::uint8_t> distance;  // FieldSide², signed, positive inside the walkable area
  };
  [[nodiscard]] GAME_API WalkableField BuildWalkableField(const Data::Terrain::TerrainLayer<std::uint16_t>& walls);
  }
  ```

- [ ] **Step 1: write the failing tests.** `StaticWalls.AgreesWithTheStockSearch`: for every `w` in 0..0xffff,
  `IsStaticallyWalkable(w) == (((w & ~0xe0) & ~0x02) < 2)`. `WalkableField.ClassesFollowTheBits`: 0 → Walkable,
  `0x01` → SafeZone, `0x04` → Wall, `0x08` → Hole, `0x0c` → Hole, `0x02` → Walkable.
  `WalkableField.DistanceMatchesBruteForce`: on a 256 × 256 grid with one 10 × 6 walkable room, every texel equals
  `clamp(lround(128 + d · 4), 0, 255)` with `d` the brute-force signed Euclidean distance to the room's border in
  texels. `WalkableField.IsDeterministic`: two builds of Lorencia's `.att` (`Client/assets/Data/world1`) are equal
  byte for byte.
- [ ] **Step 2: run; fail.**
- [ ] **Step 3: implement** with Felzenszwalb and Huttenlocher's exact distance transform (two passes of the
  one-dimensional lower envelope, once on the mask and once on its complement); no library does this in vcpkg at
  byte-stable integers (CODING_RULES §10: say so in the PR).
- [ ] **Step 4: run; pass.** Add a line to the test's output with the build time on Lorencia.
- [ ] **Step 5: commit.** `feat(world-map): build the walkable field from the wall grid`

### Task 3: the map renderer and the bake

**Files:**
- Create: `Client/src/engine/Render/Frame/IMapDrawer.h`, `Client/src/engine/Render/MapFrame.h`
- Create: `Client/src/engine/Render/Gl/GlMapRenderer.h`, `GlMapRenderer.cpp`; shaders in `Gl/Shaders.h`
- Modify: `Client/src/engine/Render/Frame/SceneCanvas.h` (add `IMapDrawer& map`), `Gl/GlFrameTarget.{h,cpp}`,
  `Gl/GlFramebuffer.{h,cpp}` (a color texture that can be kept and mipmapped)
- Test: `Client/tests/render_gl/test_gl_map_renderer.cpp`

**Interfaces:**
- Consumes: `MapView`, `MakeTopDownPass`, `WalkableField`'s two arrays.
- Produces:
  ```cpp
  namespace Client::Render {
  enum class MapShape : std::uint8_t { Circle, Ring, Diamond, Square, Triangle, Star, Arrow, Pin, Flag };
  struct MapIcon { glm::vec2 pixel; float size; float turn; MapShape shape; Color color; float fade; };
  struct MapFrame {
      MapView view;
      float pictureOpacity = 1.0f;   // 0: the schematic alone
      float opacity = 1.0f;          // the whole widget's
      bool outline = true;
      std::span<const glm::vec2> route;   // pixels, hero first
      std::span<const glm::vec2> footprint; // the camera's ground polygon, pixels
      std::span<const MapIcon> icons;     // drawn in order
  };
  }
  namespace Client::Render::Frame {
  class IMapDrawer {
  public:
      virtual ~IMapDrawer() = default;
      // Uploads the field of the map just loaded; forgets the picture.
      virtual void SetField(std::span<const std::uint8_t> classes, std::span<const std::uint8_t> distance) = 0;
      // Draws `world` once from above into the picture. Returns the time it took.
      virtual Core::Duration BakePicture(const Render::TopDownArea& area,
                                         const std::function<void(const Render::Pass3D&)>& world) = 0;
      virtual void Draw(const Render::MapFrame& frame) = 0;
  };
  class EmptyMapDrawer final : public IMapDrawer { /* does nothing; BakePicture returns zero */ };
  }
  ```

- [ ] **Step 1: write the failing tests** (they need the GL context of `render_gl/`).
  `GlMapRenderer.TheBorderIsWhereTheFieldCrossesZero`: a field with one square room, picture opacity 0, drawn at 2,
  8 and 32 pixels per cell: the pixel at the room's center has the walkable color, the one 3 cells outside the
  outside color, and along a row through the border exactly one run of outline-colored pixels 1 to 2 wide at each
  zoom. `GlMapRenderer.ThePictureFadesWithItsOpacity`: a baked solid red picture at opacity 1, 0.5 and 0.
  `GlMapRenderer.AnIconKeepsItsPixelSize`: a Circle of size 12 covers 12 ± 1 pixels across at two zooms.
  `GlMapRenderer.ThreeDrawCalls`: one frame with a route and 50 icons issues three `glDraw*` calls (count them
  through the test's `GlFunctions` wrapper).
- [ ] **Step 2: run; fail.**
- [ ] **Step 3: implement.** One fragment shader for the map quad (picture, outline from the distance with
  `fwidth`, the inner darkening, the safe-zone tint from the class texture); one for instanced icon quads whose
  shape is a distance function chosen by `shape`; the route as a triangle strip extruded on the CPU, 2 pixels wide
  with a soft edge. The picture target is 2,048 × 2,048, RGBA8 with mipmaps and a 24-bit depth buffer.
- [ ] **Step 4: run; pass.**
- [ ] **Step 5: measure the bake** in the demo rig (`/mnt/project-files/videos-mapa/rig/`): Lorencia and Devias,
  Release, three runs each; write the numbers in the PR. The rig's software GL already took about 0.5 s on
  Lorencia, mostly CPU, so Task 3b follows either way.
- [ ] **Step 6: commit.** `feat(render): draw the map from a baked picture and a walkable field`

### Task 3b: the picture cache

**Files:**
- Create: `Client/src/game/WorldMap/PictureCache.h`, `PictureCache.cpp`
- Modify: `Gl/GlMapRenderer.{h,cpp}` (read the picture back after a bake; upload a cached one)
- Test: `Client/tests/world/test_picture_cache.cpp`

**Interfaces:**
- Consumes: `IMapDrawer`.
- Produces:
  ```cpp
  namespace Client::WorldMap {
  // The hash of the map's .att, .map, .obj and height files, and of the bake's version.
  [[nodiscard]] GAME_API std::uint64_t PictureKey(const std::filesystem::path& dataFolder, Maps::MapId map);
  [[nodiscard]] GAME_API std::optional<std::vector<std::uint8_t>> LoadPicture(const std::filesystem::path& folder,
                                                                            std::uint64_t key);
  GAME_API Core::Expected<void, std::string> SavePicture(const std::filesystem::path& folder, std::uint64_t key,
                                                         std::span<const std::uint8_t> rgba);
  }
  // IMapDrawer gains: virtual std::vector<std::uint8_t> ReadPicture() = 0;
  //                   virtual void SetPicture(std::span<const std::uint8_t> rgba) = 0;
  ```

- [ ] **Step 1: write the failing tests.** `PictureCache.RoundTrips`: save 2,048² RGBA bytes, load them back equal.
  `PictureCache.AnotherKeyMisses`; `PictureCache.ACutFileMisses` (a file cut in half loads as nothing, with a
  Warning); `PictureCache.TheKeyFollowsTheFiles` (change one byte of a test map's `.att`: the key changes).
- [ ] **Step 2: run; fail.**
- [ ] **Step 3: implement.** One file a map in `Data/MuRet/MapCache/`, named by the key in hex, raw RGBA after a
  small header (magic, version, side); written to a temporary file, then renamed. The hash is the existing one the
  client uses for data checks if one exists, else FNV-1a 64 (a few lines, §10). On a miss the map loads with the
  field alone and bakes after the first frame; on a hit no bake runs.
- [ ] **Step 4: run; pass.**
- [ ] **Step 5: commit.** `feat(world-map): keep each map's baked picture on disk`

### Task 4: the module, the option and the saved state

**Files:**
- Create: `Client/src/game/WorldMap/WorldMapState.h`, `WorldMapDefines.h`, `MapSettings.h`, `MapSettings.cpp`
- Create: `Client/src/app/App/MapStateFile.h`, `MapStateFile.cpp`
- Modify: `Client/src/app/App/Config.{h,cpp}` (`[Map] Enabled`), `CommandLine.h`, `CommandLineValues.h` (`--map`),
  `GameClient.{h,cpp}`; `Client/modules.tsv`; `module-map.tsv`. The settings screen's row is the HD plan's Task 18;
  this task gives it `WorldMapState::enabled` to flip.
- Test: `Client/tests/app/test_map_config.cpp`, `test_map_state_file.cpp`; `Client/tests/ui/test_settings_map_row.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::WorldMap {
  enum class MapMode : std::uint8_t { Hidden, Minimap, Window, Full };
  enum class MapOrientation : std::uint8_t { ViewAligned, GridAligned };
  struct MapSettings {                 // what is saved
      MapMode mode = MapMode::Minimap;
      MapOrientation orientation = MapOrientation::ViewAligned;
      glm::vec2 minimapPlace{};        // reference units from the Right canvas's top-right; {0, 0} is docked
      float minimapSide = 128.0f;      // 96..256
      std::uint8_t minimapZoom = 2;    // index into {16, 24, 32, 48, 64}
      glm::vec4 windowRect{};          // reference units; zero: centered 320 × 320
      float windowPixelsPerCell = 0.0f; // 0: fit the map
      float pictureOpacity = 1.0f;
      float fullOpacity = 0.6f;
      bool outline = true, followHero = true;
      std::uint32_t iconKinds = AllIconKinds; // bit per IconKind
  };
  struct WorldMapState { bool enabled = false; MapSettings settings; /* tasks 5, 6, 9 to 12 add theirs */ };
  }
  namespace Client::App {
  [[nodiscard]] Core::Expected<WorldMap::MapSettings, std::string> ParseMapState(std::string_view text);
  [[nodiscard]] std::string WriteMapState(const WorldMap::MapSettings& settings);
  // Temporary file beside `path`, then rename.
  [[nodiscard]] Core::Expected<void, std::string> SaveMapState(const std::filesystem::path& path, std::string_view text);
  }
  ```

- [ ] **Step 1: write the failing tests.** `MapConfig.IsOffByDefault`; `MapConfig.ReadsEnabled` (`on`, `off`, case
  ignored; `maybe` is an error naming the line); `MapConfig.TheCommandLineWins`. `MapStateFile.RoundTrips` (write,
  parse, equal). `MapStateFile.ADamagedStateFileGivesDefaults`: a file cut mid-line, `Mode = banana`,
  `MinimapSide = 9999` and an unknown key each give `MapSettings{}` for that key and one Warning, never an error.
  `SettingsMapRow.TogglesTheMap`: the row's intent flips `WorldMapState::enabled`; with it off, `WorldMapState` is
  never stepped (a counter in the test double stays 0). `MapConfig.ActsOnlyInTheModernInterface`: with
  `Interface = original` and `[Map] Enabled = on`, no map state is built.
- [ ] **Step 2: run; fail.** **Step 3: implement.** The state file uses the config's INI dialect with its own
  section `[Widget]`; the writer is new (the client had none): numbers in `std::to_chars` form.
- [ ] **Step 4: run; pass. Step 5: commit.** `feat(world-map): add the Map option and its saved state`

### Task 5: the widget: modes, place, mouse and keys

**Files:**
- Create: `Client/src/game/WorldMap/MapWidget.h`, `MapWidget.cpp` (rectangles, modes, transitions, hit zones),
  `MapWidgetInput.h`, `MapWidgetInput.cpp` (the mouse and keys), `MapViewModel.h` (what the document shows: the
  rectangle, the title, the footer, the buttons' state; and the intents: minimize, maximize, close, follow, menu
  items)
- Not here: the documents, `<map-view>`, `MapBinding` and the "map pass" command are the HD plan's Task 18; it
  consumes this task's `MapWidget`, view model and intents.
- Modify: the HD interface's input order (Tab, Shift+Tab, `[`, `]` with the chat closed and `Map` on);
  `Client/src/game/Scenes/` game step (step the widget after the HUD); the party piece (its bars start below a
  docked minimap)
- Test: `Client/tests/ui/test_map_widget.cpp`, `test_map_widget_input.cpp`

**Interfaces:**
- Consumes: `MapSettings`, `MapView`, `Render::ScreenLayout` (wide stack).
- Produces:
  ```cpp
  namespace Client::WorldMap {
  enum class HitZone : std::uint8_t { None, Map, Title, ResizeGrip, Minimize, Maximize, Close, Menu, Follow };
  struct WidgetGeometry { glm::vec4 rect; Render::MapView view; Render::Canvas canvas; }; // pixels
  // The rectangle and view for `settings` on this screen, `elapsed` into a mode change.
  [[nodiscard]] GAME_API WidgetGeometry GeometryOf(const MapSettings& settings, const WidgetContext& context,
                                                   Core::Duration sinceModeChange);
  [[nodiscard]] GAME_API HitZone ZoneAt(const WidgetGeometry& geometry, glm::vec2 pixel, MapMode mode);
  struct MapClick { glm::vec2 cell; bool shift, alt, ctrl, right, doubleClick; };
  // Steps drag, resize, pan, zoom and buttons; returns a click on the map itself, if one ended this step.
  [[nodiscard]] GAME_API std::optional<MapClick> StepTheWidget(WorldMapState& state, const WidgetContext& context,
                                                              const WidgetInput& input);
  }
  ```
  `WidgetContext` carries the screen layout, the world's free rectangle, the hero's cell, the camera yaw, the map
  id and whether the siege panel shows. `WidgetInput` carries the mouse, wheel, buttons' edges and the four keys.

- [ ] **Step 1: write the failing tests.** `MapWidget.DocksAtTheWorldsTopRight` (640 × 480 and 1,920 × 1,080; with
  the inventory open the rectangle moves left by the window's width). `MapWidget.TheRectangleIsClampedToTheScreen`
  (a saved window rectangle of 1,600 × 1,200 at (3000, 50) on an 800 × 600 screen ends inside the world's area).
  `MapWidget.ModeChangesEaseFor150Ms` (at 0, 75 and 150 ms the rectangle is the start, strictly between, and the end).
  `MapWidget.MinimapZoomSteps` (radii 16, 24, 32, 48, 64 give `pixelsPerCell = side / (2 · radius)`).
  `MapWidgetInput.APressOnTheWidgetBelongsToIt` (press on the map, drag off it, release: the world sees no click and
  `mouseOnUi` is set for the whole press). `MapWidgetInput.APressOnTheWorldStaysTheWorlds` (press on the world,
  release over the map: no `MapClick`). `MapWidgetInput.TheWheelZoomsAroundTheCursor` (the cell under the cursor is
  the same before and after a notch, within 0.01). `MapWidgetInput.ADragIsNotAClick` (over 4 pixels of travel: pan,
  `followHero` false, no `MapClick`). `MapWidgetInput.TabTogglesFull`, `TabStaysTheSiegePanelsOnMap30`,
  `KeysAreIgnoredWhileTheChatIsOpen`, `BracketsStepTheOpacityBy10Percent` (clamped to 20..100 %).
- [ ] **Step 2: run; fail. Step 3: implement.** `MapWidget` owns the mode, place, size, docking, clamping and
  transitions and writes them to the view model; the documents bind to them and send their buttons, drags and
  resizes as intents; presses inside `<map-view>` (its `MapViewRect`) go to `StepTheWidget`. The map's code never
  includes RmlUi (only `game/Gui` and `engine/Gui` do).
- [ ] **Step 4: run; pass. Step 5: commit.** `feat(world-map): add the map widget's three modes`

### Task 6: what the map shows from live state, the ADR and the docs

**Files:**
- Create: `Client/src/game/WorldMap/MapIcons.h`, `MapIcons.cpp`, `MapPicture.h`, `MapPicture.cpp` (asks for the
  field and the bake when the map loads), `WorldMap.h` (the module's public header)
- Create: `docs/adr/00NN-interactive-map.md` (the next free number), a section in `Client/README.md`
- Modify: the game scene's context wiring in `Client/src/game/Session/`
- Test: `Client/tests/ui/test_map_icons.cpp`, `Client/tests/scenes/test_map_off_is_off.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::WorldMap {
  enum class IconKind : std::uint8_t { Hero, Destination, Party, Marker, Gate, Npc, Player, Monster, MonsterZone, Ping };
  struct MapThing { IconKind kind; glm::vec2 cell; float turn; std::uint16_t id; std::string_view label; float age; };
  // Hero, the gates of `map` (flag 1 rows of Gate.bmd, labelled with the target's map name and level) and the live
  // characters, highest kind last so it is drawn on top.
  [[nodiscard]] GAME_API std::vector<MapThing> ThingsInView(const IconContext& context, std::uint32_t iconKinds);
  [[nodiscard]] GAME_API std::optional<std::size_t> ThingAt(std::span<const MapThing> things,
                                                           const Render::MapView& view, glm::vec2 pixel);
  }
  ```

- [ ] **Step 1: write the failing tests.** `MapIcons.TheHeroTurnsWithItsFacing`; `GatesComeFromGateBmd` (Lorencia
  shows its flag 1 gates, labelled with `MapNames`); `AKindTurnedOffIsNotListed`; `TheHigherKindIsOnTop`;
  `ATrackedThingOutsideTheCropGoesToTheRim` (a party member 80 cells away with a 32-cell minimap: an Arrow on the
  rectangle's edge on the segment toward it). `MapOffIsOff.NoMapCodeRuns`: the game scene steps and draws 100 frames
  with `enabled` false and the test `IMapDrawer` records zero calls.
- [ ] **Step 2: run; fail. Step 3: implement. Step 4: run; pass.**
- [ ] **Step 5: stills.** In the demo rig, Lorencia at 640 × 480 and 1,920 × 1,080 in the three modes; attach them to
  the PR.
- [ ] **Step 6: lint, commit, open the PR.** `feat(world-map): show the hero, gates and what is in view`

---

## M2: click to walk (PR `feat/interactive-map-walk`)

### Task 7: the route planner

**Files:**
- Create: `Client/src/engine/Pathfinding/RoutePlanner.h`, `RoutePlanner.cpp`
- Test: `Client/tests/gamelogic/test_route_planner.cpp`, `test_route_planner_benchmark.cpp`

**Interfaces:**
- Consumes: `IsStaticallyWalkable`, `PathCell`.
- Produces:
  ```cpp
  namespace Client::Pathfinding {
  struct BlockedBox { PathCell min; PathCell max; };           // a gate's rectangle
  using Route = std::vector<PathCell>;                         // start first, goal last, each next to the previous
  class ENGINE_API RoutePlanner {
  public:
      RoutePlanner(const Data::Terrain::TerrainLayer<std::uint16_t>& walls, std::span<const BlockedBox> gates);
      [[nodiscard]] bool SameArea(PathCell a, PathCell b) const;
      // `cell` if it is in `from`'s area; else the nearest cell of that area within `radius`; else nullopt.
      [[nodiscard]] std::optional<PathCell> Snap(PathCell from, PathCell cell, int radius) const;
      // `extraWalls`: cells to avoid this once (characters in the way). A goal inside a gate box opens that box.
      [[nodiscard]] std::optional<Route> Plan(PathCell start, PathCell goal,
                                              std::span<const PathCell> extraWalls = {}) const;
      // The route's corner cells: consecutive ones see each other over the static walls.
      [[nodiscard]] Route Corners(const Route& route) const;
  };
  }
  ```

- [ ] **Step 1: write the failing tests.** `RoutePlanner.CostEqualsDijkstra` (200 seeded random pairs on Lorencia's
  `.att`: the route's cost at 10 and 14 equals a plain Dijkstra's with the same corner rule).
  `NoCornerCutting` (a diagonal between two walls is never taken). `GoesAroundAConcaveWall` (a U-shaped wall 40
  cells deep that the stock search fails on: assert `PathFinder::Find` is empty and `Plan` is not).
  `SnapsOnlyInsideTheHerosArea` (a click on a wall 3 cells from the floor snaps to it; one on an island of another
  area 5 cells away snaps to the hero's area if within 20, else nullopt). `GatesAreWallsUnlessTheGoal`.
  `EveryTenthCellIsReachableByTheStockSearch` (for 50 routes on Lorencia, `PathFinder::Find(route[i], route[i + 10])`
  succeeds for every i). `ExtraWallsAreAvoided`. `ZeroCoordinatesNeverStartARoute` (the stock search fails with a
  start at x or y 0: `Plan` from such a cell returns nullopt).
- [ ] **Step 2: run; fail. Step 3: implement** (A*, octile heuristic, binary heap over flat arrays, areas by one
  flood fill in the constructor, `Corners` by a supercover line walk). No library: the grid, the corner rule and the
  gate boxes are ours (§10).
- [ ] **Step 4: run; pass.** The benchmark test prints the median and 99th percentile of 1,000 queries on Lorencia
  and fails over 20 ms (a guard against a regression of 10 ×, not the 2 ms budget, which the PR reports).
- [ ] **Step 5: commit.** `feat(pathfinding): plan routes over the whole map`

### Task 8: the route follower

**Files:**
- Create: `Client/src/game/Movement/RouteFollower.h`, `RouteFollower.cpp`
- Modify: `Client/src/game/Movement/GameMovementState.h` (`RouteState route`), `GameMovement.cpp` (call
  `FollowTheRoute` beside `FollowTheChosen`; end the route where a click, an attack, a skill or a pick-up is
  taken), `Client/src/game/Movement/GameMovement.h` (`HeroMovementContext` gains the planner),
  `Client/src/game/Actors/In/MovementReplies.cpp` (`ApplyWalkReply`: for the hero, with `Map` on, record the echo's
  cell and time in a `Kernel` field the follower reads; Actors does not include Movement, so the record lives in
  `Kernel::WorldState` beside the hero's other server-fed fields)
- Create: `Client/tests/support/FakeLabServer.h` (the server's walk rules as the spec lists them)
- Test: `Client/tests/scenes/test_route_follower.cpp`

**Interfaces:**
- Consumes: `Route`, `RoutePlanner`, `Actors::FindThePath`, `SendThePath`.
- Produces:
  ```cpp
  namespace Client::Movement {
  enum class RouteEnd : std::uint8_t { None, Arrived, Cancelled, Blocked, NoAnswer, MapChanged, Died };
  struct WalkEcho { Pathfinding::PathCell cell; std::uint32_t tickMs = 0; bool fresh = false; };
  struct RouteState {
      Pathfinding::Route route;              // empty: not following
      std::vector<Pathfinding::PathCell> queue; // further points (Shift+click)
      std::size_t reached = 0;               // index of the route cell nearest the hero
      Pathfinding::PathCell segmentEnd{};
      std::uint32_t sentAtMs = 0, lastProgressMs = 0;
      std::uint8_t failures = 0;
      bool awaitingEcho = false, toAGate = false;
      WalkEcho echo{};
      RouteEnd lastEnd = RouteEnd::None;
  };
  GAME_API void StartTheRoute(GameMovementState& state, Pathfinding::Route route, bool toAGate, std::uint32_t nowMs);
  GAME_API void EndTheRoute(GameMovementState& state, RouteEnd why);
  // In MoveHero, when no click was taken. Sends at most one walk.
  [[nodiscard]] GAME_API Core::Expected<void, std::string> FollowTheRoute(Kernel::ActorState& hero,
                                                                         const HeroMovementContext& context);
  }
  ```
  `HeroMovementContext` gains `const Pathfinding::RoutePlanner* planner` (nullptr with `Map` off).

- [ ] **Step 1: write `FakeLabServer`** from the spec's rules and a test of its own: it drops a walk under 100 ms,
  one during the freeze after a warp, cancels one whose end is over 14 cells from the last accepted end, and echoes
  the end cell otherwise.
- [ ] **Step 2: write the failing tests.** `RouteFollower.Walks200CellsWithNoRefusal` (Lorencia, the fake server
  counts zero drops and zero cancels; the hero ends on the goal). `TheWireEqualsAClick` (each packet equals the one
  `UseGroundClick` on the same target produces from the same state). `SendsTheNextSegmentWith2CellsLeft`.
  `NeverUnder100MsApart`. `ResendsAfter1sWithoutAnEcho`. `ACancelledWalkIsSentAgain` (the first walk after a warp).
  `ThreeFailuresEndWithBlocked`. `GoesAroundACharacterOnTheTarget` (the cell before, the cell after, shorter
  segments, then a re-plan with `extraWalls`). `ReplansWhenOffTheRouteBy3Cells`. `EndsAfter5sWithoutProgress`.
  `AGateRouteEndsWithASegmentOf5OrLess`. `AnyManualActionEndsTheRoute` (a world click, an attack click, a skill, a
  floor item click, each in its own case; after it, 200 steps send no walk). `AMapChangeEndsTheRoute`.
  `DeathEndsTheRoute`. `NotOnEventMaps` (maps 9, 32, 11 to 17, 18 to 23: `StartTheRoute` is refused). `PausesUnderTheMovementLock` and
  `AShopWindowEndsTheRoute`. `TheQueueHoldsAtMost8Points`.
  `TheQueueWalksEachPointInOrder`.
- [ ] **Step 3: run; fail. Step 4: implement. Step 5: run; pass.**
- [ ] **Step 6: commit.** `feat(movement): follow a route through ordinary walks`

### Task 9: the click, the route on the map and on the ground

**Files:**
- Create: `Client/src/game/WorldMap/MapNavigation.h`, `MapNavigation.cpp` (a `MapClick` to a route; the route's
  line, flag, cells and seconds left), `Client/src/game/Terrain/RouteTrail.h`, `RouteTrail.cpp` (the destination's
  ground marker and the trail on the next 15 cells)
- Create: `Client/src/game/Kernel/IRouteRequests.h` (the port `WorldMap` asks walks through; `Session` implements it)
- Test: `Client/tests/ui/test_map_navigation.cpp`, `Client/tests/world/test_route_trail.cpp`

**Interfaces:**
- Consumes: `MapClick`, `RoutePlanner`, `StartTheRoute`, `EndTheRoute`, `RouteState`.
- Produces:
  ```cpp
  namespace Client::Kernel {
  class IRouteRequests {
  public:
      virtual ~IRouteRequests() = default;
      enum class Answer : std::uint8_t { Started, Queued, Unreachable, NotHere, Busy };
      virtual Answer WalkTo(Pathfinding::PathCell cell, bool append) = 0;
      virtual void Stop() = 0;
  };
  }
  namespace Client::WorldMap {
  struct RouteReadout { std::size_t cellsLeft; float secondsLeft; };
  [[nodiscard]] GAME_API RouteReadout ReadoutOf(const Movement::RouteState& route, float cellsPerSecond);
  }
  ```

- [ ] **Step 1: write the failing tests.** `MapNavigation.ALeftClickWalks`; `AnUnreachableClickStartsNothing` (the
  answer is `Unreachable`, the footer shows the "cannot be reached" text for 2 s, no route);
  `ShiftClickQueues`; `ARightClickOnTheFlagStops`; `EscStops`; `TheLineShrinksAsItIsWalked` (the line's first point
  is the hero); `TheReadoutUsesTheHerosSpeed` (60 cells: 20.0 s walking at 3, 16.0 s at 3.75).
  `RouteTrail.MarksTheDestinationAndTheNext15Cells`; `RouteTrail.DrawsNothingWithoutARoute`.
- [ ] **Step 2: run; fail. Step 3: implement. Step 4: run; pass.**
- [ ] **Step 5: a take in the demo rig** (a walk across Lorencia with the map in the corner); attach it to the PR.
- [ ] **Step 6: lint, commit, open the PR.** `feat(world-map): click the map to walk`

---

## M3: people and marks (PR `feat/interactive-map-marks`)

### Task 10: the NPC data file

**Files:**
- Create: `Client/src/editor/Cli/MarkersExport.h`, `MarkersExport.cpp` (command `muworld markers export <server
  data> --out <file>`); `Client/src/game/WorldMap/MapMarkersFile.h`, `MapMarkersFile.cpp`; `Client/assets/Data/MuRet/MapMarkers.txt`
  (exported from `Client/assets/ServerData`)
- Test: `Client/tests/editor/test_markers_export.cpp`, `Client/tests/world/test_map_markers_file.cpp`

**Interfaces:**
- Produces: the file, one record a line, tab-separated, `#` comments:
  `npc <map> <type> <x> <y> <facing> <role>` and `zone <map> <type> <x1> <y1> <x2> <y2> <count>`; roles `shop`,
  `smith`, `vault`, `guild`, `quest`, `guard`, `other`.
  ```cpp
  namespace Client::WorldMap {
  struct StaticNpc { std::uint8_t map, x, y, facing; std::uint16_t type; NpcRole role; };
  struct MonsterZone { std::uint8_t map, x1, y1, x2, y2; std::uint16_t type, count; };
  struct MapMarkers { std::vector<StaticNpc> npcs; std::vector<MonsterZone> zones; };
  [[nodiscard]] GAME_API Core::Expected<MapMarkers, std::string> ReadMapMarkers(std::string_view text);
  }
  ```
- [ ] **Step 1: failing tests.** `MarkersExport.ListsLorenciasNpcs` (from the repo's `MonsterSetBase.txt`: every
  row of the NPC section on map 0 appears once; the count equals the section's rows for that map).
  `MarkersExport.MergesAZonesSpots`. `MapMarkersFile.RoundTripsTheExport`. `MapMarkersFile.ABadLineNamesItsNumber`.
  `MapIcons.AStaticNpcInViewIsDrawnOnce` (the live character wins). `MapIcons.WithoutTheFileOnlyLiveNpcsShow`.
- [ ] **Steps 2 to 5: fail, implement, pass, commit.** `feat(world-map): show the NPCs of the whole map`

### Task 11: party members

**Files:**
- Create: `Client/src/game/Party/PartyListSchedule.h`, `PartyListSchedule.cpp`
- Modify: the senders of the packets on the server's shared gate (item move `24`, NPC talk `30`, shop `32` to `34`,
  trade `36`/`3a`, party `40`/`41`/`43`, guild `50`/`51`/`53`, chat `00`/`02`) to stamp
  `PartyListSchedule::lastGatedSendMs`; `MapIcons.cpp`
- Test: `Client/tests/gamelogic/test_party_list_schedule.cpp`, more cases in `test_map_icons.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::Party {
  struct PartyListSchedule { std::uint32_t lastGatedSendMs = 0, lastRequestMs = 0, intervalMs = 5000; };
  // What can send a gated packet right now: inventory, shop, trade or vault open; the chat input open; the hero
  // walking to an NPC.
  struct GatedRisk { bool gatedWindowOpen = false; bool chatInputOpen = false; bool walkingToAnNpc = false; };
  // True when a request may leave now: a party exists, a map shows, `intervalMs` passed, no gated packet left in the
  // last 350 ms, and nothing in `risk` is set.
  [[nodiscard]] GAME_API bool DueNow(const PartyListSchedule& schedule, std::uint32_t nowMs, bool inParty, bool mapShown,
                                     GatedRisk risk);
  }
  ```
- [ ] **Step 1: failing tests.** `PartyListSchedule.AsksEvery5s`; `NeverWithin350MsOfAGatedPacket`;
  `SkipsATurnInsteadOfQueueing`; `NotWithoutAPartyOrWithTheMapHidden`; `NotWhileAGatedWindowOrTheChatInputIsOpen`;
  `NotWhileWalkingToAnNpc`; `TheAnswerOpensNoWindow` (a polled `42` updates the party's data, no panel opens). `MapIcons.AMemberInViewUsesTheLiveCharacter`;
  `AMemberOutOfViewUsesTheList`; `AMemberOnAnotherMapGoesToTheEdgeWithItsMapsName`; `TheRingFadesWithTheAnswersAge`.
  `MapNavigation.ADoubleClickOnAMemberWalksToThemAndRetargets`.
- [ ] **Steps 2 to 5: fail, implement, pass, commit.** `feat(world-map): show the party on the map`

### Task 12: markers, position links, pings and `/goto`

**Files:**
- Create: `Client/src/game/WorldMap/OwnMarkers.h`, `OwnMarkers.cpp`, `MapMenu.h`, `MapMenu.cpp` (the right-click
  menu); `Client/src/game/Chat/PositionLinks.h`, `PositionLinks.cpp`
- Modify: `MapStateFile.cpp` (section `[Markers]`), the chat log's draw and click, the chat's send (Enter)
- Test: `Client/tests/ui/test_own_markers.cpp`, `test_position_links.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace Client::Chat {
  struct PositionLink { std::uint8_t map, x, y; std::size_t begin, end; }; // byte range in the line
  // "[<map name> <x>,<y>]" with a name of Maps::MapNames and x, y in 0..255.
  [[nodiscard]] GAME_API std::vector<PositionLink> FindPositionLinks(std::string_view line);
  [[nodiscard]] GAME_API std::string WritePositionLink(std::uint8_t map, std::uint8_t x, std::uint8_t y);
  // "/goto x y" with the map on: the cell; anything else: nullopt and the line goes out as always.
  [[nodiscard]] GAME_API std::optional<Pathfinding::PathCell> ReadGoto(std::string_view line);
  }
  ```
- [ ] **Step 1: failing tests.** `PositionLinks.RoundTrips` (`[Lorencia 135,128]`); `IgnoresWhatIsNotAMap`
  (`[Foo 1,2]`, `[Lorencia 300,1]`); `FindsTwoInALine`. `OwnMarkers.AreSavedPerCharacterAndMap`;
  `AMarkerOutside0To255IsDropped`; `ClickingAMarkerWalksToIt`. `Pings.AltClickSendsThePartyLink` (the party chat's
  own prefix, then the link); `OnePingEvery2s`; `APartyLineWithALinkShowsARingFor5s`; `APingOnAnotherMapShowsNoRing`.
  `Goto.IsNotSentToTheServer`; `Goto.WithTheMapOffGoesOutAsText`.
- [ ] **Steps 2 to 5: fail, implement, pass, lint, commit, open the PR.** `feat(world-map): markers, position links and pings`

---

## M4: the atlas and travel (PR `feat/interactive-map-atlas`)

### Task 13: the atlas

**Files:** create `Client/src/game/WorldMap/Atlas.h`, `Atlas.cpp` (the map list, another map's field from its
`.att`, its gates and static NPCs, the `/move` rows); test `Client/tests/ui/test_atlas.cpp`.

**Interfaces:** `[[nodiscard]] GAME_API Core::Expected<WalkableField, std::string> FieldOfMap(Maps::MapId map, const
std::filesystem::path& dataFolder);` (files read with `Data::ReadDataFile`) and `struct AtlasEntry { Maps::MapId map; std::string_view name; std::optional<MoveRow>
warp; };` with `MoveRow` the level and zen of `movereq.bmd`.

- [ ] **Step 1: failing tests.** `Atlas.ListsEveryMapWithAnAttFile`; `AnotherMapShowsItsFieldWithoutLoadingItsWorld`
  (no call to the world loader's test double); `AWarpRowSaysWhatTheMWindowsRowSays` (the same chat line);
  `AWarpRowTheHeroCannotUseIsShownAsTheMWindowShowsIt`.
- [ ] **Steps 2 to 5: fail, implement, pass, commit.** `feat(world-map): add the atlas`

### Task 14: travel across gates

**Files:** create `Client/src/engine/Pathfinding/WorldGraph.h`, `WorldGraph.cpp`; `Client/src/game/Movement/Travel.h`,
`Travel.cpp`; tests `Client/tests/gamelogic/test_world_graph.cpp`, `Client/tests/scenes/test_travel.cpp`.

**Interfaces:**
```cpp
namespace Client::Pathfinding {
struct GateLink { std::uint8_t fromMap; BlockedBox box; std::uint8_t toMap; PathCell arrival; std::uint8_t level; };
struct TravelLeg { std::uint8_t map; PathCell goal; std::optional<std::size_t> gate; }; // gate: index into the links
// Dijkstra over gates; walking costs come from `costInMap(map, a, b)` (a RoutePlanner per map, built on demand).
[[nodiscard]] ENGINE_API std::optional<std::vector<TravelLeg>> PlanTravel(std::span<const GateLink> links,
    std::uint8_t fromMap, PathCell from, std::uint8_t toMap, PathCell to, std::uint16_t heroLevel,
    const std::function<std::optional<int>(std::uint8_t, PathCell, PathCell)>& costInMap);
}
```
- [ ] **Step 1: failing tests.** `WorldGraph.LorenciaToDeviasGoesThroughTheirGate`; `AGateAboveTheHerosLevelIsNotUsed`;
  `NoWayGivesNullopt`. `Travel.WaitsForTheMapChangeRoundTrip` (no walk leaves before the fake server's freeze
  ends); `Travel.ARefusedGateEndsItWithTheServersNotice`; `Travel.NeverSendsAMoveCommand`.
- [ ] **Steps 2 to 5: fail, implement, pass, lint, commit, open the PR.** `feat(world-map): travel across gates`

---

## M5: extras, each with Emanuel's yes

### Task 15: exploration fog

`WorldMap/Explored.{h,cpp}`: one bit a cell (`std::bitset<65536>` per map), set in a 15-cell box around the hero each
step; a third R8 texture for the map shader; `muret-map-explored-<character>.bin` beside the state file. Tests:
`Explored.MarksTheBoxAroundTheHero`, `IsSavedPerCharacterAndMap`, `ADamagedFileGivesAnEmptyMap`; the shader test
`TheUnseenIsDimmer`. Off by default; a layers-menu toggle.

### Task 16: removed

It patched the lab GameServer's party list gate. Emanuel, 2026-12-07 18:42Z: MuRet will build a new server, so the
lab is not patched; the spec's § 9 lists what the map needs from that server. The number stays so later tasks keep
theirs.

### Task 17: removed

It re-skinned a frame drawn with today's kit. Since Emanuel's 2026-12-07 18:44Z message the frame is a document of
the modern interface from Task 5. The number stays so later tasks keep theirs.

### Task 18: the HD picture

Emanuel, 2026-12-07 17:57Z: "que se vea un poco mas en hd", not now; the spec's § 2 "The HD picture".

**Files:**
- Create: `Client/src/game/WorldMap/PictureGrade.h`, `PictureGrade.cpp` (exposure, curve, relief shade, sharpen on
  the CPU, once per bake)
- Modify: `GlMapRenderer.{h,cpp}` (tiles into one texture; BC1 upload; `GL_MAX_TEXTURE_SIZE` and format checks with
  the fallback), `PictureCache.{h,cpp}` (store BC1 blocks and the size), `MapSettings.h` (`PictureSize { Normal, High,
  Hd }`, the game's look as a layer), the scene's bake step (one tile a frame)
- Test: `Client/tests/world/test_picture_grade.cpp`, `test_picture_cache.cpp`, `render_gl/test_gl_map_renderer.cpp`

**Interfaces:**
- Consumes: `MakeTopDownPass(target, area)` (Task 1), `IMapDrawer`, `PictureKey` (Task 3b).
- Produces:
  ```cpp
  namespace Client::WorldMap {
  enum class PictureSize : std::uint8_t { Normal = 8, High = 16, Hd = 32 }; // texels a cell
  inline constexpr int PictureTileCells = 64;   // 16 tiles cover the 256 x 256 grid
  inline constexpr int PictureSupersample = 2;  // each tile drawn at twice its size, then scaled down
  struct PictureGrading { float exposure; float contrast; float relief; float sharpen; };
  GAME_API void GradePicture(std::span<std::uint8_t> rgba, int side,
                             const Data::Terrain::TerrainLayer<std::uint8_t>& heights, const PictureGrading& grading);
  }
  ```
  `IMapDrawer::BakePicture` gains the tile's area and the picture's texels a cell; `IMapDrawer::SetPicture` takes BC1
  blocks or RGBA.

- [ ] **Step 1: failing tests.** `PictureGrade.AFlatMapGetsNoRelief`; `ASlopeFacingTheLightIsBrighter`;
  `ExposureOneAndContrastOneChangeNothing`; `IsDeterministic`. `GlMapRenderer.TilesMatchOneShot` (a 2 × 2 tiled bake
  of a small test area equals the one-shot bake within 2 levels a channel, seams included);
  `FallsBackToNormalWithoutTheCompressedFormat` (the test's `GlFunctions` reports no S3TC);
  `FallsBackWhenTheTextureIsTooLarge`. `PictureCache.KeepsTheSizeAndTheFormat`.
- [ ] **Step 2: run; fail.**
- [ ] **Step 3: implement.** Tiles in an orthographic pass each, drawn at `PictureSupersample` times their size and
  scaled down by a box filter of that size (exact and cheap at 2); the grade on the CPU before encoding; BC1 through
  the vcpkg encoder the PR names (check vcpkg and Context7 first, §10), one encode per bake. The scene bakes one tile
  a frame while the map shows the previous picture or the field alone.
- [ ] **Step 4: run; pass.** Measure, in the demo rig, Lorencia at each size: bake time per tile, encode time, GPU
  memory; write them in the PR with before and after stills at the window's largest zoom at 1,920 × 1,080.
- [ ] **Step 5: commit.** `feat(world-map): bake an HD picture of the map`

### VM checks (when he asks)

1. A 200-cell route in Lorencia: every segment acknowledged, no rubber band.
2. The first walk after a gate: one cancelled walk at most, then the route goes on.
3. A route that ends on a gate: the warp happens.
4. Item moves while the party list is asked every 5 s: none lost.
5. Two clients in a party on different maps: each sees the other's map name and cell.

---

## Self-review notes

- Spec coverage: §1 Tasks 4 and 5; §2 Tasks 1 to 3 and 6; §3 Tasks 6, 10, 11, 12; §4 Tasks 7 to 9; §5 Tasks 13 and
  14; §6 Task 11; §7 Task 10; §8 Task 12; §9 the VM checks (its new-server list is no task); §10 Task 15; § 2's HD picture Task 18; §11 Task 4; §12 the Files
  blocks; §13 Task 5.
- The spec's "say the place cannot be reached" text and the three route-end messages are new strings: they go in
  MuRet's own text table if one exists when M2 starts, else as named constants in `MapNavigation.cpp`.
