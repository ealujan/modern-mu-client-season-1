import hashlib
import json
import re
from dataclasses import dataclass, replace
from pathlib import Path
from typing import Final

from mutools.app.documents import decode_document
from mutools.core.checks.text_checks import PRINTF_PATTERN
from mutools.core.checks.translation_checks import check_translation
from mutools.core.documents.text_table import TextTable, decode_text, text_pointer
from mutools.core.errors import ErrorCode, MutoolsError
from mutools.core.findings import Finding, Severity
from mutools.core.formats.po_file import PoEntry, PoFile, po_bytes, read_po
from mutools.core.ports import FileStore

POT_HEADER: Final = (
    ("MIME-Version", "1.0"),
    ("Content-Type", "text/plain; charset=UTF-8"),
    ("Content-Transfer-Encoding", "8bit"),
)
PLURAL_FORMS: Final = {"en": "nplurals=2; plural=(n != 1);", "es": "nplurals=2; plural=(n != 1);"}
LISTED_REFUSALS: Final = 20
_CONTEXT: Final = re.compile(r"text:(0|[1-9]\d*)")


@dataclass(frozen=True, slots=True)
class PotExport:
    path: Path
    source: Path
    entries: int
    changed: bool
    dry_run: bool


@dataclass(frozen=True, slots=True)
class Exported:
    result: PotExport
    warnings: tuple[Finding, ...]


def context_of(number: int) -> str:
    return f"text:{number}"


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


def _entry(source: Path, number: int, text: str) -> PoEntry:
    flags = ("c-format",) if PRINTF_PATTERN.search(text) else ()
    return PoEntry(context_of(number), text, "", (f"{source.name}:{number}",), flags)


def export_pot(store: FileStore, source: Path, out: Path, *, encoding: str | None, dry_run: bool) -> Exported:
    check_name(out, ".pot")
    document = decode_document(store, source, encoding=encoding).document
    if not isinstance(document, TextTable):
        raise MutoolsError(ErrorCode.USAGE, f"{source} is not a text table such as Text.bmd")
    entries: list[PoEntry] = []
    warnings: list[Finding] = []
    for number, record in enumerate(document.records):
        shown = record.split(b"\0", 1)[0]
        if not shown:
            continue
        text = decode_text(shown, document.encoding)
        if text is None:
            message = f"Text {number} is not {document.encoding}: it has no entry"
            warnings.append(Finding("TEXT_NOT_DECODABLE", Severity.WARNING, text_pointer(number), message))
        else:
            entries.append(_entry(source, number, text))
    changed = write_output(store, out, po_bytes(POT_HEADER, entries), dry_run=dry_run)
    return Exported(PotExport(out, source, len(entries), changed, dry_run), tuple(warnings))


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


def number_of(entry: PoEntry) -> int | None:
    found = None if entry.context is None else _CONTEXT.fullmatch(entry.context)
    return None if found is None else int(found[1])


def _read(store: FileStore, path: Path) -> PoFile:
    return read_po(store.read(path))


def _template(store: FileStore, path: Path) -> dict[int, PoEntry]:
    entries: dict[int, PoEntry] = {}
    for entry in _read(store, path).entries:
        number = number_of(entry)
        if number is None or number in entries:
            raise MutoolsError(
                ErrorCode.CORRUPT_FILE,
                f"{path} is not a template of export-pot: msgctxt {entry.context!r} is not a new text:<number>",
            )
        entries[number] = entry
    return entries


def _unique(pairs: list[tuple[str, object]]) -> dict[str, object]:
    found = dict(pairs)
    if len(found) != len(pairs):
        keys = [key for key, _ in pairs]
        twice = next(key for key in keys if keys.count(key) > 1)
        raise MutoolsError(ErrorCode.INVALID_VALUE, f"text {twice}: given twice", pointer=f"/{twice}")
    return found


def _translations(store: FileStore, path: Path) -> dict[str, str]:
    try:
        value = json.loads(store.read(path), object_pairs_hook=_unique)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise MutoolsError(ErrorCode.INVALID_VALUE, f"{path} is not valid JSON: {error}") from error
    if not isinstance(value, dict) or not all(isinstance(text, str) for text in value.values()):
        raise MutoolsError(ErrorCode.INVALID_VALUE, f'{path} is not a JSON object {{"<number>": "text"}}')
    return value


def _translated(template: dict[int, PoEntry], given: dict[str, str]) -> dict[int, str]:
    numbers = {str(number): number for number in template}
    accepted: dict[int, str] = {}
    refused: list[tuple[ErrorCode, str, str]] = []
    for key, text in given.items():
        number = numbers.get(key)
        if number is None:
            refused.append((ErrorCode.POINTER_NOT_FOUND, key, f"text {key}: not in the .pot"))
            continue
        findings = check_translation(f"/{key}", number, template[number].msgid, text) if text else ()
        refused += [(ErrorCode.INVALID_VALUE, key, finding.message) for finding in findings]
        accepted[number] = text
    if refused:
        code, key, _ = refused[0]
        listed = "; ".join(message for _, _, message in refused[:LISTED_REFUSALS])
        more = f"; and {len(refused) - LISTED_REFUSALS} more" if len(refused) > LISTED_REFUSALS else ""
        raise MutoolsError(code, f"{len(refused)} refused, nothing written. {listed}{more}", pointer=f"/{key}")
    return accepted


def make_po(store: FileStore, pot: Path, translations: Path, out: Path, *, language: str, dry_run: bool) -> PoMade:
    check_name(out, ".po")
    if language not in PLURAL_FORMS:
        raise MutoolsError(ErrorCode.USAGE, f"--language is {' or '.join(PLURAL_FORMS)}, not {language!r}")
    template = _template(store, pot)
    texts = _translated(template, _translations(store, translations))
    entries = [replace(template[number], msgstr=texts.get(number, "")) for number in sorted(template)]
    header = (("Language", language), *POT_HEADER, ("Plural-Forms", PLURAL_FORMS[language]))
    changed = write_output(store, out, po_bytes(header, entries), dry_run=dry_run)
    translated = sum(1 for entry in entries if entry.msgstr)
    return PoMade(out, language, len(entries), translated, len(entries) - translated, changed, dry_run)


def _entry_findings(entry: PoEntry, template: dict[int, PoEntry] | None, seen: set[int]) -> tuple[Finding, ...]:
    number = number_of(entry)
    if number is None:
        message = f"msgctxt {entry.context!r} is not text:<number>"
        return (Finding("PO_BAD_CONTEXT", Severity.ERROR, "", message),)
    pointer = text_pointer(number)
    if number in seen:
        return (Finding("PO_DUPLICATE", Severity.ERROR, pointer, f"text {number}: a second entry"),)
    seen.add(number)
    if template is not None and (number not in template or template[number].msgid != entry.msgid):
        message = f"text {number}: the .pot has no entry with this msgid"
        return (Finding("PO_NOT_IN_TEMPLATE", Severity.ERROR, pointer, message),)
    return check_translation(pointer, number, entry.msgid, entry.msgstr) if entry.msgstr else ()


def check_po(store: FileStore, path: Path, *, pot: Path | None) -> PoChecked:
    template = None if pot is None else _template(store, pot)
    entries = _read(store, path).entries
    seen: set[int] = set()
    findings = tuple(finding for entry in entries for finding in _entry_findings(entry, template, seen))
    # The client does not use a fuzzy entry.
    translated = sum(1 for entry in entries if entry.msgstr and "fuzzy" not in entry.flags)
    total = len(entries) if template is None else len(template)
    return PoChecked(path, len(entries), translated, max(total - translated, 0), findings)
