import json
import re
import struct
from collections.abc import Callable
from pathlib import Path

import pytest

from mutools.core.documents.record_table import RecordTable
from mutools.core.documents.text_table import TEXT_RECORD_COUNT, TEXT_RECORD_SIZE, TextTable
from mutools.core.formats.dialog_format import DIALOG_FORMAT
from mutools.core.formats.po_file import read_po
from mutools.core.formats.quest_format import QUEST_FORMAT
from mutools.core.formats.slide_format import SLIDE_FORMAT
from mutools.core.formats.text_format import TextFormat
from mutools.core.game_texts import LITERALS
from tests.adapters.cli.conftest import Cli, Run

type MakeTable = Callable[..., Path]

# Text.bmd without its text 800, Dialog.bmd, slide.bmd, quest.bmd and the client's own literals.
GAME_ENTRIES = 1644 + 153 + 67 + 4 + 14


@pytest.fixture
def game_tables(reference_data: Path) -> list[Path]:
    return [reference_data / "Local" / name for name in ("Text.bmd", "Dialog.bmd", "slide.bmd", "quest.bmd")]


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


def dialog_file(folder: Path, number: int, text: bytes, answers: list[bytes], count: int) -> Path:
    records = [bytes(0x400)] * 200
    numbers = struct.pack("<21i", count, *[0] * 20)
    padded = [answer.ljust(0x40, b"\0") for answer in answers]
    records[number] = (text.ljust(0x12C, b"\0") + numbers + b"".join(padded)).ljust(0x400, b"\0")
    path = folder / "Dialog.bmd"
    path.write_bytes(DIALOG_FORMAT.encode(RecordTable(tuple(records), "windows-1252-xp", None, b"")))
    return path


def slide_file(folder: Path, groups: dict[int, tuple[int, list[bytes]]]) -> Path:
    record = struct.pack("<if", 60, 2.5)
    for number in range(5):
        count, texts = groups.get(number, (-1, []))
        body = b"".join(text.ljust(0x100, b"\0") for text in texts)
        record += struct.pack("<2i", 0, count) + body.ljust(0x2000, b"\0")
    path = folder / "slide.bmd"
    path.write_bytes(SLIDE_FORMAT.encode(RecordTable((record,), "windows-1252-xp", None, b"")))
    return path


def exported(cli: Cli, out: Path, *files: Path) -> list[tuple[str | None, str, tuple[str, ...]]]:
    run = cli("text", "export-pot", *files, "--out", out)
    assert run.code == 0, run.err
    return [(entry.context, entry.msgid, entry.references) for entry in read_po(out.read_bytes()).entries]


def test_a_dialog_gives_its_text_and_the_answers_that_the_client_shows(cli: Cli, tmp_path: Path) -> None:
    source = dialog_file(tmp_path, 53, b"Va\xe1 al norte.", [b"Yes", b"", b"No", b"Old"], 3)
    assert exported(cli, tmp_path / "game.pot", source) == [
        ("dialog:53", "Va\u00e1 al norte.", ("Dialog.bmd:53",)),
        ("dialog:53:answer:0", "Yes", ("Dialog.bmd:53",)),
        ("dialog:53:answer:2", "No", ("Dialog.bmd:53",)),
    ]


def test_a_banner_is_named_by_its_group_and_its_place(cli: Cli, tmp_path: Path) -> None:
    source = slide_file(tmp_path, {0: (2, [b"One", b"Two", b"Not counted"]), 2: (1, [b"Three\0left"])})
    assert exported(cli, tmp_path / "game.pot", source) == [
        ("slide:0:0", "One", ("slide.bmd:0:0",)),
        ("slide:0:1", "Two", ("slide.bmd:0:1",)),
        ("slide:2:0", "Three", ("slide.bmd:2:0",)),
    ]


def test_one_template_takes_several_tables_in_the_order_given(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    dialogs = dialog_file(tmp_path, 1, b"Hello", [], 0)
    slides = slide_file(tmp_path, {0: (1, [b"News"])})
    contexts = [context for context, _, _ in exported(cli, tmp_path / "a.pot", table({4: "Zen"}), dialogs, slides)]
    assert contexts == ["text:4", "dialog:1", "slide:0:0"]


def quest_file(folder: Path, names: dict[int, bytes]) -> Path:
    records = [bytes(0x2A8)] * 200
    for number, name in names.items():
        records[number] = (bytes(5) + name).ljust(0x2A8, b"\0")
    path = folder / "quest.bmd"
    path.write_bytes(QUEST_FORMAT.encode(RecordTable(tuple(records), "windows-1252-xp", None, b"")))
    return path


def test_a_quest_gives_its_name_and_the_literals_follow_the_tables(cli: Cli, tmp_path: Path) -> None:
    source, out = quest_file(tmp_path, {2: b" Find it!"}), tmp_path / "game.pot"
    run = cli("text", "export-pot", source, "--literals", "--out", out)
    assert run.code == 0, run.err
    first, *literals = read_po(out.read_bytes()).entries
    assert (first.context, first.msgid, first.references) == ("quest:2", " Find it!", ("quest.bmd:2",))
    assert len(literals) == 14
    assert (literals[10].context, literals[10].msgid) == ("literal:dialog-already-open", "이미 팝업창이 떠 있습니다.")


def test_a_literals_msgid_is_the_korean_of_the_clients_bytes(reference_data: Path) -> None:
    header = reference_data.parents[1] / "src" / "game" / "Tables" / "Literals.h"
    source = header.read_text("utf-8")
    for name, korean in LITERALS:
        entry = re.search(rf'\{{"{name}",\s*((?:"(?:[^"\\]|\\.)*"\s*)+),\s*"{re.escape(korean)}"\}}', source)
        assert entry, name
        pieces = re.findall(r'"((?:[^"\\]|\\.)*)"', entry[1])
        assert b"".join(piece.encode().decode("unicode_escape").encode("latin-1") for piece in pieces) == korean.encode(
            "cp949"
        )


def test_a_table_without_texts_for_a_catalog_is_refused(cli: Cli, reference_data: Path, tmp_path: Path) -> None:
    out = tmp_path / "game.pot"
    run = cli("text", "export-pot", reference_data / "Gate.bmd", "--out", out)
    assert (run.code, run.error["code"], out.exists()) == (2, "USAGE", False)


def test_two_tables_of_one_kind_are_refused(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    source, out = table({4: "Zen"}), tmp_path / "game.pot"
    run = cli("text", "export-pot", source, source, "--out", out)
    assert (run.code, run.error["code"], out.exists()) == (2, "USAGE", False)
    assert "text:4" in run.error["message"]


def test_a_text_that_is_not_in_the_encoding_has_a_warning_and_no_entry(cli: Cli, tmp_path: Path) -> None:
    source = dialog_file(tmp_path, 53, b"\xff\xff", [b"Yes"], 1)
    run = cli("text", "export-pot", source, "--out", tmp_path / "game.pot", "--encoding", "cp949")
    (warning,) = run.json["warnings"]
    assert (run.json["data"]["entries"], warning["code"], warning["pointer"]) == (
        1,
        "TEXT_NOT_DECODABLE",
        "/records/53/text",
    )


def test_the_original_tables_give_one_entry_per_text_and_the_same_file_twice(
    cli: Cli, game_tables: list[Path], tmp_path: Path
) -> None:
    first, second = tmp_path / "a.pot", tmp_path / "b.pot"
    run = cli("text", "export-pot", *game_tables, "--literals", "--out", first)
    cli("text", "export-pot", *game_tables, "--literals", "--out", second)
    assert (run.json["data"]["entries"], len(read_po(first.read_bytes()).entries)) == (GAME_ENTRIES, GAME_ENTRIES)
    assert first.read_bytes() == second.read_bytes()


def test_the_text_with_a_persons_address_has_no_entry(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    out = tmp_path / "game.pot"
    run = cli("text", "export-pot", table({799: "one", 800: "write to someone", 801: "two"}), "--out", out)
    assert run.code == 0, run.err
    assert [entry.context for entry in read_po(out.read_bytes()).entries] == ["text:799", "text:801"]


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
    run = make_po({"text:30": "c\\nd", "text:2": "Zen"}, language="es")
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
    ("translations", "code", "context"),
    [
        ({"text:10": "%s of %d"}, "INVALID_VALUE", "text:10"),
        ({"text:10": "%d of"}, "INVALID_VALUE", "text:10"),
        ({"text:2": "%d Zen"}, "INVALID_VALUE", "text:2"),
        ({"text:30": "a b"}, "INVALID_VALUE", "text:30"),
        ({"text:30": "a\nb"}, "INVALID_VALUE", "text:30"),
        ({"text:10": "%d of %s, 100%"}, "INVALID_VALUE", "text:10"),
        ({"text:4": "Zen"}, "POINTER_NOT_FOUND", "text:4"),
        ({"2": "Zen"}, "POINTER_NOT_FOUND", "2"),
    ],
)
def test_make_po_refuses_a_translation_and_names_its_context(
    make_po: Callable[..., Run], tmp_path: Path, translations: dict[str, str], code: str, context: str
) -> None:
    run = make_po(translations)
    assert (run.error["code"], run.error["pointer"]) == (code, f"/{context}")
    assert f"{context}: " in run.error["message"]
    assert not (tmp_path / "en.po").exists()


def test_a_translation_may_leave_out_a_space_flag_and_a_width(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    pot, source, out = tmp_path / "game.pot", tmp_path / "translations.json", tmp_path / "en.po"
    cli("text", "export-pot", table({1: "en% d segundos", 2: "% s:%02d"}), "--out", pot)
    source.write_text(json.dumps({"text:1": "in %d seconds", "text:2": "%s: %d"}), "utf-8")
    run = cli("text", "make-po", pot, source, "--language", "en", "--out", out)
    assert (run.code, cli("text", "check-po", out, "--pot", pot).code) == (0, 0)


def test_a_loose_percent_flags_no_printf_marks(cli: Cli, table: MakeTable, tmp_path: Path) -> None:
    out = tmp_path / "game.pot"
    cli("text", "export-pot", table({4: "150% attack"}), "--out", out)
    assert read_po(out.read_bytes()).entries[0].flags == ()


@pytest.mark.parametrize(
    ("content", "language"),
    [
        ('{"text:2": "a", "text:2": "b"}', "en"),
        ('["Zen"]', "en"),
        ('{"text:2": 3}', "en"),
        ('{"text:2": "a"}', "fr"),
    ],
)
def test_make_po_refuses_bad_input(cli: Cli, pot: Path, tmp_path: Path, content: str, language: str) -> None:
    source = tmp_path / "translations.json"
    source.write_text(content, "utf-8")
    run = cli("text", "make-po", pot, source, "--language", language, "--out", tmp_path / "en.po")
    assert (run.code, (tmp_path / "en.po").exists()) == (2, False)


def test_a_dry_run_writes_no_po(make_po: Callable[..., Run], tmp_path: Path) -> None:
    run = make_po({"text:2": "Zen"}, "--dry-run")
    assert (run.json["data"]["changed"], (tmp_path / "en.po").exists()) == (True, False)


def test_check_po_accepts_what_make_po_wrote(cli: Cli, make_po: Callable[..., Run], pot: Path, tmp_path: Path) -> None:
    make_po({"text:2": "Zen", "text:10": "%d of %s"})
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
        ("dialog:01", "Zen", "Zen", "PO_BAD_CONTEXT"),
    ],
)
def test_check_po_finds_a_hand_edit(
    cli: Cli, pot: Path, tmp_path: Path, context: str, msgid: str, msgstr: str, code: str
) -> None:
    po = tmp_path / "es.po"
    po.write_text(f'msgctxt "{context}"\nmsgid "{msgid}"\nmsgstr "{msgstr}"\n', "utf-8")
    run = cli("text", "check-po", po, "--pot", pot)
    assert (run.code, [finding["code"] for finding in run.json["data"]["findings"]]) == (1, [code])


@pytest.mark.parametrize(
    ("context", "pointer"),
    [
        ("text:10", "/texts/10"),
        ("dialog:53", "/records/53/text"),
        ("dialog:53:answer:2", "/records/53/answers/2"),
        ("slide:1:4", "/records/0/groups/1/texts/4"),
        ("quest:2", "/records/2/name"),
        ("literal:server-move-error", "/literals/server-move-error"),
    ],
)
def test_a_finding_points_at_the_text_in_its_table(cli: Cli, tmp_path: Path, context: str, pointer: str) -> None:
    po = tmp_path / "es.po"
    po.write_text(f'msgctxt "{context}"\nmsgid "%d"\nmsgstr "%s"\n', "utf-8")
    (finding,) = cli("text", "check-po", po).json["data"]["findings"]
    assert (finding["pointer"], finding["message"].split(": ")[0]) == (pointer, context)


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


def test_the_committed_template_is_the_export_of_the_original_tables(
    cli: Cli, game_tables: list[Path], lang: Path, tmp_path: Path
) -> None:
    out = tmp_path / "game.pot"
    cli("text", "export-pot", *game_tables, "--literals", "--out", out)
    assert (lang / "game.pot").read_bytes() == out.read_bytes()


@pytest.mark.parametrize("language", ["en", "es"])
def test_the_committed_translation_passes_the_check(cli: Cli, lang: Path, language: str) -> None:
    run = cli("text", "check-po", lang / f"{language}.po", "--pot", lang / "game.pot")
    assert (run.code, run.json["data"]["entries"], run.json["data"]["missing"]) == (0, GAME_ENTRIES, 0)
