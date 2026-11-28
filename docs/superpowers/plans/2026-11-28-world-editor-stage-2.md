# World editor, stage 2: the server's files Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the editor reads and writes the server's map files (`Terrain<N>.att`, `MonsterSetBase.txt`, `gate.txt`) and
reads `Monster.txt`, the client's `Gate.bmd` gets a writer, and every one of them in the repo is written back with the
same bytes. The editor's first module, `editor/ServerData`, and its library come with it. No editor window yet.

**Architecture:** a fourth include root, `Client/src/editor/`, at layer 12 beside `app/`, built as a static library
`EditorLib` without Qt. Its module `editor/ServerData` holds one model per server file. The server's `.att` is a byte
model like stage 1's. The text files keep their bytes: the reader tokenizes them as the GameServer does (its
`GetToken`, `ReadScript.h`), and each row remembers its line and the place of each number, so a write changes only
the numbers that changed and the lines added or removed. `Gate.bmd`'s file model goes beside its loader in
`game/Tables`, as stage 1 did for the terrain. The clean server copy Emanuel sent goes into the repo as
`Client/assets/ServerData/`.

**Tech Stack:** C++20, CMake, GoogleTest; `Core::Expected`, `DataError`, `Crypto::Xor3`, `Data::Terrain::TerrainLayer`.
No new dependency.

**Spec:** [`docs/superpowers/specs/2026-11-27-world-editor-design.md`](../specs/2026-11-27-world-editor-design.md),
stage 2 of "Stages", "The server's side", "Two copies" and "Byte-exact". The GameServer's readers are in the research
repo (EmaNLJN/mu-server-repack-research-102i): `gameserver/src/reconstructed/win32-vc6/` (`MapClass.cpp`,
`MonsterSetBase.cpp`, `gate.cpp`, `MonsterAttr.cpp`, `ReadScript.h`) and MyDll's map table in
`mydll-gameserver/decompilacion-completa/reconstruction/src/mydll_gshook.cpp`.

## Global Constraints

- Byte-exact: reading and writing with no edit gives the same bytes for every file in `Client/assets/ServerData` (18
  `Terrain<N>.att`, `MonsterSetBase.txt`, `gate.txt`), for `Gate.bmd` and `Gatetest.bmd` in `Client/assets/Data`, and
  for the research sample (`Terrain1.att`, `MonsterSetBase.txt`) when `MU_CLIENT_SERVER_SAMPLE_DIR` points to it.
- `Client/assets/` is never written. Only the four kinds of server file enter the repo, never the rest of the zip
  (addresses, configuration, shops).
- Nothing under `Client/src/editor/` includes Qt, and nothing in `engine/`, `game/` or `app/` includes `editor/`
  (`check_layers.py`). `game/Tables/LoadGateTable` and its tests do not change.
- Text is bytes: no file is decoded or re-encoded (the comments are CP1252 and CP949). Line endings stay as they are;
  a new line takes the file's.
- English in code, comments, tests, commits and PR text; comments only when strictly necessary, each header with one
  line citing the GameServer reader it follows (CODING_RULES §14).
- MSVC `/WX`: every narrowing is an explicit `static_cast` (C4242, C4244). Models over a few KB live on the heap.
- One behavior, one test, red first (CODING_RULES §13). Angular commits with scopes `editor`, `data` and `assets`.
- One PR for the stage, targeting `main`, assigned to Emanuel; it compiles C++, so CI runs the whole suite. Emanuel
  merges it; nobody else does.

## Decisions taken in this plan

Emanuel reads these before any code.

1. **The root `editor/` and its library come now.** `editor/ServerData` gets its row in `Client/modules.tsv` (root
   `editor`, layer 12, `*layer<12`), its namespace is its folder (`Client::ServerData`), and `EditorLib` (static, like
   `ClientLib`) takes every `.cpp` of `src/editor/` and links `Game` and `Engine`. It builds with the client and its
   tests run in today's CI: it has no Qt. `MU_BUILD_EDITOR` (stage 4) will gate only the Qt targets. The documents
   that list the roots (CODING_RULES §5 and its namespace rule, the `muret-module` skill, ADR 0029's and the AR4
   plan's closing criterion) gain `editor/` in this PR, as the spec asks.
2. **Which server files enter the repo:** the 18 `Terrain<N>.att` the server in use loads (MyDll's hook: 1 to 12, 19,
   25, 31, 32, 34 and 35), `MonsterSetBase.txt`, `gate.txt` and `Monster.txt`, at `Client/assets/ServerData/` with
   `ServerData.sha256` and `-text` in `.gitattributes`, as #112 did for `Data`. Left out: `Terrain18.att`,
   `Terrain_5.att` and the 15 `T<N>.att` copies, which neither the stock GameServer (`GameMain.cpp`) nor MyDll
   loads.
3. **The server's `.att` is a byte model:** its 3-byte header kept as it is (the GameServer reads a byte it ignores,
   then a width and a height), the 65,536 cells, and the bytes after them. Below 65,539 bytes it is `FileTooShort`.
4. **The text files keep their bytes.** The tokenizer follows `GetToken` (`ReadScript.h`) byte for byte, so a row is
   what the GameServer reads. Each row keeps its line and the offset and length of each number. A write copies the
   file and, for each row: an unchanged row stays as it is; a changed number is replaced by its decimal text, and the
   rest of its line (separators, the trailing comment, the line ending) stays; a removed row loses its whole line; a
   new row is a new line after the row before it (after the section's opening line when it is first), laid out like
   that row (its leading whitespace and its separators, without its comment) or with single spaces when there is no
   row to copy, ending with the file's line ending. Comments and blank lines stay where they were.
5. **Where the reader refuses (`InvalidData`)**, each a case where the GameServer reads something else than the file
   seems to say, or writes outside its tables: a byte `0xFF` (its `char` compares it with `EOF`: the file ends
   there), a byte from `0x80` to `0xFE` outside a comment or a quoted name (`isspace` and `isalnum` on a negative
   `char`), a `/` that does not start `//` (the next byte is lost), a quote the file does not close, a section of
   `MonsterSetBase.txt` with no `end` (the GameServer copies the last row until its table is full), a row cut by the
   end of the file, a name where a number goes, a gate number outside 0 to 255 (`gate.cpp` indexes its 256-entry
   tables without a check), more than 400 monster types (`MonsterAttr.cpp` writes the 401st past its table), and a
   row that shares its line with another token (the writer removes and adds rows by line; no real file has one).
   Values are not checked (a direction of -1, a map of 200): those are stage 3's checks.
6. **The attribute bits a stroke writes to the server's copy are `0x01`, `0x04` and `0x08`.** Both sides read those
   three the same way: the safe zone, and two kinds of blocked cell (the GameServer blocks on both, the client does not
   draw `0x08`). The client's `0x10`, `0x20` and `0x40` stay in the client's copy: the server's path finder blocks on
   any value above 1 (`PATH.h`, `Map > 1`), and the clean copy drops them (World12's `0x20`, World31's `0x10` and
   `0x40`). `0x02` (a character, set at run time on both sides) and `0x80` (refused in the client's file) are never
   painted. What stays different between the copies stays different (see "Two copies").
7. **`Gate.bmd`'s model is `game/Tables/GateTableFile`**, beside `LoadGateTable`: the 256 records as `GateRecord`s and
   the bytes after them, each record written under its own XOR3 as the loader decrypts it. There is no original writer
   in `main.exe`; the loader (`0x54a360`) is the reference.
8. **`Monster.txt` is read only:** each type's index and name, what stage 3's checks and the spawn table need. Its
   other 26 numbers are not modelled.

## Findings (measured 2026-11-28 on the clean copy, 2026-11-27's zip)

- `Terrain<N>.att`: the 18 files are 65,539 bytes, header `00 FF FF`, nothing after the cells. `Terrain6.att` and
  `Terrain7.att` are the same file. The GameServer's `GetAttr` gives 4 (blocked) outside `width - 1` and
  `height - 1`, so with `FF FF` column 255 and row 255 are blocked on the server whatever the file says (a check for
  stage 3).
- What the GameServer reads of a cell: `0x01` (attacks, spawns and the safe zone checks), `0x02` (set and cleared at
  run time), `0x04` and `0x08` (standing and moving: blocked), any value above 1 in the path finder
  (`CanWeMoveForward`), and any value other than 0 and `0x02` in `gObjCheckAttackArea`. Client against server, cells
  that differ by pair (client, server): World12 `0x20→0x00` 92, `0x24→0x04` 16, `0x28→0x08` 12; World19 `0x01→0x00`
  575, `0x21→0x20` 139; World31 `0x0C→0x08` 37,523, `0x14→0x04` 2,309, `0x1C→0x08` 1,683, `0x40→0x00` 683; World32
  `0x0C→0x08` 33,781, `0x04→0x08` 8,587, `0x00→0x08` 7,226; World35 `0x0C→0x08` 14,770, `0x05→0x01` 2,187. Worlds 31,
  32 and 35 also hold a few hundred server cells with values from `0x10` to `0xFF` that the client never has.
- `MonsterSetBase.txt`: 116,305 bytes, 3,443 lines with CRLF, the last one ended. Five sections, one per arrangement
  0 to 4, with 277, 85, 2,311, 31 and 686 rows (3,390), each alone on its line and with a `//` comment; one byte above
  `0x7F`, in a comment. The rows make 5,651 monsters once the counts of arrangements 1 and 3 are expanded, more than
  the stock 4,200 (`OBJ_MAXMONSTER`): MyDll's relocated table holds them. Every type is in `Monster.txt`.
- `gate.txt`: 9,292 bytes, 212 lines with CRLF, 122 gates numbered up to 129, fields separated by spaces and tabs,
  each with a comment. Against `Gate.bmd` (125 gates): 119 in both, 78 equal, 26 that differ only in the level, 3 only
  on the server, 6 only in the client.
- `Monster.txt`: 30,768 bytes, 258 types of 28 fields, then `end` with no line ending.
- The research sample (`client-research/mu-golden/servidor-en-uso-vm2003/`) has `Terrain1.att` (319 bytes differ
  from the clean copy's) and `MonsterSetBase.txt` (72,566 bytes, 35 sections, 2,594 rows, `end` with no line ending,
  58 bytes above `0x7F`, all in comments), but no `gate.txt` or `Monster.txt` (the spec says otherwise; Task 6 fixes
  it).
- `Gate.bmd` and `Gatetest.bmd` in `Client/assets/Data` are both `0x900` bytes.

## Review Focus

1. **Lines the reader does not parse:** comments, blank lines, a tab-only line, a row's trailing comment, a last line
   with no line ending, CRLF against LF, bytes above `0x7F` inside comments. All of them come back the same. Tests:
   `KeepsEveryLineItDoesNotRead` (Task 3), `KeepsTheTabsAndTheComments` (Task 4), and the golden round trips.
2. **An edit that changes a number's width** (9 to 10, -1 to 255): only that number's bytes change, and the comment
   after it stays. Tests: `ChangesOnlyTheEditedNumber` (Task 3), `ChangesOnlyTheEditedGate` (Task 4).
3. **Rows added and removed at the edges:** the first row of a section, the last one before `end`, a section left
   empty, a file whose last row has no line ending. Tests: `AddsARowAfterTheSectionsOpening`,
   `AddsARowToAnEmptySection`, `RemovesTheLastRowOfASection` (Task 3), `AddsAGateAfterALastLineWithNoLineEnding`
   (Task 4).
4. **What the GameServer would read differently:** the byte after a number lost (`1,2` is two numbers), a lone `/`,
   `0xFF`, an unclosed quote, a section with no `end`. Tests in Tasks 2 and 3.
5. **Values the server stores in a byte** (a direction of -1, a type above 255): kept as written, not checked. Tests:
   `KeepsADirectionOfMinusOne` (Task 3), `DoesNotCheckTheValues` (Task 4).

## File structure

```text
Client/assets/ServerData/                                21 files of the clean copy (Task 1)
Client/assets/ServerData.sha256, Client/assets/README.md, .gitattributes
Client/modules.tsv                                       + editor/ServerData
Client/CMakeLists.txt                                    + EditorLib
Client/src/editor/ServerData/ServerAttributesFile.{h,cpp} Terrain<N>.att
Client/src/editor/ServerData/ServerScript.{h,cpp}         the GameServer's tokenizer
Client/src/editor/ServerData/ScriptRows.{h,cpp}           rows on their lines, and the writer of decision 4
Client/src/editor/ServerData/MonsterSetBaseFile.{h,cpp}   MonsterSetBase.txt
Client/src/editor/ServerData/GateFile.{h,cpp}             gate.txt
Client/src/editor/ServerData/MonsterTypes.{h,cpp}         Monster.txt, read only
Client/src/editor/ServerData/AttributeBits.h              the bits a stroke writes to the server's copy
Client/src/game/Tables/GateTableFile.{h,cpp}              Gate.bmd whole
Client/tests/editor/CMakeLists.txt, test_*.cpp            one per file above, and test_golden_server_files.cpp
Client/tests/support/ServerDataDir.{h,cpp}                the repo's ServerData and the research sample
Client/tests/data/test_gate_table_file.cpp                + the golden case in test_golden_gate_table.cpp
```

Running tests: configure again after adding a file, then build the test's target and run its suite, as in stage 1
(`cmake --build --preset linux-x64-debug --target test_gate_file && ctest --preset linux-x64-debug -R
'^GateFileTest\.'`). The cloud container builds with the stub recipe of the project memory (`cloud-container-build`);
CI (GCC and MSVC) is the final word.

---

### Task 1: The editor's root, the clean copy and the server's `.att`

**Files:**
- Create: `Client/assets/ServerData/` (the 21 files of decision 2, copied unchanged from the zip's `data/`),
  `Client/assets/ServerData.sha256`, `Client/src/editor/ServerData/ServerAttributesFile.{h,cpp}`,
  `Client/tests/editor/CMakeLists.txt`, `Client/tests/editor/test_server_attributes_file.cpp`,
  `Client/tests/editor/test_golden_server_files.cpp`, `Client/tests/support/ServerDataDir.{h,cpp}`
- Modify: `.gitattributes` (`Client/assets/ServerData/** -text`, after the `Data` line), `Client/assets/README.md` (a
  section for `ServerData`: what it is, that it is never edited, and how to check and regenerate its manifest),
  `Client/modules.tsv`, `Client/CMakeLists.txt`, `Client/tests/CMakeLists.txt` (`add_subdirectory(editor)` and
  `MU_CLIENT_REPO_SERVER_DATA_DIR` beside `MU_CLIENT_REPO_DATA_DIR`), `docs/CODING_RULES.md` (§5's roots and module
  count, the CMake rule and namespace rule 4), `.claude/skills/muret-module/SKILL.md`,
  `docs/adr/0029-game-module-boundaries.md`, `docs/superpowers/plans/2026-11-27-ar4-scenes-into-modules.md`

**Interfaces:**
- Produces: `namespace Client::ServerData`;
  `inline constexpr std::size_t ServerAttributesHeaderSize = 3;`,
  `inline constexpr std::size_t ServerAttributesSize = ServerAttributesHeaderSize + Data::Terrain::TerrainCellCount;`
  (`static_assert` it is 65,539);
  `struct ServerAttributesFile { std::array<std::byte, ServerAttributesHeaderSize> header{}; Data::Terrain::TerrainLayer<std::uint8_t> cells{}; std::vector<std::byte> tail; };`
  `Core::Expected<std::unique_ptr<ServerAttributesFile>, Data::DataError> ReadServerAttributesFile(std::span<const std::byte> file);`
  `[[nodiscard]] std::vector<std::byte> WriteServerAttributesFile(const ServerAttributesFile& attributes);`
- Produces (tests): `std::filesystem::path Tests::RepoServerDataDir();` (`Client/assets/ServerData`) and
  `std::optional<std::filesystem::path> Tests::ServerSampleDir();` (`MU_CLIENT_SERVER_SAMPLE_DIR`, with
  `GoldenDirFromValue`'s rule: unset or empty is `std::nullopt` and the test is skipped, a path that is not a folder
  fails it); fixture `GoldenServerFiles` in `test_golden_server_files.cpp` with a helper
  `std::vector<std::byte> ServerFile(std::string_view name)` that finds `name` in `RepoServerDataDir()` ignoring ASCII
  case and fails the test when it is missing.
- Produces (build): `EditorLib`, static, `target_include_directories(EditorLib PUBLIC src/editor)`, linking `Game` and
  `Engine`, with `mu_set_warnings`, `mu_set_fidelity_flags` and `mu_precompile_headers` as `ClientLib`;
  `Client/tests/editor/CMakeLists.txt` is `mu_add_module_tests(LINK_LIBS EditorLib)`.

- [ ] **Step 1: Copy the 21 files and write the manifest.** `cd Client/assets/ServerData && LC_ALL=C find . -type f
  -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > ../ServerData.sha256`; `sha256sum -c --quiet` prints nothing.
  `git add` and `git diff --cached --stat` show 21 binary-safe files with the zip's sizes (check
  `MonsterSetBase.txt` is 116,305 bytes after `git add`, so no line ending changed).
- [ ] **Step 2: Add the module, the library and the test folder** (row: `editor/ServerData	editor	12
  editor/ServerData/**	*layer<12	the server's map files: Terrain<N>.att, MonsterSetBase.txt, gate.txt, Monster.txt`).
  `check_layers.py` with CI's arguments and its unit tests pass.
- [ ] **Step 3: Write the failing unit tests** in `test_server_attributes_file.cpp`, suite `ServerAttributesFileTest`,
  on a file built in the test (`00 FF FF` and cell `k` = `k * 7 % 251`):
  - `ReadsTheHeaderAndTheCells`: `header` is `00 FF FF`, every cell matches, `tail` empty.
  - `WritesWhatItRead`: `WriteServerAttributesFile(*read)` is the same bytes.
  - `KeepsTheHeaderAsItIs`: a header `2A 10 20` reads and writes back the same.
  - `KeepsTheBytesAfterTheCells`: three more bytes are `tail` and are written back.
  - `AShortFileIsAnError`: 65,538 bytes give `DataError::FileTooShort`.
- [ ] **Step 4: Write the failing golden test** `GoldenServerFiles.EveryAttributesFileIsWrittenBackTheSame`: the 18
  names of decision 2 each read and write back `SameBytes`; and
  `GoldenServerFiles.TheSampleAttributesAreWrittenBackTheSame`, skipped without `ServerSampleDir()`, for its
  `Terrain1.att`.
- [ ] **Step 5: Run them to see them fail** (they do not compile), **implement** `ServerAttributesFile`, **run them to
  see them pass**, then `check_layers.py`, `check_named_values.py` and `misc-include-cleaner` on the new files.
- [ ] **Step 6: Update the documents of decision 1** (`editor/` as the fourth root, at layer 12 beside `app/`, never
  including it nor included by it; 60 modules).
- [ ] **Step 7: Commit** `feat(assets): add the clean copy of the server's map files` (Step 1) and
  `feat(editor): add editor/ServerData and the server's Terrain<N>.att` (the rest).

### Task 2: The GameServer's tokenizer

**Files:**
- Create: `Client/src/editor/ServerData/ServerScript.{h,cpp}`, `Client/tests/editor/test_server_script.cpp`

**Interfaces:**
- Produces: `enum class ScriptTokenKind { Number, Name, Symbol };`
  `struct ScriptToken { ScriptTokenKind kind = ScriptTokenKind::Number; std::size_t offset = 0; std::size_t length = 0; int number = 0; std::string text; };`
  (`offset` and `length` cover the token's bytes, a quoted name with its quotes; `number` is `(int)(float)atof` of a
  number's text, as `GetToken` and its callers make it; `text` is a name's bytes without quotes, or a symbol's byte);
  `Core::Expected<std::vector<ScriptToken>, Data::DataError> TokenizeServerScript(std::span<const std::byte> script);`

`GetToken`'s rules, which the tests pin: whitespace is `isspace` in the "C" locale; `//` skips to `\n`; a number
starts with a digit, `.` or `-` and takes the digits, dots and dashes that follow, and the byte after it is consumed;
a name starts with a letter and takes letters, digits, `.` and `_`; a quoted name runs to the next `"`; `#`, `;`,
`,`, `{` and `}` are symbols. The number's value: the longest prefix `atof` parses (`std::from_chars`), 0 when there is
none, truncated towards zero.

- [ ] **Step 1: Write the failing tests**, suite `ServerScriptTest`:
  - `ReadsNumbersNamesAndSymbols`: `" 12 -1 end \"Bull Fighter\" #"` gives Number 12 (offset 1, length 2), Number -1,
    Name `end`, Name `Bull Fighter` (its offset is the opening quote, its length 14), Symbol `#`.
  - `SkipsComments`: `"1 //a 2\r\n3"` gives 1 and 3.
  - `TheByteAfterANumberIsLost`: `"1,2"` gives two Numbers and no Symbol.
  - `ANumberIsTheIntegerOfItsPrefix`: `1.9` is 1, `-2.5` is -2, `1-2` is 1, `.` and `-` are 0.
  - `ACommentCanEndTheFile`: `"1 //no newline"` gives 1.
  - `RefusesWhatTheServerReadsElsewhere`: `0xFF` anywhere (in a comment too), `0x80` outside a comment, `"1 /2"` and
    `"\"open"` each give `DataError::InvalidData`.
  - `ReadsHighBytesInAComment`: `"1 //\x80\xE9\n2"` gives 1 and 2.
- [ ] **Step 2: Run them to see them fail, implement `TokenizeServerScript`, run them to see them pass.**
- [ ] **Step 3: Commit** `feat(editor): tokenize the server's text files as the GameServer does`.

### Task 3: `MonsterSetBase.txt`

**Files:**
- Create: `Client/src/editor/ServerData/ScriptRows.{h,cpp}`, `Client/src/editor/ServerData/MonsterSetBaseFile.{h,cpp}`,
  `Client/tests/editor/test_monster_set_base_file.cpp`
- Modify: `Client/tests/editor/test_golden_server_files.cpp`

**Interfaces:**
- Consumes: `TokenizeServerScript` (Task 2).
- Produces: `ScriptRows` (module-internal): the file's bytes and its rows, each with its values and, when it came from
  the file, its line (from its first byte to after its line ending) and its number tokens; its `Write` is decision 4.
  `MonsterSetBaseFile` and `GateFile` (Task 4) each hold one or more.
- Produces: `[[nodiscard]] constexpr bool HasArea(int arrangement) noexcept;` (1 and 3: the rows with the area's
  other corner and a count, nine numbers; every other arrangement has six, the GameServer's `else`);
  `struct MonsterSpawn { int type = 0; int map = 0; int distance = 0; int x = 0; int y = 0; int x2 = 0; int y2 = 0; int direction = 0; int count = 0; friend bool operator==(const MonsterSpawn&, const MonsterSpawn&) = default; };`
  (`x2`, `y2` and `count` only for `HasArea`; the file's order is type, map, distance, x, y, [x2, y2,] direction,
  [count]);
  `struct MonsterSetBaseSection { int arrangement = 0; std::vector<MonsterSpawn> spawns; };`
  `class MonsterSetBaseFile` with
  `static Core::Expected<MonsterSetBaseFile, Data::DataError> Read(std::span<const std::byte> file);`,
  `[[nodiscard]] const std::vector<MonsterSetBaseSection>& Sections() const;`,
  `void SetSpawn(std::size_t section, std::size_t index, const MonsterSpawn& spawn);`,
  `void InsertSpawn(std::size_t section, std::size_t index, const MonsterSpawn& spawn);`,
  `void EraseSpawn(std::size_t section, std::size_t index);` (an index out of range is a programming error: `assert`),
  `[[nodiscard]] std::vector<std::byte> Write() const;`

A section opens with a number at the top level and closes with the name `end`; the top level's other tokens are kept
and skipped, as `LoadSetBase` skips them.

- [ ] **Step 1: Write the failing tests**, suite `MonsterSetBaseFileTest`, on a small file written in the test with
  CRLF, a comment line, a blank line, a section 0 with two rows (`" 229 0 0 127 88 3 //Marlon"`), a section 1 with one
  nine-number row and its comment, each closed by `end`:
  - `ReadsTheSectionsAndTheirSpawns`: two sections, arrangements 0 and 1, the values in the file's order.
  - `KeepsEveryLineItDoesNotRead`: `Write()` with no edit is the same bytes.
  - `ChangesOnlyTheEditedNumber`: x from 127 to 1270 changes only those bytes; `//Marlon` and the CRLF stay.
  - `KeepsADirectionOfMinusOne`: a row with direction `-1` reads -1 and is written back as `-1`.
  - `AddsARowAfterTheSectionsOpening`: `InsertSpawn(0, 0, ...)` writes a new line right after the `0` line, with the
    first row's leading space and separators and CRLF, and the file reads back with it first.
  - `AddsARowToAnEmptySection`: in a section with no rows, the new line has single spaces.
  - `RemovesTheLastRowOfASection`: `EraseSpawn` of the row before `end` removes its whole line, nothing else.
  - `RefusesASectionWithNoEnd`, `RefusesARowCutByTheEnd`, `RefusesANameWhereANumberGoes`,
    `RefusesTwoRowsOnALine`: `DataError::InvalidData`.
- [ ] **Step 2: Write the failing golden tests** `GoldenServerFiles.TheSpawnsAreWrittenBackTheSame` (the clean
  `MonsterSetBase.txt`: five sections with 277, 85, 2,311, 31 and 686 spawns, written back `SameBytes`) and
  `GoldenServerFiles.TheSampleSpawnsAreWrittenBackTheSame` (skipped without the sample: 35 sections, 2,594 spawns).
- [ ] **Step 3: Run them to see them fail, implement `ScriptRows` and `MonsterSetBaseFile`, run them to see them
  pass.**
- [ ] **Step 4: Commit** `feat(editor): read and write MonsterSetBase.txt keeping its bytes`.

### Task 4: `gate.txt` and `Gate.bmd`

**Files:**
- Create: `Client/src/editor/ServerData/GateFile.{h,cpp}`, `Client/tests/editor/test_gate_file.cpp`,
  `Client/src/game/Tables/GateTableFile.{h,cpp}`, `Client/tests/data/test_gate_table_file.cpp`
- Modify: `Client/tests/editor/test_golden_server_files.cpp`, `Client/tests/data/test_golden_gate_table.cpp`

**Interfaces:**
- Consumes: `ScriptRows` (Task 3); `Tables::GateRecord`, `Tables::GateCount`, `Tables::GateRecordSize`,
  `Tables::GateTableSize`; `Tests::GateTableBytes` for the expected bytes.
- Produces: `struct ServerGate { int number = 0; int flag = 0; int map = 0; int x1 = 0; int y1 = 0; int x2 = 0; int y2 = 0; int target = 0; int direction = 0; int level = 0; friend bool operator==(const ServerGate&, const ServerGate&) = default; };`
  (`gate.cpp`'s ten numbers in the file's order);
  `class GateFile` with `static Core::Expected<GateFile, Data::DataError> Read(std::span<const std::byte> file);`,
  `[[nodiscard]] const std::vector<ServerGate>& Gates() const;`,
  `void SetGate(std::size_t index, const ServerGate& gate);`,
  `void InsertGate(std::size_t index, const ServerGate& gate);`, `void EraseGate(std::size_t index);`,
  `[[nodiscard]] std::vector<std::byte> Write() const;` (a row is the ten numbers after a number at the top level, as
  `CGateC::Load` reads them; a number outside 0 to 255 is `InvalidData`).
- Produces: `struct GateTableFile { std::array<GateRecord, GateCount> gates{}; std::vector<std::byte> tail; };`
  `GAME_API Core::Expected<GateTableFile, Data::DataError> ReadGateTableFile(std::span<const std::byte> file);`
  (below `GateTableSize`: `FileTooShort`) and
  `[[nodiscard]] GAME_API std::vector<std::byte> WriteGateTableFile(const GateTableFile& gates);`

- [ ] **Step 1: Write the failing tests**, suite `GateFileTest`, on a file written in the test with the clean copy's
  layout (a comment header, `"1  \t1 \t0 \t121 \t232 \t123 \t233 \t2   \t0   \t20 \t//Lorencia para Dungeon"`, a blank
  line, a tab-only line, CRLF):
  - `ReadsEveryGate`: the values in the file's order.
  - `KeepsTheTabsAndTheComments`: `Write()` with no edit is the same bytes.
  - `ChangesOnlyTheEditedGate`: the level from 20 to 100 changes those bytes only.
  - `AddsAGateAfterALastLineWithNoLineEnding`: the last row loses nothing and gains the file's CRLF before the new
    line.
  - `DoesNotCheckTheValues`: a map of 200 and a level of -5 read as written.
  - `RefusesAGateNumberOutsideTheTable` (256, -1) and `RefusesAGateCutShort`: `DataError::InvalidData`.
- [ ] **Step 2: Write the failing tests**, suite `GateTableFileTest`: `ReadsEveryRecord` and
  `WritesEachRecordUnderItsXor3` against `GateTableBytes({{1, gate}, {255, other}})`; `KeepsTheBytesAfterTheTable`;
  `AShortFileIsAnError` (`0x8FF` bytes); `LoadGateTableReadsAnEdit` (gate 7's level changed, written, read by
  `LoadGateTable` and `ReadGateRecord`).
- [ ] **Step 3: Write the failing golden tests** `GoldenServerFiles.TheGatesAreWrittenBackTheSame` (122 gates) and,
  in `test_golden_gate_table.cpp`, `GoldenGateTable.EveryGateTableIsWrittenBackTheSame` (`Gate.bmd` and `Gatetest.bmd`).
- [ ] **Step 4: Run them to see them fail, implement both, run them to see them pass.**
- [ ] **Step 5: Commit** `feat(editor): read and write gate.txt keeping its bytes` and
  `feat(data): read and write Gate.bmd whole`.

### Task 5: `Monster.txt` and the attribute bits

**Files:**
- Create: `Client/src/editor/ServerData/MonsterTypes.{h,cpp}`, `Client/src/editor/ServerData/AttributeBits.h`,
  `Client/tests/editor/test_monster_types.cpp`, `Client/tests/editor/test_attribute_bits.cpp`
- Modify: `Client/tests/editor/test_golden_server_files.cpp`

**Interfaces:**
- Consumes: `TokenizeServerScript` (Task 2); `Pathfinding::SafeZoneWallBit`, `Pathfinding::BlockedWallBit`
  (`engine/Pathfinding/TerrainWalls.h`) and `Terrain::HiddenCellBit` (`game/Terrain/TerrainCells.h`).
- Produces: `struct MonsterType { int index = 0; std::string name; };` and
  `Core::Expected<std::vector<MonsterType>, Data::DataError> ReadMonsterTypes(std::span<const std::byte> file);`
  (a row is a number at the top level and the 27 tokens after it; the third is the name, quoted or not; more than 400
  rows, a row cut short or a name where a number goes is `InvalidData`).
- Produces: `inline constexpr std::uint8_t SharedAttributeBits` = the three bits of decision 6, built from the names
  above (`static_assert` it is `0x0D`), and
  `[[nodiscard]] constexpr std::uint8_t ServerCellAfterStroke(std::uint8_t serverCell, std::uint8_t set, std::uint8_t clear) noexcept;`
  (the server's cell with the shared bits of `set` set and those of `clear` cleared, every other bit as it was).

- [ ] **Step 1: Write the failing tests**, suite `MonsterTypesTest`: `ReadsTheIndexAndTheName` (two rows in the clean
  copy's layout, the header comments and `end` with no line ending), `ReadsANameWithoutQuotes`,
  `RefusesARowCutShort`, `RefusesMoreTypesThanTheServerHolds` (401 rows). Suite `AttributeBitsTest`:
  `PaintsTheSafeZoneOnBothCopies` (`ServerCellAfterStroke(0x00, 0x01, 0) == 0x01`),
  `ClearsBothKindsOfBlockedCell` (`ServerCellAfterStroke(0x0C, 0, 0x0C) == 0x00`),
  `LeavesTheClientsOwnBitsOut` (`set` `0x20`, `0x40` or `0x10` leaves `0x00`),
  `KeepsTheServersOtherBits` (`ServerCellAfterStroke(0xF2, 0x01, 0x08) == 0xF3`).
- [ ] **Step 2: Write the failing golden test** `GoldenServerFiles.EverySpawnTypeIsAMonsterType`: 258 types, and every
  spawn type of the clean `MonsterSetBase.txt` is one of their indices.
- [ ] **Step 3: Run them to see them fail, implement both, run them to see them pass.**
- [ ] **Step 4: Commit** `feat(editor): read Monster.txt and name the attribute bits both copies share`.

### Task 6: Close the stage: the spec and the PR

**Files:**
- Modify: `docs/superpowers/specs/2026-11-27-world-editor-design.md`

- [ ] **Step 1: Correct the spec** with what this stage found: "The server's side": the research sample has
  `Terrain1.att` and `MonsterSetBase.txt` (no `gate.txt`); the server reads bits `0x01` to `0x08` and blocks its path
  on any value above 1. "Two copies": the bits a stroke writes to each copy are decision 6's. "Left to the builder":
  drop the `MonsterSetBase.txt` item (decided here). "Stages", stage 2: the files that entered the repo and the
  `Gate.bmd` model.
- [ ] **Step 2: Verify the whole stage:** `ctest -R
  '^(ServerAttributesFile|ServerScript|MonsterSetBaseFile|GateFile|GateTableFile|MonsterTypes|AttributeBits|GoldenServerFiles|GoldenGateTable|GateTable)'`
  passes, with `MU_CLIENT_SERVER_SAMPLE_DIR` set once to the research sample and once unset; `check_layers.py`,
  `check_named_values.py` and `check_rounded_math.py` pass with CI's arguments; `misc-include-cleaner` reports nothing
  on the new files; `sha256sum -c` of both manifests is clean.
- [ ] **Step 3: Commit** `docs(editor): record what stage 2 of the world editor found`.
- [ ] **Step 4: Open the PR** `feat(editor): the server's map files byte-exact (world editor, stage 2)` against
  `main`, assigned to Emanuel, with the decisions, the findings and the tests; watch CI (MSVC) to green.
