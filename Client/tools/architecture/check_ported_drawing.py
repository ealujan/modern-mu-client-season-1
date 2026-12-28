"""Checks that only the listed files of the game can draw 2D by themselves (interface step 6).

The interface is drawn by the RmlUi documents. A file under game/ whose code names the sprite batch (`SpriteBatch`) or
the text drawer (`ITextDrawer`), or draws through a context or a canvas that holds them (a quad, a text, or a helper
that takes them), needs a row in the table, with what it does there, the original's address and why it
stays or until when. A file without a row fails as UNLISTED, a row whose file does neither fails as STALE, and a row
twice, without a reason or whose address is not one of the original's code fails as BAD. Measuring text (`ITextMeasure`) needs no row.

    python3 -I Client/tools/architecture/check_ported_drawing.py --src Client/src \\
        --table Client/tools/architecture/ported-drawing.tsv
"""
import argparse
import csv
import pathlib
import re
import sys

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

from check_function_size import SOURCE_SUFFIXES
from check_rounded_math import code_of

COLUMNS = ('file', 'what', 'address', 'why')
SCOPE = 'game'
NAMED = re.compile(r'\b(?:SpriteBatch|ITextDrawer)\b'
                   r'|(?:\.|->)(?:Quad|ColorQuad|SkewedQuad|RotatedQuad)\s*\('
                   r'|\bsprites(?:\.|->)Image\s*\('
                   r'|\btext(?:\.|->)Draw\w*\s*\('
                   r'|\b(?:DrawHud\w*|DrawNumber|DrawHelp|DrawDigits)\s*\(')
ADDRESS = re.compile(r'0x[0-9a-f]{6}')
CODE = range(0x401000, 0x6b8000)


def naming_files(src: pathlib.Path, scope: str = SCOPE) -> set[str]:
    """The files under `src`/`scope` whose code names the batch or the text drawer."""
    found = set()
    for path in sorted((src / scope).rglob('*')):
        if path.suffix in SOURCE_SUFFIXES and path.is_file():
            if NAMED.search(code_of(path.read_text(encoding='utf-8', errors='replace'))):
                found.add(path.relative_to(src).as_posix())
    return found


def load_table(path: pathlib.Path) -> tuple[set[str], list[str]]:
    """The table's files and its BAD findings."""
    with path.open(encoding='utf-8', newline='') as file:
        reader = csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE)
        if tuple(reader.fieldnames or ()) != COLUMNS:
            raise ValueError(f'{path}: the columns must be {", ".join(COLUMNS)}')
        rows = list(reader)
    listed = set()
    bad = []
    for row in rows:
        name = row['file']
        if not all((row[column] or '').strip() for column in COLUMNS[1:]):
            bad.append(f'BAD {name}: it needs what it does, an address and a reason')
        address = (row['address'] or '').strip()
        if address and not (ADDRESS.fullmatch(address) and int(address, 16) in CODE):
            bad.append(f'BAD {name}: {address} is not an address of the original\'s code')
        if name in listed:
            bad.append(f'BAD {name}: listed twice')
        listed.add(name)
    return listed, bad


def findings(naming: set[str], listed: set[str]) -> list[str]:
    unlisted = [f'UNLISTED {name}' for name in sorted(naming - listed)]
    stale = [f'STALE {name}' for name in sorted(listed - naming)]
    return unlisted + stale


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--src', type=pathlib.Path, required=True)
    parser.add_argument('--table', type=pathlib.Path, required=True)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    try:
        if not (args.src / SCOPE).is_dir():
            raise ValueError(f'no {SCOPE} directory under {args.src}')
        listed, bad = load_table(args.table)
    except (OSError, ValueError) as error:
        print(error)
        return 1
    found = bad + findings(naming_files(args.src), listed)
    for finding in found:
        print(finding)
    if found:
        print(f'{len(found)} findings: the interface is drawn by the documents; see {args.table.name}')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
