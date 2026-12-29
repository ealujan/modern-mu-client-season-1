import re
from collections.abc import Iterable
from dataclasses import dataclass
from typing import Final

from mutools.core.errors import ErrorCode, MutoolsError

_ESCAPES: Final = str.maketrans({"\\": "\\\\", '"': '\\"', "\n": "\\n", "\r": "\\r", "\t": "\\t"})
_UNESCAPED: Final = {"\\": "\\", '"': '"', "n": "\n", "r": "\r", "t": "\t", "a": "\a", "b": "\b", "v": "\v"}
_QUOTED: Final = re.compile(r'"((?:[^"\\]|\\.)*)"')
_KEYWORDS: Final = ("msgctxt", "msgid", "msgstr")


@dataclass(frozen=True, slots=True)
class PoEntry:
    context: str | None
    msgid: str
    msgstr: str
    references: tuple[str, ...] = ()
    flags: tuple[str, ...] = ()
    line: int = 0


@dataclass(frozen=True, slots=True)
class PoFile:
    header: str
    entries: tuple[PoEntry, ...]


def _quoted(text: str) -> str:
    return f'"{text.translate(_ESCAPES)}"'


def _entry_lines(entry: PoEntry) -> list[str]:
    lines = [f"#: {reference}" for reference in entry.references]
    if entry.flags:
        lines.append(f"#, {', '.join(entry.flags)}")
    if entry.context is not None:
        lines.append(f"msgctxt {_quoted(entry.context)}")
    return [*lines, f"msgid {_quoted(entry.msgid)}", f"msgstr {_quoted(entry.msgstr)}"]


def po_bytes(header: Iterable[tuple[str, str]], entries: Iterable[PoEntry]) -> bytes:
    lines = ['msgid ""', 'msgstr ""', *(_quoted(f"{name}: {value}\n") for name, value in header)]
    for entry in entries:
        lines += ["", *_entry_lines(entry)]
    return ("\n".join(lines) + "\n").encode("utf-8")


def _corrupt(number: int, reason: str) -> MutoolsError:
    return MutoolsError(ErrorCode.CORRUPT_FILE, f"Line {number} of the .po: {reason}")


def _string(part: str, number: int) -> str:
    match = _QUOTED.fullmatch(part)
    if match is None:
        raise _corrupt(number, "a text in double quotes is expected")

    def replaced(escape: re.Match[str]) -> str:
        if escape[1] not in _UNESCAPED:
            raise _corrupt(number, f"unknown escape \\{escape[1]}")
        return _UNESCAPED[escape[1]]

    return re.sub(r"\\(.)", replaced, match[1])


class _Reader:
    def __init__(self) -> None:
        self.entries: list[PoEntry] = []
        self.header = ""
        self._start()

    def _start(self) -> None:
        self.fields: dict[str, str] = {}
        self.references: list[str] = []
        self.flags: list[str] = []
        self.keyword: str | None = None
        self.line = 0

    def finish(self, number: int) -> None:
        if not self.fields:
            return
        if "msgid" not in self.fields or "msgstr" not in self.fields:
            raise _corrupt(number, "an entry needs a msgid and a msgstr")
        context, msgid, msgstr = (self.fields.get(keyword) for keyword in _KEYWORDS)
        assert msgid is not None and msgstr is not None
        if context is None and not msgid:
            self.header = msgstr
        else:
            self.entries.append(PoEntry(context, msgid, msgstr, tuple(self.references), tuple(self.flags), self.line))
        self._start()

    def comment(self, line: str, number: int) -> None:
        if "msgstr" in self.fields:
            self.finish(number)
        if line.startswith("#:"):
            self.references.append(line[2:].strip())
        elif line.startswith("#,"):
            self.flags += [flag.strip() for flag in line[2:].split(",")]

    def text(self, line: str, number: int) -> None:
        if line.startswith('"'):
            if self.keyword is None:
                raise _corrupt(number, "a text with no msgid or msgstr before it")
            self.fields[self.keyword] += _string(line, number)
            return
        keyword, _, rest = line.partition(" ")
        if keyword not in _KEYWORDS:
            raise _corrupt(number, f"{keyword!r} is not msgctxt, msgid or msgstr (plural entries are not used)")
        if "msgstr" in self.fields:
            self.finish(number)
        if keyword in self.fields:
            raise _corrupt(number, f"a second {keyword} in one entry")
        self.keyword = keyword
        if keyword == "msgid":
            self.line = number
        self.fields[keyword] = _string(rest.strip(), number)


def read_po(data: bytes) -> PoFile:
    try:
        content = data.decode("utf-8-sig")
    except UnicodeDecodeError as error:
        raise MutoolsError(ErrorCode.CORRUPT_FILE, f"The .po is not UTF-8 at byte {error.start}") from error
    reader = _Reader()
    number = 0
    for number, raw in enumerate(content.split("\n"), 1):
        line = raw.strip()
        if not line:
            reader.finish(number)
        elif line.startswith("#"):
            reader.comment(line, number)
        else:
            reader.text(line, number)
    reader.finish(number)
    return PoFile(reader.header, tuple(reader.entries))
