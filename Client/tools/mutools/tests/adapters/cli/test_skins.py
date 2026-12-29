from collections.abc import Callable
from pathlib import Path

import pytest

from mutools.core.formats.po_file import read_po
from tests.adapters.cli.conftest import Cli

type MakeSkin = Callable[..., Path]


@pytest.fixture
def skin(tmp_path: Path) -> MakeSkin:
    def make(name: str, documents: dict[str, str], es: str | None = None) -> Path:
        folder = tmp_path / "skins" / name
        for document, content in documents.items():
            (folder / document).parent.mkdir(parents=True, exist_ok=True)
            (folder / document).write_text(content, "utf-8", newline="\n")
        if es is not None:
            (folder / "lang").mkdir()
            (folder / "lang" / "es.po").write_text(es, "utf-8", newline="\n")
        return folder

    return make


def test_export_pot_writes_each_word_once_with_its_places(cli: Cli, skin: MakeSkin, tmp_path: Path) -> None:
    folder = skin(
        "mine",
        {
            "b.rml": "<body>\n<p>{{tr('Close')}}</p>\n<p>{{tr('It\\'s {0}', n)}}</p>\n</body>\n",
            "a.rml": "<body>\n<mu-text data-attr-text=\"tr('Close')\"/>\n</body>\n",
        },
    )
    first, second = tmp_path / "first.pot", tmp_path / "second.pot"
    run = cli("skin", "export-pot", folder, "--out", first)
    cli("skin", "export-pot", folder, "--out", second)
    assert [(entry.msgid, entry.msgstr, entry.references) for entry in read_po(first.read_bytes()).entries] == [
        ("Close", "", ("a.rml:2", "b.rml:2")),
        ("It's {0}", "", ("b.rml:3",)),
    ]
    assert first.read_bytes() == second.read_bytes()
    data = run.json["data"]
    assert (run.code, data["documents"], data["words"], data["changed"]) == (0, 2, 2, True)


def test_a_dry_run_exports_nothing(cli: Cli, skin: MakeSkin, tmp_path: Path) -> None:
    folder = skin("mine", {"a.rml": "<body><p>{{tr('Close')}}</p></body>"})
    run = cli("skin", "export-pot", folder, "--out", tmp_path / "mine.pot", "--dry-run")
    assert (run.json["data"]["changed"], (tmp_path / "mine.pot").exists()) == (True, False)


def test_a_skin_with_every_word_translated_has_no_findings(cli: Cli, skin: MakeSkin) -> None:
    folder = skin(
        "mine",
        {"a.rml": "<body><p>{{tr('{0} of {1} %', a, b)}}</p></body>"},
        'msgid "{0} of {1} %"\nmsgstr "{1} % tiene {0}"\n',
    )
    run = cli("skin", "check", folder)
    data = run.json["data"]
    assert (run.code, data["documents"], data["words"], data["languages"], data["findings"]) == (0, 1, 1, ["es"], [])


@pytest.mark.parametrize(
    ("content", "es", "finding"),
    [
        ("<p>Close</p>", "", ("BARE_WORD", "error", "a.rml", 2)),
        ("<p>{{tr('Close')}}</p>", "", ("MISSING_TRANSLATION", "error", "a.rml", 2)),
        ("<p>{{tr('Close')}}</p>", 'msgid "Close"\nmsgstr ""\n', ("MISSING_TRANSLATION", "error", "a.rml", 2)),
        ("", '# old\nmsgid "Close"\nmsgstr "Cerrar"\n', ("UNUSED_TRANSLATION", "warning", "lang/es.po", 2)),
        (
            "<p>{{tr('Close')}}</p>",
            'msgid "Close"\nmsgstr "Cerrar"\n\nmsgctxt "menu"\nmsgid "Close"\nmsgstr "Cerrar"\n',
            ("UNUSED_TRANSLATION", "warning", "lang/es.po", 5),
        ),
        (
            "<p>{{tr('It\\'s {0}', n)}}</p>",
            'msgid "It\'s {0}"\nmsgstr "Es"\n',
            ("MARK_MISMATCH", "error", "lang/es.po", 1),
        ),
        (
            "<p>{{tr('{0} %d', n)}}</p>",
            'msgid "{0} %d"\nmsgstr "{0} %d %"\n',
            ("MARK_MISMATCH", "error", "lang/es.po", 1),
        ),
    ],
)
def test_check_finds_what_a_skin_has_wrong(
    cli: Cli, skin: MakeSkin, content: str, es: str, finding: tuple[str, str, str, int]
) -> None:
    run = cli("skin", "check", skin("mine", {"a.rml": f"<body>\n{content}\n</body>\n"}, es))
    findings = run.json["data"]["findings"]
    assert (run.code, [(at["code"], at["severity"], at["file"], at["line"]) for at in findings]) == (1, [finding])


@pytest.mark.parametrize("name", ["season1", "ejemplo"])
def test_the_shipped_skins_have_no_finding(cli: Cli, reference_data: Path, name: str) -> None:
    run = cli("skin", "check", reference_data.parent / "Interface" / "skins" / name)
    assert (run.code, run.json["data"]["findings"]) == (0, [])


def test_a_word_that_season1_translates_is_not_missing(cli: Cli, skin: MakeSkin) -> None:
    document = {"a.rml": "<body><p>{{tr('Close')}}</p><p>{{tr('Open')}}</p></body>"}
    skin("season1", document, 'msgid "Close"\nmsgstr "Cerrar"\n')
    data = cli("skin", "check", skin("mine", document)).json["data"]
    assert data["languages"] == ["es"]
    (finding,) = data["findings"]
    assert (finding["code"], "'Open'" in finding["message"]) == ("MISSING_TRANSLATION", True)


@pytest.mark.parametrize("command", [("check",), ("export-pot", "--out", "mine.pot", "--dry-run")])
def test_a_folder_that_is_not_a_skin_is_refused(cli: Cli, tmp_path: Path, command: tuple[str, ...]) -> None:
    (tmp_path / "empty").mkdir()
    name, *flags = command
    codes = [cli("skin", name, tmp_path / folder, *flags).error["code"] for folder in ("empty", "none")]
    assert codes == ["USAGE", "FILE_NOT_FOUND"]


def test_a_broken_document_names_its_file_and_line(cli: Cli, skin: MakeSkin) -> None:
    run = cli("skin", "check", skin("mine", {"a.rml": "<body>\n<p>{{tr('Close)}}</p>\n</body>"}))
    assert (run.code, run.error["code"], "a.rml" in run.error["message"]) == (30, "CORRUPT_FILE", True)
