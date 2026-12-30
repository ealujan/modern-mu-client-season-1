import html
import re
from dataclasses import dataclass
from typing import Final

from mutools.core.errors import ErrorCode, MutoolsError

TRANSLATE: Final = "tr"
SHOWN_ATTRIBUTE: Final = "text"
SHOWN_EXPRESSION: Final = "data-attr-text"
NOT_SHOWN: Final = ("head", "style", "script")
# These stay in English in every language: the original writes the first two so, AG and FPS are names.
ORIGINAL_WORDS: Final = frozenset({"Macro Time", "vs", "AG", "FPS"})
_FRAMES: Final = re.compile(r"\d+ FPS")

_TAG: Final = re.compile(r"<([^\s=/>]+)")
_ATTRIBUTE: Final = re.compile(r"""\s*([^\s=/>]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s/>"']+)))?""")
_TAG_END: Final = re.compile(r"\s*(/?)>")
_TEXT: Final = re.compile(r"(?:[^<{]|\{(?!\{))+")
_EXPRESSION: Final = re.compile(r"\{\{((?:'(?:\\.|[^'\\])*'|\}(?!\})|[^'}])*)\}\}", re.DOTALL)
_TOKEN: Final = re.compile(
    r"(?P<compared>[=!]=\s*)?'(?P<text>(?:\\.|[^'\\])*)'(?P<compares>\s*[=!]=)?"
    r"|(?P<call>[A-Za-z_]\w*)\s*\(|(?P<sign>[(),])|\w+|.",
    re.DOTALL,
)
_KEY_NAME: Final = re.compile(r"[A-Z]")
_LETTER: Final = re.compile(r"[^\W\d_]")


@dataclass(frozen=True, slots=True)
class Word:
    text: str
    line: int


@dataclass(frozen=True, slots=True)
class DocumentWords:
    translated: tuple[Word, ...]
    bare: tuple[Word, ...]


@dataclass(slots=True)
class _Call:
    name: str
    argument: int = 0


def _is_word_position(calls: list[_Call]) -> bool:
    call = next((call for call in reversed(calls) if call.name), None)
    return call is not None and call.name == TRANSLATE and call.argument == 0


class _Reader:
    def __init__(self, source: str) -> None:
        self.source = source
        self.translated: list[Word] = []
        self.bare: list[Word] = []

    def _line(self, at: int) -> int:
        return self.source.count("\n", 0, at) + 1

    def _corrupt(self, at: int, reason: str) -> MutoolsError:
        return MutoolsError(ErrorCode.CORRUPT_FILE, f"Line {self._line(at)} of the .rml: {reason}")

    def _add_bare(self, raw: str, at: int) -> None:
        text = " ".join(html.unescape(raw).split())
        allowed = text in ORIGINAL_WORDS or _KEY_NAME.fullmatch(text) or _FRAMES.fullmatch(text)
        if _LETTER.search(text) and not allowed:
            self.bare.append(Word(text, self._line(at + len(raw) - len(raw.lstrip()))))

    def _expression(self, start: int, end: int, *, shown: bool) -> None:
        calls: list[_Call] = []
        for token in _TOKEN.finditer(self.source, start, end):
            if token["text"] is not None:
                if token["compared"] or token["compares"]:
                    continue
                text = re.sub(r"\\([\\'])", r"\1", token["text"])
                if _is_word_position(calls):
                    self.translated.append(Word(html.unescape(text), self._line(token.start("text"))))
                elif shown:
                    self._add_bare(text, token.start("text"))
            elif token["call"] or token["sign"] == "(":
                calls.append(_Call(token["call"] or ""))
            elif token["sign"] == ")" and calls:
                calls.pop()
            elif token["sign"] == "," and calls:
                calls[-1].argument += 1

    def _attributes(self, at: int) -> int:
        while match := _ATTRIBUTE.match(self.source, at):
            name = match[1]
            start, end = next((match.span(group) for group in (2, 3, 4) if match[group] is not None), (at, at))
            if name.startswith("data-"):
                self._expression(start, end, shown=name == SHOWN_EXPRESSION)
            elif name == SHOWN_ATTRIBUTE:
                self._add_bare(self.source[start:end], start)
            at = match.end()
        return at

    def _after(self, at: int, end: str, reason: str) -> int:
        found = self.source.find(end, at)
        if found < 0:
            raise self._corrupt(at, reason)
        return found + len(end)

    def _tag(self, at: int) -> int:
        opened = _TAG.match(self.source, at)
        if opened is None:
            return self._after(at, ">", "a tag that does not close")
        closed = _TAG_END.match(self.source, self._attributes(opened.end()))
        if closed is None:
            raise self._corrupt(at, f"the tag {opened[1]} does not close")
        if opened[1] in NOT_SHOWN and not closed[1]:
            return self._after(at, f"</{opened[1]}>", f"{opened[1]} does not close")
        return closed.end()

    def _text(self, at: int) -> int:
        if text := _TEXT.match(self.source, at):
            self._add_bare(text[0], at)
            return text.end()
        expression = _EXPRESSION.match(self.source, at)
        if expression is None:
            raise self._corrupt(at, "a {{ or a quote in it does not close")
        self._expression(*expression.span(1), shown=True)
        return expression.end()

    def read(self) -> DocumentWords:
        at = 0
        while at < len(self.source):
            if self.source.startswith("<!--", at):
                at = self._after(at, "-->", "a comment that does not close")
            else:
                at = self._tag(at) if self.source[at] == "<" else self._text(at)
        return DocumentWords(tuple(self.translated), tuple(self.bare))


def document_words(source: str) -> DocumentWords:
    return _Reader(source).read()
