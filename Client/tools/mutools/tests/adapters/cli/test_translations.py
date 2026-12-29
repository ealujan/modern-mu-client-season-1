import json
from collections.abc import Callable
from pathlib import Path

import pytest

from mutools.core.documents.text_table import TEXT_RECORD_COUNT, TEXT_RECORD_SIZE, TextTable
from mutools.core.formats.po_file import read_po
from mutools.core.formats.text_format import TextFormat
from tests.adapters.cli.conftest import Cli, Run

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


@pytest.fixture
def pot(cli: Cli, table: MakeTable, tmp_path: Path) -> Path:
    out = tmp_path / "game.pot"
    cli("text", "export-pot", table({2: "Zen", 10: "%d de %s", 30: "a\\nb"}), "--out", out)
    return out


@pytest.fixture
def make_po(cli: Cli, pot: Path, tmp_path: Path) -> Callable[..., Run]:
    def make(translations: dict[str, str], *flags: str, language: str = "en") -> Run:
        source = tmp_path / "translations.json"
        source.write_text(json.dumps(translations), "utf-8")
        return cli("text", "make-po", pot, source, "--language", language, "--out", tmp_path / "en.po", *flags)

    return make


def test_make_po_joins_the_translations_in_record_order_and_counts_the_missing(
    make_po: Callable[..., Run], tmp_path: Path
) -> None:
    run = make_po({"30": "c\\nd", "2": "Zen"}, language="es")
    po = read_po((tmp_path / "en.po").read_bytes())
    assert [(entry.context, entry.msgstr) for entry in po.entries] == [
        ("text:2", "Zen"),
        ("text:10", ""),
        ("text:30", "c\\nd"),
    ]
    assert po.entries[1].flags == ("c-format",)
    assert po.header.splitlines() == [
        "Language: es",
        "MIME-Version: 1.0",
        "Content-Type: text/plain; charset=UTF-8",
        "Content-Transfer-Encoding: 8bit",
        "Plural-Forms: nplurals=2; plural=(n != 1);",
    ]
    assert (run.json["data"]["translated"], run.json["data"]["missing"]) == (2, 1)


@pytest.mark.parametrize(
    ("translations", "code", "record"),
    [
        ({"10": "%s of %d"}, "INVALID_VALUE", "10"),
        ({"10": "%d of"}, "INVALID_VALUE", "10"),
        ({"2": "%d Zen"}, "INVALID_VALUE", "2"),
        ({"30": "a b"}, "INVALID_VALUE", "30"),
        ({"30": "a\nb"}, "INVALID_VALUE", "30"),
        ({"10": "%d of %s, 100%"}, "INVALID_VALUE", "10"),
        ({"4": "Zen"}, "POINTER_NOT_FOUND", "4"),
    ],
)
def test_make_po_refuses_a_translation_and_names_its_record(
    make_po: Callable[..., Run], tmp_path: Path, translations: dict[str, str], code: str, record: str
) -> None:
    run = make_po(translations)
    assert (run.error["code"], run.error["pointer"]) == (code, f"/{record}")
    assert f"text {record}:" in run.error["message"]
    assert not (tmp_path / "en.po").exists()


def test_a_translation_may_leave_out_a_space_flag_and_a_width(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    pot, source, out = tmp_path / "game.pot", tmp_path / "translations.json", tmp_path / "en.po"
    cli("text", "export-pot", table({1: "en% d segundos", 2: "% s:%02d"}), "--out", pot)
    source.write_text(json.dumps({"1": "in %d seconds", "2": "%s: %d"}), "utf-8")
    run = cli("text", "make-po", pot, source, "--language", "en", "--out", out)
    assert (run.code, cli("text", "check-po", out, "--pot", pot).code) == (0, 0)


def test_a_loose_percent_flags_no_printf_marks(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    out = tmp_path / "game.pot"
    cli("text", "export-pot", table({4: "150% attack"}), "--out", out)
    assert read_po(out.read_bytes()).entries[0].flags == ()


@pytest.mark.parametrize(
    ("content", "language"),
    [('{"2": "a", "2": "b"}', "en"), ('["Zen"]', "en"), ('{"2": 3}', "en"), ('{"2": "a"}', "fr")],
)
def test_make_po_refuses_bad_input(cli: Cli, pot: Path, tmp_path: Path, content: str, language: str) -> None:
    source = tmp_path / "translations.json"
    source.write_text(content, "utf-8")
    run = cli("text", "make-po", pot, source, "--language", language, "--out", tmp_path / "en.po")
    assert (run.code, (tmp_path / "en.po").exists()) == (2, False)


def test_a_dry_run_writes_no_po(make_po: Callable[..., Run], tmp_path: Path) -> None:
    run = make_po({"2": "Zen"}, "--dry-run")
    assert (run.json["data"]["changed"], (tmp_path / "en.po").exists()) == (True, False)


def test_check_po_accepts_what_make_po_wrote(cli: Cli, make_po: Callable[..., Run], pot: Path, tmp_path: Path) -> None:
    make_po({"2": "Zen", "10": "%d of %s"})
    run = cli("text", "check-po", tmp_path / "en.po", "--pot", pot)
    data = run.json["data"]
    assert (run.code, data["findings"], data["translated"], data["missing"]) == (0, [], 2, 1)


@pytest.mark.parametrize(
    ("context", "msgid", "msgstr", "code"),
    [
        ("text:10", "%d de %s", "%s of %d", "PO_PRINTF_MISMATCH"),
        ("text:30", "a\\\\nb", "a b", "PO_NEWLINE_MISMATCH"),
        ("text:4", "Zen", "Zen", "PO_NOT_IN_TEMPLATE"),
        ("text:2", "Old", "Zen", "PO_NOT_IN_TEMPLATE"),
        ("other", "Zen", "Zen", "PO_BAD_CONTEXT"),
    ],
)
def test_check_po_finds_a_hand_edit(
    cli: Cli, pot: Path, tmp_path: Path, context: str, msgid: str, msgstr: str, code: str
) -> None:
    po = tmp_path / "es.po"
    po.write_text(f'msgctxt "{context}"\nmsgid "{msgid}"\nmsgstr "{msgstr}"\n', "utf-8")
    run = cli("text", "check-po", po, "--pot", pot)
    assert (run.code, [finding["code"] for finding in run.json["data"]["findings"]]) == (1, [code])


def test_check_po_counts_a_fuzzy_entry_as_missing(cli: Cli, tmp_path: Path) -> None:
    po = tmp_path / "es.po"
    po.write_text('#, fuzzy\nmsgctxt "text:2"\nmsgid "a"\nmsgstr "b"\n', "utf-8")
    data = cli("text", "check-po", po).json["data"]
    assert (data["entries"], data["translated"], data["missing"]) == (1, 0, 1)


def test_check_po_finds_a_record_twice(cli: Cli, tmp_path: Path) -> None:
    po = tmp_path / "es.po"
    po.write_text('msgctxt "text:2"\nmsgid "a"\nmsgstr "b"\n\n' * 2, "utf-8")
    run = cli("text", "check-po", po)
    assert [finding["code"] for finding in run.json["data"]["findings"]] == ["PO_DUPLICATE"]


@pytest.fixture
def lang(reference_data: Path) -> Path:
    return reference_data.parent / "Interface" / "lang"


def test_the_committed_template_is_the_export_of_the_original_table(
    cli: Cli, reference_data: Path, lang: Path, tmp_path: Path
) -> None:
    out = tmp_path / "game.pot"
    cli("text", "export-pot", reference_data / "Local" / "Text.bmd", "--out", out)
    assert (lang / "game.pot").read_bytes() == out.read_bytes()


@pytest.mark.parametrize("language", ["en", "es"])
def test_the_committed_translation_passes_the_check(cli: Cli, lang: Path, language: str) -> None:
    run = cli("text", "check-po", lang / f"{language}.po", "--pot", lang / "game.pot")
    assert (run.code, run.json["data"]["entries"], run.json["data"]["missing"]) == (0, 1645, 0)
