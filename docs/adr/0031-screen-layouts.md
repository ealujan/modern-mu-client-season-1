# 0031. Two screen layouts: the original's stretch and anchored canvases

**Status** · Accepted on 2026-12-07 with the first milestone of the [wide screens plan](../superpowers/plans/2026-12-04-wide-screens.md).
Emanuel chose the anchors on 2026-11-25 (over a centered 4:3 block and over the original's stretch), the culling that
keeps the same world without black squares on 2026-12-04 19:23Z, and the bottom bar whole and centered at 20:16Z
([spec](../superpowers/specs/2026-12-04-wide-screens-design.md)).

**Amended by** [ADR 0032](0032-no-original-mode.md) (2026-12-08): the Original layout is removed; every size is
anchored. Decision 10 (2026-12-11, Emanuel: "bueno, entonces hagamos como mumain") caps the scales as MuMain
([spec](../superpowers/specs/2026-12-11-interface-ceiling-design.md)). Decision 11 (2026-12-12) changes the screen
while the game runs.

## Context

`main.exe` lays its 2D out on a 640 × 480 reference screen and stretches each axis to the window (`0x620d50`,
`0x620d80`). Its 3D builds `gluPerspective` with the real viewport's width over height (`0x620db0`), so a wider window
shows more world at the sides, but the trapezoid that culls the terrain, the objects, the birds, the fish and the
characters (`0x5fb570`) and the planes of `0x5fbb00` are sized by the world width of `0x5bb8d0` (640, 450, 260), which
never looks at the real aspect. At 4:3 the screen lies inside the trapezoid; at 16:9 its top corners do not (7.1 % of
the screen at 1,920 × 1,080), and those are the black squares. Some code switches on the real width (`0x448580`,
`0x448fa0`, `0x5b0550`, `0x4b9b80`), and the text's letter step stops growing at 1,280.

MuMain lays its panels out with one uniform scale per layout (`UITransform`) and builds its culling from the real
frustum. bernatvadell/muonline draws its UI on a virtual 1,280 × 720 screen.

## Decision

1. **Two layouts, picked by the drawing area's pixel size and the interface scale** (`Render::ScreenLayout::For`,
   decision 10). **Original** at the
   original's five sizes (`Platform::OriginalResolutions`), and below 640 × 480: today's code path, byte for byte.
   **Anchored** at any other size: one scale `s = min(W / 640, H / 480)` and three canvases of 640 × 480 reference
   units at it, on the left, center and right edges, vertically centered. Each canvas is the original's 2D on a screen
   of its own, the area `{lround(640 s), lround(480 s)}` (never past the screen), moved by whole pixels: 0,
   `(W − area) / 2` or `W − area` across and `(H − area) / 2` down (`Render::CanvasTransform`). The batch reports that
   area as its screen while a canvas is active, so the code that measures the screen (`RatioX`, the text's pixel boxes,
   the pixel quads) runs unchanged and lands on the area; the vertices move by the offsets at the end. A piece keeps its
   reference coordinates and picks its canvas (`Render::Canvas`, `Render::CanvasScope`, `Ui::HudCanvasScope`); its
   step reads the mouse through the same canvas (`Ui::OnCanvas`), so a window's own hit tests (`mouseOnUi`) hold on the
   pixels it covers, and beside the bar the world keeps the mouse. A Stretch canvas keeps the original's mapping for
   what covers the screen, and Projected, for what comes from the world, is Stretch exactly: the projection gives
   screen pixels and the boxes measured around a name need the same ratio on both axes. What the original centers on
   `0x5bb8d0`'s world width takes Center: with the windows on Right, the middle of that width on Center is the middle
   of the world the windows leave free, so no canvas of its own is needed. The world is drawn to the screen's bottom
   and its mouse ray reads the pixel itself.
2. **The culling widens with the real aspect in Anchored** (`Terrain::CullingWidthOf`): the width the world pass's 432
   reference rows have at its viewport's aspect, never less than `0x5bb8d0`'s, goes where that width goes today (the
   trapezoid, the block range and the planes). At 4:3 it rounds back to the world width; at 16:9 it is 853 and at 21:9
   1,138. The original's zoom levels widen with it, since each level scales by the same width. The login and the
   character selection widen the same way, with their pass's 430 rows (`Terrain::WidthFactorOf` gives 0x5fbb00's
   argument): what a wide screen shows past the 4:3 sides draws and takes its light, and their model effects use
   the wider planes. The login's block range already reaches the map's edges and its camera, so there only the trapezoid
   and the planes change.
3. **The same world.** Nothing here draws more than the original's view in depth; the side strips show the ground and
   the client's own objects, and monsters there only once the server sends them (spec § The server).
4. **Letters as at 1,024 × 768 on the canvas** (his choice of 2026-12-04 21:19Z): up to an area 1,024 wide the step
   is the original's for that width, past it `lround(14 · width / 1024)` (`Text::AnchoredFontStep`), and the code that
   switches on the real width (the /move window, the item help, the arrows' count) reads `ScreenLayout::SwitchScreen`,
   the area with its width capped at 1,024: a window laid out for 1,024 grows with its letters.
5. **The bar's dragons** (`[Video] BarDragons`, 20:18Z card): `auto` draws the two Menu04 dragons only while the bar
   fills the width (Original, or Anchored with the center canvas at the left edge); `shown` and `hidden` force them,
   and a row of the game's Options under the 60 FPS one cycles the three for the session.
6. **The front end on the center canvas.** The login and selection windows, the loading screens' 800 × 600 design and
   the credits lie on Center: the new UI lays its windows out on the canvas's area and reads the mouse from its corner,
   clamped to it (`Ui::MouseInPixels` with a canvas, `NewUi::Step` with a canvas, `NewUiTurn::canvas`), so a
   full-screen window keeps the mouse wherever it is, as in the original. The full-screen windows' darkening covers the
   whole screen (their documents' `canvas="stretch"` shade). The scenes' 3D pass takes the screen's width over the 4:3 rows
   (`ScreenLayout::SceneViewport`), and the backgrounds behind it and the login's sands over it take a fifth canvas,
   Scene, of the same rows and the screen's width; the create preview's pass goes through Center
   (`ScreenLayout::PanelViewport`). The messages go on Left and the notices on Center, as in the game; the login's
   version text on Left; the balloons over the selection characters and the cursor stay Projected.
7. **The front end's windows grow with their letters** (2026-12-10, after Emanuel's report that the login and the
   selection break at 1,920 × 1,080): the new UI draws them in the canvas's pixels, so past an area 1,024 wide their
   letters grew (point 4) inside boxes that did not. As MuMain's `SceneWindowScale`, the login's and the selection's
   windows and the balloons over the characters lie on a grown canvas (`ScreenLayout::Grown`): the canvas's area
   divided by `g = max(1, area width / 1024)`, the same ratio the letters grow by, and drawn magnified by `g`
   (`CanvasTransform::magnification`). At 1,920 × 1,080 the center canvas is a 1,024 × 768 screen drawn × 1.40625; up
   to an area 1,024 wide nothing changes. The mouse reads the area's pixel under it (`Ui::MouseInPixels`), and the text
   drawer rasterizes at the drawn size and measures back in the area's pixels, so the letters stay as sharp as on the
   plain canvas.
8. **The front end's windows on the scene canvas** (2026-12-11, Emanuel: Menu and Credit "como en el original,
   llevados a los bordes"). Point 6's Center kept the login's bar and the selection's buttons inside the 4:3 middle,
   while the original anchors them to the screen's edges. The login's and the selection's windows now lie on Scene,
   grown as in point 7 (`Grown(Canvas::Scene)`: at 1,920 × 1,080 a 1,365 × 768 screen drawn × 1.40625): the bars
   reach the edges, the windows that center themselves stay in the middle, and the create preview goes through Scene.
   The credits stay on the grown Center, since their illustration scales by each side of their screen: the login
   steps them with that canvas in their turn (`NewUiTurn::canvas`) and draws them in its scope. Up to 4:3 Scene and
   Center are the same canvas, so nothing changes there.
9. **MuRet finishes the front end's sides** (2026-12-11, Emanuel chose retouching the sides over zooming in or 4:3
   bands, and approved each round on 1,920 × 1,080 captures). At 16:9 the login and the selection show what the
   original's designers never finished past the 4:3 sides: the left rock's cut base, hidden ground right of the lake,
   the background's black lower half right of the temple. `Terrain/FrontEndSides` finishes them with the maps' own
   models and tiles, as code tables: the original's `Data` stays as it is. `AddedObjectsOf` adds objects after the
   .obj's (on the login two slabs that finish the rock, grass and far crags; on the selection trees and grass), and
   `OpenTheLoginShore` shows the login's hidden cells right of the 4:3 edge as water and a shore that rises to the
   grass, with the light of the visible cells to their left. A 4:3 screen sees none of it. Those objects are scenery
   (`WorldObject::addedByMuRet`): their draw takes a rand() of its own and the map's step cases skip them, so the
   CRT's sequence and the sounds stay the original's.

10. **The interface stops growing at MuMain's ceilings** (2026-12-11, after Emanuel saw MuMain's own client next to
    ours at 1,920 × 1,080 and 2,560 × 1,440). Point 1's `s` becomes three scales: the fit `min(W / 640, H / 480)`,
    which only the Scene canvas's rows keep; the windows' `min(fit, 2.25 p)` for Left, Center, Right and the letters
    (`TextWidth`, so point 7's growth too); and the Hud's `min(fit, 2 p)` for a sixth canvas, **Hud**, which carries
    everything the game draws on Center (the bar, the center windows and dialogs, the overlays): MuMain's bar and center
    panels share its 2× ceiling. `p` is the player's interface scale, 75 to 150 %, 100 by default
    (`Render::InterfaceScalePercent`). A canvas whose ceiling times `p` is below the fit is capped, and a capped Hud,
    Left or Right lies on the screen's bottom (the bar on the bottom edge, the docked windows and the chat above it);
    Center stays centered for the front end, and uncapped canvases keep point 1's centering. `CanvasArea` and
    `SwitchScreen` take the canvas a piece is drawn on. The world pass reads its rows through Hud and, when Hud is
    capped, starts at the screen's top: at 1,920 × 1,080 its picture is 984 rows with 96 under it (point 2's culling
    width 843). At 1,920 × 1,080 and 100 % the bar is 1,280 pixels wide and the center windows 60 pixels lower, the
    docked windows and the letters stay as before, and at 115 % everything is as before; 2,560 × 1,440 shows the
    1080p sizes on the bottom. One letter scale, as MuMain: on Hud the letters are 12.5 % larger next to the boxes than
    at 2.25×, the proportion the original itself has at 800 × 600. What the original pins to the screen's top edge over
    the world stays there, as MuMain draws it from the window's top: the hovered monster's name, the duel and the war or
    Battle Soccer scores on **HudTop**, the status icons, the old message area and the chat log outside its window on
    **LeftTop**, and the arrows' column (the count, the helper, the durability warnings) and the raven's label on
    **RightTop**, each its canvas with the top row on the screen's top row once that canvas lies on the bottom. What
    lies in the middle (the map's banner, Crywolf's boards, the castle switches' holders) moves with its canvas, as the
    center windows do.

11. **The screen changes while the game runs; a resolution or mode change asks 15 s to keep** (2026-12-12, Emanuel:
    "¿es necesario reiniciar? ¿No se podría hacer que se apliquen en el momento?", and "Solo al tocar Aceptar" on the
    panel's card; [spec](../superpowers/specs/2026-12-12-options-accept-and-live-screen-design.md)). The options'
    resolution, display mode and interface size apply on Aceptar in the login, the selection and the game, as MuMain's
    do. app/ plans the new window with the start's rules (`App::ChangeTheScreen` through `Platform::WindowPlanFor`:
    the valid sizes, the 1,920 × 1,080 cap, borderless at the desktop's size) and `Platform::Sdl::Window::ChangeScreen`
    takes it, giving the old screen back when SDL refuses a step; the interface size is `Render::InterfaceScalePercent`.
    Every cache keyed by the screen follows the pair (size, interface percent) from the next frame, so a live change
    draws what a start at that screen draws. A new resolution or display mode that changes the window's size or mode
    asks «¿Mantener esta resolución?» for 15 s of the game's time: Mantener or Enter keep it and save its width, height
    and display mode together, whichever row changed, so the next start opens the screen kept; Volver, Esc, the time
    running out, the scene going or the game closing go back, and the config keeps the screen before. One the window
    takes as it was (borderless at another size still covers the desktop) asks nothing and is saved at once. A screen
    the window refuses changes nothing, asks nothing and is not saved, and the log says why. The resolution row shows
    the size chosen in windowed and borderless; in fullscreen, which takes the display's closest mode (it may be
    larger), it shows the mode the window got, at a fresh start as after a change. The interface size never asks. Only
    sounds or music turned on in a game that started without them still wait for a restart. What the server sees does
    not change.

## Consequences

- **Gained:** no black squares from 5:4 to 21:9, with the original's camera; one place says how the 2D lies on the
  window, so every later step (display modes, the anchored 2D, the front end) reads it.
- **Lost:** every 2D draw site needs a canvas: `Client/tools/architecture/canvas-sites.tsv` lists each function of
  the game that draws 2D with its canvas, and `check_canvas_sites.py` fails CI on a function it does not list. A size
  that is not one of the five is a new feature, not the original.
- **Pinned by:** `ScreenLayout.OriginalSizesAreOriginal`, `ScreenLayout.StretchIsScaleXBitForBit`,
  `ScreenLayout.TheThreeCanvasesShareOneArea`, `SpriteBatchCanvas.OriginalLayoutIsBitForBit`,
  `CullingWidth.OriginalKeepsTheWorldWidth`, `CullingWidth.TheWidthFactorIsOneAt640`,
  `LoginSceneModelsTest.AWideScreenWidensTheTrapezoid`,
  `CharacterSelectSceneTest.AWideScreenWidensTheTrapezoidAndTheRange`,
  the `FrontEndSides.*` tests, `MapSweep` on map 54,
  `WideScreenCoverage.TheOriginalSizesHaveNoBlackSquares`,
  `WideScreenCoverage.EveryGroundHitIsInsideAt16x10And16x9And21x9`, `GameHudTest.OnAWideScreenTheBarIsWholeAndCentered`,
  `GameCursorTest.OnAWideScreenEachCanvasReadsItsArea`, the `FontSetTest.Anchored*` tests and the front end's
  `LoginSceneSessionTest.AWideScreenTakesTheBarToTheEdges`,
  `LoginSceneSessionTest.OnAWideScreenTheCreditsStayInTheMiddle`,
  `CharacterSelectSceneTest.AWideScreenAnchorsTheBarAndThePreview` and the loading screens' `AWideScreen*` tests; the
  grown canvas by `ScreenLayout.WindowsGrowWithTheLettersPast1024`, `ScreenLayout.AGrownCanvasLaysOutAt1024x768`,
  `SpriteBatchCanvas.AGrownCanvasMagnifiesItsPixels`, `WidgetTest.OnAGrownCanvasTheMouseIsAPixelOfItsArea` and
  `TextCacheDrawerTest.OnAGrownCanvasTheLettersKeepTheirPixels`; the goldens stay green at the five sizes. The ceilings
  by `ScreenLayout.At1080pTheHudStopsAtTwiceOnTheBottom`, `ScreenLayout.At1440pTheCappedCanvasesLieOnTheBottom`,
  `ScreenLayout.UnderACappedHudTheWorldStartsAtTheTop`, `ScreenLayout.BelowTheCeilingsNothingMoves`,
  `InterfaceScale.*`, `BarDragonsTest.PastTheHudCeilingTheBarNoLongerFillsTheWidth` and
  `FontSetTest.PastTheCeilingTheLettersStayAt1080p`; the top edge by the `ScreenLayout.*TopPiecesStayOnTheScreensTop`
  tests, `ScreenLayout.OffTheBottomATopVariantIsItsCanvas` and the pieces' `*StaysOnTheScreensTop` tests. The live
  screen by `ScreenChangeTest.*`, `WindowTest.ChangesToAnotherWindowedSize`,
  `WindowTest.AFullscreenSizeTheDisplayLacksLeavesTheWindow`, the `ClientSettingsTest` screen and interface size tests,
  `ScreenThroughThePanel.*`, `OptionsPanelTest.ARefusedScreen*`, `OptionsPanelTest.AScreenTheWindowAlreadyHad*`,
  `OptionsPanelTest.TheScreenChangeHoldsItsSizeAndItsMode`, `KeepScreenTest.*` and the scenes' `*KeepsTheNewScreen`,
  `*GoesBack*` and `GameWithThePanel.LeavingTheGameWhileItAsksSendsTheWindowBack` tests.
