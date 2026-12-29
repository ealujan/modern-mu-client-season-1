from mutools.core.checks.text_checks import PRINTF_PATTERN
from mutools.core.findings import Finding, Severity

LITERAL_NEWLINE = "\\n"


def check_translation(pointer: str, number: int, source: str, translated: str) -> tuple[Finding, ...]:
    findings: list[Finding] = []
    marks, given = PRINTF_PATTERN.findall(source), PRINTF_PATTERN.findall(translated)
    if marks != given:
        message = f"text {number}: the printf marks are {given} and the original's are {marks}, in that order"
        findings.append(Finding("PO_PRINTF_MISMATCH", Severity.ERROR, pointer, message))
    lines, given_lines = source.count(LITERAL_NEWLINE), translated.count(LITERAL_NEWLINE)
    if lines != given_lines:
        message = f"text {number}: {given_lines} literal \\n and the original has {lines}"
        findings.append(Finding("PO_NEWLINE_MISMATCH", Severity.ERROR, pointer, message))
    return tuple(findings)
