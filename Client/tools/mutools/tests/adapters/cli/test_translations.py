from collections.abc import Callable
from pathlib import Path

import pytest

from mutools.core.documents.text_table import TEXT_RECORD_COUNT, TEXT_RECORD_SIZE, TextTable
from mutools.core.formats.po_file import read_po
from mutools.core.formats.text_format import TextFormat
from tests.adapters.cli.conftest import Cli

type MakeTable = Callable[..., Path]


@pytest.fixture
def table(tmp_path: Path) -> MakeTable:
    def make(texts: dict[int, str], encoding: str = "windows-1252") -> Path:
        records = [bytes(TEXT_RECORD_SIZE)] * TEXT_RECORD_COUNT
        for number, text in texts.items():
            records[number] = text.encode(encoding).ljust(TEXT_RECORD_SIZE, b"\0")
        path = tmp_path / "Text.bmd"
        path.write_bytes(TextFormat().encode(TextTable(tuple(records), encoding)))
        return path

    return make


@pytest.mark.parametrize(
    ("text", "encoding"),
    [
        ('dice "hola"', "windows-1252"),
        ("C:\\mu", "windows-1252"),
        ("one\\ntwo", "windows-1252"),
        ("one\ntwo", "windows-1252"),
        ("one\rtwo\tthree", "windows-1252"),
        ("atención, señor", "windows-1252"),
        ("안녕하세요", "cp949"),
        ("100%% de %d", "windows-1252"),
    ],
)
def test_an_exported_text_reads_back_as_it_is(
    cli: Cli, table: MakeTable, tmp_path: Path, text: str, encoding: str
) -> None:
    out = tmp_path / "game.pot"
    run = cli("text", "export-pot", table({7: text}, encoding), "--out", out, "--encoding", encoding)
    assert run.code == 0, run.err
    (entry,) = read_po(out.read_bytes()).entries
    assert (entry.context, entry.msgid, entry.msgstr) == ("text:7", text, "")


def test_an_entry_names_its_record_and_flags_printf_marks(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    out = tmp_path / "game.pot"
    cli("text", "export-pot", table({3: "Zen", 5: "%d Zen"}), "--out", out)
    assert out.read_text("utf-8") == (
        'msgid ""\n'
        'msgstr ""\n'
        '"MIME-Version: 1.0\\n"\n'
        '"Content-Type: text/plain; charset=UTF-8\\n"\n'
        '"Content-Transfer-Encoding: 8bit\\n"\n'
        "\n"
        "#: Text.bmd:3\n"
        'msgctxt "text:3"\n'
        'msgid "Zen"\n'
        'msgstr ""\n'
        "\n"
        "#: Text.bmd:5\n"
        "#, c-format\n"
        'msgctxt "text:5"\n'
        'msgid "%d Zen"\n'
        'msgstr ""\n'
    )


def test_the_original_table_gives_one_entry_per_text_and_the_same_file_twice(
    cli: Cli, reference_data: Path, tmp_path: Path
) -> None:
    source = reference_data / "Local" / "Text.bmd"
    first, second = tmp_path / "a.pot", tmp_path / "b.pot"
    run = cli("text", "export-pot", source, "--out", first)
    cli("text", "export-pot", source, "--out", second)
    assert (run.json["data"]["entries"], len(read_po(first.read_bytes()).entries)) == (1645, 1645)
    assert first.read_bytes() == second.read_bytes()


def test_a_dry_run_writes_no_template(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    out = tmp_path / "game.pot"
    run = cli("text", "export-pot", table({1: "Zen"}), "--out", out, "--dry-run")
    assert (run.code, run.json["data"]["changed"], out.exists()) == (0, True, False)


def test_an_output_that_is_not_a_po_name_is_refused(cli: Cli, table: MakeTable) -> None:
    source = table({1: "Zen"})
    before = source.read_bytes()
    run = cli("text", "export-pot", source, "--out", source)
    assert (run.code, run.error["code"], source.read_bytes()) == (2, "USAGE", before)
