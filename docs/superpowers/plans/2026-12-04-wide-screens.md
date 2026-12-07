# Wide screens implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** any monitor mode, in a window, borderless or fullscreen, with the world reaching every edge of the screen
from 5:4 to 21:9 and the 2D anchored to its edges at one scale, while the original's five sizes stay byte for byte.

**Architecture:** one value type, `Render::ScreenLayout`, built every frame from the window's real pixel size, says
whether the frame is **Original** (the five sizes: today's code path) or **Anchored**, and gives each 2D piece a
canvas transform. The culling width widens with the world pass's real aspect only in Anchored. The 2D draws and the
mouse read through the same transform, chosen per draw site from a table that a check keeps complete.

**Tech Stack:** C++20, CMake, GoogleTest, SDL3 (display modes), Python 3 for the site check.

**Spec:** [`2026-12-04-wide-screens-design.md`](../specs/2026-12-04-wide-screens-design.md). Read its § What happens
today and § The design before any task.

## Global Constraints

- Starts after the 60 FPS project (plan [`2026-12-04-smooth-60-fps.md`](2026-12-04-smooth-60-fps.md)) is merged:
  rebase on what it leaves in `App/Config.h`, `App/CommandLine.h` and the Options window.
- At 640 × 480, 800 × 600, 1,024 × 768, 1,280 × 1,024 and 1,600 × 1,200 nothing changes: layout Original, culling width
  = `0x5bb8d0`'s world width, the 2D through `ScaleX`/`ScaleY` and `ReferenceFromPixelsX/Y`, every golden green.
- Anchored only for other sizes of at least 640 × 480; `s = min(W / 640, H / 480)`, not capped.
- Canvas offsets are whole pixels: center `floor((W − 640 s) / 2)`, right `floor(W − 640 s)`, vertical
  `floor((H − 480 s) / 2)`; the scale stays an exact float.
- Culling width (Anchored) `max(w, lround(R · vw / vh))`, `R` = 432 in the game, 430 in the login and the selection.
- English; comments only where needed; keep `0x` citations; no magic numbers in touched code (name every constant).
- Lint before every push (memory `lint-before-push`: format, include cleaner, warnings as errors, MSVC-like pass,
  Python checks).
- One PR per milestone (M1 to M4), stacked when they share files; branches `feat/wide-screens-culling`, `-display`,
  `-anchored-2d`, `-front-end` (pushing them needs his tap); never merge to main without his consent.
- Emanuel's choice (2026-12-04 19:23Z): option 1, the same world without black squares; the edge strips show the
  ground and the client's objects, and monsters only where the server sends them. The original's zoom and "more
  world" wait for a server change (spec § The server).
- Emanuel's choices on the bar (2026-12-04 20:16Z and 20:18Z): the bottom bar whole and centered, the world drawn
  beside it down to the screen's bottom (no black), the `Menu04` dragons only when the bar fills the screen's width.
  No band split, no filler, no new image; never stretch or cut the life and mana orbs (`0x5a9840`, x 97 and 489).
- Aspects past 21:9 and any server change are out of scope.

## Review Focus

1. A borderless window on a monitor whose desktop is one of the five (1,280 × 1,024, 1,600 × 1,200): Original, byte
   for byte. Test: `ScreenLayout.OriginalSizesAreOriginal` (Task 1) and `WindowPlan.BorderlessAtAnOriginalSize`
   (Task 3).
2. The window ends up another size than asked (fullscreen's closest mode, a display scale): the layout follows the
   pixel size the frame target reads each frame, never the config. Test: `WindowPlan.BorderlessIgnoresConfigSize`
   (Task 3); the log line of Task 3 names the size and the layout.
3. Two windows open at 21:9: in Anchored the world still fills the screen under them and the culling is the full
   width's (1,138); in M1, before the anchored viewport, no narrower than 260. Test:
   `ScreenLayout.WorldViewportIgnoresWindowsInAnchored` (Task 5) and `CullingWidth.TwoWindowsAt21x9` (Task 2).
4. A click on a right-anchored window must not reach the world behind it. Test:
   `GameMouse.RightWindowTakesTheClickAt16x9` (Task 6).
5. A monitor mode below 640 × 480, or an odd one like 720 × 400, is refused with the list of valid sizes. Test:
   `WindowPlan.RefusesBelowReference` (Task 3).

---

## M1: the black squares go (PR `feat/wide-screens-culling`)

### Task 1: `Render::ScreenLayout`, its ADR and the canvas on `SceneCanvas`

**Files:**
- Create: `Client/src/engine/Render/ScreenLayout.h`, `Client/src/engine/Render/ScreenLayout.cpp`
- Create: `docs/adr/0031-screen-layouts.md`; Modify: `docs/adr/README.md` (its row)
- Modify: `Client/src/engine/Render/Frame/SceneCanvas.h` (member `layout`),
  `Client/src/engine/Render/Gl/GlFrameTarget.cpp:66-86` (builds it from `m_screen()` each frame)
- Test: `Client/tests/render/test_screen_layout.cpp`

**Interfaces:**
- Produces (namespace `Client::Render`):
  - `enum class LayoutKind : std::uint8_t { Original, Anchored };`
  - `enum class Canvas : std::uint8_t { Stretch, Left, Center, Right, World, Projected };` (`World`: the 640-wide
    canvas centered on the world viewport of a world width; `Projected`: position as Stretch, size at `s`)
  - `struct CanvasTransform { Canvas canvas; Core::PixelSize screen; float scale; float offsetX; float offsetY; }`
    with `float X(float) const`, `float Y(float) const`, `float Width(float) const`, `float Height(float) const`
    (reference to pixels, y from the top) and `glm::vec2 ToReference(glm::vec2 pixel) const`. A `Stretch`
    transform is exactly `ScaleX`/`ScaleY`; `Projected` positions as Stretch and sizes by `scale`.
  - `class ScreenLayout` with `static ScreenLayout For(Core::PixelSize screen)`, `LayoutKind Kind() const`,
    `Core::PixelSize Screen() const`, `float Scale() const`,
    `CanvasTransform Transform(Canvas canvas, std::int32_t worldWidth = ReferenceWidth) const` (Original: Stretch
    for every canvas) and `std::int32_t TextWidth() const` (Original: `W`; Anchored: `lround(640 · s)`).
  - `Frame::SceneCanvas::layout` (a `ScreenLayout`, defaulted to `ScreenLayout::For(ReferenceScreen)`).

- [ ] **Step 1: Write the failing tests** in `test_screen_layout.cpp`:

```cpp
TEST(ScreenLayout, OriginalSizesAreOriginal)       // the five of Platform::OriginalResolutions
{ for (auto [w, h] : Platform::OriginalResolutions) EXPECT_EQ(ScreenLayout::For({w, h}).Kind(), LayoutKind::Original); }
TEST(ScreenLayout, BelowReferenceIsOriginal)        // {600, 400} -> Original (Task 3 refuses it before)
TEST(ScreenLayout, AnchoredAt1920x1080)             // s 2.25; Left 0, Center 240, Right 480; offsetY 0; TextWidth 1440
TEST(ScreenLayout, AnchoredAt1280x800)              // s 800/480 (1.6666666f); Center 106, Right 213; TextWidth 1067
TEST(ScreenLayout, AnchoredAt1600x1280)             // s 2.5; offsetY 40; Center 0
TEST(ScreenLayout, AnchoredFourThreeModeHasNoOffsets) // {1152, 864}: s 1.8, every offset 0
TEST(ScreenLayout, StretchIsScaleXBitForBit)        // {1024, 768}: Transform(any).X(25) == ScaleX(25, screen), bitwise
TEST(ScreenLayout, RoundTripOnTheRightCanvas)       // 1920x1080: ToReference({X(631), Y(240)}) is {631, 240} ± 1e-3
TEST(ScreenLayout, ProjectedPositionsStretchAndSizesUniform) // 1920x1080: X(320) == 960, Width(10) == 22.5
TEST(ScreenLayout, WorldCanvasCentersOnTheWorld)    // 1920x1080, world width 450: offset 239, X(225) == 745.25
```

- [ ] **Step 2: Run to verify they fail:** `ninja -C build/linux-x64-debug test_screen_layout` fails: no
  `Render/ScreenLayout.h`.
- [ ] **Step 3: Implement** `ScreenLayout.h/.cpp`. Original when the size is one of `Platform::OriginalResolutions` or
  smaller than 640 × 480 in either axis (`engine/Render` may include `engine/Platform`: layer 4 over 3). The World
  canvas's offset is `floor((pw − worldWidth · s) / 2)` with `pw` the world viewport width of Task 5's formula, kept
  private here and made public by Task 5. Every pixel value is floored. Name
  every constant (`ReferenceWidth`, `ReferenceHeight` already exist). Add `layout` to `SceneCanvas` and set it in
  `GlFrameTarget::BeginFrame`.
- [ ] **Step 4: Write ADR 0031** ("Two screen layouts: the original's stretch and anchored canvases"): context (spec
  facts 2 to 5), the decision, the five sizes as the fidelity boundary, MuMain's `UITransform` as precedent,
  consequences (every 2D site picks a canvas, Task 7's table). Add its row to `docs/adr/README.md`.
- [ ] **Step 5: Run** `ctest --test-dir build/linux-x64-debug -R test_screen_layout --output-on-failure`: PASS.
- [ ] **Step 6: Commit** `feat(render): add ScreenLayout with the original and anchored layouts`.

### Task 2: the culling width from the pass's real aspect

**Files:**
- Modify: `Client/src/game/Terrain/TerrainCulling.h` and `.cpp` (new function),
  `Client/src/game/Scenes/GameDrawStages.cpp:180-207` (`CutTheTrapezoid`),
  `Client/src/game/Scenes/LoginScene.cpp` (~620, ~1830, ~2146), `Client/src/game/Scenes/CharacterSelectScene.cpp`
  (~1494), `Client/src/game/FrontEnd/SelectionWorld.cpp` (~540)
- Test: `Client/tests/world/test_culling_width.cpp`, `Client/tests/world/test_wide_screen_coverage.cpp`

**Interfaces:**
- Consumes: `Render::ScreenLayout::Kind()` (Task 1), `Render::Pass3D::viewport` (`glm::ivec4`, GL pixels).
- Produces: `[[nodiscard]] GAME_API std::int32_t Terrain::CullingWidthOf(Render::LayoutKind kind, std::int32_t
  worldWidth, const glm::ivec4& viewport, std::int32_t referenceHeight);` and the named constants
  `GameReferenceHeight = 432` (from `GameWorldViewport.height`) and `SceneReferenceHeight = 430` (from
  `Camera::WorldViewport.height`).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(CullingWidth, OriginalKeepsTheWorldWidth)  // Original, w 450, any viewport -> 450
TEST(CullingWidth, FourThreeAnchoredRoundsBack) // Anchored, w 640, viewport {0,87,1152,777} (1152 x 864) -> 640
TEST(CullingWidth, SixteenNine)                 // Anchored, w 640, viewport {0,108,1920,972} -> 853
TEST(CullingWidth, TwentyOneNine)               // Anchored, w 640, viewport {0,0,2560,972} -> 1138
TEST(CullingWidth, TwoWindowsAt21x9)            // Anchored, w 260, viewport {0,0,1705,972} -> 758, never below 260
TEST(WideScreenCoverage, EveryGroundHitIsInsideAt16x10And16x9And21x9)
```

  The coverage test ports the spec's measurement: Lorencia's camera of `GoldenTerrainTrace` on flat ground (height
  0), for each screen pixel of the world viewport (step 8 pixels) the ground point of `Pass3D::RayThrough`, and
  `PolygonContains` of the level-0 trapezoid built with the widened width passes for every hit before the far plane.
  At 1,920 × 1,080 with the width 640 it must fail (the 7.1 % of the spec): assert that too, so the test proves its
  own reach.
- [ ] **Step 2: Run to verify they fail:** `CullingWidthOf` is undefined.
- [ ] **Step 3: Implement** `CullingWidthOf` (Original: `worldWidth`; Anchored: the max of the formula, `std::lround` on
  the double quotient). In `CutTheTrapezoid` compute the world pass's viewport once with the pass width
  (`MakePass3D(canvas.screen, {0, 0, worldWidth, GameWorldViewport.height}, camera).viewport`), then feed
  `CullingWidthOf(canvas.layout.Kind(), worldWidth, viewport, GameReferenceHeight)` where `worldWidth` goes today: the
  `widthFactor` of `SphereFrustumOf` and `TerrainRangeOf` and `PolygonOfTheFrame`'s width. `DrawTheWorld` keeps
  `passWidth` for its viewport. The login and the selection pass the widened width (with `SceneReferenceHeight`) to
  `TerrainRangeOf`, `SphereFrustumOf` and the scene `TerrainPolygonOf` overload's `screenWidth`.
- [ ] **Step 4: Run** the two tests, then the goldens: `ctest --test-dir build/linux-x64-debug -R
  "test_culling_width|test_wide_screen_coverage|golden" --output-on-failure`: PASS, goldens unchanged.
- [ ] **Step 5: Commit** `feat(terrain): widen the culling with the world pass's aspect on anchored screens`.

---

## M2: display modes (PR `feat/wide-screens-display`)

### Task 3: `[Video] DisplayMode`, `--display-mode`, `--resolution` and the window plan

**Files:**
- Create: `Client/src/engine/Platform/DisplayMode.h`, `Client/src/engine/Platform/WindowPlan.h`, `.cpp`
- Modify: `Client/src/app/App/Config.h` and `.cpp` (key and resolve step), `Client/src/app/App/CommandLine.h` and
  `.cpp` (two options and their help lines), `Client/src/app/Main/Window.cpp:33-80` (`CheckResolution`,
  `OpenWindow`), `Client/src/engine/Platform/Sdl/Window.h` and `.cpp` (`WindowOptions::mode`, the SDL calls),
  `Client/src/engine/Platform/Sdl/DisplayModes.h` and `.cpp` (desktop size)
- Test: `Client/tests/platform/test_window_plan.cpp`, `Client/tests/app/test_config.cpp`,
  `Client/tests/app/test_command_line.cpp` (new cases in the existing files)

**Interfaces:**
- Produces: `enum class Platform::DisplayMode : std::uint8_t { Windowed, Borderless, Fullscreen };`,
  `std::optional<DisplayMode> Platform::ParseDisplayMode(std::string_view)` (case-insensitive `windowed`,
  `borderless`, `fullscreen`), `struct Platform::WindowPlan { DisplayMode mode; Resolution size; };` and
  `Core::Expected<WindowPlan, std::string> Platform::WindowPlanFor(DisplayMode mode, Resolution requested,
  Resolution desktop, std::span<const Resolution> monitorModes);`. `ClientConfig::displayMode` (default Windowed),
  `CommandLine::displayMode` and `CommandLine::resolution` (`--resolution 1920x1080`, also `1920×1080`).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(WindowPlan, WindowedTakesAValidSize)          // {1920,1080} in modes -> Windowed {1920,1080}
TEST(WindowPlan, BorderlessIgnoresConfigSize)      // requested {800,600}, desktop {2560,1440} -> {2560,1440}
TEST(WindowPlan, BorderlessAtAnOriginalSize)       // desktop {1280,1024} -> {1280,1024}, and ScreenLayout Original
TEST(WindowPlan, FullscreenTakesAValidSize)        // {1920,1080} -> Fullscreen {1920,1080}
TEST(WindowPlan, RefusesBelowReference)            // {720,400} listed as a monitor mode -> error naming the valid list
TEST(WindowPlan, RefusesAnInvalidSize)             // {1000,700} -> error, as CheckResolution's today
TEST(Config, ReadsDisplayMode)                     // "DisplayMode = Borderless" -> Borderless; "x" -> error, names it
TEST(CommandLine, ReadsResolutionAndDisplayMode)   // --resolution 2560x1080 --display-mode fullscreen
TEST(CommandLine, ResolutionOverridesTheConfig)    // config 800x600 + --resolution 1920x1080 -> 1920x1080
```

- [ ] **Step 2: Run to verify they fail:** `WindowPlanFor` and the new fields are undefined.
- [ ] **Step 3: Implement** the pure parts. A size below 640 × 480 that is not one of the five is refused in every
  mode (the anchored layout needs `s ≥ 1`); the error lists `DescribeValidResolutions` filtered the same way.
- [ ] **Step 4: Implement the SDL glue** in `Platform::Sdl::Window::Create`: Windowed as today; Borderless
  `SDL_SetWindowFullscreenMode(window, nullptr)` then `SDL_SetWindowFullscreen(window, true)`; Fullscreen
  `SDL_GetClosestFullscreenDisplayMode(display, w, h, 0.0f, false, &mode)` then `SDL_SetWindowFullscreenMode` and
  `SDL_SetWindowFullscreen`; then `SDL_SyncWindow`. Check each call's bool against Context7's SDL3 docs. The frame
  target keeps reading `window.PixelSize()` each frame (`SceneRuns.cpp:121`), so the layout follows the real size.
  Log once: `"window: {mode} {w} × {h}, layout {original|anchored}, s = {s}"`.
- [ ] **Step 5: Run** the tests; syntax-check `Window.cpp` against the SDL headers (memory
  `cloud-container-sdl-headers`).
- [ ] **Step 6: Document** the key and the options in the config sample (`Config.h`'s header comment and the client
  README's `[Video]` table).
- [ ] **Step 7: Commit** `feat(platform): add borderless and fullscreen display modes and --resolution`.

---

## M3: the anchored 2D of the game (PR `feat/wide-screens-anchored-2d`)

### Task 4: draws and text through the active canvas

**Files:**
- Modify: `Client/src/engine/Render/SpriteBatch.h` and `.cpp`, `Client/src/engine/Render/OriginalQuad.h` and `.cpp`
  (`FanCorners` with a transform), `Client/src/engine/Render/OriginalSkewedQuad.*`,
  `Client/src/engine/Render/Frame/ITextDrawer.h`, `Client/src/engine/Render/Frame/TextCacheDrawer.*`
- Create: `Client/src/engine/Render/Frame/CanvasScope.h`
- Test: `Client/tests/render/test_sprite_batch_canvas.cpp`

**Interfaces:**
- Consumes: `CanvasTransform`, `ScreenLayout` (Task 1).
- Produces: `void SpriteBatch::SetCanvas(const CanvasTransform&)`, `const CanvasTransform& SpriteBatch::ActiveCanvas()
  const`; `virtual void ITextDrawer::SetCanvas(const CanvasTransform&) = 0`; `QuadCorners FanCorners(const
  OriginalQuad&, const CanvasTransform&)` (the old overload forwards with the Stretch transform);
  `class Frame::CanvasScope { CanvasScope(SceneCanvas&, Canvas, std::int32_t worldWidth = ReferenceWidth);
  ~CanvasScope(); }`, which sets both and restores the previous on exit. `SpriteBatch::Begin` resets to
  `layout.Transform(Canvas::Center)` in Anchored and to Stretch in Original.

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(SpriteBatchCanvas, OriginalLayoutIsBitForBit)     // 1024x768: corners of ScaledQuad(slot, 25, 25, 10, 10) under
                                                       // CanvasScope(Right) == FanCorners(quad, screen), bitwise
TEST(SpriteBatchCanvas, RightCanvasAt16x9)             // 1920x1080: ScaledQuad(x 630, y 0, w 10, h 10) left x 1897.5
TEST(SpriteBatchCanvas, PixelQuadsIgnoreTheCanvas)     // scaleSize and scalePosition false: unchanged
TEST(SpriteBatchCanvas, ScopeRestoresThePrevious)      // nested Right inside Left -> Left after the inner scope
TEST(TextCanvas, DrawUsesTheActiveCanvas)              // fake ITextDrawer records the transform it drew with
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.** Every scaled path of `SpriteBatch` (`Quad`, `ColorQuad`, `Image`, `RotatedQuad`,
  `SkewedQuad`) maps through the active transform; the x87 order of `FanCorners` stays for Stretch.
- [ ] **Step 4: Run** the tests and the 2D goldens (`ctest -R "sprite|golden|ui"`): PASS.
- [ ] **Step 5: Commit** `feat(render): draw the 2D through the active canvas`.

### Task 5: the world viewport to the screen's bottom

**Files:**
- Modify: `Client/src/engine/Render/ScreenLayout.*` (three functions), `Client/src/engine/Render/Pass3D.h` and `.cpp`
  (overload and the extended projection), `Client/src/game/Scenes/GameDrawStages.cpp` (`CutTheTrapezoid`,
  `DrawTheWorld`), `Client/src/game/Scenes/GameScene.*` (picking's pass)
- Test: `Client/tests/render/test_screen_layout.cpp`, `Client/tests/render/test_extended_projection.cpp`,
  `Client/tests/render/test_golden_pass_3d_trace.cpp` (unchanged), `Client/tests/world/test_wide_screen_coverage.cpp`

**Interfaces:**
- Produces: `glm::ivec4 ScreenLayout::WorldViewport(const ViewportRect& rect) const` (Original: today's scaled
  rectangle with `0x620d10`'s GL y, narrowed by the windows as today; Anchored: left 0, width `W`, top `offsetY +
  rect.y · s` floored, down to the screen's bottom, GL y 0: the windows do not narrow it);
  `std::int32_t ScreenLayout::WorldExtensionBelow(const ViewportRect& rect) const` (Original 0; Anchored `H − top −
  floor(rect.height · s)`); `glm::ivec4 ScreenLayout::PanelViewport(Canvas canvas, const ViewportRect& rect) const`
  (the rectangle through that canvas); `glm::mat4 Render::ExtendedPerspective(float fovY, float aspect, float near,
  float far, float originalHeight, float extraBelow)` (the off-center frustum of spec § 2; `extraBelow` 0 is
  `gluPerspective`); `Pass3D MakePass3D(Core::PixelSize screen, const glm::ivec4& viewport, std::int32_t
  extraBelow, const Camera3D& camera)` (the old overload forwards with 0). The culling of Task 2 gets the original
  part (`viewport` with its height minus `extraBelow`).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(ScreenLayout, WorldViewportOriginalMatchesMakePass3D)   // five sizes x w {640,450,260}: equal to today's viewport
TEST(ScreenLayout, WorldViewport16x9)                        // 1920x1080, w 640: {0,0,1920,1080}, extension 108
TEST(ScreenLayout, WorldViewportIgnoresWindowsInAnchored)    // 2560x1080, w 260: {0,0,2560,1080}, extension 108
TEST(ScreenLayout, SceneViewportUsesTheFullWidth)            // 1920x1080, {0,25,640,430}: {0,57,1920,967}, no extension
TEST(ExtendedProjection, WithoutExtensionIsGluPerspective)   // extraBelow 0: equal to glm::perspective, element-wise
TEST(ExtendedProjection, TheTopRowsKeepTheirPicture)         // a point on row 500 of 972 lands on row 500 of 1080
TEST(WideScreenCoverage, TheExtensionRowsAreInsideAt16x9And21x9) // Task 2's test over the 108 added rows: all inside
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement** and switch `CutTheTrapezoid` (the original part to Task 2's function), `DrawTheWorld` and
  the picking pass to `MakePass3D(screen, layout.WorldViewport(rect), layout.WorldExtensionBelow(rect), camera)`.
  If the coverage test finds added rows outside, widen only the near half width of the culling (name the factor and
  say why in the PR), never the far.
- [ ] **Step 4: Run** the tests and `test_golden_pass_3d_trace`, `test_golden_terrain_trace`: PASS.
- [ ] **Step 5: Commit** `feat(scenes): draw the world to the screen's bottom on anchored screens`.

### Task 6: the mouse reads each piece through its canvas

**Files:**
- Modify: `Client/src/game/Ui/GameCursor.h` and `.cpp`, the 13 callers of `MouseInReferenceUnits`
  (`grep -rn "MouseInReferenceUnits(" Client/src`), `Client/src/game/Ui/GameHudContext.h` (both mouse fields)
- Test: `Client/tests/ui/test_game_mouse.cpp`

**Interfaces:**
- Consumes: `CanvasTransform::ToReference` (Task 1), `ScreenLayout::WorldViewport` (Task 5).
- Produces: `Ui::Point MouseInReferenceUnits(const Input::InputState&, const Render::ScreenLayout&, Render::Canvas,
  std::int32_t worldWidth = Render::ReferenceWidth)` (Original: today's integer `ReferenceFromPixelsX/Y`) and
  `bool MouseOverTheWorld(const Input::InputState&, const Render::ScreenLayout&, std::int32_t worldWidth)` (inside the
  world viewport's pixels and over none of the 2D that covers it: the windows right of the world width's edge on the
  right canvas, and the bar's 48 rows, and its dragons when drawn, on the center canvas).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(GameMouse, OriginalIsTheIntegerDivision)        // 1024x768, pixel (513, 385) -> (320, 240) on every canvas
TEST(GameMouse, RightCanvasAt16x9)                   // 1920x1080, pixel (1900, 540) on Right -> (631, 240)
TEST(GameMouse, RightWindowTakesTheClickAt16x9)      // w 450, pixel (1600, 540): MouseOverTheWorld false
TEST(GameMouse, WorldStillClickableLeftOfTheWindow)  // w 450, pixel (1400, 540): MouseOverTheWorld true
TEST(GameMouse, WorldBesideTheBarIsClickable)        // 1920x1080, pixel (100, 1050): MouseOverTheWorld true
TEST(GameMouse, TheBarTakesTheClick)                 // 1920x1080, pixel (960, 1050): MouseOverTheWorld false
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement**; each caller passes the canvas its piece is drawn on (Task 7's table), and the world's
  click and picking gate on `MouseOverTheWorld`.
- [ ] **Step 4: Run** the tests and `ctest -R "ui|hud|scenes"`: PASS.
- [ ] **Step 5: Commit** `feat(ui): read the mouse through each piece's canvas`.

### Task 7: the canvas table, its check and the anchoring of the game's 2D

**Files:**
- Create: `Client/tools/architecture/canvas-sites.tsv`, `Client/tools/architecture/check_canvas_sites.py`,
  `Client/tools/architecture/test_check_canvas_sites.py`
- Modify: `.github/workflows/ci.yml` (run the check beside `check_named_values.py`), every game draw site the table
  lists (HUD, windows, chat, notices, tooltips, world-projected labels)
- Test: the Python test, and `Client/tests/scenes/test_game_2d_canvases.cpp`

**Interfaces:**
- Consumes: `Frame::CanvasScope` (Task 4), the mouse function (Task 6).
- Produces: the table, one row per function that draws 2D: `file`, `function`, `canvas` (`left`, `center`, `right`,
  `world`, `stretch`, `projected`), `address` (the original's), `note`.

- [ ] **Step 1: Write the failing Python test:** a scratch tree with a function that calls `sprites.Quad(` and no row
  fails with `UNLISTED file::function`; a row whose function is gone fails with `STALE`; a listed one passes. Find
  functions with `check_function_size.py`'s splitter; the draw calls are `sprites.` / `.text.` / `canvas.` calls of
  `Quad`, `ColorQuad`, `Image`, `RotatedQuad`, `SkewedQuad`, `Draw`, `DrawBoxed`, `DrawColumns`,
  `DrawClippedAtLeft`, `DrawColumnsAtPixels`, and `ScaledQuad(`.
- [ ] **Step 2: Implement the check** and run it on `Client/src/game`: it lists every unlisted site.
- [ ] **Step 3: Fill the table** by the spec's rule (§ The design 3): right for the windows over the world and what
  `0x5bb8d0` places on its right edge; center for dialogs, notices and the bottom bar (Step 5b); world for
  what `0x5bb8d0` centers in the world (guild scores, event timers); left for the chat and the messages; stretch for
  full-screen fills; projected for names, balloons, damage numbers and the cursor. An ambiguous site: draw it at 16:9 and 21:9 and
  decide; note why in the row.
- [ ] **Step 4: Write the C++ test** `test_game_2d_canvases.cpp`: with the game scene's fakes at 1,920 × 1,080, the
  inventory's first quad starts at `x ≥ 480`, the chat's at `x < 240`; the bar's three quads (`0xe6`, `0xe7`, `0xe8`)
  span `[240, 1680]`, the orbs sit at `240 + 97 · 2.25` and `240 + 489 · 2.25`, no `0xe9` quad is drawn, and the
  potion slot Q reads the mouse on the center canvas. At 1,152 × 864 (4:3, Anchored) the two `0xe9` quads are drawn;
  with `BarDragons = hidden` at 1,024 × 768 they are not, and with `auto` the same frame's sprite vertices equal
  today's, bitwise (one quad per texture, as `0x5a9290`).
- [ ] **Step 5: Apply** a `CanvasScope` per row, in the function the row names; pass the same canvas to Task 6's mouse
  call in the same piece. A 3D model drawn inside a 2D piece (the items in the windows) takes its viewport from
  `PanelViewport(canvas, rect)`.
- [ ] **Step 5b: The bar and its dragons** (`Client/src/game/Hud/GameHud.cpp` `DrawTheBottomBar`, `App/Config.h`
  and `.cpp`, `Client/src/game/FrontEnd/OptionsWindow.cpp`, `Client/src/game/Hud/OptionsSettings.{h,cpp}`): the bar's
  row in the table is `center`, and so is every piece drawn on it. `enum class BarDragons : std::uint8_t { Auto,
  Shown, Hidden };` read from `[Video] BarDragons = auto | shown | hidden` (default `auto`), and `bool
  Hud::BarDragonsShown(const Render::ScreenLayout&, BarDragons)`: `Auto` is true in Original and in Anchored when
  `Transform(Canvas::Center).offsetX == 0`. `DrawTheBottomBar` skips the two `0xe9` quads when it is false. The
  Options window gets one row under the `60 FPS (experimental)` checkbox that cycles the three values and saves them;
  its label needs no `Text.bmd` line, as that checkbox's (`OptionsWindowTest.TheDragonsRowCyclesAndSaves`).
- [ ] **Step 6: Run** `python3 -I Client/tools/architecture/check_canvas_sites.py --src Client/src --table
  Client/tools/architecture/canvas-sites.tsv` (0 findings), the Python test and `ctest -R "scenes|hud|ui|golden"`.
- [ ] **Step 7: Commit** per area if the diff is large (HUD, windows, world-projected), one PR.

### Task 8: text by the 4:3 width at that scale

**Files:**
- Modify: `Client/src/engine/Render/Text/FontSet.h` and `.cpp`, `Client/src/engine/Render/Frame/TextCacheDrawer.*`
  (`FollowScreenWidth` becomes `FollowScreenLayout`), `GlFrameTarget.cpp:69`, the six `FontStepFor(screen.width)`
  callers (`ChatBubbleDraw.cpp:422`, `ShopSigns.cpp:310`, `PersonalShopWindow.cpp:557`, `GameMoveWindow.cpp:103`,
  `GameDialogDrawing.cpp:1720`, `GameInventoryHud.cpp:1220`)
- Test: `Client/tests/render/test_font_set.cpp`

**Interfaces:**
- Produces: `int Text::AnchoredFontStep(int textWidth)` (≤ 1,024: `FontStepFor`; above: `lround(14 · textWidth /
  1024.0)`, 1,024 × 768's letters inside the windows, his choice 21:19Z), `int Text::AnchoredFontHeight(FontKind, int
  textWidth)` (Normal and Bold `step − 1`, BigBold `2 (step − 1)`, OtherFace12 `12` up to 1,024 then
  `lround(12 · textWidth / 1024.0)`, Credits the largest of 800, 1,024, 1,280 not above `textWidth` (10 below 800),
  past 1,280 `lround(24 · textWidth / 1280.0)`),
  `int Text::FontStepFor(const Render::ScreenLayout&)` and `int Text::FontHeightFor(FontKind, const
  Render::ScreenLayout&)` (Original: today's functions on `W`; Anchored: the two above on `TextWidth()`).

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST(FontSet, AnchoredStepUpTo1024IsTheOriginals) // 640 12, 800 13, 1024 14
TEST(FontSet, AnchoredStepGrowsPast1024)          // 1100 15, 1280 18, 1440 20, 1920 26, 2560 35
TEST(FontSet, AnchoredHeights)                    // 1440: Normal 19, BigBold 38, OtherFace12 17, Credits 27
TEST(FontSet, AnchoredCreditsBelow1280)           // 1100 18, 900 14, 700 10
TEST(FontSet, OriginalLayoutUsesTheRealWidth)     // layout {1600,1200}: FontStepFor(layout) == FontStepFor(1600)
```

- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement** and switch the six callers and the text cache to the layout overloads;
  `grep -rn "screen.width\|Screen().width" Client/src/game` and route every other reader of the real width
  (`0x448580`, `0x448fa0`, `0x5b0550`, `0x4b9b80`) through `TextWidth()`, listing them in the PR. The /move window and
  the item help already lay out with `Render::DesignWidthFor` and `Render::AtPixelSizeOf` (the fix for widths past
  the four, Q-C1842), and so does the ammo count (Q-C1843): in Anchored they take `TextWidth()` with the pixel-size
  width capped at 1,024, since past it the letters grow with `s` from 1,024's and the window keeps 1,024's reference
  size.
- [ ] **Step 4: Run** `ctest -R "font|text|golden"`: PASS.
- [ ] **Step 5: Commit** `feat(text): size text by the 4:3 width of the anchored scale`.

### M3 as built

ADR 0031 holds the design M3 ended with; where it differs from the tasks above:

- **Canvases are virtual screens.** Each canvas is the original's 2D on an area of `{lround(640 s), lround(480 s)}`
  pixels at whole-pixel offsets, and `SpriteBatch::Screen()` is that area while the canvas is active, so
  `OriginalQuad`, `TextLayout` and the text cache keep their screen overloads (no `CanvasTransform` parameter) and
  the vertices move by `CanvasTransform::GlShift()`. `Projected` is Stretch exactly, not "sizes at `s`": the boxes
  measured around names need one ratio on both axes. There is no `World` canvas (M1): what centers on the world takes
  Center. An end of the 2D inside a frame (`SceneCanvas::flushSprites`, which the first UI item, a portrait or a
  preview calls) empties the batch with `SpriteBatch::Restart` and keeps the canvas: `Begin` there put Stretch back, and
  every UI item after the first drew stretched over the whole screen.
- **The mouse** is read per piece with `Ui::OnCanvas` (logic) and `Ui::HudCanvasScope` (draws); at the original's
  sizes both leave the context as it came. No `MouseOverTheWorld`: the original's own `mouseOnUi` tests, read on each
  piece's canvas, already leave the world the mouse beside the bar and left of a window, and the world's ray reads
  the pixel (`MousePixelOverTheWorld`). Its tests are in `test_game_cursor.cpp`, `test_game_ui.cpp` and
  `test_game_inventory_step.cpp`.
- **The 2D canvas tests** live in `test_game_hud.cpp` (its fixture already draws the HUD): the bar whole and centered,
  the dragons at 4:3, `BarDragons` forcing them, and `BarDragonsShown`. The table has a `caller` canvas for helpers
  that draw on whichever canvas their caller set.
- **The bar dragons' row** is in the game's Options dialog (0x93, `GameDialogSteps.cpp` and `GameDialogDrawing.cpp`),
  where the 60 FPS row is, not in the front end's `OptionsWindow`; nothing in the client writes the config, so the row
  lasts the session, as the 60 FPS one.
- **The switch screen** (`ScreenLayout::SwitchScreen`) caps the width the /move window, the item help and the arrows'
  count switch on at 1,024, on the canvas's area: at 1,920 × 1,080 they lay out as at 1,024 × 768 and grow with their
  letters. The siege's battle panel (x 489) moved to the right canvas with its step, and the /move window to the left
  canvas, at the screen's left edge as in the original, with its step.
- **The Slide.bmd banner** goes over the bar on the center canvas, as wide as it: its band takes the canvas's 640 units
  (the original's W units would run to the screen's right edge) and its step measures the spaces and the speed on that
  canvas, so the text comes in at the bar's right edge.

---

## M4: the anchored front end (PR `feat/wide-screens-front-end`)

### Task 9: login, selection, creation, loading and credits

**Files:**
- Modify: `Client/src/game/Scenes/LoginScene.cpp`, `CharacterSelectScene.cpp`, `LoadingScene.cpp`,
  `Client/src/game/FrontEnd/CreatePreview.cpp:302` (`PreviewViewport`), `Client/src/engine/Render/UiImage.*` (the
  800 × 600 design on a canvas), the credits scene, `canvas-sites.tsv` (their rows)
- Test: `Client/tests/scenes/test_front_end_canvases.cpp`, `Client/tests/render/test_ui_image.cpp`

**Interfaces:**
- Consumes: Tasks 1 to 8.
- Produces: `UiImage` placement through `CanvasTransform` (the 800 × 600 design maps into the canvas's 640 × 480
  block: `x · 640 / 800` reference units, then the canvas).

- [ ] **Step 1: Write the failing tests:** at 1,920 × 1,080 the login 2D and the selection buttons sit on the center
  canvas (first quad `x ≥ 240`); the create preview's viewport is `PanelViewport(Center, rect)`; the loading screen's
  image spans `[240, 1680]` with black beside it; their 3D passes use `WorldViewport({0, 25, 640, 430})`; at the five
  sizes every vertex equals today's, bitwise.
- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement** with `CanvasScope` and the table rows (Task 7's check must stay at 0).
- [ ] **Step 4: Run** `ctest -R "login|selection|loading|credits|create|golden"` and the canvas check: PASS.
- [ ] **Step 5: Commit** `feat(front-end): anchor the login, selection, loading and credits`.

### M4 as built

ADR 0031's sixth decision holds the design; where it differs from Task 9:

- **No `UiImage` change.** The 800 × 600 screens lay out on the batch's screen, which is the canvas's area under
  `CanvasScope`, so the loading screens, the world loading and the credits only draw under Center.
- **A fifth canvas, Scene,** for the 2D that lies behind or over a front-end pass (the backgrounds and the login's
  sands): the screen's width over Center's rows, matching `SceneViewport`, so the picture behind the 3D has no gap
  beside it.
- **The windows' mouse.** The new UI reads it on the canvas (`NewUi::Step` with a canvas puts it in each turn) and
  clamps it to the area, so the full-screen windows (Esc, options, notices, credits, create) keep it anywhere; their
  darkening goes through `Ui::DarkenTheWholeScreen` over the whole screen. Nothing at the edge of a canvas is
  clickable (the bars start 22 and 30 pixels in).
- **Tests** live with each scene's fixture instead of a new file: `test_login_scene_session.cpp`,
  `test_character_select_scene.cpp`, `test_loading_scene.cpp`, `test_world_loading_scene.cpp`, plus `test_widget.cpp`,
  `test_new_ui.cpp` and `test_screen_layout.cpp`.

### Task 10: docs and the visual check

**Files:**
- Modify: `docs/learning/PROGRESS.md` (the wave line), the client README (display modes, sizes, what is anchored),
  the spec's status line.
- [ ] **Step 1:** Update the three docs.
- [ ] **Step 2:** Put in the PR body the command lines for Emanuel's monitor: `--display-mode borderless`,
  `--resolution 2560x1080 --display-mode fullscreen` and `--resolution 1024x768` (the original's look).
- [ ] **Step 3: Commit** `docs: wide screens in the client README`.
