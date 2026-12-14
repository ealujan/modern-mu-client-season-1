import codecs
from collections.abc import Buffer
from typing import Final

NAME: Final = "windows-1252-xp"

# Copied from Client/src/engine/Core/Windows1252.cpp: bytes 80..9F as Windows XP decoded them.
_EXTENSION: Final = (
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
)  # fmt: skip

_DECODING_TABLE: Final = "".join(map(chr, (*range(0x80), *_EXTENSION, *range(0xA0, 0x100))))
_ENCODING_TABLE: Final = codecs.charmap_build(_DECODING_TABLE)


def _encode(text: str, errors: str = "strict") -> tuple[bytes, int]:
    return codecs.charmap_encode(text, errors, _ENCODING_TABLE)


def _decode(data: Buffer, errors: str = "strict") -> tuple[str, int]:
    return codecs.charmap_decode(data, errors, _DECODING_TABLE)


def _search(name: str) -> codecs.CodecInfo | None:
    if name.replace("_", "-") != NAME:
        return None
    return codecs.CodecInfo(_encode, _decode, name=NAME)


codecs.register(_search)
