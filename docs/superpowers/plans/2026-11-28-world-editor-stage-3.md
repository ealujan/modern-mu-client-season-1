# World editor, stage 3: the editing core and `muworld` Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the editor can open a whole install as a project, change it only through commands that undo exactly, paint
and sculpt with brushes, place objects, check what an edit broke, and save and export byte-exact files; `muworld`, a
command line for agents, does all of it but the brushes. No window yet.

**Architecture:** five new modules under `Client/src/editor/`, each a folder of the static `EditorLib`: `Document`
holds the install's editable state and the only way to change it (commands and their undo stack), `Tools` turn a
brush stroke or a placement into commands, `Checks` find problems and tell new ones from those the originals already
have, `Project` is the only one that touches the file system (the working copy, save, export), and `Cli` is
`muworld`'s adapter (CLI11 and JSON). `editor/App` holds `muworld`'s `main`. Bytes go in and out of `Document` whole:
`Project` reads them, `Document` parses them with the stage 1 and 2 file models and writes them back with their
writers.

**Tech Stack:** C++20, CMake, GoogleTest, CLI11 2.7.2 (already in vcpkg.json); new: nlohmann-json 3.12.0 and picosha2
1.0.1 (decision 1); `glm` for positions; the stage 1 and 2 file models, `Data::ResolveDataPath`, `Core::PathFromUtf8`,
`Maps::WorldFolderNumber`, `Terrain::TerrainHeightAt`.

**Spec:** [`docs/superpowers/specs/2026-11-27-world-editor-design.md`](../specs/2026-11-27-world-editor-design.md):
stage 3 of "Stages", "Layers", "The project", "Two copies", "Byte-exact", "What the editor edits", "The checks", "The
command line for agents" and "Tests". The GameServer's readers are in the research repo
(EmaNLJN/mu-server-repack-research-102i): `gameserver/src/reconstructed/win32-vc6/` (`MonsterSetBase.cpp`,
`gate.cpp`, `MapClass.cpp`), and MyDll's map table and enlarged tables in
`mydll-gameserver/decompilacion-completa/reconstruction/` (`src/mydll_gshook.cpp`, `CARGA_MYDLL_EN_GS.md`).

## Global Constraints

- The originals are read-only: nothing writes into the `--data` or `--server` folders, and export never writes into a
  folder it did not create. `Client/assets/` is never written, by the code or by a test.
- Byte-exact: a file loaded and written with no edit gives its bytes back; every command, applied and reverted, gives
  every file's bytes back (the comment of an erased text row too).
- Only `editor/Project` reads or writes files; the other modules take and give bytes and paths as values. Nothing
  under `Client/src/editor/` includes Qt; nothing in `engine/`, `game/` or `app/` includes `editor/`
  (`check_layers.py`).
- Paths: arguments arrive in UTF-8 (`CLI::App::ensure_utf8`), become paths only through `Core::PathFromUtf8` and are
  printed through `Core::PathText`. JSON is dumped with `error_handler_t::replace`, so a byte that is not UTF-8 never
  throws.
- The JSON envelope, the error codes and the exit codes are `mutools`' (the `ai-native-cli` skill's MuRet table):
  `{"ok": true, "schema": 1, "command", "data", "warnings"}` on stdout, `{"ok": false, "schema": 1, "error": {"code",
  "message", "suggestion", "input", "pointer"}}` on stderr; exits 0, 1 (findings or differences), 2, 20, 30, 70.
- Exceptions stop at the adapter: CLI11's and nlohmann's are caught in `Cli`; every other module returns
  `Core::Expected`, and `Project` reads `project.json` without them (`nlohmann::json::parse(text, nullptr, false)`,
  then each member's type checked before it is read).
- English in code, comments, tests, commits and PR text; comments only when strictly necessary, citing the original's
  address or the research file a rule comes from (CODING_RULES §14). MSVC `/WX`: every narrowing is a `static_cast`.
- One behavior, one test, red first (CODING_RULES §13). Angular commits with the scope `editor` (and `build` for the
  manifest). The stage is one PR targeting `main`, assigned to Emanuel, who merges it; nobody else does.

## Decisions taken in this plan

Emanuel reads these before any code.

1. **Two header-only libraries from vcpkg.** JSON is nlohmann-json 3.12.0 (MIT): it parses, dumps and applies JSON
   Patch (RFC 6902) atomically, which `muworld apply` needs. Looked at: glaze 9.0.0 (it has JSON Patch, but it is a
   C++23 library and the repo is C++20), simdjson (reads only), RapidJSON (no JSON Patch). SHA-256 is picosha2 1.0.1
   (MIT, one header). Looked at: OpenSSL (heavy for one hash), hash-library (a compiled static library), mbedTLS and
   libsodium (whole crypto libraries). Both go in the main manifest with pinned overrides, as CLI11 is: `EditorLib`
   and `muworld` build with the client in today's CI, without Qt. `MU_BUILD_EDITOR` stays for stage 4's Qt targets.
2. **The document is the whole install.** The project is a whole install (the spec's call), and three of its files
   hold every map, so `Document` loads all of it: the 18 world folders the server loads (`World1` to `World12`, 19,
   25, 31, 32, 34, 35: each folder's `.map`, `.att`, `.obj`, `TerrainHeight.OZB` and the server's `Terrain<N>.att`),
   `MonsterSetBase.txt`, `gate.txt`, `Gate.bmd` and `Monster.txt` (read only). About 10 MB in memory. A world is
   named by its folder number; its maps come from `Maps::WorldFolderNumber`. A file the originals lack is an absent
   layer (`World6` has no `TerrainHeight.OZB`): `info` lists it and a tool that needs it refuses. `TerrainLight.OZJ`
   is not loaded: nothing paints it before stage 6. The variants by game state (`EncTerrain312.att`,
   `EncTerrain351.att` and `352`, `TerrainLight1/2`) are not edited either: stage 6, with the per-map behavior.
3. **Undo restores text lines.** Stage 2's `ScriptRows::Erase` forgets the line it removes, so an erased spawn put
   back would lose its comment. `Erase` now returns the row (`ScriptRow`) and `Restore` puts it back with its line,
   so reverting an erase gives the file's bytes back. A set reverted to the file's value gets the file's text back
   already (the writer compares with the token).
4. **Checks compare with the originals.** The originals already break several rules (see Findings: 45 objects of
   World9 with no model, 40,057 cells of World31 whose two copies differ, a gate to map 36). Export would never run if those blocked
   it, so `Checks` runs on the project and on the originals and a finding is new when the originals have none with
   the same code and identity (the values its rule reads, never the row number, so an edit to another field of a row
   that breaks a rule in the originals adds nothing). Only new errors stop export; `muworld
   check` lists the new ones, and `--all` adds the old ones marked `"original": true`. This also covers the spec's
   "a cell the editor changed where the copies now differ": untouched cells differ in the originals already.
5. **What the checks read from the server.** Fixed spawns (arrangements 0 and 4) are not checked for walkability:
   the GameServer puts them where the row says (`GetPosition`, `0x40cbb0`), and 208 of the clean copy's stand on
   blocked cells on purpose (NPCs on `0x05`, the event gates of maps 11 to 16 on `0x08`). Areas (1 and 3) and the
   random spot (2) are checked as `GetPosition` reads a cell: free is `0x01`, `0x04` and `0x08` clear, inside
   `GetAttr`'s bounds (with the header's width and height `FF FF`, column and row 255 are blocked). The spot moves by
   up to 3 cells at load and `GetPosition` looks up to 3 cells around that, so its check looks at the 13 × 13
   square. A gate's target is checked on the target's map, where the player lands, with `0x04` and `0x08`; the GameServer's
   `GetGate` (`0x491500`) tests the map the player leaves, a bug the check does not copy. The monster table is the
   repack's: `0x2000` records of 10 bytes, type a WORD, the rest bytes, stopping at `0x1fff` (`CARGA_MYDLL_EN_GS.md`).
   `CGateC` keeps every `gate.txt` field in a BYTE (`gs_classes.h`), so the gate checks read the low bytes and a
   value over 255 is `GATE_VALUE_TRUNCATED` (gate 87's level 280 in the originals).
6. **The brushes' formulas** (the spec leaves the falloff to the builder). Positions are world units, 100 per cell.
   Heights and the alpha are per vertex, at `(100x, 100y)`; tiles and attributes per cell, at its center
   `(100x + 50, 100y + 50)`. A dab at point `p` weighs a vertex `w = (1 − d²/r²)²` when `d² < r²`, else 0, and takes
   in a cell when its center's `d² < r²`. A stroke works on a float copy of what it touches, dab after dab in the
   path's order, and rounds once at the end (`std::lround`, clamped to 0..255): bytes are what the file stores.
7. **Export's folder.** `<out>/client/` holds the changed client files at their paths inside `Data`, `<out>/server/`
   the server's at their paths inside its data folder, and `<out>/muworld-export.json` says which project wrote them;
   a folder that exists is used only when it is empty or holds that file of the same project. The paths are the ones
   found in the originals (`Client/assets/Data` has `world1/` and `World7/`, `Object1/` and `object4/`), so the
   export lands on the same files on Linux too, where `Data::ResolveDataPath` prefers an exact match.
8. **`muworld`'s JSON view and patches.** Objects, spawns and gates are JSON (Task 7). `apply` takes RFC 6902 with
   `test`, `replace`, `add` and `remove`: unlike `mutools`, which edits fixed tables with `test` and `replace`, here
   rows come and go. Cells are readable (`get`) and not patchable: painting stays in the window. A float that is not
   finite is the string of its bits (`"0x7FC00000"`), so Devias' two NaN positions survive a round trip.
9. **What waits.** The free-slot check (a model put in a slot a map script or the family's specials also use) comes
   with the first command that puts a model in a slot; stage 3 has none. Tools for spawns and gates by click come
   with the window (stage 4); stage 3 has their commands and `muworld apply`. The commands report the files they
   changed; stage 4 adds what its views need to redraw.

## Findings (measured 2026-11-28 on `Client/assets/Data` and `Client/assets/ServerData`)

- The server loads maps 0 to 24, 30, 31, 33 and 34 (MyDll: `Terrain1` to `Terrain11` for 0 to 10, `Terrain12` for 11
  to 17, `Terrain19` for 18 to 23, `Terrain25`, `31`, `32`, `34` and `35` for 24, 30, 31, 33 and 34); maps 25 to 29
  and 32 have no attributes on the server. Each of those files' number is the client's world folder of its maps.
- `MonsterSetBase.txt`: 3,390 rows (277, 85, 2,311, 31 and 686 by arrangement), 5,651 monsters once counts expand
  (the table holds 8,191). Fixed rows on cells with `0x04` or `0x08`: 40 of arrangement 0 and 168 of arrangement 4.
  Two rows of arrangement 1 have y 881 and 884: the server keeps the low byte, 113 and 116, and with `GetPosition`'s
  clamp of a width or height below 1 each area has one free cell, (222, 113) and (225, 116) of `Terrain3.att`; 3 rows
  of arrangement 2 have no free cell in their 7 × 7 square (2 in the 13 × 13 the two random shifts can reach); 16 rows
  have direction −2. Every type is in `Monster.txt`, every map is loaded.
- Gates: 122 on the server, 125 in `Gate.bmd` (a record of nine zeros is no gate). Gate 116 targets map 36 on both
  sides. No target is missing or fully blocked; 26 server and 19 client targets are partly blocked.
- Objects: 57,191 in the 18 worlds. Types with no model file: World2 60 (9 objects), World4 43, World5 40, World7
  −515, World9 35 (38), 38 (6) and 3, World12 37 (9), World31 35, World35 79 and 80. None is outside the grid: the 69
  with x or y between −508 and 0 (World1 1, World2 1, World31 58, World34 5, World35 4) get sector 0, because
  `0x606660` truncates toward 0, and are created, as World3's two NaN positions are (Q-C186).
- The cell the original checks in worlds 1 to 5 (Q-C26, `0x5f863c`), as a WORD: map 0 cell (135, 123) = 5, map 1
  (227, 120) = 4, map 2 (208, 55) = 5, map 3 (186, 119) = 5, map 4 (193, 75) = 5; the repo's files pass.
- Cells whose `0x01`, `0x04` or `0x08` differ between the client's and the server's copy: World1 247, World3 44,
  World5 8, World7 88, World12 1, World19 714, World31 40,057, World32 50,214, World34 53, World35 17,421; none in
  the other eight.

## Review Focus

1. **Undo of an erased text row:** the line comes back with its comment and line ending, also for the first and last
   row of a section and for a row that was new. Tests: `RestoresAnErasedRowWithItsComment` and
   `ErasingANewRowAndRestoringItWritesTheSameLine` (Task 1), `EraseSpawnRevertsToTheSameBytes` (Task 3).
2. **A patch that fails halfway** leaves the project as it was: no file saved, no half of the edit. Test:
   `AFailingOperationUndoesTheOnesBefore` (Task 8).
3. **Originals with mixed case** (`world1/` and `World7/`): the project copies and the export land on the originals'
   own paths. Test: `ExportUsesTheOriginalsPaths` (Task 6).
4. **The originals' own problems** do not block export, but an edit that makes an untouched row break (a wall
   painted over an area spawn) does. Tests: `AFindingTheOriginalsHaveIsNotNew` and `AWallUnderAnAreaSpawnIsNew`
   (Task 5).
5. **A brush at the grid's edge** (a dab at (0, 0) or past (25,600, 25,600)) touches only cells inside the grid and its
   undo restores them. Test: `ABrushAtTheEdgeStaysInTheGrid` (Task 4).

## File structure

```text
vcpkg.json, Client/CMakeLists.txt                     nlohmann-json, picosha2; EditorLib without editor/App; muworld
Client/modules.tsv                                    + editor/Document, Tools, Checks, Project, Cli, App
Client/src/editor/ServerData/ScriptRows.{h,cpp}       Erase returns the row, Restore puts it back (Task 1)
Client/src/editor/ServerData/{MonsterSetBaseFile,GateFile}.{h,cpp}   RestoreSpawn, RestoreGate
Client/src/editor/ServerData/ServerMaps.{h,cpp}       MyDll's map table
Client/src/editor/Document/                           DocumentFile, DocumentState, LoadDocument, Command, Document,
                                                      CellCommands, ObjectCommands, SpawnCommands, GateCommands
Client/src/editor/Tools/                              Brush, Sculpt, PaintTiles, PaintAttributes, Placement
Client/src/editor/Checks/                             Finding, FindingCodes, ObjectChecks, SpawnChecks, GateChecks,
                                                      CellChecks, FileChecks, RunChecks
Client/src/editor/Project/                            Sha256, ProjectManifest, InstallReader, Project, Export,
                                                      RoundTrip
Client/src/editor/Cli/                                ErrorCode, Envelope, JsonView, Describe, Commands, PatchApply, Run
Client/src/editor/App/MuWorldMain.cpp                 muworld's main
Client/tests/editor/                                  test_*.cpp per file, support/SmallInstall.{h,cpp}
.claude/skills/muret-world/SKILL.md                   the agents' manual, recipes run as tests (Task 9)
```

Running tests: configure again after adding a file, then build the test's target and run its suite
(`cmake --build --preset linux-x64-debug --target test_document && ctest --preset linux-x64-debug -R
'^DocumentTest\.'`). The cloud container builds with the stub recipe of the project memory (`cloud-container-build`),
plus clones of `nlohmann/json` v3.12.0 and `okdshin/PicoSHA2` v1.0.1 behind fake config files; CI (GCC and MSVC) is
the final word.

---

### Task 1: Server files ready for undo

**Files:**
- Create: `Client/src/editor/ServerData/ServerMaps.{h,cpp}`, `Client/tests/editor/test_server_maps.cpp`,
  `test_script_rows.cpp`
- Modify: `Client/src/editor/ServerData/ScriptRows.{h,cpp}`, `MonsterSetBaseFile.{h,cpp}`, `GateFile.{h,cpp}`,
  `Client/tests/editor/test_monster_set_base_file.cpp`, `test_gate_file.cpp`

**Interfaces:**
- Produces: `struct ScriptRow { std::vector<int> values; std::pair<std::size_t, std::size_t> line{}; std::vector<ScriptToken> numbers; };`
  (stage 2's private `Row`, now public and opaque to callers: only `Restore` reads it);
  `ScriptRow ScriptRows::Erase(std::size_t group, std::size_t index);`,
  `void ScriptRows::Restore(std::size_t group, std::size_t index, ScriptRow row);` (puts it back at `index`; a row
  from the file takes its line back out of the erased lines, so the write copies it again);
  `ScriptRow MonsterSetBaseFile::EraseSpawn(std::size_t section, std::size_t index);`,
  `void MonsterSetBaseFile::RestoreSpawn(std::size_t section, std::size_t index, ScriptRow row);`,
  `ScriptRow GateFile::EraseGate(std::size_t index);`, `void GateFile::RestoreGate(std::size_t index, ScriptRow row);`,
  `friend bool operator==(const MonsterSetBaseSection&, const MonsterSetBaseSection&) = default;`
- Produces: `[[nodiscard]] std::optional<std::uint8_t> ServerAttributesNumber(int map) noexcept;` (the `N` of the
  `Terrain<N>.att` MyDll loads for `map`, the Findings' table; `std::nullopt` for a map it does not load) and
  `inline constexpr std::array<std::uint8_t, 18> ServerAttributesNumbers{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 19, 25, 31, 32, 34, 35};`

- [ ] **Step 1: Write the failing tests.** `ScriptRowsTest` on a three-row file with CRLF and a comment on each row:
  - `RestoresAnErasedRowWithItsComment`: `Erase(0, 1)` then `Restore(0, 1, row)` writes the file's bytes.
  - `RestoresTheFirstAndTheLastRow`: the same for rows 0 and 2.
  - `ErasingANewRowAndRestoringItWritesTheSameLine`: `Insert`, `Write` (bytes A), `Erase`, `Restore`: bytes A again.
  - `RestoresAfterAnotherEdit`: `Erase(0, 1)`, `SetValues(0, 0, ...)`, `Restore(0, 1, row)`: only row 0's number
    changed.
  `MonsterSetBaseFileTest.RestoresAnErasedSpawn` and `GateFileTest.RestoresAnErasedGate`: the file's bytes and
  `Sections()` / `Gates()` as read. `ServerMapsTest.FollowsMyDllsTable`: 0 → 1, 10 → 11, 11 and 17 → 12, 18 and 23 →
  19, 24 → 25, 25 → none, 29 → none, 30 → 31, 31 → 32, 32 → none, 33 → 34, 34 → 35, 35 → none, −1 → none.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then the stage 2 suites
  (`ctest -R 'ServerData|ScriptRows|MonsterSetBase|GateFile|ServerMaps|GoldenServerFiles'`).
- [ ] **Step 3: Commit** `feat(editor): restore an erased row of a server text file`.

### Task 2: The document's state, loaded and written as bytes

**Files:**
- Create: `Client/src/editor/Document/DocumentFile.{h,cpp}`, `DocumentState.h`, `LoadDocument.{h,cpp}`,
  `Client/tests/editor/support/SmallInstall.{h,cpp}`, `Client/tests/editor/test_document_file.cpp`,
  `test_load_document.cpp`
- Modify: `Client/modules.tsv` (`editor/Document	editor	12	editor/Document/**	*layer<12;editor/ServerData	the
  install being edited: worlds, spawns, gates; commands and undo`), `Client/tests/editor/CMakeLists.txt` (a static
  `EditorTestSupport` from `support/*.cpp`, linked by every editor test)

**Interfaces:**
- Produces (`namespace Client::Document`):
  `enum class FileKind : std::uint8_t { Mapping, Attributes, Objects, Heights, ServerAttributes, Spawns, ServerGates, ClientGates, MonsterTypes };`
  `enum class Side : std::uint8_t { Client, Server };`
  `struct DocumentFile { FileKind kind = FileKind::Mapping; std::uint8_t world = 0; friend auto operator<=>(const DocumentFile&, const DocumentFile&) = default; };`
  (`world` only for the five per-world kinds, 0 otherwise);
  `[[nodiscard]] Side SideOf(FileKind kind) noexcept;`
  `[[nodiscard]] std::string OriginalName(DocumentFile file);` — as the original asks for it, with `\`:
  `World1\EncTerrain1.map`, `.att`, `.obj`, `World1\TerrainHeight.OZB` (`0x6d12e8`'s format), `Terrain1.att`,
  `MonsterSetBase.txt`, `gate.txt`, `Gate.bmd`, `Monster.txt`;
  `[[nodiscard]] std::vector<std::uint8_t> MapsOf(std::uint8_t world);` (the maps of `Maps::OriginalMaps` below 54
  whose `Maps::WorldFolderNumber` is `world`).
- Produces: `struct World { std::uint8_t number = 0; std::unique_ptr<Data::Terrain::TerrainMappingFile> mapping; std::unique_ptr<Data::Terrain::TerrainAttributesFile> attributes; std::optional<Data::Terrain::TerrainObjectsFile> objects; std::unique_ptr<Data::Terrain::TerrainHeightsFile> heights; std::unique_ptr<ServerData::ServerAttributesFile> serverAttributes; std::bitset<Assets::WorldModelCount> models; };`
  (a null layer is a file the originals lack; `models` holds the object types whose model file the originals have);
  `struct DocumentState { std::map<std::uint8_t, World> worlds; ServerData::MonsterSetBaseFile spawns; ServerData::GateFile serverGates; Tables::GateTableFile clientGates; std::vector<ServerData::MonsterType> monsterTypes; };`
- Produces: `struct WorldBytes { std::uint8_t number = 0; std::optional<std::vector<std::byte>> mapping, attributes, objects, heights, serverAttributes; std::bitset<Assets::WorldModelCount> models; };`
  `struct InstallBytes { std::vector<WorldBytes> worlds; std::vector<std::byte> spawns, serverGates, clientGates, monsterTypes; };`
  `struct LoadError { DocumentFile file; Data::DataError error; };`
  `Core::Expected<DocumentState, LoadError> LoadDocumentState(const InstallBytes& bytes);`
  `Core::Expected<std::vector<std::byte>, Data::DataError> WriteDocumentFile(const DocumentState& state, DocumentFile file);`
  (`assert`s the layer is present and the kind is not `MonsterTypes`; the `.obj`'s int16 limit is its `DataError`).
- Produces (tests): `Document::DocumentState Tests::SmallInstall();` — World 1 alone: tiles 0, alpha 0, heights
  100, client and server attributes 0 (server header `00 FF FF`) but cell (135, 123), Q-C26's, at 5 on both sides,
  `models` 0 to 9, two objects
  (type 3 at (1050, 1050, 150) angle 0 scale 1, type 5 at (2050, 2050, 150)); spawns
  `"0\r\n1 0 0 120 120 2 //npc\r\nend\r\n1\r\n3 0 30 100 100 110 110 -1 5\r\nend\r\n2\r\n4 0 30 130 130 -1\r\nend\r\n4\r\n131 0 0 14 75 1\r\nend\r\n"`;
  gates `"1 1 0 120 120 122 122 2 1 0 //in\r\n2 2 0 140 140 141 141 0 1 0 //out\r\n"` and the same two in
  `clientGates`; monster types 1, 3, 4 and 131. Every check test starts from it and breaks one rule.

- [ ] **Step 1: Write the failing tests.** `DocumentFileTest`: `NamesEachFileAsTheOriginalAsks` (one case per kind),
  `TellsTheSides`, `MapsOfAWorld` (World12 → 11 to 17, World10 → 9 and 32, World25 → 24 to 29 and 36).
  `LoadDocumentTest` on bytes written from `SmallInstall()`: `LoadsWhatItIsGiven`, `AnAbsentFileIsAnAbsentLayer`,
  `ACorruptFileNamesItself` (a 10-byte `.map` gives `LoadError{Mapping, 1}` with `FileTooShort`),
  `WritesEveryFileBackTheSame` (each present file of each kind).
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then `check_layers.py` and
  `misc-include-cleaner` on the new files.
- [ ] **Step 3: Commit** `feat(editor): load and write the install being edited`.

### Task 3: Commands and the undo stack

**Files:**
- Create: `Client/src/editor/Document/Command.h`, `Document.{h,cpp}`, `CellCommands.{h,cpp}`,
  `ObjectCommands.{h,cpp}`, `SpawnCommands.{h,cpp}`, `GateCommands.{h,cpp}`, `Client/tests/editor/test_document.cpp`,
  `test_cell_commands.cpp`, `test_object_commands.cpp`, `test_spawn_commands.cpp`, `test_gate_commands.cpp`

**Interfaces:**
- Consumes: Task 1's `EraseSpawn`/`RestoreSpawn`, `EraseGate`/`RestoreGate`; Task 2's state.
- Produces: `struct DocumentChange { std::vector<DocumentFile> files; };`
  `class Command { public: virtual ~Command() = default; virtual DocumentChange Apply(DocumentState& state) = 0; virtual DocumentChange Revert(DocumentState& state) = 0; [[nodiscard]] virtual std::string Describe() const = 0; };`
  (copy and move deleted, default constructor protected). An index or a layer a command does not find is a
  programming error (`assert`): callers validate.
- Produces: `class Document { public: explicit Document(DocumentState state); [[nodiscard]] const DocumentState& State() const; DocumentChange Execute(std::unique_ptr<Command> command); std::optional<DocumentChange> Undo(); std::optional<DocumentChange> Redo(); [[nodiscard]] std::vector<std::string> History() const; [[nodiscard]] std::size_t Position() const; [[nodiscard]] const std::set<DocumentFile>& Changed() const; void MarkSaved(); };`
  (`Execute` applies and drops the redo tail; `Changed` gathers every file a change named since construction or the
  last `MarkSaved`, undo and redo included; `History` describes the commands oldest first, `Position` counts the
  applied ones).
- Produces: `enum class CellLayer : std::uint8_t { Heights, Tiles1, Tiles2, Alpha, ClientAttributes, ServerAttributes };`
  `struct CellRect { int left = 0; int top = 0; int right = 0; int bottom = 0; };` (half-open, inside 0..256);
  `struct CellPatch { CellLayer layer = CellLayer::Heights; CellRect rect; std::vector<std::uint8_t> before; std::vector<std::uint8_t> after; };`
  (row by row; the client attributes are the low bytes, the high bytes of a two-byte file never change);
  `[[nodiscard]] std::vector<std::uint8_t> ReadCells(const World& world, CellLayer layer, CellRect rect);`
  `class CellsCommand final : public Command` with `CellsCommand(std::uint8_t world, std::vector<CellPatch> patches, std::string description);`
- Produces: `class InsertObject final : public Command` (`std::uint8_t world, std::size_t index, Data::Terrain::TerrainObject object`),
  `EraseObject` (`world, index`; keeps the object at `Apply`), `SetObject` (`world, index, object`; keeps the old one);
  `InsertSpawn`, `EraseSpawn` (keeps the `ScriptRow`), `SetSpawn` (`std::size_t section, std::size_t index, ServerData::MonsterSpawn spawn`);
  `struct GateSides { std::optional<ServerData::ServerGate> server; std::optional<Tables::GateRecord> client; };`
  `[[nodiscard]] GateSides GateOf(const DocumentState& state, int number);` (a client record of nine zeros is none);
  `class SetGate final : public Command` (`int number, GateSides after`: a side that appears is inserted, on the
  server after the last gate with a lower number; one that goes is erased, its row kept; one that stays is set);
  `class CommandList final : public Command` (`std::vector<std::unique_ptr<Command>> commands, std::string description`:
  applies in order, reverts in reverse, names every file once).

- [ ] **Step 1: Write the failing tests.** A helper writes every present file of a state (`WriteDocumentFile`) into a
  `std::map<DocumentFile, std::vector<std::byte>>`; "reverts to the same bytes" compares that map before `Execute` and
  after `Undo`, on `SmallInstall()`:
  - `DocumentTest`: `ExecuteAppliesAndUndoReverts`, `RedoAppliesAgain`, `ExecuteDropsTheRedoTail`,
    `UndoWithNothingToUndoIsEmpty`, `ChangedNamesTheFilesUntilMarkSaved`, `HistoryDescribesEachCommand`.
  - `CellCommandsTest`: `HeightsRevertToTheSameBytes`, and the same for each layer; `TheHighBytesStay` (a two-byte
    `.att` world: the high bytes are written back unchanged after a client-attribute patch);
    `TwoLayersInOneCommandNameTwoFiles`.
  - `ObjectCommandsTest`: `InsertRevertsToTheSameBytes`, `EraseRevertsToTheSameBytes`, `SetRevertsToTheSameBytes`,
    `SetKeepsTheBitsOfANan` (a position of `0x7FC00001` comes back with those bits after undo).
  - `SpawnCommandsTest`: `InsertSpawnRevertsToTheSameBytes`, `EraseSpawnRevertsToTheSameBytes` (the `//npc` comment
    comes back), `SetSpawnRevertsToTheSameBytes`, `UndoingTwoErasesInASectionRestoresBoth`.
  - `GateCommandsTest`: `SetChangesBothSides`, `ANewGateGoesToBothAndRevertsToTheSameBytes`,
    `RemovingASideRevertsToTheSameBytes`, `TheServerKeepsItsGatesInOrder` (gate 3 goes after gate 2, gate 0 before
    gate 1), `GateOfReadsANineZeroRecordAsNone`.
  - `CommandListTest`: `RevertsInReverse` (insert at 0 then set 0, undone: the bytes before).
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass.**
- [ ] **Step 3: Commit** `feat(editor): change the document only through commands that undo exactly`.

### Task 4: Brushes and placement

**Files:**
- Create: `Client/src/editor/Tools/Brush.{h,cpp}`, `Sculpt.{h,cpp}`, `PaintTiles.{h,cpp}`, `PaintAttributes.{h,cpp}`,
  `Placement.{h,cpp}`, `Client/tests/editor/test_brush.cpp`, `test_sculpt.cpp`, `test_paint_tiles.cpp`,
  `test_paint_attributes.cpp`, `test_placement.cpp`
- Modify: `Client/modules.tsv` (`editor/Tools	editor	12	editor/Tools/**	*layer<12;editor/Document;editor/ServerData
  brushes and placement as commands, without input or drawing`)

**Interfaces:**
- Consumes: Task 3's commands and `ReadCells`.
- Produces (`namespace Client::Tools`): `enum class ToolError : std::uint8_t { LayerMissing, InvalidBrush, IndexOutOfRange };`
  `using ToolResult = Core::Expected<std::unique_ptr<Document::Command>, ToolError>;` (a null command: the intent
  changes nothing); `[[nodiscard]] float BrushWeight(float squaredDistance, float radius) noexcept;` (decision 6);
  `[[nodiscard]] Document::CellRect DabBounds(std::span<const glm::vec2> path, float radius, bool vertices);` (clipped
  to the grid).
- Produces: `enum class SculptMode : std::uint8_t { Raise, Lower, Smooth, Flatten, Set };`
  `struct SculptBrush { SculptMode mode = SculptMode::Raise; float radius = 0.0f; float strength = 0.0f; std::uint8_t target = 0; };`
  `ToolResult Sculpt(const Document::World& world, const SculptBrush& brush, std::span<const glm::vec2> path);`
  Per dab and vertex with weight `w`: Raise `h += s·w`, Lower `h −= s·w` (`s ≥ 0`, in height bytes); Set
  `h += (target − h)·min(1, s·w)`; Flatten the same with `target` the byte at the vertex nearest `path[0]` before the
  stroke; Smooth `h += (m − h)·min(1, s·w)`, `m` the mean of the 3 × 3 vertices around it inside the grid, taken from
  the copy as the dab found it (`0 ≤ s ≤ 1` for the last three).
- Produces: `enum class TileLayer : std::uint8_t { Base, Overlay };`
  `struct TileBrush { TileLayer layer = TileLayer::Base; std::uint8_t tile = 0; float radius = 0.0f; float strength = 0.0f; };`
  `ToolResult PaintTiles(const Document::World& world, const TileBrush& brush, std::span<const glm::vec2> path);`
  Base: the cells taken in get `tile` in layer 1. Overlay: they get `tile` in layer 2, and each vertex with weight
  `w` moves its alpha towards 255 (strength above 0) or 0 (below 0) by `min(1, |s|·w)` (`−1 ≤ s ≤ 1`, not 0).
- Produces: `inline constexpr std::uint8_t PaintableAttributeBits = 0x7D;` (never `0x02` or `0x80`);
  `enum class AttributeSides : std::uint8_t { Both, Client, Server };`
  `struct AttributeBrush { std::uint8_t set = 0; std::uint8_t clear = 0; float radius = 0.0f; AttributeSides sides = AttributeSides::Both; };`
  `ToolResult PaintAttributes(const Document::World& world, const AttributeBrush& brush, std::span<const glm::vec2> path);`
  (a cell taken in: client `(c | set) & ~clear`, server `ServerData::ServerCellAfterStroke(s, set, clear)`; bits
  outside `PaintableAttributeBits`, or in both `set` and `clear`, are `InvalidBrush`).
- Produces: `struct Snap { bool ground = false; float grid = 0.0f; };`
  `[[nodiscard]] std::optional<float> GroundHeight(const Document::World& world, float x, float y);` (the game's
  views made by `LoadTerrainHeights` and `LoadTerrainAttributes` from the files' bytes, asked through
  `Terrain::TerrainHeightAt`, `0x5f93c0`; `std::nullopt` without heights or attributes);
  `[[nodiscard]] glm::vec2 SnapToGrid(glm::vec2 position, float step) noexcept;` (the nearest multiple of `step`);
  `ToolResult PlaceObject(const Document::World& world, Data::Terrain::TerrainObject object, Snap snap);` (appended);
  `ToolResult MoveObjects(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap);`
  `ToolResult CopyObjects(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap);`
  (the copies appended in the indices' order); `ToolResult DeleteObjects(const Document::World& world, std::span<const std::size_t> indices);`
  (erased from the highest index down; repeated indices count once). Rotating and scaling are a `Document::SetObject`
  with the new angle or scale: no tool adds anything to them.

- [ ] **Step 1: Write the failing tests** on `SmallInstall()`'s World 1 (heights 100, all flat):
  - `BrushTest`: `WeighsOneAtTheCenterAndZeroAtTheRadius`, `WeighsAQuarterAtHalfTheSquaredRadius`.
  - `SculptTest`: `RaisesWithTheFalloff` (Raise, radius 200, strength 10, path {(1000, 1000)}: vertex (10, 10) 110,
    (11, 10) 106, (11, 11) 103, (12, 10) 100), `LowersTheSameWay` (94 at (11, 10)), `SetsTowardsTheTarget` (Set 160,
    strength 1, radius 100: (10, 10) 160, (11, 10) 100), `FlattensToTheFirstPoint`, `SmoothsTowardsTheMean` (a
    single 200 at (10, 10), Smooth strength 1 radius 100: (10, 10) becomes 111), `RoundsOnceAtTheEnd` (ten dabs of
    Raise 0.3 at the same point give 103, not 100), `ClampsToAByte`, `ABrushAtTheEdgeStaysInTheGrid` (dabs at (0, 0)
    and (25,600, 25,600) radius 300: the command's rectangles stay inside 0..256 and its undo restores the bytes),
    `NothingChangesGivesNoCommand`, `NoHeightsIsLayerMissing`, `ANonPositiveRadiusIsInvalid`.
  - `PaintTilesTest`: `PaintsTheBaseLayerInsideTheRadius` (radius 50 at (1050, 1050): cell (10, 10) only),
    `PaintsTheOverlayAndRaisesTheAlpha`, `ANegativeStrengthLowersTheAlpha`.
  - `PaintAttributesTest`: `WritesBothCopies` (set `0x04`: client and server `0x04`), `TheServerGetsOnlyItsBits`
    (set `0x10`: client `0x10`, server unchanged), `OneSideOnly`, `ClearsABit`, `RefusesBitTwoAndBitEight`,
    `RefusesTheSameBitSetAndCleared`.
  - `PlacementTest`: `GroundHeightIsTheGamesHeight` (150 on flat heights of 100), `SnapsToTheGrid` ((1049, 1151) step
    100 → (1000, 1200)), `PlacesAnObjectOnTheGround`, `MovesObjectsByAnOffset`, `CopiesObjects`,
    `DeletesObjectsFromTheHighestIndex`, `AnIndexOutOfRangeIsRefused`.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass.**
- [ ] **Step 3: Commit** `feat(editor): sculpt, paint and place as commands`.

### Task 5: The checks

**Files:**
- Create: `Client/src/editor/Checks/Finding.h`, `FindingCodes.h`, `ObjectChecks.{h,cpp}`, `SpawnChecks.{h,cpp}`,
  `GateChecks.{h,cpp}`, `CellChecks.{h,cpp}`, `FileChecks.{h,cpp}`, `RunChecks.{h,cpp}`,
  `Client/tests/editor/test_object_checks.cpp`, `test_spawn_checks.cpp`, `test_gate_checks.cpp`,
  `test_cell_checks.cpp`, `test_file_checks.cpp`, `test_run_checks.cpp`
- Modify: `Client/modules.tsv` (`editor/Checks	editor	12	editor/Checks/**	*layer<12;editor/Document;editor/ServerData
  the rules that find problems before export`), `Client/src/game/WorldObjects/WorldObjects.h` (`GAME_API` on
  `SectorOf`, so the check uses `0x606660`'s own rule)

**Interfaces:**
- Produces (`namespace Client::Checks`): `enum class Severity : std::uint8_t { Error, Warning };`
  `struct ObjectPlace { std::uint8_t world = 0; std::size_t index = 0; };`
  `struct SpawnPlace { std::size_t section = 0; std::size_t index = 0; };`
  `struct GatePlace { int number = 0; Document::Side side = Document::Side::Server; };`
  `struct CellPlace { std::uint8_t world = 0; std::uint8_t x = 0; std::uint8_t y = 0; };`
  `struct FilePlace { Document::DocumentFile file; };`
  `using Place = std::variant<ObjectPlace, SpawnPlace, GatePlace, CellPlace, FilePlace>;`
  `struct Finding { std::string_view code; Severity severity = Severity::Error; Place place; std::string message; std::string identity; };`
  (`identity` is the thing's own values as text: an object's world, type and position bits; a spawn's every field; a
  gate's side, number and fields; a cell's world and coordinates; a file's name);
  `[[nodiscard]] std::vector<Finding> RunChecks(const Document::DocumentState& state);`
  `[[nodiscard]] std::vector<Finding> NewFindings(std::span<const Finding> current, std::span<const Finding> original);`
- The rules (codes in `FindingCodes.h`, each a `std::string_view` constant):

| Code | Severity | When |
| --- | --- | --- |
| `OBJECT_MODEL_MISSING` | warning | the type has no model file in `models` (the game skips it, Q-C23) |
| `OBJECT_OUTSIDE_GRID` | warning | `SectorOf` gives −1 for x or y (`0x606660` does not create it) |
| `TOO_MANY_OBJECTS` | error | more objects than an int16 count |
| `SPAWN_TYPE_UNKNOWN` | error | the type is not in `Monster.txt` |
| `SPAWN_MAP_NOT_LOADED` | error | `ServerAttributesNumber(map)` is none |
| `SPAWN_VALUE_TRUNCATED` | error | map, distance, x, y (x2, y2 with an area) outside 0..255, the type outside 0..65,535, the direction outside −1..255 |
| `SPAWN_AREA_BLOCKED` | error | no free cell (decision 5) in `[x, x + max(x2 − x, 1)) × [y, y + max(y2 − y, 1))` (1, 3) or in the 13 × 13 square around (x, y) (2) |
| `TOO_MANY_SPAWNS` | error | the monsters, counts expanded (at least 1 a row), above 8,191 |
| `GATE_TARGET_MISSING` | error | `target` is not 0 and no gate of that number on the same side |
| `GATE_MAP_NOT_LOADED` | error | server side: the gate's or its target's map has no server attributes |
| `GATE_TARGET_BLOCKED` | error | no cell of the target's area (`[x1, x2) × [y1, y2)`, one cell when a side is 0, as `GetGate`) without `0x04` and `0x08` on the target's map, in that side's copy |
| `GATE_ONE_SIDE` | warning | the gate is on one side only |
| `ATTRIBUTE_SIDES_DIFFER` | warning | a cell's `0x01`, `0x04` or `0x08` differ between the client's and the server's copy |
| `DATA_ERROR_CELL` | error | maps 0 to 4: the cell of the Findings' table (with the high byte in a two-byte file) is not its value (Q-C26) |
| `FILE_NOT_WRITTEN_AS_READ` | error | `MonsterSetBase.txt` or `gate.txt`, written and read back, gives other rows (a number above 2²⁴ comes back rounded through the GameServer's float) |

- [ ] **Step 1: Write the failing tests**, one per rule, each on `SmallInstall()` with only that rule broken:
  `RunChecks` gives exactly that code at the expected place, and `RunChecks(SmallInstall())` gives none
  (`RunChecksTest.TheSmallInstallIsClean`). Also `SpawnChecksTest.AFixedSpawnOnABlockedCellIsFine`,
  `SpawnChecksTest.AnAreaWithOneFreeCellIsFine`, `GateChecksTest.ATargetOfZeroIsTheGateItself`,
  `CellChecksTest.ColumnTwoFiftyFiveIsBlockedOnTheServer` (an area spawn on x 255 only is `SPAWN_AREA_BLOCKED`), and
  `RunChecksTest.AFindingTheOriginalsHaveIsNotNew` (the same object outside the grid in both),
  `RunChecksTest.AWallUnderAnAreaSpawnIsNew` (a `CellsCommand` sets `0x04` over the whole area of the arrangement 1
  spawn: one new `SPAWN_AREA_BLOCKED`), `RunChecksTest.RenumberedRowsKeepTheirIdentity` (a spawn inserted before an
  old finding's row does not make it new).
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass.**
- [ ] **Step 3: Commit** `feat(editor): check an install and tell new findings from the originals'`.

### Task 6: The project: working copy, save and export

**Files:**
- Create: `Client/src/editor/Project/Sha256.{h,cpp}`, `ProjectManifest.{h,cpp}`, `InstallReader.{h,cpp}`,
  `Project.{h,cpp}`, `Export.{h,cpp}`, `RoundTrip.{h,cpp}`, `Client/tests/editor/support/CopyOrigins.{h,cpp}`,
  `Client/tests/editor/test_sha256.cpp`,
  `test_project_manifest.cpp`, `test_project.cpp`, `test_export.cpp`, `test_round_trip.cpp`,
  `test_golden_install.cpp`
- Modify: `vcpkg.json` (`nlohmann-json` and `picosha2`, with overrides `3.12.0#2` and `1.0.1`), `Client/CMakeLists.txt`
  (`find_package(nlohmann_json CONFIG REQUIRED)`, `find_path(PICOSHA2_INCLUDE_DIR picosha2.h REQUIRED)`; `EditorLib`
  links `nlohmann_json::nlohmann_json` PUBLIC and sees picosha2 PRIVATE), `Client/modules.tsv`
  (`editor/Project	editor	12	editor/Project/**	*layer<12;editor/Checks;editor/Document;editor/ServerData	the working
  copy: create, open, save, export; the only module that reads and writes files`)

**Interfaces:**
- Consumes: Task 2's `InstallBytes`, `LoadDocumentState`, `WriteDocumentFile`, `OriginalName`; Task 3's `Document`;
  Task 5's `RunChecks`, `NewFindings`.
- Produces (`namespace Client::Project`): `[[nodiscard]] std::string Sha256Hex(std::span<const std::byte> bytes);`
  (lowercase);
  `enum class ProjectErrorKind : std::uint8_t { NotFound, NotAProject, NotEmpty, Corrupt, StaleOriginal, ChecksFailed, Io };`
  `struct ProjectError { ProjectErrorKind kind = ProjectErrorKind::Io; std::string message; std::filesystem::path path; std::vector<Checks::Finding> findings; };`
  `struct Origins { std::filesystem::path clientData; std::filesystem::path serverData; };`
  `struct ProjectFile { Document::DocumentFile file; std::string relative; std::string originalSha256; };`
  (`relative` as found in the original, with `/`).
- Produces: the manifest `<project>/project.json`:
  `{"schema": 1, "client": {"data": "<absolute>", "files": {"world1/EncTerrain1.att": "<sha256>"}}, "server": {"data": "<absolute>", "files": {"MonsterSetBase.txt": "<sha256>"}}}`
  (`ReadManifest`/`WriteManifest` in `ProjectManifest.h`; another schema or a missing member is `Corrupt`).
- Produces: `class Project` with
  `static Core::Expected<Project, ProjectError> Create(const std::filesystem::path& folder, const Origins& origins);`
  (the folder is absent or empty, else `NotEmpty`; the origins load whole, else the first failure: `NotFound` for a
  required file, `Corrupt` for one that does not read; writes `project.json` and nothing else),
  `static Core::Expected<Project, ProjectError> Open(const std::filesystem::path& folder);`,
  `[[nodiscard]] const Origins& GetOrigins() const;`, `[[nodiscard]] const std::vector<ProjectFile>& Files() const;`,
  `Core::Expected<Document::Document, ProjectError> Load() const;` (each file from `client/` or `server/` when the
  project holds it, else from the original),
  `Core::Expected<Document::Document, ProjectError> LoadOriginals() const;`,
  `Core::Expected<void, ProjectError> Save(Document::Document& document);` (writes `Changed()` files, each to a
  temporary file renamed over the old one; a file entering the project records its original's SHA-256 first; then
  `project.json`, then `MarkSaved`),
  `Core::Expected<std::vector<ProjectFile>, ProjectError> StaleOriginals() const;`
  Required files: `Gate.bmd` in the client data, `MonsterSetBase.txt`, `gate.txt` and `Monster.txt` in the server's;
  the per-world files are optional (decision 2). Names resolve with `Data::ResolveDataPath` in both folders. `models`:
  Lorencia's from `Assets::LorenciaModelFiles()`, the others' `Object<N>\` + `Data::Models::ModelFileName("Object",
  k + 1)` for k from 0 to 159.
- Produces: `struct ExportedFile { Document::Side side = Document::Side::Client; std::string relative; };`
  `struct ExportResult { std::vector<ExportedFile> written; std::vector<Checks::Finding> warnings; };`
  `Core::Expected<ExportResult, ProjectError> Export(const Project& project, const std::filesystem::path& out, bool dryRun);`
  (decision 7, in this order: new error findings → `ChecksFailed` with them; a stale original → `StaleOriginal`
  naming it; a folder that is not empty and not this project's export → `NotEmpty`; then the files and
  `muworld-export.json`, `{"schema": 1, "project": "<absolute>", "files": [...]}`).
- Produces: `struct RoundTripReport { std::vector<std::string> same; std::vector<std::pair<std::string, std::size_t>> different; std::vector<std::pair<std::string, Data::DataError>> unreadable; };`
  (`different` with the first differing offset; a file its reader refuses is not "the same bytes") and
  `Core::Expected<RoundTripReport, ProjectError> RoundTripFolders(const std::filesystem::path& clientData, const std::optional<std::filesystem::path>& serverData);`
  (every `EncTerrain*.map`, `.att`, `.obj` and `TerrainHeight.OZB` in every `World*` folder, `Gate.bmd`, and on the
  server every 65,539-byte `Terrain*.att`, `MonsterSetBase.txt` and `gate.txt`).

- Produces (tests): `Project::Origins Tests::CopyOrigins(const std::filesystem::path& folder);` in
  `support/CopyOrigins.{h,cpp}`: copies from the repo's assets `world1/` and `World7/` with their four files each,
  `Gate.bmd`, and the server's `Terrain1.att`, `Terrain7.att`, `MonsterSetBase.txt`, `gate.txt` and `Monster.txt`,
  keeping the originals' names, so a test can change an original.

- [ ] **Step 1: Write the failing tests**, each project test on `CopyOrigins` in a `Tests::TemporaryFolder`:
  - `Sha256Test`: `HashesTheFipsVectors` (`""` → `e3b0c442…7852b855`, `"abc"` → `ba7816bf…f20015ad`, written whole in
    the test).
  - `ProjectManifestTest`: `WritesAndReadsBack`, `RefusesAnotherSchema`, `RefusesAMissingMember`.
  - `ProjectTest`: `CreateWritesOnlyTheManifest`, `CreateRefusesAFolderThatIsNotEmpty`,
    `CreateNamesAMissingRequiredFile`, `LoadReadsTheOriginalsUntilAnEdit`, `SaveCopiesOnlyTheChangedFiles` (a
    `SetObject` in World7: `client/World7/EncTerrain7.obj` exists and nothing else does), `SaveRecordsTheOriginalsHash`,
    `TheOriginalsNeverChange` (every original's SHA-256 before and after create, save and export),
    `ASecondSaveWritesOnlyWhatChangedSince`, `StaleOriginalsNamesAChangedOriginal`, `OpenRefusesAFolderWithoutAManifest`.
  - `ExportTest`: `WritesTheChangedFilesUnderClientAndServer`, `ExportUsesTheOriginalsPaths` (`client/world1/...`,
    not `World1`), `RefusesANewError` (a spawn of type 999: `ChecksFailed` with one finding, nothing written),
    `AnOldErrorDoesNotStopIt`, `StopsOnAStaleOriginal`, `RefusesAFolderItDidNotCreate`,
    `ReplacesItsOwnPreviousExport`, `DryRunWritesNothing`.
  - `RoundTripTest.TheCopiedOriginsComeBackTheSame`, `RoundTripTest.ReportsAFileThatDoesNotRead` (a `gate.txt` with
    a byte `0xFF` in a comment is in `unreadable` with `InvalidData`).
  - `GoldenInstall.EveryFileOfTheRepoComesBackTheSame`: `Project::Create` over `Client/assets/Data` and
    `Client/assets/ServerData` into a temporary folder, `Load`, then every present file's `WriteDocumentFile` equals
    its bytes on disk.
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**, then `check_layers.py` and
  `misc-include-cleaner` on the new files.
- [ ] **Step 3: Commit** `build(editor): add nlohmann-json and picosha2` (manifest and CMake) and
  `feat(editor): a project as a working copy of an install, with save and export`.

### Task 7: `muworld`: the envelope, the view and the read commands

**Files:**
- Create: `Client/src/editor/Cli/ErrorCode.{h,cpp}`, `Envelope.{h,cpp}`, `JsonView.{h,cpp}`, `Describe.{h,cpp}`,
  `Commands.{h,cpp}`, `Run.{h,cpp}`, `Client/src/editor/App/MuWorldMain.cpp`, `Client/tests/editor/test_json_view.cpp`,
  `test_muworld.cpp`
- Modify: `Client/CMakeLists.txt` (`EditorLib` leaves out `src/editor/App/` and links `CLI11::CLI11` PRIVATE;
  `add_executable(muworld src/editor/App/MuWorldMain.cpp)` linking `EditorLib`, in `bin/` like `Main`),
  `Client/modules.tsv` (`editor/Cli	editor	12	editor/Cli/**	*layer<12;editor/Checks;editor/Document;editor/Project;
  editor/ServerData	muworld's adapter: CLI11 and JSON` and `editor/App	editor	12	editor/App/**
  *layer<12;editor/Cli	the composition roots: muworld's main`)

**Interfaces:**
- Consumes: Task 6's `Project`, `Export`, `RoundTripFolders`; Task 5's findings.
- Produces (`namespace Client::Cli`):
  `enum class ErrorCode : std::uint8_t { Usage, InvalidValue, NotEditable, FileNotFound, PointerNotFound, NotAProject, CorruptFile, StaleFile, TestFailed, NotEmpty, ChecksFailed, IoError, InternalError };`
  `[[nodiscard]] std::string_view ErrorCodeName(ErrorCode code) noexcept;` (`USAGE`, `INVALID_VALUE`, … as
  `mutools` spells its own) and `[[nodiscard]] int ExitCodeOf(ErrorCode code) noexcept;` (2 for the first three, 20
  for the next three, 70 for `InternalError`, 30 for the rest).
- Produces: `int Run(std::span<const std::string> arguments, std::istream& in, std::ostream& out, std::ostream& err);`
  (the program name not included; one JSON line on `out` or on `err`; returns the exit code; the error's `input` is
  `{"command": "<name>", "arguments": [...]}` as received). `MuWorldMain.cpp` only builds the arguments from
  `CLI::App::ensure_utf8(argv)` and calls it.
- Produces (`JsonView.h`): the view, dumped with `error_handler_t::replace`:
  `/worlds/<N>` → `{"maps": [...], "missing": [the absent files' names], "objects": count}`;
  `/worlds/<N>/objects/<i>` → `{"type": int, "position": [x, y, z], "angle": [x, y, z], "scale": float}`;
  `/worlds/<N>/cells/<x>/<y>` → `{"height", "tile1", "tile2", "alpha", "client", "server"}` (null for an absent
  layer); `/spawns/<s>` → `{"arrangement": int, "spawns": [...]}`, each spawn `{"type", "map", "distance", "x", "y",
  "direction"}` plus `"x2", "y2", "count"` with an area; `/gates` → an object keyed by gate number, each
  `{"server": {...} | null, "client": {...} | null}` with `flag, map, x1, y1, x2, y2, target, direction, level`.
  A finite float is a number, any other the string `"0x"` and its eight hex digits; a string of that form reads back
  as those bits. Functions: `nlohmann::json ObjectsView(const Document::World&)`, `nlohmann::json ObjectView(const Data::Terrain::TerrainObject&)`,
  `Core::Expected<Data::Terrain::TerrainObject, std::string> ObjectFromView(const nlohmann::json&)`, the same pair for
  spawns (with the section's arrangement) and gate sides, `nlohmann::json SpawnsView(const ServerData::MonsterSetBaseFile&)`,
  `nlohmann::json GatesView(const Document::DocumentState&)`, `nlohmann::json CellView(const Document::World&, std::uint8_t x, std::uint8_t y)`,
  and `Core::Expected<nlohmann::json, ErrorCode> Resolve(const Document::DocumentState&, std::string_view pointer)`
  (builds only the root the pointer names).
- The commands' `data`:
  - `project create --data <dir> --server <dir> <project> [--dry-run]` → `{"project", "client", "server", "dry_run"}`.
  - `info <project>` → `{"project", "client", "server", "files": [{"side", "path", "original_sha256", "original_changed"}], "worlds": [...]}`,
    each world its `/worlds/<N>` view with `"world": N`.
  - `get <project> <pointer> [--limit N] [--offset K]` → `{"pointer", "value"}`, and for an array also `"total",
    "offset", "limit"` (limit 100 by default, at most 1,000).
  - `check <project> [--all] [--limit N] [--offset K]` → `{"findings": [{"code", "severity", "pointer", "message",
    "original"}], "total", "offset", "limit", "errors", "warnings"}`, paged as `get` (added by the final review);
    exit 1 when there is a new finding. A `Place` becomes the view's pointer (`/worlds/1/objects/17`,
    `/spawns/2/spawns/40`, `/gates/18/server`, `/worlds/31/cells/120/45`, `/files/gate.txt`).
  - `export <project> <out> [--dry-run]` → `{"out", "written": [{"side", "path"}], "dry_run"}`, the new warnings in
    the envelope's `warnings`.
  - `roundtrip <data> [--server <dir>]` → `{"same": n, "different": [{"path", "offset"}], "unreadable": [{"path", "error"}]}`;
    exit 1 when either list is not empty.
  - `muworld` alone or `--help` → the description: `{"name", "version", "brief", "commands": [{"name", "description", "parameters": [{"name", "type", "required", "description"}], "examples"}], "exit_codes", "error_codes"}`,
    built from the CLI11 app (its help flag replaced by ours); `<command> --help` → that command's entry; `--brief`
    → the paragraph the skill opens with (Task 9); `--version` → `{"version": "0.1.0"}`.
  `ProjectErrorKind` maps to `FileNotFound`, `NotAProject`, `NotEmpty`, `CorruptFile`, `StaleFile`, `ChecksFailed`
  and `IoError`; a CLI11 parse error is `Usage`; any other exception is `InternalError`.

- [ ] **Step 1: Write the failing tests.** `JsonViewTest`: `AnObjectRoundTripsThroughTheView`,
  `ANanIsTheStringOfItsBits` (and reads back to the same bits), `MinusZeroStaysMinusZero`,
  `ASpawnHasTheFieldsOfItsArrangement`, `AGateShowsBothSides` (`null` on the missing one), `ResolveBuildsOnlyItsRoot`,
  `ResolveRefusesAPointerOutsideTheView`. `MuWorldTest`, through `Run` with `std::stringstream`s on the small install
  of `Tests::CopyOrigins` (Task 6) in a temporary folder:
  - `TheDescriptionListsEveryCommand`, `ACommandsHelpIsItsEntry`, `VersionIsJson`.
  - `CreateThenInfo`, `CreateIntoAFolderThatIsNotEmptyIsNotEmpty` (code `NOT_EMPTY`, exit 30, on `err`, `out`
    empty, `input` as received), `InfoOnAFolderWithoutAManifestIsNotAProject` (exit 20), `AnUnknownCommandIsUsage`
    (exit 2).
  - `GetPagesAnArray` (`--limit 1 --offset 1` on World1's objects: one object, total 2870), `GetACell`,
    `GetAPointerThatIsNotThereIsPointerNotFound`.
  - `CheckOnAnUntouchedProjectHasNoNewFindings` (exit 0), `CheckAllMarksTheOriginals` (World1's object outside the
    grid, `"original": true`).
  - `ExportWritesNothingWithoutChanges`, `RoundtripOfTheCopiedOriginsIsTheSame`.
  - `EveryErrorCodeHasItsExitCode` (the table above, all thirteen).
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass**; build `muworld` and run
  `muworld info` on a project by hand once, to see the line on stdout.
- [ ] **Step 3: Commit** `feat(editor): muworld, the command line for agents`.

### Task 8: `muworld apply`

**Files:**
- Create: `Client/src/editor/Cli/PatchApply.{h,cpp}`, `Client/tests/editor/test_patch_apply.cpp`
- Modify: `Client/src/editor/Cli/Commands.cpp`, `Describe.cpp`

**Interfaces:**
- Consumes: Task 7's view; Task 3's commands; Task 6's `Project::Save`.
- Produces: `struct PatchChange { std::string op; std::string pointer; nlohmann::json before; nlohmann::json after; };`
  `struct PatchError { ErrorCode code = ErrorCode::InvalidValue; std::string message; std::string pointer; };`
  `Core::Expected<std::vector<PatchChange>, PatchError> ApplyPatch(Document::Document& document, const nlohmann::json& patch);`
  and the command `apply <project> <patch.json | -> [--dry-run]` → `{"changed", "changes": [{"op", "pointer", "old",
  "new"}], "dry_run"}` (`old` and `new` are the view's values at the pointer, `null` where there is none; `test`
  operations are not listed).

How `ApplyPatch` works (the part the signature does not decide):

1. The patch is an array of objects with `op` and `path` (and `value` for `test`, `replace` and `add`); `move`,
   `copy` or anything else is `InvalidValue` at `/<k>/op`.
2. Each operation, in order: its root (`/worlds/<N>/objects`, `/spawns`, `/gates`) is rendered from the document;
   any other path is `NotEditable` (cells, a world's summary, a section's `arrangement`, adding or removing a
   section). The single operation is applied to that root with `nlohmann::json::patch`; out_of_range 401, 403 and
   405 are `PointerNotFound`, other_error 501 is `TestFailed`, parse errors 104 and 105 are `InvalidValue`.
3. The operation becomes a command: objects and spawns by depth (`.../<i>` add → `InsertObject` or `InsertSpawn`
   at `i`, `-` at the end; remove → `Erase…`; replace → `Set…`; a field below `.../<i>` → `Set…` of the patched row;
   add or remove of a field → `InvalidValue`), every value read back through `ObjectFromView` and its siblings (a
   type outside int16, a client gate field outside 0..255, a missing or extra field, an all-zero client gate:
   `InvalidValue`); gates by comparing each number's sides before and after (→ one `SetGate`). A replace that
   leaves the view as it was runs nothing.
4. After each command the root is rendered again and must equal the patched one, else `InternalError`.
5. On any error every command this patch ran is undone, so the document is as it was; the error carries
   `/<k>` plus the operation's pointer.

- [ ] **Step 1: Write the failing tests**, suite `PatchApplyTest`, on `SmallInstall()`:
  `ReplacesAnObjectsField`, `AddsAnObjectAtTheEnd`, `RemovesAnObject`, `MovesASpawn` (replace x, the comment stays in
  the written file), `AddsASpawnWithTheFieldsOfItsSection`, `RefusesASpawnWithAMissingField`,
  `AddsAGateToBothSides`, `RemovesOneSideOfAGate`, `ATestThatFailsIsTestFailed`, `AFailingOperationUndoesTheOnesBefore`
  (op 0 moves an object, op 1 tests a wrong value: `TestFailed` at `/1`, and every file's bytes are as before),
  `CellsAreNotEditable`, `MoveAndCopyAreRefused`, `ReplacingAValueWithItselfChangesNothing`,
  `ANanPositionComesBackWithItsBits`. `MuWorldTest`: `ApplyReadsThePatchFromStdin`, `ApplyDryRunSavesNothing`,
  `ApplySavesTheProject` (the file appears under `client/`).
- [ ] **Step 2: Run them to see them fail, implement, run them to see them pass.**
- [ ] **Step 3: Commit** `feat(editor): muworld apply, objects, spawns and gates as JSON Patch`.

### Task 9: The skill, its recipes and the documents

**Files:**
- Create: `.claude/skills/muret-world/SKILL.md`, `Client/tests/editor/test_muworld_recipes.cpp`
- Modify: `AGENTS.md` (a row for the skill beside `muret-bmd`'s), `docs/CODING_RULES.md` (§5's `editor` row: the six
  modules and what they do not do; the module count from `modules.tsv`), `docs/superpowers/specs/2026-11-27-world-editor-design.md`
  (stage 3 "Done", with what moved: decisions 2, 4, 5, 7 and 9), `Client/tests/CMakeLists.txt`
  (`MU_CLIENT_SKILL_FILE`, the skill's path, beside `MU_CLIENT_REPO_DATA_DIR`)

**Interfaces:**
- Consumes: `Cli::Run` (Tasks 7 and 8).
- Produces: the skill, in the shape of `muret-bmd`: its first paragraph is `--brief`; when to use it (a task that
  names `muworld`, a map's objects, NPC or monster spawns, gates between maps, `MonsterSetBase.txt`, `gate.txt`,
  `Gate.bmd`, or one of the finding codes); setup (`project create` once per install); the view's pointers; recipes
  marked `<!-- recipe: <name> -->` above a `bash` block: `create-and-inspect`, `move-an-npc`, `add-a-monster-area`,
  `add-a-gate`, `check-and-export`, `roundtrip`. A line may end in `# exit N` and use `<<'EOF'` for stdin; `$DATA`,
  `$SERVER` and `$TMP` are the test's.

- [ ] **Step 1: Write the failing tests**, suite `MuWorldRecipes`: `TheSkillHasRecipes` (at least six),
  `EveryRecipeRuns` (parameterized over the recipes: each line split as a shell splits words, `$VAR` replaced,
  run through `Run` in-process with the repo's `Client/assets/Data` and `ServerData` and a temporary folder; the exit
  code is the line's `# exit N` or 0, and the envelope's `ok` and `schema` hold), `TheBriefMatchesTheSkill`.
- [ ] **Step 2: Write the skill and run the recipes until they pass**; then the whole editor suite
  (`ctest -R 'editor|ServerData|Document|Tools|Checks|Project|MuWorld|PatchApply|JsonView|Golden(ServerFiles|Install)'`).
- [ ] **Step 3: Update the documents of this task's list.**
- [ ] **Step 4: Commit** `docs(editor): the muret-world skill, with its recipes run as tests` and
  `docs(editor): stage 3 done in the spec and the coding rules`.
