import pytest

from mutools.core.errors import ErrorCode, MutoolsError
from mutools.core.formats.po_file import read_po


def test_a_hand_written_file_reads_with_split_strings_crlf_and_a_bom() -> None:
    lines = ['\ufeffmsgid ""', 'msgstr "Language: es\\n"', "", "# note", 'msgctxt "text:1"', 'msgid ""', '"a"', '"b"']
    data = "\r\n".join([*lines, 'msgstr "c"', ""])
    po = read_po(data.encode("utf-8"))
    assert po.header == "Language: es\n"
    assert [(entry.context, entry.msgid, entry.msgstr) for entry in po.entries] == [("text:1", "ab", "c")]


@pytest.mark.parametrize(
    "data",
    [
        b'msgid "a\nmsgstr ""\n',
        b'msgid "a"\n',
        b'msgid "a\\q"\nmsgstr ""\n',
        b'msgid_plural "a"\n',
        b'"a"\n',
        b"\xff",
    ],
)
def test_a_broken_file_is_corrupt(data: bytes) -> None:
    with pytest.raises(MutoolsError) as caught:
        read_po(data)
    assert caught.value.code is ErrorCode.CORRUPT_FILE
