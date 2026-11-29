---
name: muret-world
description: Use when inspecting or editing a MU Online 1.02 world with `muworld` - a map's objects (EncTerrain<N>.obj), its NPCs and monster spawns (MonsterSetBase.txt), the gates between maps (gate.txt and Gate.bmd), a working copy (project) or an export of an install, a byte-exact round trip of a Data folder - when a task names `muworld`, a map's NPC, monster area or gate, or when `muworld` answers with an error code such as TEST_FAILED, NOT_EDITABLE, CHECKS_FAILED or STALE_FILE or a finding such as SPAWN_AREA_BLOCKED, SPAWN_TYPE_UNKNOWN, GATE_TARGET_MISSING or OBJECT_MODEL_MISSING.
---

# Editing MU worlds with muworld

muworld reads MU Online 1.02 worlds (terrain, objects, spawns and gates) and edits their objects, spawns and gates
byte-exact, from a CLI built for agents. Every command prints one JSON object on stdout, {ok: true, schema, command,
data, warnings}, or one on stderr when it fails, {ok: false, schema, error: {code, message, suggestion, input,
pointer}}, and exits 0, 1 (new findings or differences), 2 (usage), 20 (not found), 30 (precondition) or 70 (a bug in
the tool). The originals are read-only: `muworld project create --data <Data> --server <server data> <project>` makes a
working copy, `info`, `get` and `check` read it, `apply` changes it with a JSON Patch (test, replace, add, remove) from
a file or from stdin (`-`), and `export` writes the changed files to a new folder once the checks find no new error.
Places are JSON Pointers (/worlds/1/objects/17, /spawns/2/spawns/40, /gates/18/server, /worlds/1/cells/120/45). `muworld
<command> --help` describes one command as JSON.

This version reads the 1.02 install's 18 worlds: each `World<N>` folder's EncTerrain`<N>`.map, .att, .obj and
TerrainHeight.OZB, `Gate.bmd`, and the server's `Terrain<N>.att`, `MonsterSetBase.txt`, `gate.txt` and `Monster.txt`.
It edits objects, spawns and gates; the cells (heights, tiles, attributes) are read-only here, and the world editor's
window (stage 4) paints them. The tool is in `Client/src/editor/` and its contract is the
[spec](../../../docs/superpowers/specs/2026-11-27-world-editor-design.md) and the
[stage 3 plan](../../../docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).

## Setup, once

The window executable is `muworldeditor`, built with the editor presets. Agents use `muworld`.

```bash
cmake --build --preset linux-x64-debug --target muworld      # build/linux-x64-debug/bin/muworld
muworld project create --data ~/mu/Data --server ~/mu/server/Data ~/mu/lorencia-edit
```

`--data` is the client's `Data` folder and `--server` the GameServer's data folder (the one with `Terrain1.att`,
`MonsterSetBase.txt`, `gate.txt` and `Monster.txt`); the repo has both, `Client/assets/Data` and
`Client/assets/ServerData`. The project folder must not exist or be empty, and never be inside `--data` or `--server`
(`INVALID_VALUE`); it holds only `project.json` until an
`apply` saves: then the changed files appear under `client/` and `server/` with the originals' own names (`world1/`
stays `world1/`). The originals are never written. If a project already exists, use it: `muworld info <project>`
lists its held files, and `original_changed: true` means an original changed after the project copied it
(`STALE_FILE` on export).

## The view

Every place is a JSON Pointer into one view of the install. `get` on an array pages it (`--limit`, 1 to 1,000, 100 by
default, and `--offset`) and says its `total`.

| Pointer | Value |
| --- | --- |
| `/worlds` | every world, keyed by its folder number |
| `/worlds/1` | `{"maps": [0], "missing": [files the originals lack], "objects": 2870}` |
| `/worlds/1/objects/17` | `{"type", "position": [x, y, z], "angle": [x, y, z], "scale"}` |
| `/worlds/1/cells/120/45` | `{"height", "tile1", "tile2", "alpha", "client", "server"}`, `null` for a missing layer (read-only) |
| `/spawns/2` | `{"arrangement", "spawns": [...]}`, a section of `MonsterSetBase.txt` in file order |
| `/spawns/2/spawns/40` | `{"type", "map", "distance", "x", "y", "direction"}`, plus `"x2", "y2", "count"` in arrangements 1 and 3 |
| `/gates/18` | `{"server": {...} or null, "client": {...} or null}`, `gate.txt`'s row and `Gate.bmd`'s record |
| `/gates/18/server` | `{"flag", "map", "x1", "y1", "x2", "y2", "target", "direction", "level"}` |

- **Objects:** the world is 256 by 256 cells of 100 units, so x and y go from 0 to 25,600; the angles are degrees.
  A float that is not finite shows as the string `"0x"` and its eight hex digits, and a patch writes those bits back.
  `type` picks the object's model (outside Lorencia, `Object<N>/Object<type + 1>.bmd`).
- **Spawns:** `map` is the server's map number (Lorencia 0, Dungeon 1, Devias 2), not the world folder's. Arrangements
  1 and 3 place `count` monsters inside the rectangle (`x`, `y`) to (`x2`, `y2`); 0, 2 and 4 place one at (`x`, `y`),
  `distance` cells around it. The server keeps `type` in two bytes, 0 to 65,535, and the low byte of `map`,
  `distance`, `x`, `y`, `x2` and `y2`. A section's arrangement and the sections themselves are not editable.
- **Gates:** a gate is a number on both sides, the server's `gate.txt` and the client's `Gate.bmd`; either side may be
  missing. An entrance (`flag` 1) moves the player to its `target` gate; a landing (`flag` 2, `target` 0) is where they
  arrive. Both sides hold bytes, 0 to 255: the server keeps the low byte of each `gate.txt` field and checks it so.

## Changing things: apply

`apply <project> <patch.json | -> [--dry-run]` takes a JSON Patch (RFC 6902) of `test`, `replace`, `add` and `remove`,
from a file or from stdin (`-`), and saves the project. It answers `{"changed", "changes": [{"op", "pointer", "old",
"new"}], "dry_run"}`, `old` and `new` being the view's values, `null` where there is none.

- **All or nothing:** a failing operation undoes the ones before it and nothing is saved. The error's `pointer` is the
  operation in the patch (`/1`), and its message names the operation's path.
- **Guard each edit:** `test` the value the tool last showed you, then `replace`. If it is no longer that value,
  nothing is written and the call ends with `TEST_FAILED` (exit 30).
- **One row at a time:** `add` and `remove` take a whole object (`/worlds/7/objects/-`), spawn
  (`/spawns/1/spawns/-`) or gate (`/gates/130`); a field is only replaced. `-` adds at the end, and the change names
  the index it took. A gate's side goes away with `{"op": "replace", "path": "/gates/2/client", "value": null}`.
- **Every field, no other:** an added row carries all of its fields and nothing else (`INVALID_VALUE`), and a
  spawn's fields are its arrangement's.
- **Idempotent:** a replace with the value already there changes nothing, lists nothing and saves nothing.
- **Not editable:** cells, a world's summary, a section's arrangement, and adding or removing a section
  (`NOT_EDITABLE`, exit 2).

## Checking and exporting

`check <project>` runs the GameServer's and the client's rules and lists only the findings the originals do not have,
the new ones; it exits 1 when there is one. `check --all` lists the originals' own findings too, marked
`"original": true` (the repo's install has about a hundred thousand, most of them cells whose two sides differ). The
list is paged like `get` (`--limit`, `--offset`, `total`); `errors` and `warnings` count the new findings.
`export <project> <out>`
writes the project's files to `out/client` and `out/server` with `muworld-export.json`, but only when there is no new
error: a new error is `CHECKS_FAILED` (exit 30) with the first ones in the message, and the new warnings travel in the
envelope's `warnings`. `out` must not exist, be empty, or hold this project's earlier export, and never be inside the
originals' folders. `--dry-run` lists what
it would write.

| Finding | Severity | Means |
| --- | --- | --- |
| `OBJECT_MODEL_MISSING` | warning | the object's type has no model file: the game skips it |
| `OBJECT_OUTSIDE_GRID` | warning | the object is outside the 256 by 256 grid: the game does not create it |
| `TOO_MANY_OBJECTS` | error | more objects than the .obj can count |
| `SPAWN_TYPE_UNKNOWN` | error | the type is not in `Monster.txt` |
| `SPAWN_MAP_NOT_LOADED` | error | the server loads no `Terrain<N>.att` for that map |
| `SPAWN_VALUE_TRUNCATED` | error | a value does not fit the server's table; the message names it |
| `SPAWN_AREA_BLOCKED` | error | no free cell where the server places the monster |
| `TOO_MANY_SPAWNS` | error | more monsters than the server's table holds |
| `GATE_TARGET_MISSING` | error | no gate with the entrance's target number |
| `GATE_MAP_NOT_LOADED` | error | the gate's map, or its target's, has no attributes the server loads |
| `GATE_TARGET_BLOCKED` | error | every cell where the player lands is blocked |
| `GATE_ONE_SIDE` | warning | the other side has no gate with that number |
| `GATE_VALUE_TRUNCATED` | error | a `gate.txt` value does not fit the server's byte; the message names it |
| `ATTRIBUTE_SIDES_DIFFER` | warning | a cell's client and server attributes differ |
| `DATA_ERROR_CELL` | error | a cell the client checks at load lost its value: the game stops with "Data error" |
| `FILE_NOT_WRITTEN_AS_READ` | error | the file gives other rows when the GameServer reads it back |

## Errors

| Code | Exit | Means |
| --- | --- | --- |
| `USAGE` | 2 | an unknown command or option; `muworld --help` describes them |
| `INVALID_VALUE` | 2 | a value, a patch or a row that is not what the field takes, or a folder inside the originals |
| `NOT_EDITABLE` | 2 | the place is read-only here |
| `FILE_NOT_FOUND` | 20 | a required file or folder is not there |
| `POINTER_NOT_FOUND` | 20 | nothing at that pointer |
| `NOT_A_PROJECT` | 20 | no `project.json` in that folder |
| `CORRUPT_FILE` | 30 | a file does not read as the game reads it |
| `STALE_FILE` | 30 | an original changed after the project copied it |
| `TEST_FAILED` | 30 | a patch's `test` found another value |
| `NOT_EMPTY` | 30 | the folder is not empty (and, for export, holds no export of this project) |
| `CHECKS_FAILED` | 30 | a new error stops the export |
| `IO_ERROR` | 30 | the disk refused a read or a write |
| `INTERNAL_ERROR` | 70 | a bug in muworld: report the command |

## Recipes

`$DATA` is `Client/assets/Data`, `$SERVER` is `Client/assets/ServerData` and `$TMP` is a scratch folder. A test runs
each recipe in its own new `$TMP`, so the lines are the tool's real syntax and the values are the repo's install.
`# exit N` marks a call that ends with N.

Make a project and look around: a world's summary, its first objects, a cell, and a pointer that is not there.

<!-- recipe: create-and-inspect -->
```bash
muworld project create --data $DATA --server $SERVER $TMP/lorencia
muworld info $TMP/lorencia
muworld get $TMP/lorencia /worlds/1
muworld get $TMP/lorencia /worlds/1/objects --limit 5
muworld get $TMP/lorencia /worlds/1/cells/130/130
muworld get $TMP/lorencia /worlds/1/objects/2870   # exit 20
```

Move an NPC: Wizard Pasi (type 254) is row 15 of section 0, at (118, 113) in Lorencia. The `test` on the type proves
the row is the one you mean.

<!-- recipe: move-an-npc -->
```bash
muworld project create --data $DATA --server $SERVER $TMP/lorencia
muworld get $TMP/lorencia /spawns/0/spawns/15
muworld apply $TMP/lorencia - <<'PATCH'
[{"op": "test", "path": "/spawns/0/spawns/15/type", "value": 254},
 {"op": "replace", "path": "/spawns/0/spawns/15/x", "value": 120}]
PATCH
```

Add an area of five Spiders (type 3) to Lorencia's spots (section 1, arrangement 1), then check it lands on free cells.

<!-- recipe: add-a-monster-area -->
```bash
muworld project create --data $DATA --server $SERVER $TMP/lorencia
muworld get $TMP/lorencia /spawns/1/spawns/0
muworld apply $TMP/lorencia - <<'PATCH'
[{"op": "add", "path": "/spawns/1/spawns/-", "value":
  {"type": 3, "map": 0, "distance": 5, "x": 170, "y": 100, "x2": 180, "y2": 110, "direction": -1, "count": 5}}]
PATCH
muworld check $TMP/lorencia
```

Add an entrance in Lorencia that leads to Devias's landing gate 19, on both sides. Gate 130 is free: its `get` ends
with 20, and `get /gates` lists the numbers taken.

<!-- recipe: add-a-gate -->
```bash
muworld project create --data $DATA --server $SERVER $TMP/lorencia
muworld get $TMP/lorencia /gates/19
muworld get $TMP/lorencia /gates/130   # exit 20
muworld apply $TMP/lorencia - <<'PATCH'
[{"op": "add", "path": "/gates/130", "value": {
  "server": {"flag": 1, "map": 0, "x1": 160, "y1": 125, "x2": 161, "y2": 126, "target": 19, "direction": 0, "level": 15},
  "client": {"flag": 1, "map": 0, "x1": 160, "y1": 125, "x2": 161, "y2": 126, "target": 19, "direction": 0, "level": 15}}}]
PATCH
muworld check $TMP/lorencia
```

Check and export, after a mistake: a spawn of a type `Monster.txt` does not have is a new error, `check` ends with 1
and `export` refuses; fixing the type lets it through. `--dry-run` first shows what it would write.

<!-- recipe: check-and-export -->
```bash
muworld project create --data $DATA --server $SERVER $TMP/lorencia
muworld apply $TMP/lorencia - <<'PATCH'
[{"op": "add", "path": "/spawns/1/spawns/-", "value":
  {"type": 999, "map": 0, "distance": 5, "x": 170, "y": 100, "x2": 180, "y2": 110, "direction": -1, "count": 5}}]
PATCH
muworld check $TMP/lorencia   # exit 1
muworld export $TMP/lorencia $TMP/export   # exit 30
muworld apply $TMP/lorencia - <<'PATCH'
[{"op": "replace", "path": "/spawns/1/spawns/85/type", "value": 3}]
PATCH
muworld check $TMP/lorencia
muworld export $TMP/lorencia $TMP/export --dry-run
muworld export $TMP/lorencia $TMP/export
```

Prove that every world file of an install comes back byte for byte: read and write back each `EncTerrain<N>` file,
`TerrainHeight.OZB`, `Gate.bmd` and the server's files, without a project. Exit 1 lists what did not.

<!-- recipe: roundtrip -->
```bash
muworld roundtrip $DATA --server $SERVER
```
