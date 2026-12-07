# Interactive map: a minimap and a full map you can click to walk

- **Status:** design for Emanuel's review. Docs only: no code starts before his yes.
- **Plan:** [`2026-12-07-interactive-map.md`](../plans/2026-12-07-interactive-map.md).
- **Mode:** a piece of the modern interface (the HD interface design, route C): it exists only with
  `[Video] Interface = modern`, behind its own setting there (`Map`, off by default, experimental). With `original`,
  or with `Map` off, the client is today's, byte for byte.
- **When:** with the modernization of the interface (Emanuel, 2026-12-07 18:44Z): the HD interface plan's M10, after
  `modern` is offered (its M9). The engine parts (bake, field, planner) can go earlier, alone, only if he asks.

## The ask

Emanuel, 2026-12-07 16:12Z: "arma un plan para incorporar un mapa porque una de las versiones que le falta a esta es
un mapa custom, que sea lo mas interactivo posible, lo ideal seria que sea lo suficientemente inteligente como para
que se pueda achicar, maximizar, se pueda marcar en el mapa y el personaje vaya, etc., y si tenemos que tocar el
servidor para esto, entonces hagamoslo, tratemos de usar tecnicas interesantes, buenas practicas y lo que usa la
industria para esta clase de cosas".

Earlier decisions that still hold:

- 2026-12-04 16:15Z (memory `sixty-fps-own-behavior`): fidelity binds the original mode only; a new feature takes its
  behavior from how other clients and the industry do it, and a server limit is written down, not a reason to hold
  the feature back.
- 2026-11-25 and 2026-12-04 (ADR 0031, PRs #715 to #719, merged 2026-12-07): on wide screens every 2D piece lies on
  an anchored canvas; at the original's five sizes the 2D is the original's.
- Two sibling designs are being written the same day: a modern HD interface (it picks the UI library) and a free
  camera (rotate, zoom, tilt). This design names where it meets each.
- 2026-12-07 18:42Z (Emanuel, in the free camera's thread): MuRet will end up with a new server of its own, so the lab
  GameServer is not patched; what a feature needs from the server is written down as a requirement for that server.
- 2026-12-07 18:44Z (Emanuel, here): "esto del mapa interactivo lo agregaria para cuando queramos modernizar el hub".
  The map comes with the modern interface: its frame and controls are documents of that interface, and it is built
  on that interface's host.

**Intent.** Know where you are, see where things are, and get there with one click: a map that is part of playing,
not a picture to look at.

## What happens today

**The original 1.02 has no general map.** What it has (research 06):

- The `/move` window (key M, `0x448580`/`0x448fa0`): a list of warps from `movereq.bmd`; the server decides
  (`client-move-command`).
- The Castle Siege battle panel (`0x40f850`, textures of `World31\Map1/2.jpg`, toggled by Tab on map 30): a small
  minimap fed by the siege packets `B6` and `BB`. It is the only minimap in `main.exe`.
- F1 cycles two help texts. There is no Tab map: Webzen added it in Season 5 Part 3 (2010).

**Walking** (research 06 § Caminar, `Movement/GameMovement.cpp`, `engine/Pathfinding`):

- A click picks a terrain cell; `PathFinding2` (`0x4eac00`, our `Pathfinding::PathFinder`) runs an A* limited to 500
  expansions (then 50 toward the closest cell) and returns at most 15 cells; `SendMove` (`0x56acd0`) puts at most 14
  of them on the wire, the start and 13 steps. A click farther than that budget reaches walks toward it and stops
  short, or fails behind a concave wall.
- The original already walks without a click in one case: the D window's follow (`0x59b94b`, `FollowTheChosen`)
  re-paths toward a character on every step. That slot of `MoveHero` is where an automatic walk belongs.
- The hero walks 3 cells per second, 3.75 running (`0x508940`).
- The terrain's `.att` grid (65,536 WORDs, `Pathfinding::TerrainWalls`) carries the walls (`0x04`), the holes
  (`0x08`), the safe zone (`0x01`) and, live, the cells characters occupy (`0x02`).

**What the lab GameServer does with a walk** (research repo, `gameserver/ghidra/out/all`, read 2026-12-07; static
reading, nothing run):

- The walk handler `0x424470` drops a walk sent under 100 ms after the last one, or while the character is
  regenerating or teleporting. It does **not** read the map's attributes for the path, does **not** compare the
  packet's start cell with its own, and has no speed check or hack counter. It takes the start cell as the
  character's position, checks only that the path's end is within 14 cells per axis of the previous accepted end
  (`0x461800`), and answers with an echo that carries the end cell (the client sees it as `D3`).
- It then advances the character one cell about every 600 ms (`0x459e80`, timer of 300 ms, thresholds 400 and 520),
  slower than the client's 3 cells per second: the server trails inside each path and is put back on the client's cell
  by the next walk. That is what happens today whenever a player clicks again while walking.
- So a long route sent as consecutive ordinary walks is accepted as it is: **walking far needs no server change**.
- The party list (`C1 03 42`, handler `0x41f870`) answers with each member's **map, X and Y** at any distance, but
  only when asked (the original asks on opening the party window) and through a 300 ms gate (`0x4140c0`) it shares
  with item moves, shops, trade and chat. The every-second party packet `44` carries life only.
- Nothing else is sent about what lies outside the view: no NPC list, no positions of other players or monsters.
- `gameserver.exe` is packed and extended by a protected `mydll.dll`: an opcode neither knows disconnects the
  client, so a new packet is not something this lab can add cheaply. It is not patched either (above): what the map
  would want from a server goes to the new server's list (§ 9).

## What other projects do

Full notes with file and line references: `analisis/2026-12-07-mapa-interactivo/` in the project files (three
reports: MU clients, the lab server, industry practice).

| Who | Minimap | Full map | Picture | Click to walk | Server change |
| --- | --- | --- | --- | --- | --- |
| Webzen S5.3 to S6 = MuMain | no | Tab overlay, fixed 45 degrees, one zoom | drawn art, 20 maps | no | none |
| Webzen S8+ | new shape | Tab, `+ -` size, `[ ]` opacity | drawn art | not verified | packets `E7 01..03` (party every second, map objects) |
| L-G-g/OpenMU `tabmap` (S6 mod) | no | whole zone, turns with the camera | game's art | **yes**: own A* over the grid, 10-cell segments through the stock path and walk; right click stops | none |
| MuEmu kayito 0.97k | corner, 7 zooms | yes | **generated** from the wall grid at map load | no | none |
| muthanlong S6 mod | draggable | yes | custom art | repeats the stock path every 2 s | a flag that turns the server's checks off (unsafe) |
| xulek/muonline (MonoGame) | no | Tab, wheel zoom | generated from walls and heights | no | none |

- **MuMain** walks far only by repeating the stock 15-cell path until arrival (`Automation::WalkTo`); it sticks
  behind concave obstacles. OpenMU's server-side `BotNavigator` plans a whole route and walks it in short hops.
- **Industry.** Path of Exile pre-renders its minimap and overlays a separate walkability layer with its own opacity;
  Diablo draws the automap from the walkable cells. Tibia's open client (OTClient) and Old School RuneScape walk on a
  map click: OTClient plans the whole route, sends it in protocol-sized pieces, re-plans on arrival and stops on any
  manual step. Ragnarok's `/navi`, WoW and FFXIV only guide. FFXIV and WoW share map positions as chat links. Fixed
  MMO maps are shown whole; fog of war is for games where exploring is the point.

## Goals

1. One map widget with three modes: a corner **minimap**, a movable and resizable **window**, and a **full** overlay;
   minimize and maximize move between them with a short animation.
2. A picture of every map without drawing any by hand: rendered by our engine from the map's own terrain and
   objects, with the walkable area drawn over it, at any zoom.
3. **Click to walk** anywhere on the current map: a whole-map route, shown on the map and on the ground, walked
   without the server noticing anything but ordinary walks; any manual action cancels it.
4. Things on the map: the hero and where the camera looks, gates, NPCs, party members, players and monsters in view,
   the player's own markers, and positions shared through chat.
5. Later steps: other maps (an atlas) and travel across gates; an optional exploration fog.
6. Only in the modern interface, and off there until the player turns it on; the original interface never shows it.
   With it on, the client still sends only packets the original sends.

## Non-goals and anti-goals

- Not a port of Webzen's Tab map or its `Minimap_*.bmd` files (they do not exist for 1.02).
- No new opcode and no change to `mydll.dll`. No flag that makes the server trust the client.
- No bot: the map walks; it does not attack, pick up, use potions or keep walking after the player takes over.
- Not hand-drawn art per map; not a second 3D view drawn every frame.
- The map never takes the mouse from the world except over its own rectangle, and never hides the bar.
- Auto-walk never spends zen: a warp is always an explicit click on a warp row.

## Constraints

- Fidelity: `Map` off is today's client, goldens untouched. `Map` on may change the `rand()` sequence (each path
  search and send draws from it), as 60 FPS does.
- The lab server: walks at least 100 ms apart; at most 13 steps per packet; each path's end within 14 cells of the
  last accepted end; no walk until the map-change round trip (`F3 12`) is over; the first walk after a warp may be
  cancelled once; a gate request passes only with the server's own cell within 5 cells of the gate.
- Blood Castle, Chaos Castle and Devil Square have their own walk rules on the server: no auto-walk there (maps 9
  and 32, 11 to 17, 18 to 23 in `Maps/MapId.h`).
- New player-facing text is English, in the map's document or in code, as the 60 FPS row's `"60 FPS (experimental)"`
  is.
- ADR 0031: the map pass's draw site names its canvas in `canvas-sites.tsv`, and the widget works at every screen
  size the modern interface supports.
- The map is built on the modern interface's host (RmlUi 6.3, `engine/Gui` and `game/Gui`, from the HD interface
  design) and follows its rules: a view model, intents, documents in the theme `mu`, a row in `modern-pieces.tsv`.
- CODING_RULES: English, no magic numbers, libraries before hand-written code (§10), modules and layers (§5).
- VM checks stay pending until Emanuel asks (memory `client-wave-scaling`).

## Approaches

### The picture

| | Approach | Trade-off |
| --- | --- | --- |
| A | Drawn art per map (Webzen) | needs an artist for 30 maps; none exists for 1.02 |
| B | Schematic from the wall grid (kayito, xulek) | cheap and always right about where you can walk; abstract |
| **C** | **Our engine renders each map from straight above, once, into a texture; the walkable area goes over it as a second layer (Path of Exile's two layers)** | best look, no art; needs an orthographic pass and a bake |
| D | A second live 3D view every frame | doubles the world's draw cost; unreadable at map scale |

**Chosen: C**, and B is C's second layer: with the picture's opacity at 0 the map is the schematic, so both looks
ship and the player picks with a slider.

### Walking far

| | Approach | Trade-off |
| --- | --- | --- |
| A | Repeat the stock 15-cell path toward the far point (MuMain, muthanlong) | sticks behind concave walls: the stock search gives up after 500 cells |
| **B** | **Plan the whole route over the 256 × 256 grid, then walk it in short segments, each sent through the stock path and walk exactly as a click on that cell (L-G-g, OTClient)** | no server change; the wire shows only ordinary walks |
| C | A new "walk to" packet the server plans | needs a new opcode in a protected DLL; not needed |
| D | A flag that turns the server's checks off | a security hole |

**Chosen: B.**

### Party members on the map

| | Approach | Trade-off |
| --- | --- | --- |
| **A** | **Ask for the party list (`42`) every few seconds while a map shows** | works today; positions refresh slowly, and a request within 300 ms of an item move drops one of the two |
| B | A, plus a 5-byte patch of the lab GameServer that takes the list request out of the shared 300 ms gate | refresh every second; patches a server MuRet will replace |
| C | A pushed packet like Season 8's `E7 01` | needs a new opcode |

**Chosen: A.** What B and C give (positions every second, without the shared gate) is a requirement for the new
server (§ 9).

### The window's frame and buttons

Draw them with today's kit first and re-skin them later, or build them as documents of the modern interface.
**Chosen (Emanuel, 18:44Z): documents of the modern interface**, and no today's-kit version. The HD interface plan
(its § 8 and Task 18) owns how the widget is shown: the frame, buttons, menu, footer, marker list and tooltips are
documents in the theme `mu` (`minimap.rml`, `map-window.rml`, `map-full.rml`), and the picture is a custom element
`<map-view>` that, like `<item-grid>`, only reports its rectangle (`MapViewRect`); the host emits a "map pass"
command and `GlMapRenderer` draws into that rectangle. This design owns what the map does. The map's own code knows
nothing of its frame.

## The design

### 1. One widget, three modes

```text
 minimap (corner)            window (move, resize)             full (Tab)
 +-----------+ [-][+][o]     +--------------------------+      .---------------------------------.
 |  .  N     |               | Lorencia        [_][^][x]|      |            whole map,            |
 |    >      |               |                          |      |      translucent, the game       |
 | hero-     |               |   pan, wheel zoom,       |      |      goes on underneath          |
 | centered  |               |   click = walk           |      |                                  |
 +-----------+               +------------------- 135,128+      '---------------- [ ] opacity ----'
```

- **Minimap:** a square of 128 units (96 to 256 by dragging its corner), hero-centered, five zoom steps (a radius of
  16, 24, 32, 48 or 64 cells), with three buttons: zoom out, zoom in, open as window. Docked by default at the top
  right of the world's free area (the windows that open on the right push it left, and the party's life bars start
  below it). A strip along its top shows on hover and drags it anywhere; once dragged it
  stays where it was put, snaps to edges within 8 units and stops pushing the life bars; "Dock" in its menu puts it
  back. With no free area left (at 640 × 480 with both right-hand windows open) it hides until there is room.
- **Window:** a frame with a title (the map's name) and three buttons: minimize (to the minimap), maximize (to full),
  close (hidden); drag the title to move, an edge or corner to resize (from 160 × 160 to the world's area); the wheel
  zooms around the cursor (× 1.25 a notch, from the whole map to 8 pixels per cell at the canvas scale); dragging
  inside pans and turns "follow the hero" off; a button turns it back on. The footer shows the cell under the cursor.
- **Full:** the whole map centered over the world's area, translucent (60 % by default), with the game running
  underneath; it never covers the bar. `[` and `]` change the opacity, as in Webzen's later clients. At 45 degrees
  the map is a diamond sized to fit the area's height.
- **Places and sizes** are in the modern interface's units (its density ratio and `UiScale`) and saved as a corner
  and an offset from it, so a resolution change keeps the widget at its corner; each frame clamps it inside the
  world's area. The widget's code owns the mode, place, size and transitions and hands them to the document's data
  model; the document lays its frame out around them.
- **Moving between them:** minimize goes to the minimap, maximize to full, and the rectangle and the zoom ease for
  150 ms so the map is seen growing from its corner. The first time the option is turned on, the minimap shows. Tab
  opens full and closes it back to the mode before; Shift+Tab cycles hidden, minimap, window. On map 30 Tab always
  keeps its original job (the siege panel): there, full opens from the window's button. Keys are read only with the
  chat input closed.
- **The mouse** (Dear ImGui's rule, kept by the modern interface's host, which takes input before the world): a
  press that starts on the widget belongs to it until release, and the world
  gets nothing from it; a press that starts on the world belongs to the world even if it ends over the map. The wheel
  goes to the map only while the cursor is over it, so the free camera keeps the wheel over the world. A press that
  moves less than 4 pixels is a click, more is a drag. Full covers the world's area, so while it shows the world
  takes no clicks: Tab or Esc gives them back.
- **Clicks, the same in the three modes:** on the ground, walk there; on a marker, walk to it; on an NPC, walk to the
  nearest free cell beside it (it does not talk); on a gate, walk into it and so cross it, as walking there by hand
  does; on a party member, walk to where the list puts them, and a double-click makes the destination follow them.
  Right click opens the map's menu (add marker, copy position to chat, ping; on a marker rename and remove).
- **Orientation:** view-aligned by default (up on the map is up on the screen: at the original camera the grid is
  turned 45 degrees, as in Webzen's map; with the free camera it turns with the yaw). A toggle switches to grid-aligned
  ("north-up"). The transform comes from the camera's real yaw, never from a constant.
- **The layers menu:** picture opacity; walkable outline; cell coordinates; icons by kind; orientation; follow the
  hero; exploration fog (when that step exists).
- Everything the player sets (mode, place, size, zoom, opacities, layers, orientation) is saved and restored.

### 2. The picture: a bake and a walkable field

**The bake.** When a map loads, the engine draws its terrain and its static objects once from straight above with an
orthographic projection (a new `Render::MakeTopDownPass`, a `Pass3D` like any other) into an off-screen target
(`Render::Gl::GlFramebuffer`, already in the engine), 2,048 × 2,048 texels (8 per cell) with mipmaps. The culling is
off for that one draw; lights are the map's own static light; no characters, effects or weather; water and animated
objects at their first frame. Roofs are drawn: the town looks as it does from above, and the walkable outline shows
the floor under them. The demo rig measured this on Lorencia (software GL, 4 cores): about 0.5 s a bake, almost all
on the CPU side. So the result is **cached on disk** (`Data/MuRet/MapCache/`, keyed by the hash of the map's files)
and a map bakes once per install; until its picture exists the map shows the walkable field alone. If an indoor map
(Dungeon, Lost Tower) shows a ceiling over its floor, the bake leaves out objects above the walking height; M1 checks
both by eye.

**The walkable field.** From the `.att` grid alone: a class per cell (walkable, safe zone, wall, hole; an 8-bit
texture read without filtering) and a signed distance field of the walkable area, 1,024 × 1,024 (four samples per
cell from the cell grid; an 8-bit texture, 128 at the border, a quarter texel a step, so it reaches 8 cells each
way and stays the same bytes on every machine), computed on the CPU at map load with an exact
Euclidean distance transform (Felzenszwalb and Huttenlocher's two-pass algorithm, a few milliseconds). The safe zone
is walkable. One fragment shader composes the
map from the two textures: the picture at its opacity; a crisp border where the distance crosses zero, at any zoom;
a soft darkening just inside walls; a tint over the safe zone; outside the map, nothing. The border is anti-aliased
from screen-space derivatives, so it stays one pixel wide from the smallest minimap to the largest window.

**The HD picture (a later step).** Emanuel, 2026-12-07 17:57Z, after seeing the demo's Lorencia from above: "que se
vea un poco mas en hd", not now, kept in the plan. M1's picture has 8 texels a cell, while the ground's own textures
carry 64 (a 256-pixel tile covers 4 cells), so a window zoomed in on a 1080p or 4K screen shows it soft. The step:

- bakes 32 texels a cell (8,192 × 8,192) as 16 tiles of 64 × 64 cells, each its own top-down pass, drawn at twice
  the size and scaled down with a good filter, so object edges and ground detail come out clean (supersampling);
- keeps it compressed (BC1: 32 MB, 43 MB with mipmaps, against 85 MB for 4,096 × 4,096 uncompressed), encoded once
  with a vcpkg encoder (§10) and stored in the disk cache; a setting picks normal (2,048), high (4,096) or HD
  (8,192), and the client falls back to normal when the driver lacks the compressed format or that texture size;
- grades it as a map rather than with the game's dim light: exposure and a gentle curve, a relief shade from the
  heights, a light sharpen; the game's own look stays a choice in the layers menu;
- bakes one tile a frame after the map shows, so the load never waits (16 tiles at about 0.5 s each on the rig's
  software GL; far less on a real GPU), and only once per map and install;
- uses the HD interface's upscaled ground textures if its pack brings them.

M1 already takes the picture's size and area as parameters, so the step changes numbers and adds the tiles, the
compression and the grading.

**Maps other than the current one** (the atlas step) show the walkable field only: it needs just the 64 KB `.att`.

**Icons** are drawn by a second small shader as instanced quads whose shapes are functions, not images: sharp at
every size, no art files. Each kind differs by shape as well as color, so the map reads without color; the NPC roles
share one shape and differ by an inner mark. Names and numbers use the client's text renderer. If the HD interface
brings an icon set, the same instances can sample it.

| Shape | Kinds |
| --- | --- |
| arrow | the hero; a tracked thing outside the crop, on the rim |
| flag (triangle on a stem) | the destination |
| ring with a number | a party member |
| pin (circle on a point) | an own marker |
| ring with a gap | a gate |
| diamond, inner mark by role | an NPC (shop, smith, vault, guild, quest, guard, other) |
| dot | a player |
| small square | a monster |
| expanding ring | a ping |

**Draw cost:** the map, the route and the icons take three draw calls; the frame, the view's outline, pings and fog
add a few; text as usual. A budget, not a test.

### 3. What the map shows

| Thing | Shape | Where its data comes from |
| --- | --- | --- |
| Hero | arrow, turning with the facing | the hero's own state |
| The camera's view | outline of the ground the camera sees | `Terrain::TerrainPolygonOf`, already computed for culling |
| Gates of this map | portal, label "to *map*", required level | the client's `Gate.bmd` (flag 1 rows of this map) |
| NPCs in view | by role (shop, smith, vault, guild, quest, guard, other) | the live characters the server sent; the role from a table by NPC type in `game/WorldMap`, written by hand from `Monster.txt` |
| NPCs of the whole map | same, dimmer | a new data file exported from the server's `MonsterSetBase.txt` (§ 7) |
| Monster zones | soft area with the monster's name | same file, optional layer, off by default |
| Players in view | dot; party and guild colored | live characters |
| Monsters in view | small dot | live characters |
| Party members | ring with a number, name on hover; "in *other map*" at the edge | in view: live; else the party list (§ 6) |
| Own markers | pin with a label | saved per character and map (§ 8) |
| Destination and route | flag, line, remaining cells and seconds | the navigation (§ 4) |
| Pings | expanding ring for 5 s | chat position links (§ 8) |

Hovering an icon shows its name; the footer shows the cursor's cell. Icons keep their pixel size while the map
zooms; when two overlap, the higher kind is drawn on top and takes the hover (hero, destination, party, pings,
markers, gates, NPCs, players, monsters, then the route, the view's outline and the monster zones). A tracked thing
outside the minimap's crop (the destination, a party member) shows as an arrow on the rim. The minimap's crop is a
square in both orientations.

### 4. Click to walk

```text
click on the map -> cell -> snap to the nearest reachable cell -> RoutePlanner (whole map, static walls)
   -> route (cells) -> RouteFollower: next target = route[i + 10] -> stock FindThePath + SendThePath
   -> the server's echo confirms -> next segment when 2 cells remain ... -> arrival
```

**The planner** (`Pathfinding::RoutePlanner`, engine, no game state):

- A* over the 256 × 256 grid on the **static** walls only (the `.att` without the live character bit): 8 neighbors,
  costs 10 and 14, the octile distance as heuristic, ties broken toward the goal, flat arrays and a binary heap. A
  diagonal step needs both of its side cells free (no corner cutting): stricter than the stock search, so every
  route cell is one the stock search can reach.
- **Areas.** One flood fill per map labels each connected walkable area. "Is it reachable?" is one comparison, and
  a click on a wall, a roof or another area snaps to the nearest cell of the hero's area within 20 cells (straight
  distance); farther than that a system line in the chat and a note at the cursor for 2 s say the place cannot be
  reached, and nothing moves.
- **Gates are walls** to the planner unless the destination is a gate: a route never crosses a gate's rectangle by
  accident.
- A second pass removes route cells that lie on a straight walkable line (a line-of-sight walk over the static
  grid), so the drawn route is a few straight strokes. The follower still walks cell targets.
- Budget: a query's 99th percentile under 2 ms on the largest open map; the plan adds a benchmark test.

**The follower** (`Movement::RouteFollower`, in the slot of `MoveHero` where the original's follow runs):

- It acts only when the original would accept a held mouse button: same counters, same blocks. A block the game
  puts on (the movement lock, a stun) pauses it; a window the player opens that stops walking (shop, trade, vault,
  NPC talk) ends it, as a manual action does.
- Each time, the target is the route cell 10 ahead of the hero's place on the route (or the last). That place is
  the nearest route cell among the next 15 after the last one used, so a route that comes back near itself does not
  jump. It runs the stock search to that cell and sends the stock walk: the bytes on the wire are those of a click on
  that cell. Ten, not 13, leaves the stock search room to go around a monster. The stock search may take other cells
  of the same length (in the demo walk 47 of 57 differed, never by more than 2 cells).
- It sends the next segment when 2 cells of the current one remain, so the hero does not stop between segments, and
  never under 100 ms after the last.
- **Acknowledgement:** the server's echo for the hero with the segment's end cell (`Actors::In::ApplyWalkReply`
  records it when `Map` is on). No echo within 1 s, or an echo with another cell (the server cancelled, as after a
  warp): send again from the hero's cell. One failure is such a segment, or one whole Blocked ladder; any confirmed
  segment resets the count; three in a row end the walk with a system line. The echo is read statically, never seen
  live: if the VM check shows it does not come, a setting makes the follower judge progress by the hero's cell alone.
- **Blocked:** if the stock search finds no path to the target (a character stands on it), try once each: the route
  cells before and after it, shorter segments down to one step, a new plan with the occupied cells as walls, a wait
  of 500 ms.
- **Off the route** by more than 3 cells for 1 s (a knock-back, a skill): plan again from where the hero is. No
  progress for 5 s: plan again once, then end.
- **A gate as destination:** the hero's level is checked against `Gate.bmd` first; too low, the map says so and
  nothing moves. The target is the gate's cell nearest the hero. The last segment starts within 5 cells of the gate:
  the server takes each walk's start as its own cell, so when the hero steps on the gate the server's cell is within
  those 5 cells and its gate check passes.
- **It ends** on arrival and on anything the player does: a click on the world, an attack, a skill, a pick-up, a
  right click on the route or its flag, Esc (which then does nothing else), the Stop button. It ends on death and on
  a map change. It never resumes by itself.
- **Not available** on Blood Castle, Chaos Castle and Devil Square maps (the map still shows there).

**What the player sees:** on the map, the route as a line from the hero to a flag, shrinking as it is walked, with
the remaining cells and seconds (cells over 3, or over 3.75 running); on the ground, a marker on the destination
cell and a faint trail on the next cells of the route. Shift+click adds a further point: the route becomes a queue
of up to 8 points walked in order. A plain click replaces the queue; cancelling clears all of it.

### 5. Other maps and travel (a later step)

- **The atlas:** the window gains a list of maps. Any map can be opened as a walkable-field picture with its gates
  and NPCs, without loading its world.
- **The world graph:** nodes are gates; an edge inside a map is the planner's walking cost between two gates, and an
  edge between maps is a gate and its target, kept only if the hero meets what the client can check (the gate's
  level, the Atlans and Icarus rules it already knows). Dijkstra over that graph gives "walk to this gate, cross,
  walk to that gate, cross, walk to the point".
- A click on another map's point starts that travel; each map change waits for the round trip to finish, expects
  one cancelled walk, and goes on. A refused gate ends the travel with the server's own notice.
- **Warps:** the atlas shows the `/move` rows (level and zen from `movereq.bmd`) beside their maps. Clicking one
  does what the M window's row does. Travel never warps by itself.

### 6. Party members

- With a party and a map showing, the client asks for the list (`C1 03 42`) every 5 seconds: the request the
  original sends on opening the party window. The answer updates the party's data only: it opens nothing.
- A request and a packet that shares the server's 300 ms gate (item moves, shop, trade, NPC talk, chat) must not
  come within 300 ms of each other, or the server drops the later one. The client never delays the player's action,
  so the scheduler keeps clear of them instead: it asks only when no gated packet left in the last 350 ms, no window
  that sends one is open (inventory, shop, trade, vault), the chat input is closed and the hero is not walking to an
  NPC; otherwise it skips the turn. What is left is a player who opens one of those and acts within 350 ms of a
  request: rare, and the new server removes it (§ 9).
- A member in view is drawn from its live character, so nearby members move smoothly; one out of view is drawn where
  the last list put it, with a ring that fades as the answer ages.
- Double-click on a member: walk to where they are; the destination follows each new answer.
- With the new server (§ 9) the interval drops to 1 second, or positions are pushed.

### 7. NPCs of the whole map: a data file

The server does not tell where NPCs stand until they are in view. Their places are in the server's own
`MonsterSetBase.txt`, already in `Client/assets/ServerData/`. A new command of the world tool, `muworld markers
export`, writes `Data/MuRet/MapMarkers.txt`: tab-separated, a first line with the format's version, then one line per
NPC (map, type, x, y, facing; the file's NPC section, exact duplicates dropped) and per monster zone (map, type,
rectangle with its corners put in order, count; the spot section only, the invasions left out). The file is
committed under `Client/assets/Data/MuRet/`, and a test checks it equals a fresh export. The client reads it at
start; names come from its own `NpcName` table and roles from its role table. Without the file the map shows only
the NPCs in view. A server with other spawns exports its own file.

### 8. Markers, shared positions and pings (no server change)

- **Markers:** right click on the map, "Add marker": a pin with a label, saved per character and map. Click a
  marker to walk to it; right click to rename or remove. At most 64 a map per character; labels of up to 32 bytes in
  the chat's code page; the key is the server's name and the character's name.
- **Position links:** "Copy position to chat" writes `[Lorencia 135,128]` into the chat input, with the map's name
  as the client's `Text.bmd` writes it. Every MuRet client recognizes that pattern in any chat line (map names
  matched longest first, so names with spaces work) and makes it clickable: click to see it on the map, Ctrl+click
  to walk there. An original client shows the same text, readable as it is. A link to another map shows a notice
  until the atlas exists (M4), then opens that map's page.
- **Pings:** Alt+click on the map sends that link through the party chat. MuRet clients in the party show the line
  as any link and an expanding ring on the spot for 5 seconds. One ping every 2 seconds at most, sent and shown per
  member.
- **`/goto x y`:** typed in the chat with the map on, it starts the walk and is not sent to the server; with bad
  numbers a system line shows how to use it.

### 9. The server

**Needed for this design: nothing.** Walking far, NPC and gate icons, markers, links, pings and slow party
positions work against today's lab GameServer.

**What the map needs from the new server** (Emanuel, 2026-12-07 18:42Z: no patch to the lab GameServer; write down
what the feature needs from the server MuRet will build). None of it blocks M1 to M4; each makes the map better:

1. **Party positions every second:** the party list request outside the 300 ms gate it shares with item moves, shop,
   trade, NPC talk and chat, or the members' map and cell pushed every second, like Season 8's `E7 01`. Today: every
   5 s, kept clear of the gate by the client (§ 6).
2. **The walk's answer kept:** the echo with the path's end cell, which the follower uses as its acknowledgement, and
   a pull-back the client honours when the server refuses a step.
3. **Walls checked on every walk,** with the same `.att` the client plans on, so the map's route and the server
   agree; the lab server checks none.
4. **Map objects:** NPC places of the current map sent on entering it, like Season 8's `E7 03`, so no exported data
   file is needed (§ 7).
5. **A wider view** around the hero, which the free camera also needs: more live dots on the minimap.
6. **Pings** as a party packet instead of a chat line (§ 8).

For the record, the lab's gate is the call at `0x41f895` in the list handler `0x41f870`; the research report has the
reading. It is a fact about the lab, not a patch this design plans.

**Found on the way, not this design's to fix:** the lab server never checks walls on a player's walk; the client
ignores the server's pull-back packet (`11`), which `mydll.dll` does not translate; a raw `D3` or `DF` from the
client is dropped by `mydll.dll`.

**To check on the live server when VM work resumes:** the hero's echo arrives with each segment's end cell; a
200-cell route walked with no cancelled segment; the first walk after a gate; a gate reached at the end of a route;
item moves while the party list is polled.

### 10. Exploration fog (optional, off by default)

One bit per cell per map and character (8 KB a map), set within 15 cells of the hero (the server's view square) as
it walks, saved in a file per character beside the state file. The shader dims and desaturates what was never seen, with a soft edge from the bilinear filter. It is
cosmetic: gates, NPCs from the data file and the route still work. Fixed MMO maps are normally shown whole, so this
ships only if Emanuel wants it after trying the map.

### 11. Turning it on, and what is saved

- The modern interface's settings screen (`settings.rml`; the HD plan's Task 18 adds the row): "Interactive map
  (experimental)";
  `[Map] Enabled = on` in `muret-client.ini`; `--map on|off` on the command line, which wins over the file. Both act
  only with `Interface = modern`; with `original` the setting is read and ignored. The row acts at once (the map
  shows, and bakes if its picture is not cached yet). The log writes one Warning when it is on. With it off, or in
  the original interface, the client builds no map state and no follower, so none of their code can run.
- State file `muret-map.ini`, beside the config, written by the client (temporary file, then rename) at the end of a
  drag or a change, at most once a second, and on exit: the widget's mode, place, size, zoom, opacities, layers and
  orientation; the markers per character and map. A missing or damaged file means defaults, with a Warning.

### 12. Where the code goes

| Module | New |
| --- | --- |
| `engine/Pathfinding` | `RoutePlanner` (A*, areas, snap, straightening) |
| `engine/Render` | `MakeTopDownPass`; the map view's transform (cell to pixel and back) as plain math |
| `engine/Render/Gl` | `GlMapRenderer` (the two shaders), the bake into a `GlFramebuffer` |
| `game/WorldMap` (new, layer 9) | state, the walkable field, icons, the widget's modes and input, markers, the data file's reader, the map's view model and intents |
| `game/Gui`, `engine/Gui`, `Client/assets/Interface/` | the HD interface plan's Task 18: the map's documents, their binding, `<map-view>`, the "map pass" command, the settings row |
| `game/Movement` | `RouteFollower`, its state, the echo's record |
| `game/Party` | the list scheduler |
| `game/Chat` | position links and `/goto` |
| `app` | `[Map]`, `--map`, the state file |
| `editor/Cli` | `muworld markers export` |

`game/WorldMap` receives what it reads (the hero, the live characters, the terrain, the gates, the party, the
camera) in a context the scene fills, as `HeroMovementContext` does, and includes no sibling module. Its public
header declares the small ports the others use: "walk to this cell" (Movement implements it; Chat's links and
`/goto` call it) and "a map is showing" (Party's scheduler reads it). `app` wires them.

### 13. Where it meets the other two designs

- **HD interface:** the map is that plan's M10 (its § 8, Task 18), after `modern` is offered. Split: this design
  says what the map does; that one how it is shown (documents, `<map-view>`, the map pass, the settings row, three
  rows in `modern-pieces.tsv` with no ported counterpart). `MapWidget` (here) owns the mode, zoom, pan, clicks, and
  the place and size with docking, clamping and the 150 ms ease, all tested here and saved in the state file; it
  writes them into the view model, and the documents bind to them and send drags and resizes as intents. Icons are
  the shader's shapes, or the theme's icon set if the pack brings one.
- **Free camera:** the map turns with the yaw, draws the camera's real footprint, and leaves the wheel to the camera
  over the world. What each needs from the new server sits in one list there.

## Testing

- **Planner:** routes on the real `.att` of Lorencia, Devias, Dungeon and Lost Tower; cost equal to a plain Dijkstra
  on random pairs; the corner rule; areas and snap; every route cell reachable by the stock search from the cell
  10 before it.
- **Follower:** a fake server that applies the lab server's rules as read (100 ms, 14 cells, the echo, the frozen
  walks after a warp, one cancelled walk) walks scripted routes of 200 cells with zero refusals; every cancel rule;
  blocked cells; the gate approach.
- **Wire:** with `Map` on, each walk packet equals the one a click on the same cell produces.
- **Off means off:** every golden runs with `Interface = original` and stays byte for byte; a test checks that in
  the original interface, and in the modern one with `Map` off, the scene holds no map state and no follower, and no
  party list request leaves. The modern interface's parity suite runs with `Map` off.
- **View:** cell to pixel and back in the three modes, both orientations, both layouts; hit tests; the mouse rule.
- **Field:** the distance transform against a brute-force one; the same bytes on every run.
- **Party scheduler:** no request within 350 ms after a gated packet, none while a gated window is open or the chat
  input is open. **Files:** the state file (with its markers) round trips; damaged input gives defaults;
  `MapMarkers.txt` equals a fresh export.
- **Speed:** a benchmark prints the planner's median and 99th percentile on Lorencia; the test fails only at 10 times
  the 2 ms budget, a guard against regressions, since CI machines differ.
- **By eye,** in the demo rig: stills of the bake and of the three modes on Lorencia at 640 × 480 and 1,920 × 1,080.

## Milestones

| | Milestone (one PR each, stacked) | The player gets |
| --- | --- | --- |
| M1 | The map and its window | the picture, the three modes, resize, zoom, opacity; the hero, the view, gates, what is in view |
| M2 | Click to walk | the planner, the follower, the route on the map and the ground, the queue of points |
| M3 | People and marks | the NPC data file, party positions, markers, position links, pings, `/goto` |
| M4 | The atlas and travel | other maps, travel across gates, the warp rows |
| M5 | Extras, each with his yes | the HD picture; the fog; the HD interface's skin; the VM checks |

M1 to M4 run as the HD interface plan's M10, after its M9, with its Task 18, as he asked: the map comes with the
modernization of the interface. Each milestone ends with the map usable. Milestone PRs are
large on purpose (Emanuel, 2026-11-11 and 2026-12-03).

## Left to the builder

- The exact reference sizes and colors of the frame, the icons and the route.
- The state file's key names and the cache's file format.
- The ground trail's look (a decal strip or tinted cells). The demo's soft gold reads olive on dark ground: pick a
  color that reads on Lorencia's grass and on the bridges.
- The ADR's number: the next free one when M1's PR opens.
