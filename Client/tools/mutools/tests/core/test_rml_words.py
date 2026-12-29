import pytest

from mutools.core.errors import ErrorCode, MutoolsError
from mutools.core.formats.rml_words import Word, document_words


def body(content: str) -> str:
    return f"<rml>\n<head><title>Not shown</title></head>\n<body>\n{content}\n</body>\n</rml>\n"


@pytest.mark.parametrize(
    ("content", "words"),
    [
        ("<p>{{tr('Accept')}}</p>", ["Accept"]),
        ("<p>{{ on ? tr('On') : tr( 'Off' ) }}</p>", ["On", "Off"]),
        ("<p>{{tr(on ? 'On' : 'Off')}}</p>", ["On", "Off"]),
        ("<p>{{tr('It\\'s {0}', n)}}</p>", ["It's {0}"]),
        ("<p>{{tr('C:\\\\mu')}}</p>", ["C:\\mu"]),
        ("<p>{{tr('Back to {0}', tr('Window'))}}</p>", ["Back to {0}", "Window"]),
        ("<p>{{n > 1 && n < 5 ? tr('A > B') : ''}}</p>", ["A > B"]),
        ("<mu-text data-attr-text=\"tr('Life > {0} &amp; up', n)\"/>", ["Life > {0} & up"]),
        ("<img data-attr-help=\"tr('Close')\" src='a.png'/>", ["Close"]),
        ("<!-- <p>{{tr('Old')}}</p> -->", []),
        ("<p>{{mitre('Close', 1)}}</p>", []),
        ("<p>{{tr(name)}}</p>", []),
    ],
)
def test_the_words_of_tr_are_read(content: str, words: list[str]) -> None:
    assert [word.text for word in document_words(body(content)).translated] == words


@pytest.mark.parametrize(
    ("content", "words"),
    [
        ("<p>Close</p>", ["Close"]),
        ("<p> Keep this\n  size? </p>", ["Keep this size?"]),
        ("<p>{{count}} of {{total}}</p>", ["of"]),
        ('<mu-text text="Options"/>', ["Options"]),
        ("<p>{{on ? 'On' : 'Off'}}</p>", ["On", "Off"]),
        ("<p>{{tr('Back to {0}', 'Window')}}</p>", ["Window"]),
        ("<mu-text data-attr-text=\"'Back to ' + name\"/>", ["Back to"]),
        ("<p>{{name}}</p>", []),
        ("<p>{{n + ' %'}} 100&nbsp;% (+3)</p>", []),
        ("<p>{{kind == 'luck' ? n : 0}}{{'luck' != kind}}</p>", []),
        ("<div class=\"a\" data-if=\"kind == 'luck'\" data-attr-src=\"on ? 'a.png' : 'b.png'\"/>", []),
        ('<p>Q</p><p>vs</p><mu-text text="Macro Time"/>', []),
        ("<p>AG</p><p>FPS</p><p>30 FPS</p>", []),
        ("<p>AG up</p><p>no FPS</p>", ["AG up", "no FPS"]),
        ("<style>p { color: red; }</style>", []),
        ("<!-- Close -->", []),
    ],
)
def test_a_word_outside_tr_is_bare(content: str, words: list[str]) -> None:
    assert [word.text for word in document_words(body(content)).bare] == words


def test_a_word_has_the_line_where_it_starts() -> None:
    found = document_words(body("<div a='1'\n     data-attr-text=\"on\n ? tr('On') : 0\">\n\n  Close\n</div>"))
    assert (found.translated, found.bare) == ((Word("On", 6),), (Word("Close", 8),))


@pytest.mark.parametrize("content", ["<p>{{tr('Close)}}</p>", "<p>{{name</p>", '<p class="a>', "<!-- open"])
def test_a_document_that_does_not_close_what_it_opens_is_refused(content: str) -> None:
    with pytest.raises(MutoolsError) as refused:
        document_words(f"<body>\n{content}")
    assert (refused.value.code, "Line 2" in refused.value.message) == (ErrorCode.CORRUPT_FILE, True)
