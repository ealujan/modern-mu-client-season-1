"""The texts that a language's catalog translates, each with the context (msgctxt) the client looks it up by."""

import re
from collections.abc import Callable, Iterator
from dataclasses import dataclass
from typing import Any, Final

from mutools.core.documents.text_table import TextTable, decode_text, text_pointer
from mutools.core.json_types import JsonObject, JsonValue
from mutools.core.leaves import is_blank, leaf_text

CATALOG_FILES: Final = "Text.bmd, Dialog.bmd or slide.bmd"

_NUMBER: Final = r"(0|[1-9]\d*)"
_POINTERS: Final = (
    (re.compile(f"text:{_NUMBER}"), text_pointer),
    (re.compile(f"dialog:{_NUMBER}"), "/records/{}/text".format),
    (re.compile(f"dialog:{_NUMBER}:answer:{_NUMBER}"), "/records/{}/answers/{}".format),
    (re.compile(f"slide:{_NUMBER}:{_NUMBER}"), "/records/0/groups/{}/texts/{}".format),
)


@dataclass(frozen=True, slots=True)
class GameText:
    context: str
    place: str
    # None: its bytes are not text in the table's encoding.
    text: str | None


def pointer_of(context: str) -> str | None:
    for pattern, pointer in _POINTERS:
        if match := pattern.fullmatch(context):
            return pointer(*map(int, match.groups()))
    return None


def _table_texts(table: TextTable) -> Iterator[GameText]:
    for number, record in enumerate(table.records):
        if shown := record.split(b"\0", 1)[0]:
            yield GameText(f"text:{number}", f"{number}", decode_text(shown, table.encoding))


def _leaf(context: str, place: str, value: JsonValue) -> Iterator[GameText]:
    if not is_blank(value) and (text := leaf_text(value)) != "":
        yield GameText(context, place, text)


def _shown(texts: list[Any], count: int) -> list[Any]:
    # The client reads as many as the count says, and none where it is negative.
    return texts[: max(count, 0)]


def _dialog_texts(records: list[Any]) -> Iterator[GameText]:
    for number, record in enumerate(records):
        yield from _leaf(f"dialog:{number}", f"{number}", record["text"])
        for answer, text in enumerate(_shown(record["answers"], record["answer_count"])):
            yield from _leaf(f"dialog:{number}:answer:{answer}", f"{number}", text)


def _slide_texts(records: list[Any]) -> Iterator[GameText]:
    for number, group in enumerate(records[0]["groups"]):
        for place, text in enumerate(_shown(group["texts"], group["count"])):
            yield from _leaf(f"slide:{number}:{place}", f"{number}:{place}", text)


_RECORD_TEXTS: Final[dict[str, Callable[[list[Any]], Iterator[GameText]]]] = {
    "dialog": _dialog_texts,
    "slide": _slide_texts,
}


def game_texts(format_name: str, document: object, view: JsonObject) -> tuple[GameText, ...] | None:
    """None: a catalog has no texts of this format."""
    if isinstance(document, TextTable):
        return tuple(_table_texts(document))
    texts_of = _RECORD_TEXTS.get(format_name)
    records = view.get("records")
    return tuple(texts_of(records)) if texts_of is not None and isinstance(records, list) else None
