# Interface ceiling: the bar at 2×, the windows and letters at 2.25×, as MuMain

- **Status:** draft for Emanuel's approval (2026-12-11). He chose MuMain's rule at 22:19Z ("bueno, entonces hagamos
  como mumain") after seeing MuMain's own client next to ours. Plan:
  [2026-12-11-interface-ceiling.md](../plans/2026-12-11-interface-ceiling.md). Calls he did not make are marked
  "(Claude's call)"; a builder check read it against the code, and what it settled is marked "(builder's call)".
- **Part of:** step 3 of the resolution plan he approved on 2026-12-10 21:44Z (the Claude Doc
  [Cómo manejan la resolución MuMain y otros juegos](https://claude.ai/artifact/GhCFeQ7rTcP8Dsof8EfhQ7)): 1 the
  1920 × 1080 cap (PR #31), 2 render scale (merged, #43 to #50), **3 a ceiling on the interface's scale with a player
  preference of 75 to 150 %**, 4 optional integer interface scale, 5 the system's display scale, 6 live changes from
  Options, 7 lifting the cap.
- **Measured on:** `main` at `a6b2a31`; MuMain (`sven-n/MuMain`) release v1.51.0, its own client run against OpenMU
  at 1920 × 1080 and 2560 × 1440 (pictures `modernizacion/resolucion/35-mumain-*.png` in the project files).

## Why

Today every 2D canvas grows with the screen without limit: `s = min(W / 640, H / 480)` gives 2.25 at 1080p, 3 at
1440p and 4.5 at 4K, so on a big screen the bar and the windows take the same share of it as at 640 × 480 and the world
gets no more room. MuMain stops the interface at a fixed size and lets the player grow or shrink it. Emanuel wants the
interface not to look too small; MuMain's own client showed that at 1080p its windows are exactly ours and only its
bar is smaller, and that the 150 % preference brings the size back on a bigger screen.

## What MuMain does

Read from `src/source/UI/Scaling/UITransform.cpp` and seen in its client. MuMain has no license file: this design takes
its behavior, not its code.

- Each part has its own ceiling: the bar (HUD) 2×, the center panels 2×, the docked windows (inventory, character,
  shops, on the right) 2.25×, the letters 2.25×. A part's scale is `min(fit, ceiling × preference)`, where
  `fit = min(W / 640, H / 480)` (MuMain also clamps it at 1 from below and multiplies the ceiling by the system's
  display scale: step 5 here).
- `[UI] UIScalePercent`, 75 to 150 %, default 100, also a "UI Scale" row of its Options window.
- The bar sits on the screen's bottom edge and the docked windows right above it, on the right edge, whatever the
  screen's height. At 1080p a strip of world about 10 pixels tall shows between the windows and the bar.
- Measured on its client: at 1920 × 1080 the bar is 1,280 pixels wide (2×) and the inventory 427 (2.25×); at
  2560 × 1440 the same pixel sizes; at 2560 × 1440 and 150 % the bar is 1,920 (3×) and the windows 3×.

## What changes here

Three scales replace the one `s` (Claude's names):

| Scale | Value | Used by |
| --- | --- | --- |
| fit | `min(W / 640, H / 480)`, today's `s` | the Scene canvas's rows (front-end 3D), nothing else changes size with it |
| windows | `min(fit, 2.25 × p)` | the Left, Center and Right canvases, and the letters (`TextWidth`, so the front end's window growth too) |
| hud | `min(fit, 2 × p)` | a new canvas, **Hud**: the game's bar and everything the game draws on Center today |

`p` is the player's preference, 75 to 150 %, 100 by default. Where a scale equals fit, its canvases lie as today.

1. **A Hud canvas for the game** (Claude's call). Everything the game scene draws or steps on Center today moves to
   `Render::Canvas::Hud`, 640 × 480 reference units at the hud scale, centered across: the interface pass's stages
   (bar, event time, old windows, duel request, dialogs, overlays, set label, dialog item), the steps that read the
   mouse there, the panels' dialog, the hover, the tooltips' and the chat's center parts, and the bar dragons' test.
   The original's centering on `0x5bb8d0`'s free world goes with them. The front end (`LoginScene`,
   `CharacterSelectScene`, `LoadingScene`, `WorldLoadingScene`) keeps Center: its windows have no bar to sit on and
   already follow their own growth rule (ADR 0031 decision 7). MuMain's bar and center panels share the 2× ceiling,
   so one canvas carries both. Left keeps the chat log, the messages, the event countdown and the /move window.
2. **Capped canvases sit on the bottom edge** (MuMain's placement). A canvas is capped when its ceiling times `p` is
   below fit, comparing those two numbers (at equality it is not: builder's call). A capped Hud, Left or Right canvas
   lies on the screen's bottom (`offsetY = H − area.height`): the bar on the bottom edge, the docked windows and the
   chat lines above it. Center stays vertically centered: the front end's windows are centered on the screen. Uncapped
   canvases keep today's vertical centering, so a 5:4 screen at 2× keeps its bands.
3. **The world reaches the screen's top.** `WorldViewport` and `WorldExtensionBelow` read their rows through Hud; when
   Hud is capped and on the bottom, the world pass still starts at the screen's top row (the prototype's black band is
   what happens otherwise). At 16:9 the world pass already covers the whole screen today and still does; the camera's
   projection and the mouse ray keep reading the pass's own viewport. Only a tall capped screen (1600 × 1280) changes:
   its world now starts at the top instead of under a band. `SceneViewport` keeps the fit rows, so the login's and the
   selection's 3D fill what they fill today.
4. **Per-canvas areas.** `CanvasArea` and `SwitchScreen` take the canvas (`PanelViewport` already does): the old
   windows, the guild notice, the friend and letter windows, the /move window, the item help and the arrows' count
   read the area of the canvas they are drawn on.
5. **One letter scale, as MuMain** (Claude's call). The letters follow the windows scale everywhere, the bar's and the
   center windows' too, so at 1080p their text is 12.5 % larger next to them than today. Boxes measured from their
   text follow it; a fixed box that overflows shows in the pictures and is fixed in the same PR. Letters per canvas
   would need two font sets in one frame.
6. **The preference** (Claude's call on the names): `[Video] InterfaceScale` in `config.ini`, 75 to 150, and
   `--interface-scale`; out of range is a configuration error, as `RenderScale`. The window's log line gives the three
   scales. It applies at start; the Options row and the live change are step 6.
7. **One value for every layout** (Claude's call). The preference is held once by the engine's Render module, 100
   until `app/` sets it from the configuration, which is read before the window is made (later Options sets it too),
   and `ScreenLayout::For(screen)` reads it, so every layout drawn or hit-tested in a frame agrees. It is read and
   written on the main thread, where frames are laid out; a test that changes it restores it. The other way, carrying it with the drawing area through every caller (about 35), risks a caller
   that misses it and lays out at another scale than the mouse reads.
8. **ADR 0031** gets decision 10: the three scales and their ceilings; decision 1's "picked by the drawing area's size
   alone" becomes "by the drawing area's size and the interface scale".

## What it looks like

- **1920 × 1080, 100 %:** the bar 1,280 pixels wide (today 1,440), the center windows and dialogs 11 % smaller and
  60 pixels lower (their canvas is 960 rows on the bottom instead of 1,080), the inventory and character windows and
  the letters as today. A strip of world 12 pixels tall between the windows and the bar, as in MuMain.
- **1920 × 1080, 115 % or more:** exactly today's interface.
- **2560 × 1440 and up:** the 1080p sizes, on the bottom; 150 % gives 3× bar and windows at 1440p. Today PR #31 caps
  the window at 1080p, so this shows once step 7 lifts the cap.
- **Below 1080p** (fit under 2): nothing changes at 100 %; 75 % shrinks the interface.

## Goals, non-goals

- Goals: MuMain's ceilings and preference, the game's interface on the bottom edge, the world at the screen's top, no
  change at 115 % on 1080p, the front end unchanged at 100 % up to 1080p.
- Non-goals: the Options row and changing it while playing (step 6), the system's display scale (step 5), integer
  scales (step 4), capping the front end's 3D, the RmlUi port (it draws through the same canvases when it lands).
- Anti-goals: a piece drawn at one scale and hit-tested at another; the world cut at the top; text that overflows
  its box.

## Known effects to check in the pictures

- Pieces the original lines up between Center and Right (the free world's middle when windows are open) meet at
  different scales: off by up to 11 % of their distance at 1080p.
- The center dialogs lie lower than the screen's middle when Hud is capped (60 pixels at 1080p, 240 at 1440p).
- The prototype clipped "Crear 0/0" to "ear 0/0" in the character window at 1440p with every canvas at 2×: some path
  reads the screen instead of its canvas. Point 4 is where it is found.

## Testing

- `test_screen_layout`: the three scales at 1280 × 720, 1920 × 1080, 2560 × 1440 and 3840 × 2160 and at 75, 100, 115
  and 150 %; bottom placement of capped Hud, Left and Right; Center centered; uncapped 5:4 unchanged; the world
  viewport from the top when capped; the scene viewport unchanged; per-canvas `SwitchScreen` and `CanvasArea`; the
  mouse round trip on Hud.
- Config and command line: the key, the flag, the range errors.
- The suites that draw the game at 1080p (HUD, move window, item help, characterization), with their pictures
  compared before and after, and captures at 1080p and 1440p at 75, 100 and 150 % for Emanuel.
