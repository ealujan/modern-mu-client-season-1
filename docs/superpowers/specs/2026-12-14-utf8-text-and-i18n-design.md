# UTF-8 inside, named codecs at the edges, modern line ends, and a translated client

- **Status:** direction approved by Emanuel on 2026-12-14 05:42Z ("UTF-8 adentro y códecs con nombre en los bordes
  [...] esto me gusta, pero lo haría después de la implementación del nuevo diseño, podés armar el plan"). He read the
  analysis in Spanish as the Claude Doc
  [Codificación de texto y saltos de línea en el cliente moderno](https://claude.ai/artifact/ETun3mkMNAWfWgXdRL92ZK);
  this file is its English summary for the repository. At 05:41Z he also asked for the client to be translatable
  (internationalization), part D here. Calls he did not make are marked "(Claude's call)"; open questions are at the end.
- **Plan:** [2026-12-14-utf8-text-and-i18n.md](../plans/2026-12-14-utf8-text-and-i18n.md).
- **Starts after** the interface plan ([design](2026-12-12-interface-data-and-skins-design.md), § Order of work) has
  moved the windows to RmlUi, steps 4 to 6: RmlUi documents are UTF-8 already, so each window ported first is one less
  hand-made conversion to change here (Claude's reading of "después de la implementación del nuevo diseño").
- **Amends:** [ADR 0016](../../adr/0016-texto-occidental-en-windows-1252.md) (the XP Windows-1252 profile stays, as the
  default codec, no longer as the text inside the client).
- **Measured on:** `main` at `4e75199`.

## The ask

- 2026-12-14 05:29Z: how text encoding and line ends work in this client, what to do in a modern version, how MuMain and
  other open-source games solve it, which library (Context7), "uno de los problemas que tiene este cliente es la
  codificación de caracteres en sistemas operativos viejos".
- 05:34Z: "este cliente fue pensado para Windows XP [...] tratemos de ver si lo podemos llegar a codificación más nueva
  y saltos de línea más modernos para Linux/Windows".
- 05:41Z: "mi idea es hacer una internacionalización del cliente".

## What exists today

- Game text lives in `std::string` as Windows-1252 bytes: Text.bmd, chat, names, letters. Each edge converts by hand:
  SDL input and paste through `Core::EncodeWindows1252Xp` (the XP best fit, 441 pairs), copy through
  `Core::DecodeWindows1252`, RmlUi `<mu-text>` encodes its UTF-8 attribute to 1252, FreeType picks the glyph with
  `Core::Windows1252CodePoint` and keeps 256 advances (`FreeTypeRasterizer.cpp:163`).
- Paths are UTF-8 through `u8string` (`Core/PathText.h`); argv arrives in UTF-8 through `SDL_main.h`.
- Code-page leftovers: `SystemFonts.cpp` (`RegEnumValueA`, `GetWindowsDirectoryA`), `Environment.cpp` (`_dupenv_s`, the
  auto-login variables), `LoginReplies.cpp:368` (`path::string()`, which throws in MSVC on a letter outside the ANSI
  page), `Startup.cpp:110` (`path` from a UTF-8 `std::string`), `error_code::message()` (MSVC's `FormatMessageA`: en-US
  first, then the system language in the ANSI page), `Main` without `WIN32` writes UTF-8 to a console in the OEM page.
- The ini reader takes the UTF-8 BOM, LF and CRLF, and rejects a lone CR; it does not recognize UTF-16 (Notepad's
  "Unicode", PowerShell 5.1's `>`). `ConfigWriter.cpp` keeps the BOM and the line end of an existing file and writes a
  new file with LF.
- Files in the original's formats keep CRLF (`MacroFile.cpp:57`, `ScriptRows.cpp:40`); letters carry `\r\n` on the
  wire (`OldEditLines.cpp:34`).

## Goals

1. **UTF-8 inside.** Every text the client holds is UTF-8 in `std::string`. Legacy bytes exist only in a wire or data
   buffer and inside a codec.
2. **Named codecs at the edges.** The server's texts go through the server's codec, `[Server] TextEncoding`, default
   `windows-1252` (the XP profile, byte for byte as today). The original's data files go through `[Data] TextEncoding`,
   default `windows-1252`. Other single-byte pages (1250, 1251, 1253, 1254, 1257) and `utf-8` for servers that speak it
   (OpenMU sends every packet string as UTF-8) are options. Never the system's ANSI page.
3. **Windows through its W functions.** Explicit UTF-8 to UTF-16 conversion at every Windows call that takes text;
   nothing depends on the ANSI page or on the `activeCodePage` manifest (Windows 10 1903+ only, ignored by GDI).
4. **Letters beyond one byte.** The fonts look glyphs up by code point, with bundled fallback faces for the scripts the
   main face lacks.
5. **Modern line ends.** Read LF and CRLF everywhere; write an existing file with the end it has; a new file of ours
   with the system's end (CRLF on Windows, LF on Linux); the original's formats and the wire keep CRLF; text in memory
   uses LF.
6. **A translatable client.** Translations in gettext `.po` files, one per language, read at run time; Text.bmd is the
   fallback; RmlUi documents translated through `SystemInterface::TranslateString`; a language row in the options panel.

## Non-goals

- No change to what the server sees with the default codec: same bytes, same lengths, same timing.
- No ICU, no HarfBuzz (no complex scripts: Arabic, Thai, Indic). ICU can come later for gender or finer plurals.
- No double-byte pages (949, 936, 950) until a server needs one.
- Chat and notices from the server are not translated: they are in the server's language.
- Log lines stay in Spanish and are not translated.

## The design

### A. The edges with Windows and the line ends (no visible change)

`Platform::WideText` converts UTF-8 to UTF-16 and back (`MultiByteToWideChar` and `WideCharToMultiByte` with
`CP_UTF8`, `MB_ERR_INVALID_CHARS`), Windows only. The font list, the environment and the system error texts go through
it; paths go through `Core::PathText` and `Core::PathFromUtf8` only. `Core::StderrSink` writes with `WriteConsoleW`
when its stream is a console. The ini reader names UTF-16 and invalid UTF-8 with "save it as UTF-8"; the writer creates
a new file with the system's end. mutools gets a `cp1252` codec equal to `Core/Windows1252.cpp`.

### B. Named codecs

`Core::TextCodec` decodes bytes to UTF-8 and encodes UTF-8 to bytes within a byte limit, never cutting a letter. Its
codecs: `windows-1252` (today's XP profile), five generated single-byte tables, and `utf-8`. Every single-byte codec
round-trips the 256 bytes, so a name the server sent goes back as the same bytes (a whisper reply finds its player).
Names that identify a player also keep their wire bytes next to their display text (Claude's call), so a name that
does not decode cleanly still works as an address.

### C. UTF-8 inside

The tables decode at load, the protocol decodes and encodes at its read and write functions, the text fields hold UTF-8
and measure their limits in the server codec's bytes, the caret moves by letter, `<mu-text>` takes UTF-8 as it is, and
FreeType draws by code point with advances in a map. Checks the original runs on bytes (the character name's `80..af`
rule) run on the encoded bytes.

### D. Translation

`I18n::Catalog` reads `.po` files with tinygettext (zlib licence, reads `.po` directly, knows the `Plural-Forms`
formulas; used by SuperTux and 0 A.D.; vendored in `third_party/`, since vcpkg has no port). Lookups by `msgctxt` and
`msgid`; placeholders `{0}` formatted with `std::vformat` and checked at load (a translation that does not format is
dropped and the original text shows). mutools exports Text.bmd to a `.pot` once (`msgctxt` = the record number). The
language is `[Interface] Language`, chosen in the options panel; a change reloads the open documents. English is the
main language (Emanuel, 2026-12-14 08:24Z): the default and the fallback is `en`, our own texts are written in English
(their `msgid`), and Spanish is the second language, `es.po`, holding today's Spanish texts.

## How others do it

MuMain holds `wchar_t` inside and converts to UTF-8 at RmlUi, logs and files, talks UTF-8 to OpenMU, translates with
ResX files turned into typed C++ (12 languages), and bundles fallback fonts (Liberation Sans, DejaVu Sans, Noto Sans TC,
SC and JP, NanumGothic). OpenMW keeps UTF-8 with a configurable legacy `encoding` (win1250, win1251, win1252) from
generated tables and translates with ICU MessageFormat. ScummVM has a `CodePage` per game. OpenTTD keeps UTF-8 and
converts to `wchar_t` for Windows. Wesnoth translates with Boost.Locale; SuperTux and 0 A.D. with tinygettext.

## Constraints

- docs/CODING_RULES.md, `.clang-format`, one concept per PR, English code and comments, one behavior per test.
- Library APIs looked up in Context7 before use (Emanuel's standing preference).
- MuMain has no license: behavior only.
- Windows CI (`windows-2022`, toolset v143) runs every Windows-only test.
- The oldest Windows is **Windows 10** (Emanuel, 2026-12-14 06:01Z, card "Windows 10, sin cortar a 7"). The code still
  calls nothing Windows 7 lacks (no `activeCodePage` manifest, no API newer than Windows 7), so it likely keeps running
  there without being promised or tested. Visual Studio 2026's toolset cannot target Windows 7, 8 or 8.1, so moving to
  it later is allowed.

## Testing

- Golden wire tests: with the default codec every text packet's bytes equal today's.
- Codec tests: the XP vectors of `test_windows1252*` move to the codec; each generated table round-trips 256 bytes and,
  on Windows CI, matches `MultiByteToWideChar` for its page.
- Windows-only tests: a UTF-16 round trip of "ñ€漢😀", an environment variable "Ñandú" read back in UTF-8, a system
  error text that is valid UTF-8.
- Line-end tests in the config reader and writer for UTF-16, ANSI and a new file.
- Catalog tests with a small `.po` in `Client/tests/vectors/`: plural forms for Spanish, Russian and Polish, a missing
  key, a translation whose placeholders do not format.

## Answered questions

Emanuel answered all four on 2026-12-14; the tasks take these answers.

1. The oldest Windows: **Windows 10** (06:01Z card, and 08:24Z "yo uso windows 10 como mínimo"), see Constraints.
2. A new ini's line end: the system's (CRLF on Windows, LF on Linux), read from his 08:24Z answer to aim at Windows 10.
3. The first languages: **English and Spanish, English the main one** (08:24Z "castellano e inglés, donde el inglés sea
   el principal"). Neither needs a new font; the DejaVu fallback of C stays for names in other scripts.
4. The translation files: **`.po`** (08:24Z "hagamos como recomendás").
