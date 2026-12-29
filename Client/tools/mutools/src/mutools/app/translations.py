import hashlib
from dataclasses import dataclass
from pathlib import Path
from typing import Final

from mutools.app.documents import decode_document
from mutools.core.checks.text_checks import PRINTF_PATTERN
from mutools.core.documents.text_table import TextTable, decode_text, text_pointer
from mutools.core.errors import ErrorCode, MutoolsError
from mutools.core.findings import Finding, Severity
from mutools.core.formats.po_file import PoEntry, po_bytes
from mutools.core.ports import FileStore

POT_HEADER: Final = (
    ("MIME-Version", "1.0"),
    ("Content-Type", "text/plain; charset=UTF-8"),
    ("Content-Transfer-Encoding", "8bit"),
)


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


def _check_name(path: Path, suffix: str) -> None:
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
    _check_name(out, ".pot")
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
