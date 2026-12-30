# 0040. UTF-8 inside: bytes for the rules, letters for the eyes

**Status** · Accepted as parts B to D of
[UTF-8 inside and a translated client](../superpowers/specs/2026-12-14-utf8-text-and-i18n-design.md), a direction
Emanuel approved on 2026-12-14. It replaces the part of [ADR 0016](0016-texto-occidental-en-windows-1252.md) about what
the client holds and what the rasterizer reads; 0016's windows-1252 profile stays, as the default codec.

## Context

- **What the original does.** `main.exe` has no encoding of its own: a text is bytes, one per letter in the system's
  page, from the packet and `Text.bmd` to `TextOutA`. Its rules run on those bytes: 10 for a name, 60 for a chat
  message, the triggers that `0x576960` looks for, the bytes `80..af` that may not be in a new character's name.
- **What the client did.** It held the same windows-1252 bytes and converted at each edge: SDL's input, the clipboard,
  RmlUi, the rasterizer. A server with another page showed the wrong letters, and a text of ours outside windows-1252,
  a translation first of all, could not be shown.
- **The way here.** While the texts moved one family at a time, a tolerant reader (`ReadMixed`) took each one in either
  encoding. It hid the sources that nobody had moved, so it goes with the last of them.

## Decision

1. **Bytes for the rules, UTF-8 for the eyes.** Whatever is compared, sorted, limited or sent as the original does
   keeps the original's bytes. Whatever is shown, measured or typed is UTF-8 in a `std::string`. A text changes once,
   at its source, with `Core::Decode` or `Core::Encode` and an encoding with a name (`Core/TextCodec.h`): never
   tolerant, never the system's page.
2. **Two encodings, both from the config** (`Kernel::TextEncodings`): `[Server] TextEncoding` for what the server sends
   and reads, `[Data] TextEncoding` for the original's tables. Both are windows-1252 without the key.
3. **The wire.** A text of a packet is a `Network::WireText`, which does not turn into a string by itself: `Bytes()` is
   for the rules, `Shown(encoding)` for the eyes, `ToWire(utf8, encoding, maxBytes)` for sending.
4. **Names stay bytes** in the state (players, guilds, sets), because they are the key that a whisper, a trade or a
   guild uses; the page may lack a letter, and the bytes still find the player. `Kernel::ShownName` decodes a copy
   where one is drawn.
5. **The tables.** `TextTable::Text(i)` is UTF-8 and translated; `TextTable::Record(i)` is the file's bytes, for a
   comparison or a send. The other tables decode when they load, or keep both (`ItemRecord`).
6. **Fields.** `Ui::TextField` holds UTF-8, moves by letter and counts its limit in the server's bytes; `Encoded()` is
   what is sent.
7. **Translation.** `lang/en.po` and `lang/es.po`, gettext files read by tinygettext (vendored in
   [`third_party/tinygettext`](../../third_party/tinygettext/README.md)), are looked up by context: `text:<n>`
   (`Text.bmd`), `dialog:`, `slide:`, `quest:` and `literal:` (the 14 Korean texts of the executable). The `msgid` is
   the original's text, which shows when an entry is missing. A blank `msgstr` (`" "`) on a `slide:` takes that banner
   out: so go the 19 that name the old server's page, its VIP or its commands (Emanuel, 2026-12-30). A skin's own words
   are English inside `tr('...')`, with its own `lang/es.po`.
8. **The language** is `[Interface] Language` and a row of the options panel. Without the key, it is the first of the
   system's preferred languages that has a catalog, or English. `App::LanguageChange` applies it between two frames, so
   that no frame has two languages, and `IScene::TextsChanged` tells the scene to read again the texts it keeps.
9. **What is not translated:** the names of items, sets, monsters and NPCs, the commands and the emotes' triggers, what
   the server or a player says, and what was already said when the language changed.
   Fifteen items and six skills, which the installation's tables have in Chinese, in Korean or with a stray byte, get
   their English name when the client starts (`Tables/MendedNames.h`).

## Consequences

- **The server sees the same bytes** with the default encodings: the wire goldens and the recordings under
  `Client/tests/data` did not change.
- **Another page.** Names, chat, letters and tables read and write in the page the config names. A letter it does not
  have goes as `?`. The files' bytes are compared with the server's bytes as they are, so when `[Server]` and `[Data]`
  differ, the accented triggers 270 and 271 (emotes) and the word 457, which a new name may not have, no longer match.
  Their ASCII neighbours do.
- **An invalid text shows U+FFFD** instead of a letter that may be wrong: a source that forgets to decode is seen.
- **Gained:** letters outside windows-1252, which the fallback fonts draw, and a language that changes while playing.
- **Lost:** a table's text is held twice, and a count of bytes is no longer a count of letters. A constant that counts
  letters says it (`ChatTextLetters`).
- **What holds it:** `check_layers.py` fails when a file under `game/` names one of the old conversions. The tests are
  `TextCodecTest`, `WireTextTest`, `TextFieldTest`, `GoldenTextTable`, `CatalogTest`, and one per place that shows a
  name in windows-1251, such as `SiegeViewsTest.TheHoldersAreReadInTheServersEncoding`.
