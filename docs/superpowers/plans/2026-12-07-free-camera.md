# Free camera implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** an opt-in free camera in the game scene (switched in Options or with F9; middle drag turns and tilts, the
wheel zooms from D 300 to 1,400, F11 resets) whose culling follows what it sees. Then, as a second step, the camera
looks up past the horizon onto a sky and a fog in tune with each map, made from the Data's own `Logo/sky0`. With the
mode off, the original byte for byte.

**Architecture:** one value, `Camera::FreeView` (yaw offset, tilt, D and its target), lives beside the game camera's
state. With `CameraMode::Free` the game's draw builds the frame's camera from it (`Camera::FreeCameraOf`) instead of
`StepGameCamera`, and replaces the trapezoid with the real frustum's footprint on the ground (`Terrain::FootprintOf`),
which has the trapezoid's form, so every consumer reads it unchanged. What the server must send for it (a ±18-cell
square instead of the original camera's trapezoid) is a requirement for the new server, spec § 5, not a task here: the
lab GameServer stays unpatched (his call, 2026-12-07 18:42Z). The second step adds the module `game/Sky`: a style
per map, `sky0` tinted for the map on the CPU, a dome mesh drawn first in the world pass through the model batch, and
the model batch's fog in the sky's horizon color on everything after it.

**Tech Stack:** C++20, CMake, GoogleTest, SDL3 input.

**Spec:** [`2026-12-07-free-camera-design.md`](../specs/2026-12-07-free-camera-design.md). Read its § What happens
today and § The design before any task.

## Global Constraints

- Starts after the wide screens stack (#715, #716, #718, #719) is merged: it uses `ScreenLayout`, the culling width,
  the world pass extended under the bar (`WorldPassOf`, `PictureOf` in `Scenes/GameDrawStages.cpp`) and the Options
  window's `BarDragons` row.
- With `CameraMode::Original` nothing changes: `StepGameCamera`, `PolygonOfTheFrame`, the wheel's readers, every golden
  green. A test pins it in each task that touches a shared path.
- The free camera never applies in the login, the selection, while the camera tour runs or on map 6 with "webzen".
- Limits (spec § 2): D 300 to 1,400; tilt 35° to 75°, the minimum falling linearly to 25° from D 1,000 to D 500;
  pivot 34.7 below the base height, rising linearly to 140 above it from D 1,000 to D 300; far plane from 1,500 to
  4,000 before the pass's × 1.4 (C2 lowers the tilt's floor to 12° and lets the far plane reach the fog's end × 1.2).
  Every number is a named constant with where it comes from.
- English; comments only where needed; keep `0x` citations; lint before every push (memory `lint-before-push`).
- Two PRs: C1 (`feat/free-camera`), then C2 (`feat/free-camera-sky`) stacked on it. Pushing a branch other than the
  thread's needs his tap; never merge to main without his consent.
- The sky and the fog exist only with `CameraMode::Free`; Castle Siege's fog keeps its rectangle on map 30.

## Review Focus

1. Mode Original stays the original: `FreeCamera.OriginalModeIsStepGameCamera` and the goldens (Task 4).
2. At its defaults the free camera is the original camera, also on 0x40 cells and map 30:
   `FreeCamera.DefaultsAreTheOriginalCamera` (Task 1).
3. No black ground inside the limits at 4:3, 16:9 and 21:9: `FreeCameraCoverage.FootprintHoldsEveryGroundHit`
   (Task 2).
4. A wheel notch is used once: over the chat log it scrolls, over the world it zooms, never both:
   `FreeCameraInput.WheelOverTheLogScrollsOnly` and `WheelOverTheWorldZoomsOnly` (Task 5).
5. F9 and the Options row switch the same mode, and turning it on starts from the original view:
   `FreeCameraInput.F9SwitchesTheModeBothWays` (Task 5).
6. Mode Original draws no sky and turns no fog on: `FreeCameraScene.NoSkyNoFogInOriginal` and the goldens (Task 9).
7. The dome never hides the world: it writes no depth and draws first, `SkyDome.DrawsWithoutDepthWriteOrFog` and
   `FreeCameraScene.SkyDrawsFirstInFree` (Task 9).

---

## C1: the free camera (PR `feat/free-camera`)

### Task 1: `FreeView`, the orbit and its ADR

**Files:**
- Create: `Client/src/game/Camera/FreeCamera.h`, `Client/src/game/Camera/FreeCamera.cpp`
- Modify: `Client/src/game/Camera/CameraState.h` (member `free`)
- Create: `docs/adr/0032-free-camera.md`; Modify: `docs/adr/README.md` (its row under "The client's screen")
- Test: `Client/tests/world/test_free_camera.cpp`

**Interfaces:**
- Produces (namespace `Client::Camera`):
  - `enum class CameraMode : std::uint8_t { Original, Free };`
  - `struct FreeView { float yaw = 0.0f; float tilt = OriginalTilt; float distance = 1000.0f; float targetDistance =
    1000.0f; };` (`yaw` is the offset from the original's −45°; `OriginalTilt` = 41.5°, from pitch −48.5 at
    `0x635ae0`)
  - `[[nodiscard]] GAME_API Render::Camera3D FreeCameraOf(const FreeView& view, const GameCameraInput& input,
    float farPlane);`
  - `[[nodiscard]] GAME_API FreeView ClampedView(FreeView view);` (D, then the tilt's floor for that D)
  - `void StepFreeDistance(FreeView& view, const Kernel::StepTime* time);` (D eases to its target like
    `0x6361d0`'s share, per drawn frame)
  - `[[nodiscard]] GAME_API float PivotLiftAt(float distance);`

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(FreeCamera, DefaultsAreTheOriginalCamera)  // hero on a plain cell: FreeCameraOf(FreeView{}, input, 2000) ==
                                                // StepGameCamera's position and angles within 1e-3
TEST(FreeCamera, DefaultsFollowTheFixedHeightCell) // cellAttribute 0x40: base 1,201, same equality
TEST(FreeCamera, DefaultsFollowMapThirty)       // map 30: base 255, same equality
TEST(FreeCamera, TurningKeepsTheDistanceToThePivot) // yaw 90: same horizontal distance, angles.z -45 + 90
TEST(FreeCamera, PivotClimbsWhenClose)          // PivotLiftAt(1000) 0, PivotLiftAt(300) 174.7, linear between
TEST(FreeCamera, ClampsDistanceAndTilt)         // D 100 -> 300, D 2000 -> 1400; tilt 20 at D 1000 -> 35, at D 500 -> 25
TEST(FreeCamera, DistanceEasesToItsTarget)      // target 1400 from 1000: moves toward it, never past it
TEST(FreeCamera, ShakeAndRockingStillApply)     // shake adds to angles.x; map 5 rocks as in StepGameCamera
```

- [ ] **Step 2: Run to verify they fail:** `ninja -C build/linux-x64-debug test_free_camera` fails: no
  `Camera/FreeCamera.h`.
- [ ] **Step 3: Implement.** Pivot: `FollowedPointOf(input)` in x and y, z = the base height `NormalCamera` uses
  (map 30, the tour, the 0x40 cell or the hero) minus 34.7 plus `PivotLiftAt(D)`; position = pivot +
  `r · (cos tilt · back, sin tilt)` with `r = D / cos 41.5°` and `back` from `Offset(-1, yaw)`; angles
  `(tilt − 90 + shake, 0, −45 + yaw)`; then map 5's rocking and the zoom offset exactly as `StepGameCamera` applies
  them (move those two into helpers both call; no copy). Derive 34.7 from `HeightOffset` and the tilt in a
  `constexpr` so it is not a literal.
- [ ] **Step 4: Write ADR 0032** ("A free camera mode beside the original's"): context (spec facts 1 to 4), the
  decision (opt-in mode, the orbit, the footprint, the controls), MuMain's orbital camera as precedent, the mode off as
  the fidelity boundary, consequences (the server requirement of spec § 5, OpenMU's `InfoRange`). Add its row.
- [ ] **Step 5: Run** `ctest --test-dir build/linux-x64-debug -R test_free_camera --output-on-failure`: PASS.
- [ ] **Step 6: Commit** `feat(camera): add the free view and its orbit around the hero`.

### Task 2: the footprint and the far plane

**Files:**
- Modify: `Client/src/game/Terrain/TerrainCulling.h` and `.cpp`
- Test: `Client/tests/world/test_free_camera_coverage.cpp`

**Interfaces:**
- Consumes: `Render::Pass3D` (`view`, `projection`, `viewport`, `extendedBelow`), `Render::Pass3D::RayThrough`.
- Produces: `[[nodiscard]] GAME_API TerrainPolygon FootprintOf(const Render::Pass3D& pass, float groundHeight);`
  (corners in cells, far left, far right, near right, near left, grown by `FootprintMargin` = one 4-cell block) and
  `[[nodiscard]] GAME_API float FreeFarPlaneOf(const Render::Camera3D& camera, const glm::mat4& view,
  const glm::ivec4& viewport, float groundHeight);` (the top corners' depth along the view axis where they meet the
  ground × 1.1, clamped to 1,500 .. 4,000).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(FreeCameraCoverage, FootprintHoldsEveryGroundHit) // yaw every 15, tilt 25..75 by 10 at their D, D 300..1400
                                                       // by 100, at 1024x768, 1920x1080, 2560x1080: every pixel
                                                       // (step 8) of the world pass hits the ground inside
                                                       // PolygonContains(FootprintOf(...)) and before the far plane
TEST(FreeCameraCoverage, TrapezoidFailsTurned)         // the trapezoid at yaw 180 misses hits: the test reaches
TEST(FreeCameraCoverage, FootprintOrderMatchesTheTrapezoid) // at the defaults, the trapezoid's order and
                                                            // winding: PolygonContains reads it the same
TEST(FreeCameraCoverage, FarPlaneStaysInItsRange)      // every case above: 1,500 <= far <= 4,000, peak about 3,620
```

- [ ] **Step 2: Run to verify they fail:** `FootprintOf` is undefined.
- [ ] **Step 3: Implement** with `RayThrough` at the four corners of the pass's viewport (its extended rows
  included); the hits on `z = groundHeight`; to cells with `CellsPerUnit`; the margin pushes each corner away from the
  quad's center. Name the margin, the 1.1 and the clamp.
- [ ] **Step 4: Run** the new test and `test_terrain_culling`: PASS.
- [ ] **Step 5: Commit** `feat(terrain): add the free camera's footprint and far plane`.

### Task 3: the mode in the config, the command line and the Options window

**Files:**
- Modify: `Client/src/app/App/Config.h`, `Config.cpp` (`[Camera] Mode`), `CommandLine.h`, `CommandLine.cpp`,
  `CommandLineValues.h`, `CommandLineValues.cpp` (`--camera`), `GameClient.h`, `GameClient.cpp`,
  `Client/src/app/Main/SceneRuns.cpp` (as `barDragons` goes)
- Modify: `Client/src/game/Ui/GameUiState.h` (`Camera::CameraMode cameraMode`, "Not from the original: [Camera]
  Mode, ADR 0032"), `Client/src/game/Hud/Dialogs/GameDialogDrawing.cpp` and `GameDialogSteps.cpp` (a row below
  `BarDragons`: "Free camera", every language like "60 FPS (experimental)"; the rows below move down one `AddedRow`)
- Test: `Client/tests/app/test_config.cpp`, `Client/tests/app/test_command_line.cpp`,
  `Client/tests/scenes/test_game_dialog_drawing.cpp` and `test_game_dialog_steps.cpp` (where the 60 FPS row is tested)

**Interfaces:**
- Produces: `GAME_API void SwitchTheCameraMode(GameUiState& ui, Camera::FreeView& view);` (flips `cameraMode`; on the
  way to Free, `view = FreeView{}`), which the row's click and Task 5's F9 both call.

- [ ] **Step 1: Write the failing tests:** `[Camera] Mode = free` parses, `original` is the default, a wrong value
  names the key and the values; `--camera free` overrides the config; the row draws "Free camera  on/off", a click
  flips `cameraMode` and resets `FreeView` to its defaults; the Options window's other rows keep their clicks.
- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement** following `Pacing` and `BarDragons` key for key. Add `--camera` to the help text and the
  README's command-line table.
- [ ] **Step 4: Run** the three test files: PASS.
- [ ] **Step 5: Commit** `feat(app): choose the free camera in the config, the command line and the Options window`.

### Task 4: the game's draw uses the free camera

**Files:**
- Modify: `Client/src/game/Scenes/GameDrawStages.cpp` (`CameraOfTheFrame`, `CutTheTrapezoid`)
- Test: `Client/tests/scenes/test_free_camera_scene.cpp`

**Interfaces:**
- Consumes: Tasks 1 to 3.
- Produces: `[[nodiscard]] bool FreeCameraApplies(const GameFrame& frame);` (mode Free, game scene, no tour, not map 6
  with "webzen").

- [ ] **Step 1: Write the failing tests** (the scene test harness of `test_scene_cameras.cpp`):

```cpp
TEST(FreeCameraScene, OriginalModeIsStepGameCamera) // mode Original: drawn camera and polygon equal today's
TEST(FreeCameraScene, FreeAtDefaultsDrawsTheOriginalView) // mode Free, FreeView{}: the drawn camera equals Original's
TEST(FreeCameraScene, FreeTurnedUsesTheFootprint)  // yaw 180: frame.drawPolygon == FootprintOf(worldPass, base)
TEST(FreeCameraScene, CharactersStepWithTheFootprint) // a monster behind the hero (outside the trapezoid, inside the
                                                      // footprint) is stepped and drawn (0x508f00 reads the polygon)
TEST(FreeCameraScene, TourKeepsTheOriginalCamera)  // the camera tour running: Original's camera even in Free
TEST(FreeCameraScene, PickingFollowsTheTurn)       // yaw 180: a click on a cell behind the hero walks there
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.** In `CameraOfTheFrame`, when `FreeCameraApplies`, ease D (`StepFreeDistance`) and return
  `FreeCameraOf` with the far plane of `FreeFarPlaneOf` (the state's `farPlane` and level stay untouched, so going back
  to Original resumes them). In `CutTheTrapezoid`, keep `SphereFrustumOf` and `TerrainRangeOf` with the real modelview
  and `widthFactor`, and set `frame.drawPolygon = Terrain::FootprintOf(worldPass, base)` instead of
  `PolygonOfTheFrame`; store it where the trapezoid goes (`CameraState::trapezoid`), so the next step's characters,
  birds and fish read it. Terrain picking already validates against the frame's range and polygon
  (`TerrainPicking.cpp`, `Validate`).
- [ ] **Step 4: Run** the new test, the scene cameras' tests and the goldens: `ctest --test-dir
  build/linux-x64-debug -R "free_camera|scene_cameras|shared_game_camera|camera_tour|golden" --output-on-failure`.
- [ ] **Step 5: Commit** `feat(scenes): draw the game with the free camera and its footprint`.

### Task 5: the controls

**Files:**
- Modify: `Client/src/game/Scenes/GameSceneUi.cpp` (beside `LatchTheRightButton` and `LatchTheWheel`), the hover
  that tells the world from the 2D (the same test the left click uses to reach the world)
- Create: `Client/src/game/Camera/FreeCameraInput.h`, `.cpp` (pure: input in, `FreeView` out)
- Test: `Client/tests/world/test_free_camera_input.cpp`, `Client/tests/scenes/test_free_camera_scene.cpp`

**Interfaces:**
- Produces: `struct FreeCameraInput { bool middleDown; glm::vec2 mouseReference; std::int32_t wheel; bool overTheWorld;
  bool resetPressed; bool switchPressed; };` and `void SteerTheFreeView(FreeView& view, FreeDrag& drag,
  const FreeCameraInput& input);` (`FreeDrag` keeps the drag's start and whether it began over the world).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(FreeCameraInput, MiddleDragTurnsAndTilts)       // +40 reference px: yaw +10; -20 px vertical: tilt +5
TEST(FreeCameraInput, DragFromAWindowDoesNothing)    // started with overTheWorld false: no change until released
TEST(FreeCameraInput, WheelOverTheWorldZoomsOnly)    // one notch in: target D -100; GameUiState::wheel back to 0
TEST(FreeCameraInput, WheelOverTheLogScrollsOnly)    // scene test: the chat log scrolls, D unchanged
TEST(FreeCameraInput, ResetRestoresTheDefaults)      // F11: FreeView{}
TEST(FreeCameraInput, F9SwitchesTheModeBothWays)     // scene test: F9 Original -> Free (FreeView{}) -> Original; the
                                                     // Options row draws the mode it left
TEST(FreeCameraInput, RightHeldThroughAMiddleDrag)   // scene test: rightDown stays set across the middle's release
TEST(FreeCameraInput, OriginalModeIgnoresTheMiddleAndKeepsTheWheel) // mode Original: no view change, wheel kept
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.** The drag in reference units (`ScreenLayout`'s transform of the world canvas), degrees per
  unit named (spec: 0.25° per reference pixel; tune in Step 5). Read the wheel from `GameUiState::wheel` only when over
  the world and clear it then. F11 is `Input::Key::F11` and F9 `Input::Key::F9` (the original reads no F7 to F12);
F9 calls `SwitchTheCameraMode` and is read in both modes, every other control only in Free. Steer once per drawn frame
  before `CameraOfTheFrame`, so 60 FPS turns smoothly.
- [ ] **Step 4: Run** both test files and `test_input_state`: PASS.
- [ ] **Step 5: Look at it** with the video probe of the demo rig (project files, `videos-camara-libre/rig`) driven by
  the real input: F9, a drag, a zoom to 300 and to 1,400, F11, F9 again, at 1,920 × 1,080 in Lorencia, Devias, Lost
  Tower and Tarkan; grow `FootprintMargin` if a slope shows a black block, and say so in the PR.
- [ ] **Step 6: Commit** `feat(scenes): turn, tilt and zoom the free camera with the middle button and the wheel`.

### Task 6: docs

**Files:** `Client/README.md` (the free camera, its config, `--camera`, F9, the controls, the server note),
`docs/superpowers/plans/2026-12-07-free-camera.md` ("C1 as built" if anything changed).

- [ ] **Step 1:** Write them; state what the server must send (spec § 5): the lab GameServer leaves the measured
  empty areas, OpenMU needs an `InfoRange` of 18, the new server takes the requirement.
- [ ] **Step 2:** Lint, full client build and the touched tests; open the PR with the renders of Task 5.
- [ ] **Step 3: Commit** `docs: the free camera in the client README`.

---

## C2: the sky and the fog (PR `feat/free-camera-sky`, stacked on C1)

### Task 7: looking up

**Files:**
- Modify: `Client/src/game/Camera/FreeCamera.h`, `.cpp` (`FreeView::lookUp`, the tilt's floor, the eye's clearance)
- Modify: `Client/src/game/Camera/FreeCameraInput.cpp` (a drag past the floor raises the view)
- Modify: `Client/src/game/Terrain/TerrainCulling.cpp` (`FootprintOf` and `FreeFarPlaneOf` when the top rays miss the
  ground)
- Test: `Client/tests/world/test_free_camera.cpp`, `test_free_camera_input.cpp`, `test_free_camera_coverage.cpp`

**Interfaces:**
- Produces: `FreeView::lookUp` (degrees above the orbit's line of sight, 0 to 10), `SkyTiltFloor` = 12°,
  `MaximumLookUp` = 10°, `EyeClearance` = 50; `FreeFarPlaneOf` gains the fog's end: when a top corner's ray does not
  meet the ground before it, the far plane is that end × 1.2.

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(FreeCamera, TiltFloorIsTwelve)                 // tilt 5 clamps to 12 at every D (C1's 35/25 floor is gone)
TEST(FreeCamera, LookUpTurnsTheViewNotTheEye)       // lookUp 10: same eye position, angles.x raised by 10
TEST(FreeCamera, EyeStaysAboveTheGround)            // a hill behind the hero: eye z >= ground height there + 50
TEST(FreeCameraInput, DragPastTheFloorLooksUp)      // at tilt 12, 40 px more: lookUp 10 (clamped), tilt 12
TEST(FreeCameraInput, DragBackLowersTheViewFirst)   // the other way: lookUp back to 0 before the tilt grows
TEST(FreeCameraInput, ResetClearsTheLookUp)         // F11: FreeView{}
TEST(FreeCameraCoverage, FootprintReachesTheFarPlaneAboveTheHorizon) // tilt 12, lookUp 10: the far corners sit
                                                    // where the far plane meets the ground; every ground hit inside
TEST(FreeCameraCoverage, FarPlaneReachesTheFogsEndAtTheHorizon) // top rays above the horizon: far = 6,500 x 1.2
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.** Below the floor the drag's vertical part feeds `lookUp` (the same degrees per reference
  pixel); upward it empties `lookUp` before it tilts. The eye's height reads the terrain under it
  (`Terrain::TerrainHeightAt`) and rises to the clearance; the pivot stays. A top ray that misses the ground ends the
  footprint where it crosses the far plane, projected onto the ground.
- [ ] **Step 4: Run** the three test files and `test_terrain_culling`: PASS.
- [ ] **Step 5: Commit** `feat(camera): let the free camera look up past the horizon`.

### Task 8: the styles per map and the tinted texture

**Files:**
- Create: `Client/src/game/Sky/SkyStyle.h`, `SkyStyle.cpp` (the table), `SkyTexture.h`, `SkyTexture.cpp` (the tint)
- Modify: `Client/modules.tsv` (row `game/Sky`, layer 9, `*layer<9`, "the free camera's sky and fog"), the game
  library's source list, `Client/src/engine/Render/TextureSlot.h` (`SkyTextureSlot` after the alliance marks, in
  `TextureSlotCount`)
- Test: `Client/tests/world/test_sky_style.cpp`, `Client/tests/world/test_sky_texture.cpp`

**Interfaces:**
- Produces (namespace `Client::Sky`):
  - `enum class SkyKind : std::uint8_t { Open, Closed };` (Closed: a dark fog, no dome)
  - `struct SkyStyle { SkyKind kind; glm::vec3 zenith; glm::vec3 horizon; glm::vec3 below; glm::vec3 tint{1.0f};
    float textureWeight; float desaturate; float lift; Render::ModelFog fog; };`
  - `[[nodiscard]] GAME_API const SkyStyle& SkyStyleOf(Maps::MapId map);`
  - `[[nodiscard]] GAME_API Data::Textures::Texture TintedSkyOf(const Data::Textures::Texture& sky0,
    const SkyStyle& style);` (per texel: `mix(c, luma, desaturate) · tint + lift · luma`, luma 0.3/0.59/0.11)
- The demo's values (rig `videos-camara-libre/rig/probe_video.cpp`):

  | Map | Zenith | Horizon | Below | Tint | Weight | Desaturate | Lift | Fog |
  | --- | --- | --- | --- | --- | --- | --- | --- | --- |
  | Lorencia | 0.06, 0.07, 0.15 | 0.70, 0.50, 0.38 | 0.50, 0.36, 0.28 | 1.6, 1.3, 1.2 | 0.95 | 0 | 0.15 | 2,200 to 6,500 |
  | Devias | 0.18, 0.30, 0.52 | 0.74, 0.81, 0.89 | 0.64, 0.72, 0.82 | 1.2, 1.35, 1.6 | 0.85 | 0.9 | 0.9 | 2,000 to 6,000 |

- The first proposal for the rest, which Task 10's renders settle: Open for Noria, Arena, Tarkan, Icarus (the dome over
  the cloud floor), the Castle Siege map, Aida and both Crywolf maps; Closed for Dungeon, Lost Tower, Atlans (a blue
  fog, under water), Devil Square, Blood Castle, Chaos Castle, Kalima and the Land of Trials. Exile stays out (the map
  is excluded).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(SkyStyle, LorenciaIsTheDemosDusk)       // the table's row equals the demo's values
TEST(SkyStyle, DeviasIsTheDemosColdBlue)
TEST(SkyStyle, ClosedMapsHaveNoDome)         // Dungeon, Lost Tower, Blood Castle 1..7, Chaos Castle 1..6, Kalima 1..7
TEST(SkyStyle, EveryLoadedMapHasAStyle)      // every map MapLoad accepts
TEST(SkyStyle, FogEndsPastTheServersSquare)  // every open style: fog start >= 1,800 (the ±18 square), end > start
TEST(SkyTexture, TintsDesaturatesAndLifts)   // a grey and a red texel through Devias's style
TEST(SkyTexture, KeepsTheSizeAndAlpha)
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement** the table as named rows, one per map or range, with the demo's values where they exist.
- [ ] **Step 4: Run** both test files and `check_layers.py`: PASS.
- [ ] **Step 5: Commit** `feat(sky): add a sky style per map and the tinted sky texture`.

### Task 9: the dome and the fog in the world pass

**Files:**
- Create: `Client/src/game/Sky/SkyDome.h`, `SkyDome.cpp` (the mesh into the model batch)
- Modify: `Client/src/game/Scenes/GameDrawStages.cpp` (the stages "sky" after "castle siege fog" and "sky fog off"
  after "castle siege fog off", both at address 0), `Client/src/game/Scenes/GameWorldPass.cpp` (`DrawTheSky`,
  `LiftTheSkyFog`, the tinted texture's upload on a map's first frame, like `LoadTheObjectModels`), the far plane in
  `CameraOfTheFrame` (the style's fog end)
- Test: `Client/tests/world/test_sky_dome.cpp`, `Client/tests/scenes/test_free_camera_scene.cpp`

**Interfaces:**
- Produces: `struct SkyDomeView { glm::vec3 eye; float farPlane; float turn; };` and `GAME_API void
  AppendTheSkyDome(Render::ModelBatch& models, const SkyStyle& style, const SkyDomeView& view);` (radius 0.9 × far;
  48 segments around; rings at the horizon, every 2° to 14°, then every 4° to 46°, every 8° to the zenith; a skirt to
  −15° fading to `below`; the band from 0° to 46° in `SkyTextureSlot` with u running 0 to 1 and back three times around,
  v = elevation / 40°, alpha `weight · smooth(0.5°, 14°) · (1 − smooth(30°, 46°))`; `turn` drifts it, one turn in
  500 s as in the demo)

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(SkyDome, HorizonAndZenithColors)          // the 0° ring has the horizon color, the top the zenith's
TEST(SkyDome, GradientFollowsTheDemosCurve)    // each ring: mix(horizon, zenith, smooth(0, 70, e)^0.7)
TEST(SkyDome, BandFadesInAndOut)               // band alpha 0 at 0.5°, the weight at 14° and 30°, 0 at 46°
TEST(SkyDome, CenteredOnTheEyeInsideTheFarPlane) // every vertex 0.9 far from the eye
TEST(SkyDome, MirroredRepeatsAroundTheBand)    // u: 0, 1, 0, 1, 0, 1, 0 at the sixths
TEST(SkyDome, DrawsWithoutDepthWriteOrFog)     // both ranges: depthWrite false, alphaTest false, fog nullopt
TEST(FreeCameraScene, SkyDrawsFirstInFree)     // Lorencia in Free: the dome's ranges come first; the terrain's,
                                               // the objects', the characters' and the tail's carry its fog
TEST(FreeCameraScene, NoSkyNoFogInOriginal)    // Original: no dome, fog nullopt on every range
TEST(FreeCameraScene, ClosedMapsGetTheirFogOnly) // Lost Tower in Free: no dome, the dark fog
TEST(FreeCameraScene, CastleSiegeFogWins)      // map 30, hero in the rectangle: CastleSiegeFog on the ranges
TEST(FreeCameraScene, TheSkyFollowsTheMap)     // Lorencia, then Devias: SkyTextureSlot reloaded with Devias's tint
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.** `DrawTheSky` runs only when `FreeCameraApplies`: it keeps the batch's fog (Castle Siege's
  when on), sets none, appends the dome for an open style, then sets the kept fog or the style's. `LiftTheSkyFog`
  turns it off after the tail. Load `Logo/sky0.OZJ` with `LoadOzjTexture` once per scene and upload `TintedSkyOf`
  through `ITextureStore` when the map changes; release it when the scene ends. The far plane: `FreeFarPlaneOf` with
  the style's fog end.
- [ ] **Step 4: Run** the new tests, the free camera's, the scene cameras' and the goldens: `ctest --test-dir
  build/linux-x64-debug -R "sky|free_camera|scene_cameras|golden" --output-on-failure`.
- [ ] **Step 5: Look at it** with the demo rig's probe (`DEMO_SHOT=sky`), now drawn by the client instead of the
  rig's post-process: Lorencia and Devias side by side with the demo's frames. If the rings show in the gradient, add
  rings; if they still show, the fallback is a full-screen quad with the demo's per-pixel math (spec § Approaches).
- [ ] **Step 6: Commit** `feat(scenes): draw the sky dome and the fog with the free camera`.

### Task 10: every map's style and the docs

**Files:** `Client/src/game/Sky/SkyStyle.cpp`, `Client/README.md` (the sky with the free camera),
`docs/adr/0032-free-camera.md` (§ The sky and the fog), this plan ("C2 as built" if anything changed).

- [ ] **Step 1:** Render every map of the table at the demo's sky pose (tilt 12°, view raised 10°, D 650, a full turn)
  with the probe, into one contact sheet per kind, with the proposal's values.
- [ ] **Step 2:** Send him the sheets and set the table from his answers; his choices go in the PR's description.
- [ ] **Step 3:** Write the docs.
- [ ] **Step 4:** Lint, full client build and the touched tests; open the PR with the sheets and the frame time at the
  horizon in Lorencia (headless numbers are not his machine's; his look at 60 FPS on Windows is the check).
- [ ] **Step 5: Commit** `feat(sky): set every map's sky and document it`.

## Left to the builder

Names, the drag's degrees per pixel after looking at it, D's easing, `FootprintMargin` after the hilly maps, the
the dome's ring count and drift, and every map's sky after his review.
