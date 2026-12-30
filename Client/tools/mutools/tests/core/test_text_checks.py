from pathlib import Path

import pytest

from mutools.core.checks.text_checks import check_text_record, check_text_table, printf_marks, printf_specifiers
from mutools.core.checks.translation_checks import check_translation
from mutools.core.documents.text_table import TEXT_RECORD_COUNT, TEXT_RECORD_SIZE, TextTable


def test_specifiers_skip_the_percent_sign() -> None:
    assert printf_specifiers("%s chance de sucesso : %d%%") == ("%s", "%d")


@pytest.mark.parametrize(
    ("text", "marks"),
    [
        ("% d points for % s", ("%d", "%s")),
        ("%02d:%-5s and %0.2f", ("%d", "%s", "%f")),
        ("%*d of %.*f", ("%*d", "%*f")),
        ("%I64d Zen, %lu", ("%I64d", "%lu")),
        ("100%% sure", ("%%",)),
        ("150% attack, 5% ", ("%?", "%?")),
        ("+20%", ("%?",)),
    ],
)
def test_a_mark_is_what_printf_takes_from_its_arguments(text: str, marks: tuple[str, ...]) -> None:
    assert printf_marks(text) == marks


# The pairs that the client's I18n::Catalog must judge the same way.
MARKS = Path(__file__).resolve().parents[4] / "tests" / "data" / "i18n" / "marks.tsv"


@pytest.mark.parametrize(
    ("text", "translation", "accepted"),
    [line.split("\t") for line in MARKS.read_text(encoding="utf-8").splitlines() if not line.startswith("#")],
)
def test_check_po_judges_the_marks_as_the_client_does(text: str, translation: str, accepted: str) -> None:
    findings = check_translation("/texts/1", "text:1", text, translation)
    assert [finding.code for finding in findings] == ([] if accepted == "yes" else ["PO_PRINTF_MISMATCH"])


def test_a_loose_percent_is_not_a_specifier() -> None:
    assert printf_specifiers("150% attack") == ()


def test_changing_a_specifier_is_a_warning() -> None:
    records = [bytes(TEXT_RECORD_SIZE)] * TEXT_RECORD_COUNT
    records[577] = b"Aumenta %d%% de Dano".ljust(TEXT_RECORD_SIZE, b"\0")
    original = TextTable(tuple(records), "cp1252")
    edited = original.with_text(577, "Aumenta %s%% de Dano")
    findings = check_text_table(edited, original)
    assert [(finding.code, finding.severity, finding.pointer) for finding in findings] == [
        ("PRINTF_CHANGED", "warning", "/texts/577")
    ]


def test_an_unchanged_table_has_no_findings() -> None:
    table = TextTable((bytes(TEXT_RECORD_SIZE),) * TEXT_RECORD_COUNT, "cp1252")
    assert check_text_table(table, table) == ()


def findings_of_record(record: bytes) -> list[tuple[str, str]]:
    records = [bytes(TEXT_RECORD_SIZE)] * TEXT_RECORD_COUNT
    records[9] = record.ljust(TEXT_RECORD_SIZE, b"\0")
    findings = check_text_table(TextTable(tuple(records), "cp1252"), None)
    return [(finding.code, finding.pointer) for finding in findings]


def test_bytes_after_the_end_of_a_text_are_a_tail() -> None:
    assert findings_of_record(b"abc\0xyz") == [("TEXT_HAS_TAIL", "/texts/9")]


def test_bytes_the_encoding_cannot_read_are_not_decodable() -> None:
    assert findings_of_record(b"\x81") == [("TEXT_NOT_DECODABLE", "/texts/9")]


def test_one_record_is_checked_against_its_bytes_before() -> None:
    before = b"Aumenta %d%% de Dano".ljust(TEXT_RECORD_SIZE, b"\0")
    after = b"Aumenta %s%% de Dano".ljust(TEXT_RECORD_SIZE, b"\0")
    assert [finding.code for finding in check_text_record(577, after, before, "cp1252")] == ["PRINTF_CHANGED"]
    assert check_text_record(577, after, None, "cp1252") == ()
    assert check_text_record(577, after, after, "cp1252") == ()
