import re

from mutools.core.documents.text_table import TEXT_RECORD_SIZE, TextTable, decode_text, has_tail, text_pointer
from mutools.core.findings import Finding, Severity

# The client's I18n::Catalog compares by the same rule. Many texts of Text.bmd say "% d" or "% s" for "%d" or "%s";
# before any other letter "% " is a loose percent ("150% attack").
PRINTF_PATTERN = re.compile(
    r"%(?:%| [ds]|[-+#0']*(\*|\d+)?(?:\.(\*|\d+)?)?((?:hh|h|ll|l|L|j|z|t|I64|I32|I)?[diouxXeEfFgGaAcspn]))"
)
_PERCENT = re.compile(rf"{PRINTF_PATTERN.pattern}|%")
LOOSE_PERCENT = "%?"


def _mark(match: re.Match[str], spaced: bool) -> str:
    if match[0] == "%" or (not spaced and match[0] in ("% d", "% s")):
        return LOOSE_PERCENT
    if match[3] is None:
        return match[0].replace(" ", "")
    return "%" + "*" * [match[1], match[2]].count("*") + match[3]


def printf_marks(text: str, spaced: bool = True) -> tuple[str, ...]:
    """Without `spaced`, "% d" and "% s" are loose percents."""
    return tuple(_mark(match, spaced) for match in _PERCENT.finditer(text))


def printf_marks_match(source: str, translated: str) -> bool:
    """The client's rule: a text without conversions is not given to sprintf, so loose percents do not count."""
    converts = bool(printf_specifiers(source))
    marks, given = printf_marks(source), printf_marks(translated, spaced=converts)
    if not converts:
        marks = tuple(mark for mark in marks if mark != LOOSE_PERCENT)
        given = tuple(mark for mark in given if mark != LOOSE_PERCENT)
    return marks == given


def printf_specifiers(text: str) -> tuple[str, ...]:
    return tuple(mark for mark in printf_marks(text) if mark not in ("%%", LOOSE_PERCENT))


def check_text_record(index: int, record: bytes, before: bytes | None, encoding: str) -> tuple[Finding, ...]:
    pointer = text_pointer(index)
    text = decode_text(record, encoding)
    findings: list[Finding] = []
    if b"\0" not in record:
        findings.append(
            Finding(
                "TEXT_FILLS_RECORD",
                Severity.WARNING,
                pointer,
                f"Text {index} fills all {TEXT_RECORD_SIZE} bytes with no 0 after it: "
                "the client reads it on into the next record",
            )
        )
    if text is None and has_tail(record):
        findings.append(
            Finding(
                "TEXT_HAS_TAIL",
                Severity.INFO,
                pointer,
                f"Text {index} has bytes after its first 0, which the client does not show: kept as hex",
            )
        )
    elif text is None:
        findings.append(
            Finding("TEXT_NOT_DECODABLE", Severity.INFO, pointer, f"Text {index} is not {encoding}: kept as hex")
        )
    elif before is not None and before != record:
        earlier = decode_text(before, encoding)
        if earlier is not None and printf_specifiers(earlier) != printf_specifiers(text):
            findings.append(
                Finding(
                    "PRINTF_CHANGED",
                    Severity.WARNING,
                    pointer,
                    f"Text {index} changed its printf specifiers from {printf_specifiers(earlier)} "
                    f"to {printf_specifiers(text)}: the client may pass it to sprintf",
                )
            )
    return tuple(findings)


def check_text_table(table: TextTable, original: TextTable | None) -> tuple[Finding, ...]:
    findings: list[Finding] = []
    for index, record in enumerate(table.records):
        before = None if original is None else original.records[index]
        findings.extend(check_text_record(index, record, before, table.encoding))
    return tuple(findings)
