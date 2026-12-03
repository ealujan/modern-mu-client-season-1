"""Checks that the client's comments carry no Spanish characters (CODING_RULES §9: comments go in English).

A comment fails when it holds ñ, an accented vowel, ü, ¿ or ¡ outside a cited research title: the text between « and
», between double quotes, or after § up to the next comma, semicolon, colon, period or parenthesis (06 § El paso del
juego, 04, "La entrada al mundo"). A title that holds one of those marks goes in « » or quotes (06 § «El personaje,
vértice a vértice»). A title may wrap: // lines one under another are read as one comment. String and character
literals are code, not comments, and are not read.

    python3 -I Client/tools/architecture/check_comment_language.py --src Client/src Client/tests
"""
import argparse
import bisect
import pathlib
import re
import sys

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

from check_rounded_math import NOT_READ, SOURCE_SUFFIXES

SPANISH = re.compile(r'[ñÑáéíóúÁÉÍÓÚüÜ¿¡]')
CITED_TITLE = re.compile(r'§\s*(?:«[^»]*»|"[^"]*")|«[^»]*»|"[^"]*"|§[^,;:.()]*')
MARKER = re.compile(r'^\s*(?://+|/\*+|\*+(?!/))?')


def comment_runs(text: str) -> list[list[tuple[int, str]]]:
    """The comments, each with its offset: a // line right under another joins its run, so a title may wrap."""
    runs: list[list[tuple[int, str]]] = []
    last_end = None
    for match in NOT_READ.finditer(text):
        body = match.group()
        if not body.startswith(('//', '/*')):
            continue
        between = text[last_end:match.start()] if last_end is not None else 'code'
        if body.startswith('//') and runs and runs[-1][-1][1].startswith('//') and not between.strip() \
                and between.count('\n') == 1:
            runs[-1].append((match.start(), body))
        else:
            runs.append([(match.start(), body)])
        last_end = match.end()
    return runs


def spanish_lines(text: str) -> list[int]:
    """The lines of the comments that hold a Spanish character outside a cited title."""
    starts = [0] + [index + 1 for index, char in enumerate(text) if char == '\n']
    found = set()
    for run in comment_runs(text):
        flat, places = [], []
        for offset, body in run:
            for line in body.split('\n'):
                content = MARKER.sub('', line, count=1) + ' '
                flat.append(content)
                places += [bisect.bisect_right(starts, offset)] * len(content)
                offset += len(line) + 1
        masked = CITED_TITLE.sub(lambda title: ' ' * len(title.group()), ''.join(flat))
        found.update(places[spanish.start()] for spanish in SPANISH.finditer(masked))
    return sorted(found)


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', type=pathlib.Path, default=pathlib.Path('.'))
    parser.add_argument('--src', nargs='+', required=True, help='folders to read, relative to the root')
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    found = []
    for folder in args.src:
        for path in sorted((args.root / folder).rglob('*')):
            if path.suffix in SOURCE_SUFFIXES and path.is_file():
                text = path.read_text(encoding='utf-8', errors='replace')
                found += [(path.relative_to(args.root).as_posix(), line) for line in spanish_lines(text)]
    for file, line in found:
        print(f'{file}:{line}: a comment in Spanish; comments go in English (CODING_RULES §9)')
    print(f'{len(found)} comment lines with Spanish characters')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
