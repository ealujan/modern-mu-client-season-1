# 0031. Two screen layouts: the original's stretch and anchored canvases

**Status** · Accepted on 2026-12-07 with the first milestone of the [wide screens plan](../superpowers/plans/2026-12-04-wide-screens.md).
Emanuel chose the anchors on 2026-11-25 (over a centered 4:3 block and over the original's stretch), the culling that
keeps the same world without black squares on 2026-12-04 19:23Z, and the bottom bar whole and centered at 20:16Z
([spec](../superpowers/specs/2026-12-04-wide-screens-design.md)).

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

1. **Two layouts, picked by the drawing area's pixel size alone** (`Render::ScreenLayout::For`). **Original** at the
   original's five sizes (`Platform::OriginalResolutions`), and below 640 × 480: today's code path, byte for byte.
   **Anchored** at any other size: one scale `s = min(W / 640, H / 480)` and three canvases of 640 × 480 reference
   units at it, on the left, center and right edges, vertically centered. A piece keeps its reference coordinates and
   picks its canvas (`Render::Canvas`); the mouse reads it back through the same transform. A Stretch canvas keeps the
   original's mapping for what covers the screen, and Projected places what comes from the world as Stretch and sizes
   it at `s`. What the original centers on `0x5bb8d0`'s world width takes Center: with the windows on Right, the middle
   of that width on Center is the middle of the world the windows leave free, so no canvas of its own is needed.
2. **The culling widens with the real aspect in Anchored** (`Terrain::CullingWidthOf`): the width the world pass's 432
   reference rows have at its viewport's aspect, never less than `0x5bb8d0`'s, goes where that width goes today (the
   trapezoid, the block range and the planes). At 4:3 it rounds back to the world width; at 16:9 it is 853 and at 21:9
   1,138. The original's zoom levels widen with it, since each level scales by the same width.
3. **The same world.** Nothing here draws more than the original's view in depth; the side strips show the ground and
   the client's own objects, and monsters there only once the server sends them (spec § The server).

## Consequences

- **Gained:** no black squares from 5:4 to 21:9, with the original's camera; one place says how the 2D lies on the
  window, so every later step (display modes, the anchored 2D, the front end) reads it.
- **Lost:** every 2D draw site needs a canvas (the plan's Task 7 lists them in a table a check keeps complete), and a
  size that is not one of the five is a new feature, not the original.
- **Pinned by:** `ScreenLayout.OriginalSizesAreOriginal`, `ScreenLayout.StretchIsScaleXBitForBit`,
  `CullingWidth.OriginalKeepsTheWorldWidth`, `WideScreenCoverage.TheOriginalSizesHaveNoBlackSquares` and
  `WideScreenCoverage.EveryGroundHitIsInsideAt16x10And16x9And21x9`; the goldens stay green at the five sizes.
