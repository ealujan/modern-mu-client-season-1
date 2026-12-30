import re
from collections.abc import Iterable, Mapping
from dataclasses import dataclass
from typing import Final

from mutools.core.checks.text_checks import printf_marks, printf_marks_match
from mutools.core.findings import Severity
from mutools.core.formats.po_file import PoEntry

# "{{" is a brace, as the client's I18n::Format reads it.
_NUMBERED: Final = re.compile(r"\{\{|\{\d\}")


@dataclass(frozen=True, slots=True)
class SkinFinding:
    code: str
    severity: Severity
    file: str
    line: int
    message: str


@dataclass(frozen=True, slots=True)
class Place:
    file: str
    line: int


def _numbered(text: str) -> frozenset[str]:
    return frozenset(_NUMBERED.findall(text)) - {"{{"}


def _shown(text: str) -> str:
    return " ".join([*sorted(_numbered(text)), *printf_marks(text)]) or "none"


def _keeps_marks(source: str, translated: str) -> bool:
    return _numbered(source) == _numbered(translated) and printf_marks_match(source, translated)


def bare_word(text: str, place: Place) -> SkinFinding:
    message = f"{text!r} is not in tr('...'): it stays the same in every language"
    return SkinFinding("BARE_WORD", Severity.ERROR, place.file, place.line, message)


def missing_translations(
    language: str, words: Mapping[str, tuple[Place, ...]], entries: Iterable[PoEntry]
) -> tuple[SkinFinding, ...]:
    translated = {entry.msgid for entry in entries if entry.context is None and entry.msgstr}
    return tuple(
        SkinFinding(
            "MISSING_TRANSLATION", Severity.ERROR, places[0].file, places[0].line, f"{text!r} has no {language} text"
        )
        for text, places in words.items()
        if text not in translated
    )


def entry_findings(file: str, words: Iterable[str], entries: Iterable[PoEntry]) -> tuple[SkinFinding, ...]:
    used = frozenset(words)
    findings: list[SkinFinding] = []
    for entry in entries:
        if entry.context is not None or entry.msgid not in used:
            message = f"no document of the skin has tr({entry.msgid!r})"
            findings.append(SkinFinding("UNUSED_TRANSLATION", Severity.WARNING, file, entry.line, message))
        elif entry.msgstr and not _keeps_marks(entry.msgid, entry.msgstr):
            message = f"{entry.msgid!r} has the marks {_shown(entry.msgid)} and its text {_shown(entry.msgstr)}"
            findings.append(SkinFinding("MARK_MISMATCH", Severity.ERROR, file, entry.line, message))
    return tuple(findings)
