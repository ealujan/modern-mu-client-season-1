from mutools.core.checks.text_checks import printf_marks, printf_marks_match
from mutools.core.findings import Finding, Severity

LITERAL_NEWLINE = "\\n"


def _listed(marks: tuple[str, ...]) -> str:
    return " ".join(marks) or "none"


def check_translation(pointer: str, number: int, source: str, translated: str) -> tuple[Finding, ...]:
    findings: list[Finding] = []
    marks, given = printf_marks(source), printf_marks(translated)
    if not printf_marks_match(source, translated):
        shown = f"are {_listed(given)} and the original's are {_listed(marks)}"
        message = f"text {number}: the printf marks {shown}, in that order"
        findings.append(Finding("PO_PRINTF_MISMATCH", Severity.ERROR, pointer, message))
    lines, given_lines = source.count(LITERAL_NEWLINE), translated.count(LITERAL_NEWLINE)
    if lines != given_lines:
        message = f"text {number}: {given_lines} literal \\n and the original has {lines}"
        findings.append(Finding("PO_NEWLINE_MISMATCH", Severity.ERROR, pointer, message))
    return tuple(findings)
