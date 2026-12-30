import hashlib
import json
from collections.abc import Iterable
from dataclasses import dataclass, replace
from pathlib import Path
from typing import Final

from mutools.app.documents import open_document
from mutools.core.checks.text_checks import PRINTF_PATTERN
from mutools.core.checks.translation_checks import check_translation
from mutools.core.errors import ErrorCode, MutoolsError
from mutools.core.findings import Finding, Severity
from mutools.core.formats.po_file import PoEntry, PoFile, po_bytes, read_po
from mutools.core.game_texts import (
    CATALOG_FILES,
    LITERALS_FILE,
    GameText,
    game_texts,
    literal_texts,
    pointer_of,
)
from mutools.core.ports import FileStore

POT_HEADER: Final = (
    ("MIME-Version", "1.0"),
    ("Content-Type", "text/plain; charset=UTF-8"),
    ("Content-Transfer-Encoding", "8bit"),
)
PLURAL_FORMS: Final = {"en": "nplurals=2; plural=(n != 1);", "es": "nplurals=2; plural=(n != 1);"}
LISTED_REFUSALS: Final = 20


@dataclass(frozen=True, slots=True)
class PotExport:
    path: Path
    sources: tuple[Path, ...]
    entries: int
    changed: bool
    dry_run: bool


@dataclass(frozen=True, slots=True)
class Exported:
    result: PotExport
    warnings: tuple[Finding, ...]


def check_name(path: Path, suffix: str) -> None:
    if path.suffix.casefold() != suffix:
        raise MutoolsError(ErrorCode.USAGE, f"--out is a {suffix} file, not {path.name}")


def write_output(store: FileStore, out: Path, data: bytes, *, dry_run: bool) -> bool:
    current = store.read(out) if store.exists(out) else None
    if current == data:
        return False
    if not dry_run:
        expected = None if current is None else hashlib.sha256(current).hexdigest()
        store.write(out, data, expected_sha256=expected)
    return True


def _texts_of(store: FileStore, source: Path, encoding: str | None) -> tuple[GameText, ...]:
    opened = open_document(store, source, encoding=encoding)
    texts = game_texts(opened.identified.format.name, opened.document, opened.view)
    if texts is None:
        raise MutoolsError(ErrorCode.USAGE, f"{source} is not {CATALOG_FILES}: a catalog has no texts of it")
    return texts


def _entry(source: str, context: str, place: str, text: str) -> PoEntry:
    flags = ("c-format",) if PRINTF_PATTERN.search(text) else ()
    return PoEntry(context, text, "", (f"{source}:{place}",), flags)


def export_pot(
    store: FileStore, sources: Iterable[Path], out: Path, *, literals: bool, encoding: str | None, dry_run: bool
) -> Exported:
    check_name(out, ".pot")
    sources = tuple(sources)
    entries: dict[str, PoEntry] = {}
    warnings: list[Finding] = []
    for source in sources:
        for found in _texts_of(store, source, encoding):
            if found.context in entries:
                raise MutoolsError(ErrorCode.USAGE, f"{source}: {found.context} is in another of the files too")
            if found.text is None:
                message = f"{found.context} is not text in the file's encoding: it has no entry"
                pointer = pointer_of(found.context) or ""
                warnings.append(Finding("TEXT_NOT_DECODABLE", Severity.WARNING, pointer, message))
            else:
                entries[found.context] = _entry(source.name, found.context, found.place, found.text)
    if literals:
        for found in literal_texts():
            entries[found.context] = _entry(LITERALS_FILE, found.context, found.place, found.text or "")
    changed = write_output(store, out, po_bytes(POT_HEADER, entries.values()), dry_run=dry_run)
    return Exported(PotExport(out, sources, len(entries), changed, dry_run), tuple(warnings))


@dataclass(frozen=True, slots=True)
class PoMade:
    path: Path
    language: str
    entries: int
    translated: int
    missing: int
    changed: bool
    dry_run: bool


@dataclass(frozen=True, slots=True)
class PoChecked:
    path: Path
    entries: int
    translated: int
    missing: int
    findings: tuple[Finding, ...]


def _read(store: FileStore, path: Path) -> PoFile:
    return read_po(store.read(path))


def _template(store: FileStore, path: Path) -> dict[str, PoEntry]:
    entries: dict[str, PoEntry] = {}
    for entry in _read(store, path).entries:
        context = entry.context or ""
        if pointer_of(context) is None or context in entries:
            raise MutoolsError(
                ErrorCode.CORRUPT_FILE,
                f"{path} is not a template of export-pot: msgctxt {entry.context!r} is not a new text's",
            )
        entries[context] = entry
    return entries


def _unique(pairs: list[tuple[str, object]]) -> dict[str, object]:
    found = dict(pairs)
    if len(found) != len(pairs):
        keys = [key for key, _ in pairs]
        twice = next(key for key in keys if keys.count(key) > 1)
        raise MutoolsError(ErrorCode.INVALID_VALUE, f"{twice}: given twice", pointer=f"/{twice}")
    return found


def _translations(store: FileStore, path: Path) -> dict[str, str]:
    try:
        value = json.loads(store.read(path), object_pairs_hook=_unique)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise MutoolsError(ErrorCode.INVALID_VALUE, f"{path} is not valid JSON: {error}") from error
    if not isinstance(value, dict) or not all(isinstance(text, str) for text in value.values()):
        raise MutoolsError(ErrorCode.INVALID_VALUE, f'{path} is not a JSON object {{"<msgctxt>": "text"}}')
    return value


def _check_given(template: dict[str, PoEntry], given: dict[str, str]) -> None:
    refused: list[tuple[ErrorCode, str, str]] = []
    for context, text in given.items():
        if context not in template:
            refused.append((ErrorCode.POINTER_NOT_FOUND, context, f"{context}: not a msgctxt of the .pot"))
            continue
        findings = check_translation(f"/{context}", context, template[context].msgid, text) if text else ()
        refused += [(ErrorCode.INVALID_VALUE, context, finding.message) for finding in findings]
    if refused:
        code, context, _ = refused[0]
        listed = "; ".join(message for _, _, message in refused[:LISTED_REFUSALS])
        more = f"; and {len(refused) - LISTED_REFUSALS} more" if len(refused) > LISTED_REFUSALS else ""
        raise MutoolsError(code, f"{len(refused)} refused, nothing written. {listed}{more}", pointer=f"/{context}")


def make_po(store: FileStore, pot: Path, translations: Path, out: Path, *, language: str, dry_run: bool) -> PoMade:
    check_name(out, ".po")
    if language not in PLURAL_FORMS:
        raise MutoolsError(ErrorCode.USAGE, f"--language is {' or '.join(PLURAL_FORMS)}, not {language!r}")
    template = _template(store, pot)
    texts = _translations(store, translations)
    _check_given(template, texts)
    entries = [replace(entry, msgstr=texts.get(context, "")) for context, entry in template.items()]
    header = (("Language", language), *POT_HEADER, ("Plural-Forms", PLURAL_FORMS[language]))
    changed = write_output(store, out, po_bytes(header, entries), dry_run=dry_run)
    translated = sum(1 for entry in entries if entry.msgstr)
    return PoMade(out, language, len(entries), translated, len(entries) - translated, changed, dry_run)


def _entry_findings(entry: PoEntry, template: dict[str, PoEntry] | None, seen: set[str]) -> tuple[Finding, ...]:
    context = entry.context or ""
    pointer = pointer_of(context)
    if pointer is None:
        message = f"msgctxt {entry.context!r} is not one of export-pot's"
        return (Finding("PO_BAD_CONTEXT", Severity.ERROR, "", message),)
    if context in seen:
        return (Finding("PO_DUPLICATE", Severity.ERROR, pointer, f"{context}: a second entry"),)
    seen.add(context)
    if template is not None and (context not in template or template[context].msgid != entry.msgid):
        message = f"{context}: the .pot has no entry with this msgid"
        return (Finding("PO_NOT_IN_TEMPLATE", Severity.ERROR, pointer, message),)
    return check_translation(pointer, context, entry.msgid, entry.msgstr) if entry.msgstr else ()


def check_po(store: FileStore, path: Path, *, pot: Path | None) -> PoChecked:
    template = None if pot is None else _template(store, pot)
    entries = _read(store, path).entries
    seen: set[str] = set()
    findings = tuple(finding for entry in entries for finding in _entry_findings(entry, template, seen))
    # The client does not use a fuzzy entry.
    translated = sum(1 for entry in entries if entry.msgstr and "fuzzy" not in entry.flags)
    total = len(entries) if template is None else len(template)
    return PoChecked(path, len(entries), translated, max(total - translated, 0), findings)
