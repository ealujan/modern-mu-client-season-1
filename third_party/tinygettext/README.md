# tinygettext (vendored)

https://github.com/tinygettext/tinygettext at commit `0ebef71ef7aa07ec6d026164fbe9472e6f82a583` (zlib licence,
`LICENSE.md`). It reads gettext `.po` files; `Client/src/engine/I18n/Catalog.cpp` is its only user.

Built with `TINYGETTEXT_UTF8_ONLY` (no iconv, no SDL2), static, linked into Engine.

Left out: `DictionaryManager`, the file system classes (with `dirent.h`), `Language` and `tinygettext.cpp`, the tests
and the upstream build files.

Changes to the sources, each marked "MuRet change" or listed here:

- `POParser::parse` takes `use_fuzzy` (upstream's static entry point always used the fuzzy entries).
- `Dictionary` keeps each plural entry's `msgid_plural` (`get_plural_ids`), to check its placeholders.
- `po_parser.cpp`: `isspace` gets an `unsigned char` (a UTF-8 byte is negative as `char`, and MSVC's Debug library
  aborts on it), and the unused include of `language.hpp` is gone.

Known limit: `Plural-Forms` is looked up in a fixed table of formulas (`plural_forms.cpp`), ignoring spaces. A formula
written otherwise is logged as unknown.
