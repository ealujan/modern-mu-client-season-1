import codecs
from pathlib import Path

import pytest

from mutools.core.xp1252 import NAME

UNDEFINED_IN_PYTHON = bytes([0x81, 0x8D, 0x8F, 0x90, 0x9D])


def test_the_bytes_python_leaves_undefined_decode_to_their_c1_controls() -> None:
    assert UNDEFINED_IN_PYTHON.decode(NAME) == "\x81\x8d\x8f\x90\x9d"


def test_byte_80_decodes_to_the_euro_sign() -> None:
    assert b"\x80".decode(NAME) == "€"


def test_all_256_bytes_round_trip() -> None:
    everything = bytes(range(256))
    assert everything.decode(NAME).encode(NAME) == everything


def test_bytes_below_80_and_from_a0_are_latin_1() -> None:
    latin_1 = bytes(range(0x80)) + bytes(range(0xA0, 0x100))
    assert latin_1.decode(NAME) == latin_1.decode("latin-1")


def test_encoding_a_character_outside_the_table_raises() -> None:
    with pytest.raises(UnicodeEncodeError):
        "漢".encode(NAME)


def test_python_cp1252_keeps_its_own_meaning() -> None:
    with pytest.raises(UnicodeDecodeError):
        b"\x81".decode("cp1252")


@pytest.mark.parametrize("spelling", ["windows-1252-xp", "WINDOWS-1252-XP", "windows_1252_xp"])
def test_the_name_is_found_however_python_spells_it(spelling: str) -> None:
    assert codecs.lookup(spelling).name == NAME


def test_a_text_file_round_trips_through_open(tmp_path: Path) -> None:
    path = tmp_path / "text.txt"
    text = "\x81 € ñ\nsecond line\n"

    with open(path, "w", encoding=NAME, newline="") as stream:
        stream.write(text)

    assert path.read_bytes() == b"\x81 \x80 \xf1\nsecond line\n"
    with open(path, encoding=NAME, newline="") as stream:
        assert stream.read() == text
