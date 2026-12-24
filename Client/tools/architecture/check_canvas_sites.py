"""Checks that every function of the game that draws 2D names the canvas it draws on (ADR 0031).

A function draws 2D when its body calls one of the batch's or the text's drawing members (`sprites.Quad(`,
`text.Draw(`, `canvas.ColorQuad(` and the like) or `ScaledQuad(`. Each one has a row in the table: its file under the
source root, its name as check_function_size.py reads it, the canvas (left, center, right, stretch, projected, scene,
hud, their top variants hud-top, left-top and right-top, or caller for a helper that draws on whichever canvas its
caller set), the original's address and a note. A drawing function without a row fails as UNLISTED, a row that names
no drawing function fails as STALE, and a row with another canvas, twice, or without an address or a note fails as
BAD.

    python3 -I Client/tools/architecture/check_canvas_sites.py --src Client/src \\
        --table Client/tools/architecture/canvas-sites.tsv
"""
import argparse
import csv
import pathlib
import re
import sys

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

from check_function_size import SOURCE_SUFFIXES, functions
from check_rounded_math import code_of

COLUMNS = ('file', 'function', 'canvas', 'address', 'note')
CANVASES = ('left', 'center', 'right', 'stretch', 'projected', 'scene', 'hud', 'hud-top', 'left-top', 'right-top',
            'caller')
SCOPE = 'game'
DRAW_MEMBERS = ('Quad', 'ColorQuad', 'Image', 'RotatedQuad', 'SkewedQuad', 'Draw', 'DrawBoxed', 'DrawColumns',
                'DrawClippedAtLeft', 'DrawColumnsAtPixels')
DRAW_CALL = re.compile(r'\b(?:sprites|text|canvas)\s*(?:\.|->)\s*(?:' + '|'.join(DRAW_MEMBERS) + r')\s*\('
                       r'|\bScaledQuad\s*\(')


def drawing_functions(src: pathlib.Path, scope: str = SCOPE) -> set[tuple[str, str]]:
    """The (file, function) pairs under `src`/`scope` whose bodies draw 2D."""
    found = set()
    root = src / scope
    for path in sorted(root.rglob('*')):
        if path.suffix not in SOURCE_SUFFIXES or not path.is_file():
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        lines = code_of(text).split('\n')
        file = path.relative_to(src).as_posix()
        for function in functions(text, file):
            body = '\n'.join(lines[function.line - 1:function.line - 1 + function.lines])
            if DRAW_CALL.search(body):
                found.add((file, function.name))
    return found


def load_table(path: pathlib.Path) -> tuple[set[tuple[str, str]], list[str]]:
    """The table's (file, function) pairs and its BAD findings."""
    with path.open(encoding='utf-8', newline='') as file:
        reader = csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE)
        if tuple(reader.fieldnames or ()) != COLUMNS:
            raise ValueError(f'{path}: the columns must be {", ".join(COLUMNS)}')
        rows = list(reader)
    listed = set()
    bad = []
    for row in rows:
        key = (row['file'], row['function'])
        where = f'{row["file"]}::{row["function"]}'
        if row['canvas'] not in CANVASES:
            bad.append(f'BAD {where}: the canvas must be one of {", ".join(CANVASES)}, not {row["canvas"]!r}')
        if not row['address'].strip() or not row['note'].strip():
            bad.append(f'BAD {where}: it needs an address and a note')
        if key in listed:
            bad.append(f'BAD {where}: listed twice')
        listed.add(key)
    return listed, bad


def findings(drawing: set[tuple[str, str]], listed: set[tuple[str, str]]) -> list[str]:
    unlisted = [f'UNLISTED {file}::{name}' for file, name in sorted(drawing - listed)]
    stale = [f'STALE {file}::{name}' for file, name in sorted(listed - drawing)]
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
    found = bad + findings(drawing_functions(args.src), listed)
    for finding in found:
        print(finding)
    if found:
        print(f'{len(found)} findings: give each drawing function its canvas in {args.table.name} (ADR 0031)')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
