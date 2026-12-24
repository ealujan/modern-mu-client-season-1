# UTF-8 inside, named codecs, modern line ends and translations — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every text the client holds is UTF-8; the server's texts and the original's data go through a named codec
(default `windows-1252`, today's bytes); Windows is reached through its W functions; line ends follow one rule; and the
client can be translated with `.po` files.

**Architecture:** Four parts, each a stack of small PRs. A fixes the edges with Windows and the line ends without any
visible change. B puts the codecs behind one `Core::TextCodec` seam. C moves the text inside to UTF-8, drawing first so
nothing shows half-converted. D adds the catalog, Text.bmd's export, RmlUi's translation hook and the language row.

**Tech Stack:** C++20, SDL3, RmlUi 6.3, FreeType, GoogleTest, CMake/Ninja; Python 3 (mutools, the table generator);
tinygettext (vendored, part D).

**Spec:** `docs/superpowers/specs/2026-12-14-utf8-text-and-i18n-design.md`

## When it starts

After the interface plan's steps 4 to 6 (`docs/superpowers/specs/2026-12-12-interface-data-and-skins-design.md`,
§ Order of work), as Emanuel asked on 2026-12-14 05:42Z. Part A touches no window and can run earlier if he wants it.
Before each part: re-measure the paths below on the `main` of that day (the interface steps move and delete drawing
code), and look up every library call in Context7 first (Emanuel's standing preference; tinygettext is not in Context7:
read its README and headers).

## Global Constraints

- What the server sees does not change with the default codec: the same bytes, lengths and timing in every packet.
- Text inside the client is UTF-8 in `std::string`. Legacy bytes live only in `std::vector<std::byte>` or
  `std::span<const std::byte>` buffers of the wire and of data files, and inside `Core::TextCodec`.
- Oldest Windows: 10 (Emanuel, 2026-12-14). Call nothing Windows 7 lacks, so it likely still runs there untested.
- Windows: W functions and `CP_UTF8` only; never `CP_ACP`, `path::string()`, `path(std::string)`, an `A` function that
  takes or returns text, or a reliance on the `activeCodePage` manifest.
- Codec names, exactly: `windows-1252`, `windows-1250`, `windows-1251`, `windows-1253`, `windows-1254`, `windows-1257`,
  `utf-8` (ASCII case-insensitive). Defaults: `[Server] TextEncoding = windows-1252`,
  `[Data] TextEncoding = windows-1252`, `[Interface] Language = en`.
- Languages: English (main: default, fallback and the language our own texts are written in) and Spanish (`es.po`).
- `windows-1252` is ADR 0016's XP profile: the 32-entry extension of `Core/Windows1252.cpp` and the 441 best-fit pairs.
- Line ends: read LF and CRLF (a lone CR stays an error in the ini); an existing file keeps its end; a new file of ours
  gets CRLF on Windows and LF elsewhere; the original's formats (Macro.txt, gate.txt, MonsterSetBase.txt) and letters on
  the wire keep CRLF; text in memory uses LF.
- No ICU, no HarfBuzz, no double-byte page in this plan.
- docs/CODING_RULES.md, `.clang-format`, functions <= 60 lines, comments only for why, in English; one behavior per
  test; CI Debug builds with -Werror on Linux and MSVC on `windows-2022`. Windows-only tests compile only on Windows.
- MuMain has no license: behavior only.

## Review Focus

1. A name with a letter the server codec lacks ("Łukasz" with `windows-1252`): it goes out best-fitted as XP did
   (`Lukasz`), the 10-byte limit counts encoded bytes, and with `utf-8` no letter is cut in half at the limit (Task C5).
2. A name or message whose bytes do not decode cleanly (another client's code page, a stray byte under `utf-8`): it
   shows without a crash, and a whisper reply or a party invite to that name sends the bytes that arrived (Task C4).
3. An ini saved as UTF-16 (Notepad "Unicode", PowerShell 5.1 `>`) or as ANSI by Windows 7's Notepad: the client says
   "guardalo como UTF-8" and the writer leaves the file as it was (Task A6).
4. A Windows user folder or install path with letters outside the ANSI page (a Japanese user name on a Spanish
   Windows): fonts, the log, crash reports and the config still work (Tasks A1 to A4).
5. The language changed in the options panel while a window is open: the documents reload in the new language and
   the game state behind them (open windows, typed text) is the same as before (Task D3).

---

## Part A: the edges with Windows and the line ends

### Task A1: UTF-16 conversion and the environment

**Files:**
- Create: `Client/src/engine/Core/WideText.h`, `WideText.cpp` (Windows only, `#ifdef _WIN32`)
- Modify: `Client/src/engine/Core/Environment.cpp` (the engine's sources are globbed: no CMake change)
- Test: `Client/tests/core/test_wide_text.cpp`, `Client/tests/core/test_environment.cpp`

**Interfaces:**
- Produces: `std::optional<std::wstring> Core::Utf16FromUtf8(std::string_view utf8)` and
  `std::optional<std::string> Core::Utf8FromUtf16(std::wstring_view utf16)`: empty optional on invalid input (a lone
  surrogate, a malformed UTF-8 sequence), never a `?`.

- [ ] Failing tests (Windows): `"ñ€漢😀"` round-trips; a lone `0xD800` and the bytes `"\xC3"` give no value; an empty
  input gives an empty string. `ReadEnvironmentVariable("MURET_TEST_VAR")` after `_wputenv_s(L"MURET_TEST_VAR",
  L"Ñandú")` returns `"Ñandú"` in UTF-8.
- [ ] Implement with `MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ...)` and `WideCharToMultiByte(CP_UTF8,
  WC_ERR_INVALID_CHARS, ...)`; `ReadEnvironmentVariable` reads with `_wdupenv_s` and converts.
- [ ] Linux and Windows tests pass; commit `feat(core): Windows text through UTF-16, the environment in UTF-8`.

### Task A2: The font list through the W registry

**Files:**
- Modify: `Client/src/engine/Platform/Sdl/SystemFonts.cpp`
- Test: the existing system fonts test (find it: `grep -rln FontEntryNamesFace Client/tests`)

**Interfaces:**
- Consumes: `Core::Utf8FromUtf16`, `Core::Utf16FromUtf8` (A1).
- Produces: `FindSystemFontFile` unchanged in signature; it now reads `RegQueryInfoKeyW`, `RegEnumValueW` and
  `GetWindowsDirectoryW`, matches `FontEntryNamesFace` on the entry converted to UTF-8, and builds the path from UTF-16.

- [ ] Failing test: `FontEntryNamesFace("ＭＳ ゴシック & MS UI Gothic (TrueType)", "ＭＳ ゴシック", false)` is true (UTF-8 in,
  ASCII-only case folding as today); on Windows, `FindSystemFontFile("Arial", false)` names a file that exists.
- [ ] Implement; delete the comment about the A functions.
- [ ] Tests pass; commit `fix(platform): read the font list with the registry's W functions`.

### Task A3: Paths never through the code page

**Files:**
- Modify: `Client/src/game/FrontEnd/In/LoginReplies.cpp` (the warning that prints `MainCheckFile().string()`),
  `Client/src/app/App/Startup.cpp` (`mainCheckFile` built from a `std::string`)
- Test: `Client/tests/app/test_startup.cpp` or the closest existing startup test

**Interfaces:**
- Consumes: `Core::PathText`, `Core::PathFromUtf8` (exist).

- [ ] Failing test: a command line whose executable name is `"mü.exe"` gives `mainCheckFile` equal to
  `Core::PathFromUtf8("mü.exe")`; the warning text holds `"mü.exe"` in UTF-8.
- [ ] Implement; `grep -rn "\.string()\|path(std::string" Client/src` finds nothing else that is a path.
  The grep misses `path(<a narrow variable>)` (Part A's final review found `Gui/SkinFiles.cpp`): also read every
  `std::filesystem::path(` whose argument is a `std::string` or `std::string_view`. A name taken from the command line
  goes through `App::PathFromArgument` (UTF-8 on Windows, the system's bytes elsewhere).
- [ ] Tests pass; commit `fix(app): the main check file's path stays UTF-8`.

### Task A4: System error texts in UTF-8

**Files:**
- Create: `Client/src/engine/Core/ErrorText.h`, `ErrorText.cpp`
- Modify: every log or player text built from `std::error_code::message()` (49 calls in 14 files on `4e75199`:
  `grep -rn "\.message()" Client/src`)
- Test: `Client/tests/core/test_error_text.cpp`

**Interfaces:**
- Produces: `std::string Core::ErrorText(const std::error_code& error)`: valid UTF-8 always. On Windows, for
  `std::system_category()`, `FormatMessageW` tried with en-US, then the system's language, then neutral (the STL's order),
  converted with `Utf8FromUtf16` and trailing blanks cut; otherwise `error.message()`.

- [ ] Failing tests: `ErrorText(std::make_error_code(std::errc::no_such_file_or_directory))` is non-empty valid UTF-8;
  on Windows, `ErrorText({ERROR_FILE_NOT_FOUND, std::system_category()})` is non-empty valid UTF-8 without a trailing
  newline.
- [ ] Implement; replace the calls.
- [ ] Tests pass; commit `fix(core): system error texts reach the log in UTF-8`.

### Task A5: The console gets UTF-16

**Files:**
- Modify: `Client/src/engine/Core/StderrSink.cpp`, `Client/src/engine/Platform/Sdl/SdlLog.cpp` (its `fputs` to
  stderr), `Client/src/app/App/Startup.cpp` (the exit text's `fputs`)
- Create: `Client/src/engine/Core/ConsoleText.h`, `ConsoleText.cpp`
- Test: `Client/tests/core/test_stderr_sink.cpp`

**Interfaces:**
- Produces: `void Core::WriteText(std::FILE* stream, std::string_view utf8)`: on Windows, when the stream's handle is a
  console (`GetConsoleMode` succeeds), `WriteConsoleW` with `Utf16FromUtf8`; otherwise the bytes as they are.

- [ ] Failing test: `WriteText` to a `tmpfile()` writes the UTF-8 bytes of `"línea"` unchanged (both systems).
- [ ] Implement; the three writers use it.
- [ ] Tests pass; check by hand once in `cmd.exe` on Windows that a Spanish error shows its accents; commit
  `fix(core): the Windows console shows the log's accents`.

### Task A6: The ini's encodings and a new file's line end

**Files:**
- Modify: `Client/src/app/App/Config.cpp`, `Config.h` (the comment that lists the errors), `ConfigWriter.cpp`,
  `ConfigWriter.h`
- Test: `Client/tests/app/test_config.cpp`, `Client/tests/app/test_config_writer.cpp`

**Interfaces:**
- Produces: `ParseConfig` refuses a text that starts with `FF FE` or `FE FF` with the line-1 error
  `"el archivo está en UTF-16: guardalo como UTF-8"`; its "no es UTF-8" errors end with `": guardalo como UTF-8"`.
  `WriteConfigChanges` refuses a UTF-16 file the same way and leaves it untouched; a file with no line end yet gets
  `"\r\n"` on `_WIN32` and `"\n"` elsewhere.

- [ ] Failing tests: `RejectsUtf16LittleEndianWithAHint`, `RejectsUtf16BigEndianWithAHint`,
  `AnAnsiPathSaysToSaveAsUtf8` (the bytes `"Path = C:\\Juegos\\Ca\xF1ada\\mu.log"`), `LeavesAUtf16FileAsItWas`;
  `CreatesAFileThatDoesNotExist` now expects the system's end.
- [ ] Implement.
- [ ] Tests pass; commit `feat(app): the ini names UTF-16 and ANSI files, and a new one gets the system's line end`.

### Task A7: mutools decodes Windows-1252 like the client

**Files:**
- Create: `Client/tools/mutools/src/mutools/core/xp1252.py`
- Modify: `Client/tools/mutools/src/mutools/core/catalog.py` (the `cp1252` defaults), the `--encoding` check in
  `mutools/app/documents.py`
- Test: `Client/tools/mutools/tests/core/test_xp1252.py`

**Interfaces:**
- Produces: a codec registered as `windows-1252-xp` (Python's `codecs.register`) with the client's 32-entry extension;
  the catalog's defaults use it; `--encoding cp1252` keeps meaning Python's codec.

- [ ] Failing tests: `bytes([0x81, 0x8D, 0x8F, 0x90, 0x9D]).decode("windows-1252-xp") == "\x81\x8d\x8f\x90\x9d"`; the
  256 bytes round-trip; byte `0x80` decodes to `"€"`.
- [ ] Implement; ruff and mypy strict pass (the mutools skills).
- [ ] Tests pass; commit `fix(mutools): decode Windows-1252 with the client's XP table`.

## Part B: named codecs

### Task B1: `Core::TextCodec` with the XP profile behind it

**Files:**
- Create: `Client/src/engine/Core/TextCodec.h`, `TextCodec.cpp`
- Modify: `Core/Windows1252.{h,cpp}` and `Core/Windows1252BestFit.{h,cpp}` become the codec's internals (their tests
  move)
- Test: `Client/tests/core/test_text_codec.cpp` (from `test_windows1252.cpp`)

**Interfaces:**
- Produces:
  - `enum class Core::TextEncoding { Windows1252, Windows1250, Windows1251, Windows1253, Windows1254, Windows1257, Utf8 };`
  - `std::optional<TextEncoding> Core::TextEncodingNamed(std::string_view name)` and
    `std::string_view Core::NameOf(TextEncoding encoding)` (the names in Global Constraints).
  - `std::string Core::Decode(TextEncoding encoding, std::span<const std::byte> bytes)`: UTF-8; an invalid `utf-8`
    sequence decodes as U+FFFD; single-byte pages never fail.
  - `struct Core::Encoded { std::vector<std::byte> bytes; std::size_t replaced = 0; bool cut = false; };`
  - `Core::Expected<Encoded, std::string> Core::Encode(TextEncoding encoding, std::string_view utf8, std::size_t maxBytes)`:
    error only for invalid UTF-8; stops before the first letter that would pass `maxBytes` and sets `cut`; counts the
    `?` it wrote in `replaced`.

- [ ] Failing tests: the XP vectors of `test_windows1252.cpp` through `Encode(Windows1252, ..., SIZE_MAX)`;
  `Encode(Utf8, "ññ", 3)` gives `C3 B1` with `cut`; `Encode(Windows1252, "Łukasz", 10)` gives `"Lukasz"` with
  `replaced == 0`; `Decode(Windows1252, every byte)` then `Encode` returns the same 256 bytes;
  `TextEncodingNamed("UTF-8") == Utf8`, `TextEncodingNamed("latin1")` is empty.
- [ ] Implement; Windows1252 only in this task (the other pages are B2); old callers keep working through thin
  wrappers that later tasks delete.
- [ ] Tests pass; commit `refactor(core): one TextCodec seam, the XP Windows-1252 profile behind it`.

### Task B2: Generated single-byte tables

**Files:**
- Create: `Client/tools/codepages/generate_tables.py`, `Client/src/engine/Core/CodePageTables.cpp` (generated, checked
  in, with a header line naming the script)
- Modify: `Client/src/engine/Core/TextCodec.cpp`
- Test: `Client/tests/core/test_text_codec.cpp`, `Client/tools/codepages/test_generate_tables.py`

**Interfaces:**
- Consumes: `TextEncoding` (B1).
- Produces: decoding and encoding for 1250, 1251, 1253, 1254 and 1257. The generator uses Python's own `cp125x` codecs;
  a byte a page leaves undefined decodes to the C1 code point of the same value (as XP did for 1252); encoding has no
  best fit (`?`), Claude's call.

- [ ] Failing tests: each page round-trips its 256 bytes; `Decode(Windows1251, {0xC6})` is `"Ж"`; on Windows,
  `Decode(page, {b})` equals `MultiByteToWideChar(page, 0, ...)` for every byte `b` (a mismatch is a finding to record
  in the test, not to hide); the generator run again gives the same file.
- [ ] Implement.
- [ ] Tests pass; commit `feat(core): Windows code pages 1250, 1251, 1253, 1254 and 1257 from generated tables`.

## Part C: UTF-8 inside

### Task C1: The codecs in the config

**Files:**
- Modify: `Client/src/app/App/Config.{h,cpp}` (keys, the header comment that documents them)
- Test: `Client/tests/app/test_config.cpp`

**Interfaces:**
- Produces: `ClientConfig::serverText` and `ClientConfig::dataText` of type `Core::TextEncoding`, default
  `Windows1252`, read from `[Server] TextEncoding` and `[Data] TextEncoding`; an unknown name is an error that lists the
  valid ones.

- [ ] Failing tests: both defaults; `utf-8` and `WINDOWS-1251` read; `latin1` is refused naming the seven valid names.
- [ ] Implement; commit `feat(app): the server's and the data's text encodings in the config`.

### Task C2: The fonts draw UTF-8 by code point

**Files:**
- Modify: `Client/src/engine/Render/Text/FreeTypeRasterizer.{h,cpp}`, `ITextMeasure` and its users,
  `Client/src/engine/Gui/Season1/MuText.{h,cpp}` (delete `Windows1252Of`), the fallback face list (config or bundled
  folder, Claude's call at execution: bundled `Data/MuRet/Fonts/DejaVuSans.ttf` and `DejaVuSans-Bold.ttf`)
- Test: the rasterizer tests (`grep -rln FreeTypeRasterizer Client/tests`), `Client/tests/gui/test_season1_elements.cpp`,
  the render goldens

**Interfaces:**
- Produces: the rasterizer and the measure take `std::string_view utf8`; advances live in a map keyed by `char32_t`,
  filled on first use; a code point the main face lacks is drawn from the first fallback face that has it, else
  `.notdef`. Callers that still hold Windows-1252 bytes decode with `Core::Decode(TextEncoding::Windows1252, ...)` at
  the point they hand text to drawing; C3 to C5 remove those calls.

- [ ] Failing tests: the synthetic font's U+20AC glyph for `"€"` (today's discriminating test, now in UTF-8); `"Ж"`
  drawn from a synthetic fallback face; the width of `"abcd"` unchanged; every render golden of Western text unchanged.
- [ ] Implement; `<mu-text>` passes its attribute as it is.
- [ ] Tests pass on Linux and Windows; commit `feat(render): the game's fonts draw UTF-8 by code point, with fallbacks`.

### Task C3: The data tables decode at load

**Files:**
- Modify: `Client/src/game/Tables/TextTable.{h,cpp}`, `DialogTable`, `ItemTable`, `NpcNames`, `MoveRequirements`,
  `GateTable`, `Credits`, `FilterWords` and any other table with text (`grep -rln "std::string" Client/src/game/Tables`),
  `GameData.cpp` (passes `dataText`)
- Test: the tables' tests

**Interfaces:**
- Consumes: `ClientConfig::dataText` (C1), `Core::Decode` (B1).
- Produces: every table text is UTF-8; `LoadTextTable(file, Core::TextEncoding)` and the same parameter on the other
  loaders.

- [ ] Failing tests: a Text.bmd record with byte `E9` reads `"é"`; the original Text.bmd's 258 high-byte records all
  decode; the filters still match a Western word.
- [ ] Implement; remove the C2 decode calls these tables fed.
- [ ] Tests pass; commit `feat(tables): the original's texts are UTF-8 from the moment they load`.

### Task C4: The wire's texts

**Files:**
- Create: `Client/src/game/Protocol/WireText.h`, `WireText.cpp`
- Modify: the protocol readers and writers of names and messages (`Chat`, `Messenger` with its `FixedText`, `Party`,
  `Guild`, `Social`, `Player`, `PersonalShop`, `FrontEnd`, `Session`), the session that holds `serverText`
- Test: the protocol tests; a new `Client/tests/protocol/test_wire_text.cpp`

**Interfaces:**
- Consumes: `ClientConfig::serverText` (C1), `Core::Decode`, `Core::Encode` (B1).
- Produces: `struct Protocol::WireName { std::string text; std::vector<std::byte> bytes; };` (UTF-8 to show, the bytes
  as received to address a player); `WireName Protocol::ReadName(std::span<const std::byte> field, Core::TextEncoding)`
  and `std::vector<std::byte> Protocol::NameField(const WireName& name, std::size_t size)` (the received bytes when the
  name came from the server, else the text encoded); messages decode to UTF-8 on read and encode within their byte
  limit on write; letters keep `\r\n` on the wire and LF in memory.

- [ ] Failing tests: with the default codec every existing writer test keeps its expected bytes (golden); a name read
  as `{0x4A, 0xE9}` shows `"Jé"`; under `utf-8`, a name with the stray byte `0xFF` shows with U+FFFD and a whisper to it
  sends `0xFF` back; a letter body `"a\nb"` goes out as `a\r\nb` and comes back as `"a\nb"`.
- [ ] Implement.
- [ ] Tests pass; commit `feat(protocol): the server's texts through its codec, names keep their bytes`.

### Task C5: Text fields hold UTF-8

**Files:**
- Modify: `Client/src/game/Ui/TextField.{h,cpp}`, `OldEditInput.cpp`, `OldEditLines.cpp`, `ChatInput.{h,cpp}`,
  `FrontEnd/Credentials.cpp` (since Part A it encodes `--auto-login`'s UTF-8 environment values with
  `EncodeWindows1252Xp`; it moves to `Encode(serverText, ...)` like the login window), the character creation's
  high-byte check that ADR 0016 keeps (bytes `80..af` at even positions)
- Test: `Client/tests/ui/test_text_field.cpp` and the edit tests

**Interfaces:**
- Consumes: `Core::Encode` (B1), the session's `serverText` (C4).
- Produces: fields store UTF-8; the byte limit (10 for names and the whisper target, 50 for messages) is checked with
  `Encode(serverText, text, limit)` and a letter that does not fit is refused whole; the caret, backspace and selection
  move by code point (`Core::ReadUtf8CodePoint`); paste and IME text are taken as UTF-8 with no conversion; the
  creation check's `80..af` even-position rule runs on the encoded bytes.

- [ ] Failing tests: under `windows-1252` a name field takes 10 `"ñ"`, under `utf-8` five; `"Łukasz"` is sent as
  `Lukasz` under `windows-1252`; backspace after `"é"` removes the whole letter; pasting `"ab\r\ncd"` in a one-line field
  stops before CR (as the XP EDIT) and in a letter keeps both lines.
- [ ] Implement; remove the last C2 decode calls.
- [ ] Tests pass; commit `feat(ui): text fields hold UTF-8 and count the server's bytes`.

### Task C6: Remove the old conversions and record the decision

**Files:**
- Modify: delete `Core::DecodeWindows1252` and `Core::EncodeWindows1252Xp` outside the codec; `Client/docs/research/
  12-codificacion.md` § Consecuencias (one paragraph pointing to the new ADR)
- Create: `docs/adr/00NN-utf8-inside.md` (the next free number), amending ADR 0016
- Test: the whole suite (this task changes no behavior)

- [ ] `grep -rn "Windows1252\|EncodeWindows1252Xp\|DecodeWindows1252" Client/src` finds only `Core/TextCodec*` and the
  generated tables.
- [ ] ADR: context (the XP profile, this plan), decision (UTF-8 inside, named codecs, W functions, line-end rule),
  consequences (other pages, the default bytes unchanged).
- [ ] Full suite on Linux and Windows; commit `docs(adr): the client's text is UTF-8 inside`.

## Part D: translations

### Task D1: The catalog

**Files:**
- Create: `third_party/tinygettext/` (pinned commit, zlib licence file, CMake target), `Client/src/engine/I18n/Catalog.h`,
  `Catalog.cpp`, a `modules.tsv` row for `engine/I18n` (the muret-module skill)
- Test: `Client/tests/i18n/test_catalog.cpp`, vectors `Client/tests/vectors/i18n/{es,ru,pl}.po`

**Interfaces:**
- Produces:
  - `static Core::Expected<I18n::Catalog, std::string> I18n::Catalog::Load(const std::filesystem::path& poFile)`
  - `std::string_view Catalog::Translate(std::string_view context, std::string_view id) const` (the id when missing)
  - `std::string_view Catalog::TranslatePlural(std::string_view context, std::string_view singular,
    std::string_view plural, std::uint64_t n) const`
  - `std::string I18n::Format(std::string_view pattern, std::span<const std::string> arguments)`: `{0}` to `{9}`
    replaced, `{{` and `}}` literal; at load, a translation whose placeholders differ from its `msgid`'s is dropped and
    logged.

- [ ] Failing tests: Russian picks forms 0, 1 and 2 for 1, 3 and 5; Polish for 1, 2 and 5; a missing key returns the
  id; a translation with `{1}` for a `msgid` with only `{0}` is dropped; a `.po` with a UTF-8 BOM and CRLF loads.
- [ ] Implement over tinygettext (read its API first); the path reaches it as UTF-8 through `Core::PathText`.
- [ ] Tests pass; commit `feat(i18n): a translation catalog over tinygettext`.

### Task D2: Text.bmd as the source language

**Files:**
- Modify: mutools (a `text export-pot` command, the ai-native-cli skill's envelope), `Client/src/game/Tables/TextTable.cpp`
  (asks the catalog first)
- Create: `Client/assets/Data/MuRet/Lang/game.pot` (generated), `en.po` and `es.po` (first check the language of
  Text.bmd's texts: the `.po` of that language is a copy; the other is a translation Claude drafts and Emanuel reviews)
- Test: mutools tests; `Client/tests/gamelogic/` or the tables' test for the lookup

**Interfaces:**
- Consumes: `I18n::Catalog` (D1), the UTF-8 table (C3).
- Produces: `msgctxt "text:<record>"`, `msgid` = the record's text; `TextTable::Text(n)` returns the active catalog's
  translation, else the table's text.

- [ ] Failing tests: `export-pot` writes 1,645 entries for the original Text.bmd (its non-empty records); with an
  `en.po` that translates record 456, `Text(456)` returns it, and record 457 still returns the table's text.
- [ ] Implement; commit `feat(i18n): Text.bmd exported to a .pot and looked up through the catalog`.

### Task D3: RmlUi documents translated

**Files:**
- Modify: `Client/src/engine/Gui/GuiSystemInterface.{h,cpp}` (`TranslateString`), `GuiHost` (reload the open
  documents when the language changes), the skin guide in `Client/assets/Interface/`
- Test: `Client/tests/gui/test_gui_host.cpp`

**Interfaces:**
- Consumes: `I18n::Catalog` (D1).
- Produces: every RML text node goes through `Translate("skin", text)`; `GuiHost::SetCatalog(const I18n::Catalog*)`
  reloads the open documents and binds their models again.

- [ ] Failing tests: a document with `Options` shows `Opciones` with an `es.po` that translates it; after
  `SetCatalog`, an open document shows the new language and its bound model values are unchanged (Review Focus 5).
- [ ] Implement (RmlUi's localisation page in Context7 first); commit `feat(gui): skins translated through the catalog`.

### Task D4: Our own texts and their extraction

**Files:**
- Create: `Client/tools/i18n/extract.py` (builds `Client/assets/Data/MuRet/Lang/muret.pot` from `I18n::Text("ctx",
  "id")` calls and from the skins' RML text), its test
- Modify: the player-facing texts in C++ (the options panel's rows and notes, error windows the player reads), which
  become English `msgid`s, and `es.po` that keeps today's Spanish for them; log lines stay as they are
- Test: `Client/tools/i18n/test_extract.py`, the options panel tests

**Interfaces:**
- Produces: `std::string_view I18n::Text(std::string_view context, std::string_view id)` (the active catalog's
  translation); CI checks that `muret.pot` matches a fresh extraction, like `contracts.md`.

- [ ] Failing tests: the extractor finds a call and an RML text and writes them with their `#:` references; a panel row
  shows its Spanish text under `es.po`.
- [ ] Implement; commit `feat(i18n): the client's own texts are translatable`.

### Task D5: The language row

**Files:**
- Modify: `Client/src/app/App/Config.{h,cpp}` (`[Interface] Language`), `Client/src/game/Gui/OptionsPanel.{h,cpp}`,
  the season1 options document, `Client/assets/Interface/contracts.md`, the app wiring that loads the catalog and the
  fallback fonts the language needs
- Test: `test_config.cpp`, the options panel tests

**Interfaces:**
- Consumes: D1 to D4.
- Produces: `ClientConfig::language` (`en` by default; a code without a `.po` falls back to `en` with a warning); a
  "Idioma" row listing the `.po` files found, applied on Aceptar like the panel's other rows.

- [ ] Failing tests: the config default and round trip; the row lists `es` and `en` when both files exist; Aceptar
  with `es` changes the open documents and saves `Language = es`.
- [ ] Implement; check the real client in the login, the selection and the game (captures to project files); commit
  `feat(options): choose the language`.

## Self-review notes

- Spec coverage: goals 1 to 6 map to C1-C6, B1-B2, A1-A5, C2, A6 with the Global Constraints' line-end rule, and D1-D5.
  The non-goals hold: no ICU, no HarfBuzz, no double-byte page, server chat untranslated, logs untranslated.
- Order: drawing (C2) changes before any text source (C3-C5), so no screen ever shows UTF-8 bytes as Windows-1252.
- Names: `Core::TextEncoding`, `Core::Decode`, `Core::Encode`, `Core::Encoded`, `Protocol::WireName`, `I18n::Catalog`
  are used with the same spelling in every task.
- The spec's four questions are answered (spec, Answered questions): Windows 10, the system's line end for a new ini,
  English (main) and Spanish, `.po`.
