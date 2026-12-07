# Free camera: turn, tilt and zoom around the hero, and what the server must send

- **Status:** design for Emanuel's review. Code starts after his OK, on top of the wide screens work (plan
  [`2026-12-04-wide-screens.md`](../plans/2026-12-04-wide-screens.md), merged on main at `96c58c5`).
- **Plan:** [`2026-12-07-free-camera.md`](../plans/2026-12-07-free-camera.md).
- **Demo:** three videos in the project files, not in the repo (`videos-camara-libre/`): the free camera with today's
  GameServer next to one that sends the square of § 5, a close-up around the hero, and the sky and the fog in Lorencia
  and Devias.
  Their rig (local hooks, a scripted camera, the sky as a post-process) is there too.

## The ask

Emanuel, 2026-12-07 14:52Z: "podriamos unlockear la camara, como hacen openmu, y otros servidores entiendo que esto se
hace desde el cliente, pero tambien se tiene que tocar el servidor? busca en internet y fijate como lo hace mu main y
lugares afines". After the research, his choice on a card (15:24Z): a spec for the client and a patch for the
GameServer. Then (15:59Z): "la idea de la camara libre tambien es que sea que se pueda acercar bastante al personaje
[...] que pueda ver al personaje de cerca". And (16:27Z): "de que si se enfoque el cielo darle efectos lindos, que no
quede tan opaco [...] que se pueda ver un cielo que vaya en sintonia con el mapa, pero no se si esto es agregar assets
nuevos". On the sky demo (18:02Z): "si me gusta este estilo". On this spec (18:42Z): "si se podria activar en
opciones, y por medio de un shortcut estaria bien, y un patch del gameserver no se, por ahora diria que falta su contra
parte del servidor, pero la idea es que vamos a terminar haciendo un servidor nuevo, pero dejaria anotado que requeris
cosas del servidor para esto, si,, el c2 por ahora dejalo asi". So: a key turns the mode on and off besides the
Options row; the lab GameServer is not patched, and what the server must send is written down as a requirement for
the new server (§ 5); the sky step stays as it is.

Earlier decisions that still hold:

- 2026-12-04 16:15Z (memory `sixty-fps-own-behavior`): fidelity binds the original mode only; a new feature takes its
  behavior from how other clients do it.
- 2026-12-04 19:23Z, wide screens: "a futuro en todo caso ajustamos el servidor para que mande mas datos". This is
  that server change.
- 2026-12-07 07:41Z: a before/after demo comes first, then the PRs.

**Intent.** A player who turns it on can look around the hero (turn all the way, tilt, zoom out a little and in a
lot) the way MuMain's orbital camera does, with the ground, the objects and the monsters filling what the camera
sees. With it off, the original's camera, byte for byte.

## What happens today

Addresses from the research repo's ASM (`client-research/mainexe-vmxp-c32bbd5f/decompiled`) and the GameServer's
(`gameserver/ghidra/out/all`, `gameserver/disasm/gs_oep.asm`).

1. **The camera.** `0x635ae0` (MuRet `Camera::StepGameCamera`): yaw −45 (`0x7d36870`, written by scene 5's first
   step), pitch −48.5, fov 35, the camera D behind the followed point and D − 150 above its base height (the hero's z,
   1,201 on attribute 0x40 cells, 255 on map 30, 300 while the camera tour runs). D eases to `1000 + 100 · level`
   (`0x6361d0`); the far plane is 2,000 to 3,200 by level. Its view line crosses the followed point 34.7 below the base
   height at D 1,000. Map 5 rocks it, map 6 with "webzen" has its own fixed camera, the login and the selection their
   own.
2. **No input moves it.** No mouse button or the wheel reaches the camera (02 § El WndProc). The middle button's three
   flags are read by nobody; releasing it releases the right one (Q-C154), which MuRet's right-button latch
   (`LatchTheRightButton` in `Scenes/GameSceneUi.cpp`) does not reproduce. The wheel (`0x7d366d8`, notches) is kept
   until a reader takes it: the chat log and the lists while the mouse is over them (`0x479960` and its neighbors),
   the Esc menu's volume (`0x625782`), `0x6529e0`, `0x497950`. A notch over the world waits there for the next reader.
   `0x632dd0` would step the camera level with Ctrl and the wheel, but nothing calls it.
3. **The culling is the original camera's shape.** The trapezoid of `0x5fb570` (2,400 ahead at level 0, half widths
   1,190 and 540, turned 45° on every map but 0x37 and map 6 with "webzen", where it follows −yaw) feeds the terrain
   cells and blocks, the objects and their sectors, the birds and fish and the characters (`0x508f00`, the previous
   draw's trapezoid). The block range and the sphere frustum of `0x5fbb00` come from the real modelview
   (`Terrain::TerrainRangeOf`, `SphereFrustumOf`). Picking (`Render::Pass3D::RayThrough`), billboards and the names over
   heads already use the real matrices. The 3D sound reads only the listener's position, no orientation
   (`Audio::Playback::SetListener`). No fog outside map 30.
4. **The server sends only the original camera's view.** The lab GameServer 1.02 builds one trapezoid for every
   object (`0x470a30`: 2,400 ahead, half widths 1,190 and 550, target 0.53 at `.rdata 0x50d7d0`, near 0.19 at
   `0x50d7d4`, turned 45°; `0x470c00` stores its corners in cells at `gObj+0x30c` and `+0x31c`) and `0x470d70` tells
   whether a cell is in an observer's view: inside ±15 cells on each axis **and** inside the trapezoid, about 11 cells
   ahead and 8 behind, 324 cells in all. The callers `0x4710d0` and `0x4717e0` fill the viewports (75 objects for a
   player, 20 for a monster).
5. **No sky.** No 1.02 map draws a sky: past the terrain the camera sees the clear color, and the original camera
   never looks at the horizon. The Data has sky textures nobody loads, in `Logo/`: `sky0` and `sky5` (dusk with red
   clouds), `sky2` (night), `sky3` (teal), `sky4` (an orange glow), `cloud` and `bkcloud`, used by `logo01.bmd` and
   `Logo04.bmd`, which 1.02 never opens (its login loads `Logo03` and `Logo05`, 06 § La escena del login).
   `Object3/sky.jpg` is a stone wall; Icarus's cloud floor (`Object11/cloud.bmd`) is in use. The model renderer has a
   linear fog (`Render::ModelFog`: color, start, end on the eye distance), which only Castle Siege's objects turn on
   (`0x42b0a0`).
6. **Measured** (flat ground, the camera orbiting the hero as § 2 of the design does, every screen point's ground hit
   tested against the server's view in cells; `cliente/camara-libre/orbit.py` in the project files). Share of the
   world viewport where nothing from the server can appear:

   | Camera | Today, 4:3 | Today, 16:9 | ±18 square, 16:9 |
   | --- | --- | --- | --- |
   | original | 0 % | 5.4 % | 0 % |
   | turned 90° | 5.5 % | 9.6 % | 0 % |
   | turned 180° | 10.6 % | 18.3 % | 0 % |
   | D 1,400, worst yaw | 26 % | 37 % | 1.0 % |
   | D 1,400, tilt 35°, worst yaw | 31 % | 41 % | 4.5 % |
   | D 1,400, tilt 30°, worst yaw | 35 % | 47 % | 9.4 % |
   | D 2,000, worst yaw | 55 % | 66 % | 9.6 % |
   | tilt 35° to 75°, D 300 to 1,000, any yaw | | | 0 % |
   | close and low: tilt 25°, D 300 to 500, worst yaw | | | 2 to 4 % |

   The demo video shows the same with Lorencia's ground marked red where today's server sends nothing.

## What other projects do

| Project | Camera | Server |
| --- | --- | --- |
| [MuMain](https://github.com/sven-n/MuMain) (OpenMU's client) | `Camera/`: the default camera with an 8-rung zoom (`Data/Camera/PlayerZoom.json`, 1,000 to 1,700) and an orbital camera on F9: middle drag turns and tilts (pitch ±80), wheel zooms (radius 600 to 3,000), F10 locks the zoom, F11 resets. Culling from a hull of the real frustum; fog from far to 1.25 · far | OpenMU sends a square, `InfoRange` 12 by default (`GameConfiguration`), configurable; its code notes raising it for wide screens and zoomed-out cameras |
| 1.04d camera mod (`L-G-g` / OpenMU `client-mods/camera3d`) | wheel 500 to 2,000, middle drag turns and tilts (−25 to +30 around the original), the terrain culling follows the real yaw, the culling area × 1.8 | none: the server's range is the limit |
| IGCN (Season 16+) | "3D Camera" | a paid server plugin, on or off per map |
| Webzen 1.02 | none (§ What happens today) | the trapezoid |

## Goals

1. A **free camera** mode, off by default, chosen in the config, on the command line and in the Options window, like
   the 60 FPS mode, and switched on and off in the game with one key (F9). Off, nothing changes.
2. In the game scene with the mode on: the middle button dragged turns the camera around the hero (any yaw) and tilts
   it; the wheel over the world zooms from **D 300** (close to the hero, his ask) to **D 1,400**; one key goes back to
   the original view.
3. Whatever the camera shows, the client draws: ground, objects, characters, birds and fish, with no black squares at
   any yaw, tilt or zoom inside the limits, at every aspect the wide screens work supports.
4. The server's part is written down (§ 5): with a server that sends the square it asks for, monsters, players and
   floor items can appear on all the ground the camera shows, except at most 4.5 % of a 16:9 screen, in its top
   corners, at the lowest tilts (35° at D 1,400; 25° close to the hero). With today's lab GameServer the camera works
   and shows the empty areas measured in § What happens today, 6.
5. Close to the hero, the hero stays in the middle of the screen: the point the camera turns around rises from below
   the feet to the chest.
6. Second step: the camera can look up past the horizon, and there the player sees a sky in tune with each map and a
   fog that hides where the ground and the server's reach end, made from the Data's own `sky0` tinted per map, with no
   new assets (the style of the demo, his yes on 18:02Z).

## Non-goals and anti-goals

- Not here: the free camera in the login, the character selection and the camera tour (their cameras are scripted);
  views of the horizon in the first step (the second adds them, with the sky and the fog); new painted skies (a later
  choice if he wants one per map); a per-map switch (IGCN has one; offered as a follow-up); patching the lab
  GameServer or its castle siege twin `GSCS` (his call, 18:42Z: the server's part goes to the new server); saving the
  view between sessions; fading the walls and trees between the camera and a close hero (a follow-up if close views
  inside towns need it).
- A failure even if it runs: any changed byte with the mode off; a wheel turn that scrolls a list and also zooms; a
  click that lands somewhere other than what the cursor shows after a turn; black ground inside the limits.

## Constraints

- Fidelity binds the mode off. With it on, the camera is a new feature (memory `sixty-fps-own-behavior`).
- The wide screens work (`ScreenLayout`, the culling width, the world pass extended under the bar) lands first; the free
  camera's culling takes the world pass as that work leaves it.
- The GameServer is not MuRet's: it is the lab's packed `gameserver.exe` on a Windows Server 2003 VM, and it stays
  unpatched. A new server is planned; § 5 is what it must do for this camera.
- English, few comments, no magic numbers in touched code; lint before each push; milestone PRs.

## Approaches

### The culling with the free camera

1. **Turn and scale the original trapezoid** (the −yaw path of map 0x37 already exists). Cheap, but the trapezoid only
   fits the original tilt: from above the view is almost a square around the hero, and lower the top of the screen
   reaches past 2,400. Black squares come back.
2. **The real frustum's footprint (chosen)**, as MuMain does: the world viewport's four corner rays meet the ground
   plane, which gives a convex quad. It has the trapezoid's shape (four corners in cells, far ones first), so
   `PolygonContains` and every consumer take it unchanged, and it follows any yaw, tilt, zoom and aspect, including the
   wide screens' rows under the bar.
3. **No polygon, only the block range.** Draws everything in the frustum's bounding box: more draws, and objects pop at
   the box's square edges.

### The controls

1. **Middle drag and the wheel (chosen)**, as MuMain's orbital camera and the 1.04d mod: the original never uses the
   middle button, and the wheel only when the mouse is over a list or the volume.
2. Right drag: the right button is the skill button.
3. Keys to turn: Q, W, E and R are the potions, and most letters are read (02 § El teclado y el mouse en el paso y en
   el frame).

### The sky

1. **A sky dome from the Data's `sky0`, tinted per map, and the renderer's fog in the sky's horizon color (chosen,
   the demo).** No new files; one texture gives a dusk in Lorencia and a cold overcast in Devias. The dome is a mesh
   in the model batch, so it needs no new GL program and its tests run without GL; a full-screen quad with a shader
   that casts each pixel's ray (the demo's math, exact per pixel) is the fallback if the dome's rings show.
2. Painted skies per map: the best look, but new art for every map. Kept for later.
3. Fog only, a flat color above the horizon: cheap, but the "opaco" look he wants to leave.

### The server's part

The lab GameServer sends only what the original camera sees (§ What happens today, 4).

1. **A requirement for the new server (chosen, his call 18:42Z):** § 5 says what the server must send and why, with
   the numbers; the client works without it and shows the empty areas.
2. A launcher that patches the running lab GameServer (researched: the bytes are in § 5 for reference). Not now:
   `gameserver.exe` is ASPack-packed, so the patch has to go into memory after the unpacking stub runs, and the server
   is going to be replaced.
3. A proxy `mumsg.dll` that patches from `DllMain`: more moving parts for the same bytes.

## The design

### 1. The mode

`Camera::CameraMode { Original, Free }`, `[Camera] Mode = original | free` (default `original`), `--camera MODE`, and
a row in the GAME Options window (dialog `0x93`) below the wide screens' `BarDragons` row, like the 60 FPS row. The
row switches at once (nothing to rebuild) and goes back to the original view. **F9** switches the same mode in the
game scene (MuMain's key for its orbital camera; the original reads no F7 to F12), and the row shows it. Turning it
on, by either, starts from the defaults, which are the original view, so the picture does not jump. With `Original`
the code path is today's: `StepGameCamera` and the trapezoid.

### 2. The orbit

`Camera::FreeView { yaw, tilt, distance, targetDistance }`, kept for the session, the same across map changes. The
defaults are the original view: yaw offset 0 (the camera's −45), tilt 41.5°, D 1,000. From it and the frame's
`GameCameraInput`:

- **Pivot:** the followed point's x and y (`FollowedPointOf`) at the original's base height minus 34.7 (where the
  original's view line crosses it at D 1,000). Closer than D 1,000 it rises linearly to the chest, 140 above the base
  height at D 300.
- **Position:** the pivot plus `r · (cos tilt · back, sin tilt)`, with `r = D / cos 41.5°` and `back` the yaw's
  backward direction; angles `(tilt − 90 + shake, 0, yaw)`. Map 5's rocking and the effects' zoom offset (`0x7d3689c`)
  apply on top, as in the original.
- **At its defaults the free camera is the original's camera** of that frame (a test pins it).
- **Limits:** D from 300 to 1,400; tilt up to 75°, and down to 35°, or to 25° close to the hero (25° at D ≤ 500,
  linear up to 35° at D 1,000). The camera stays at least 50 above the terrain under it.
- **Far plane:** the depth along the view axis where the top corner rays meet the ground, times 1.1, from 1,500 to
  4,000 (within the limits it peaks at about 3,620, at tilt 35° and D 1,400), times the pass's 1.4 as today.
- **Where the original's camera is special** it stays: while the camera tour runs, on map 6 with "webzen", in the
  login and the selection. On map 30 and on attribute 0x40 cells the base height is the original's.

### 3. The controls (mode Free, game scene)

- **Middle button dragged:** horizontal pixels turn (0.25° per pixel at 640 reference width, the drag measured in
  reference units so it feels the same at every size), vertical ones tilt. The drag starts only over the world (not
  over a window or the bar). If a fidelity fix ever ports Q-C154, it applies in Original only: in Free the middle
  button is the camera's and must not drop a held skill.
- **Wheel:** with the mouse over the world (not over a window, a list or the bar), each notch moves the target D by
  100 and D eases to it at the original's smoothing rate (`0x6361d0`), per drawn frame at both paces. The camera
  clears the notches it takes (`GameUiState::wheel`), as the other readers do, so a notch over the world no longer
  waits for the chat log.
- **F11:** back to the defaults (MuMain's reset key; the original reads no F7 to F12). **F9** turns the mode off and
  on (§ 1); in Original it is the only key the free camera reads.
- The view is drawn per frame from the input of that frame, so turning is smooth at 60 FPS too.

### 4. What follows the camera

- **The footprint.** `Terrain::FootprintOf(view, projection, viewport, groundHeight)`: the four corner rays of the
  world pass (with the wide screens' extension) meet the plane at the pivot's base height; the quad, in cells, is
  grown by one 4-cell block on each side for slopes, and replaces `PolygonOfTheFrame` in `CutTheTrapezoid`. Every
  consumer that reads the frame's polygon (terrain, objects and sectors, birds and fish, characters on the next step)
  gets it. The polygon state's effective level stays 0.
- **The range and the frustum** keep `TerrainRangeOf` and `SphereFrustumOf` with the real modelview and the far plane
  above.
- **Picking** casts through the real pass already; the terrain picking must search the footprint's cells, not the
  trapezoid's (checked in the plan).
- **Sound** is by distance only: nothing to change.

### 5. What the server must send (a requirement for the new server)

Not built here: the lab GameServer stays as it is, and the new server takes this as a requirement.

- **The view is a square around each player, not the original camera's trapezoid.** ±18 cells (1,369 cells, 4.2
  times today's 324) leaves 0 % of a 16:9 screen without server objects at the original tilt up to D 1,000 for any
  yaw and 1 % at D 1,400 (§ What happens today, 6); 4.5 % at the lowest tilt. ±20 would leave 2.4 % at D 1,400 and
  35°.
- **Enough slots.** With Lorencia's `MonsterSetBase` a ±18 square holds up to 77 objects in one spot (a 1.02 player's
  viewport has 75), and up to 84 at ±20; Chaos Castle passes 75 already today. The new server should size its
  viewport for the square.
- **Traffic:** more objects per viewport means more traffic per player.
- **Monsters** keep their own view; what a player sees depends on the player's square only.
- **The sky's fog** starts at about 2,000, just past ±18 cells, so what the server does not send is already in the
  haze (§ 6).
- OpenMU already does it: it sends a square (`InfoRange`, 12 by default; 18 with the free camera).

For reference, if the lab GameServer is ever patched (SHA-256 `b2a4521b…a7d5e`, unpacked image; `0x470d70` tests a
cell against an observer's ±15 box and trapezoid):

| VA | Original | Patched | Why |
| --- | --- | --- | --- |
| `0x470d96`, `0x470da8`, `0x470dba`, `0x470dcc` | `0f` | `12` | the box's four `sub`/`add reg, 0xf` imm8: ±15 becomes ±18 |
| `0x470dd9` | `c7 45` | `eb 7a` | `jmp 0x470e55`: skip the trapezoid loop, return 1 |

The executable is ASPack-packed: these bytes exist only in memory, after the unpacking stub runs (81 bytes from
`0x470d8a` through `0x470dda` identify the build). The callers `0x4710d0` and `0x4717e0` fill both players' (75) and
monsters' (20) viewports; whether a monster picks its target from its viewport alone was not read.

### 6. The sky and the fog (second step)

- **Only with the free camera.** With the mode off nothing is drawn or fogged differently; Castle Siege keeps its own
  fog.
- **Looking up.** The orbit's tilt floor drops to 12°, and dragging further down keeps the camera where it is and
  raises the view, up to 10° above the horizontal (the demo's last pose: tilt 12°, view raised 10°, D 650). The camera
  stays at least 50 above the ground.
- **The sky dome**, first in the world pass, before the terrain: a dome of triangles around the camera's eye, inside
  the far plane, sent through the model batch with no fog, no depth write and no alpha test, so the terrain and
  everything after it draw over it. Two layers: the gradient from the horizon to the zenith in the vertices' colors
  (rings dense enough that the interpolation follows the demo's curve), then `Logo/sky0` on a band from the horizon to
  46° in alpha blend, its three mirrored repeats written into the band's texture coordinates, faded in from 0.5° to
  14° and out from 30° to 46° in the vertices' alpha, drifting slowly as the band turns. The texture is tinted for
  the map on the CPU when the map loads (tint, desaturation and lift per texel) into a slot of MuRet's own after the
  original's table. Below the horizon a skirt fades from the horizon color to a slightly darker one, so the map's
  edge melts into it.
- **The fog**, through `ModelFog` on every pass of the world (terrain, objects, characters, effects), in the sky's
  horizon color, from about 2,000 (where the ±18 square ends: the monsters the server does not send are already in the
  haze) to about 6,500. When the view reaches the horizon the far plane grows to the fog's end × 1.2.
- **A style per map** (`SkyStyle`: zenith and horizon colors, the texture's tint, desaturation and lift, the fog's start
  and end), in one table: open maps get a sky; closed ones (Dungeon, Lost Tower, Atlans, Kalima, the event maps' halls)
  get a dark fog and no sky; Icarus keeps its cloud floor under a sky. Lorencia and Devias take the demo's values; the
  rest are chosen on renders of every map that he reviews.

## Testing

- **Mode off:** the goldens stay green; `GameCamera` with `CameraMode::Original` is `StepGameCamera`.
- **The orbit:** the defaults give the original camera (position and angles within 1e-3) on a normal cell, an 0x40
  cell and map 30; the limits clamp; the pivot climbs as D falls below 1,000; F11 restores the defaults.
- **Coverage:** for yaws every 15°, tilts 25° to 75° and D 300 to 1,400 at 4:3, 16:9 and 21:9 on flat ground, every
  world pixel's ground hit (step 8) is inside the footprint (`PolygonContains`), and the far plane holds every hit.
- **Input:** a middle drag turns, a drag that starts on a window does not, a wheel notch over the chat log scrolls it
  and leaves D, a notch over the world zooms and leaves the chat log, F11 resets, F9 switches the mode both ways and
  the Options row follows, holding the right button through a middle drag keeps it held.
- **The sky:** the dome's mesh (its vertices' colors at the horizon and the zenith, the band's alpha at 0.5°, 14°, 30°
  and 46°, centered on the eye and inside the far plane), its draw state (no depth write, no fog, first in the pass),
  the tinted texture's texels, each map's style kind, no dome and no fog in Original (goldens), the fog on every range
  after the dome in Free.

## Milestones

| PR | What | Why in this order |
| --- | --- | --- |
| C1 | the free camera: mode, config, command line, Options row, F9, orbit, controls, footprint, far plane, ADR | usable alone with OpenMU or as a look around the hero, with today's empty areas on the lab server |
| C2 | the sky and the fog: looking up, the sky dome, the fog, the styles per map | after C1, on its camera |

The server's part (§ 5) is not a milestone here: it goes to the new server.

## Left to the builder

Type and function names, the drag's degrees per pixel, the easing of D, the exact block margin of the footprint on
the steepest maps (checked with renders of Devias, Lost Tower and Tarkan), and every map's sky colors after his
review.
