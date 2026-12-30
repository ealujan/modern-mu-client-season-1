from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path
from typing import Final

from mutools.app.translations import POT_HEADER, check_name, write_output
from mutools.core.checks.skin_checks import (
    Place,
    SkinFinding,
    bare_word,
    entry_findings,
    missing_translations,
)
from mutools.core.errors import ErrorCode, MutoolsError
from mutools.core.formats.po_file import PoEntry, po_bytes, read_po
from mutools.core.formats.rml_words import DocumentWords, document_words
from mutools.core.ports import FileStore

LANGUAGES: Final = "lang"
# The client looks here for a word that the skin does not translate.
BASE_SKIN: Final = "season1"


@dataclass(frozen=True, slots=True)
class SkinPotExport:
    path: Path
    skin: Path
    documents: int
    words: int
    changed: bool
    dry_run: bool


@dataclass(frozen=True, slots=True)
class SkinChecked:
    path: Path
    documents: int
    words: int
    languages: tuple[str, ...]
    findings: tuple[SkinFinding, ...]


@dataclass(frozen=True, slots=True)
class _Skin:
    documents: dict[str, DocumentWords]

    def words(self) -> dict[str, tuple[Place, ...]]:
        places: dict[str, list[Place]] = {}
        for file, document in self.documents.items():
            for word in document.translated:
                places.setdefault(word.text, []).append(Place(file, word.line))
        return {text: tuple(places[text]) for text in sorted(places)}


def _document(store: FileStore, path: Path) -> DocumentWords:
    try:
        return document_words(store.read(path).decode("utf-8-sig"))
    except UnicodeDecodeError as error:
        raise MutoolsError(ErrorCode.CORRUPT_FILE, f"{path} is not UTF-8 at byte {error.start}") from error
    except MutoolsError as error:
        raise MutoolsError(error.code, f"{path}: {error.message}") from error


def _read_skin(store: FileStore, folder: Path) -> _Skin:
    documents = [path for path in store.list_files(folder) if path.suffix.casefold() == ".rml"]
    if not documents:
        raise MutoolsError(ErrorCode.USAGE, f"{folder} is not a skin: it has no .rml document")
    return _Skin({path.relative_to(folder).as_posix(): _document(store, path) for path in documents})


def _translations(store: FileStore, skin: Path) -> dict[str, tuple[PoEntry, ...]]:
    folder = skin / LANGUAGES
    if not store.exists(folder):
        return {}
    found: dict[str, tuple[PoEntry, ...]] = {}
    for path in store.files_in(folder):
        if path.suffix.casefold() != ".po":
            continue
        try:
            found[path.stem] = read_po(store.read(path)).entries
        except MutoolsError as error:
            raise MutoolsError(error.code, f"{path}: {error.message}") from error
    return found


def export_skin_pot(store: FileStore, folder: Path, out: Path, *, dry_run: bool) -> SkinPotExport:
    check_name(out, ".pot")
    skin = _read_skin(store, folder)
    words = skin.words()
    entries = [
        PoEntry(None, text, "", tuple(f"{place.file}:{place.line}" for place in places))
        for text, places in words.items()
    ]
    changed = write_output(store, out, po_bytes(POT_HEADER, entries), dry_run=dry_run)
    return SkinPotExport(out, folder, len(skin.documents), len(words), changed, dry_run)


def _findings(
    skin: _Skin, own: dict[str, tuple[PoEntry, ...]], base: dict[str, tuple[PoEntry, ...]]
) -> Iterator[SkinFinding]:
    for file, document in skin.documents.items():
        for word in document.bare:
            yield bare_word(word.text, Place(file, word.line))
    words = skin.words()
    for language in sorted(own.keys() | base.keys()):
        entries = own.get(language, ())
        yield from missing_translations(language, words, (*entries, *base.get(language, ())))
        yield from entry_findings(f"{LANGUAGES}/{language}.po", words, entries)


def check_skin(store: FileStore, folder: Path) -> SkinChecked:
    skin = _read_skin(store, folder)
    own = _translations(store, folder)
    base = _translations(store, folder.resolve().parent / BASE_SKIN)
    findings = tuple(_findings(skin, own, base))
    languages = tuple(sorted(own.keys() | base.keys()))
    return SkinChecked(folder, len(skin.documents), len(skin.words()), languages, findings)
