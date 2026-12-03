"""Checks that no client function grows past the size limit: a ratchet on today's long functions.

A function is a body in the client's Allman style: a line holding only "{" after a signature with its parameters,
and the next line that holds only "}" at the same indentation. Its size is the lines from the first line of its
signature to its closing brace, comments and blank lines included. A lambda or a local block counts with the function
around it. A function over the limit (60 lines) fails unless the baseline lists it with at least its size; a row whose
function shrank, went under the limit or left fails too, so the baseline only shrinks: --shrink-baseline rewrites it
with the smaller sizes and never adds or grows a row. Functions of the same name in one file match the rows of that
name from the largest down. A function the exceptions file lists (a switch transcribed from the original, which grows
with the cases the port adds) is not measured.

    python3 -I Client/tools/architecture/check_function_size.py --src Client/src \\
        --baseline Client/tools/architecture/function-size-baseline.tsv \\
        --exceptions Client/tools/architecture/function-size-exceptions.tsv [--shrink-baseline]
"""
import argparse
import csv
import pathlib
import re
import sys
from dataclasses import dataclass

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

from check_rounded_math import code_of

LIMIT = 60
SOURCE_SUFFIXES = ('.h', '.cpp')
BASELINE_COLUMNS = ('file', 'function', 'lines')
EXCEPTION_COLUMNS = ('file', 'function', 'why')
OPENING = re.compile(r'^(\s*)\{\s*$')
NOT_A_FUNCTION = re.compile(r'^(?:namespace|struct|class|enum|union|extern|if|for|while|switch|else|do|try|catch|case'
                            r'|default)\b')
NAME = re.compile(r'((?:[A-Za-z_~][\w]*\s*::\s*)*(?:operator\s*[^\s(]+|~?[A-Za-z_]\w*))\s*$')
OPERATOR = re.compile(r'operator\s*[^\s(]*')
TEMPLATE_ARGUMENTS = re.compile(r'<[^<>]*>')
MAX_SIGNATURE_LINES = 8


@dataclass(frozen=True)
class Function:
    file: str
    name: str
    line: int
    lines: int


def _signature_start(lines: list[str], opening: int, indent: str) -> int | None:
    """The first line of the signature above the body that opens at `opening`, or None if it is not a function's."""
    start = opening - 1
    while start >= 0 and opening - start <= MAX_SIGNATURE_LINES:
        line = lines[start]
        if not line.strip():
            return None
        if line.startswith(indent) and not line[len(indent)].isspace():
            return start
        start -= 1
    return None


def _name_of(signature: str) -> str | None:
    if NOT_A_FUNCTION.match(signature) or signature.rstrip().endswith((';', ',')):
        return None
    head = signature.split('(', 1)[0]
    if '(' not in signature or '=' in OPERATOR.sub('', head):
        return None
    while TEMPLATE_ARGUMENTS.search(head):
        head = TEMPLATE_ARGUMENTS.sub('', head)
    name = NAME.search(head)
    return re.sub(r'\s+', '', name.group(1)) if name else None


def functions(text: str, file: str) -> list[Function]:
    """The functions of one source, outermost only, in the order they appear."""
    lines = code_of(text).split('\n')
    found = []
    index = 0
    while index < len(lines):
        opening = OPENING.match(lines[index])
        start = _signature_start(lines, index, opening.group(1)) if opening else None
        name = _name_of(' '.join(line.strip() for line in lines[start:index])) if start is not None else None
        if name is None:
            index += 1
            continue
        closing = re.compile(rf'^{re.escape(opening.group(1))}\}}')
        end = next((at for at in range(index + 1, len(lines)) if closing.match(lines[at])), len(lines) - 1)
        found.append(Function(file, name, start + 1, end - start + 1))
        index = end + 1
    return found


def functions_under(src: pathlib.Path) -> list[Function]:
    found = []
    for path in sorted(src.rglob('*')):
        if path.suffix in SOURCE_SUFFIXES and path.is_file():
            found += functions(path.read_text(encoding='utf-8', errors='replace'), path.relative_to(src).as_posix())
    return found


def _rows(path: pathlib.Path, columns: tuple[str, ...]) -> list[dict[str, str]]:
    with path.open(encoding='utf-8', newline='') as file:
        reader = csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE)
        if tuple(reader.fieldnames or ()) != columns:
            raise ValueError(f'{path}: the columns must be {", ".join(columns)}')
        return list(reader)


def load_baseline(path: pathlib.Path) -> dict[tuple[str, str], list[int]]:
    baseline: dict[tuple[str, str], list[int]] = {}
    for row in _rows(path, BASELINE_COLUMNS):
        if not row['lines'].isdigit() or int(row['lines']) <= LIMIT:
            raise ValueError(f'{path}: {row["file"]} {row["function"]} has {row["lines"]!r} lines, not over {LIMIT}')
        baseline.setdefault((row['file'], row['function']), []).append(int(row['lines']))
    return {key: sorted(sizes, reverse=True) for key, sizes in baseline.items()}


def load_exceptions(path: pathlib.Path) -> set[tuple[str, str]]:
    exceptions = set()
    for row in _rows(path, EXCEPTION_COLUMNS):
        if not row['why'].strip():
            raise ValueError(f'{path}: {row["file"]} {row["function"]} needs a why')
        exceptions.add((row['file'], row['function']))
    return exceptions


def write_baseline(path: pathlib.Path, baseline: dict[tuple[str, str], list[int]]) -> None:
    with path.open('w', encoding='utf-8', newline='') as file:
        writer = csv.writer(file, delimiter='\t', lineterminator='\n', quoting=csv.QUOTE_NONE)
        writer.writerow(BASELINE_COLUMNS)
        for (name, function), sizes in sorted(baseline.items()):
            writer.writerows((name, function, size) for size in sizes)


@dataclass
class Comparison:
    grown: list[tuple[Function, int | None]]
    shrunk: dict[tuple[str, str], list[int]]


def compare(found: list[Function], baseline: dict[tuple[str, str], list[int]],
            exceptions: set[tuple[str, str]]) -> Comparison:
    """Pairs each long function with its name's rows from the largest down; shrunk holds the sizes to write."""
    long: dict[tuple[str, str], list[Function]] = {}
    for function in found:
        if function.lines > LIMIT and (function.file, function.name) not in exceptions:
            long.setdefault((function.file, function.name), []).append(function)
    result = Comparison([], {})
    for key in sorted(long.keys() | baseline.keys()):
        measured = sorted(long.get(key, []), key=lambda function: -function.lines)
        allowed = baseline.get(key, [])
        kept = []
        for position, function in enumerate(measured):
            bound = allowed[position] if position < len(allowed) else None
            if bound is None or function.lines > bound:
                result.grown.append((function, bound))
            kept.append(min(function.lines, bound) if bound is not None else None)
        if [size for size in kept if size is not None] != allowed[:len(kept)] or len(allowed) > len(measured):
            result.shrunk[key] = [size for size in kept if size is not None]
    return result


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--src', type=pathlib.Path, required=True)
    parser.add_argument('--baseline', type=pathlib.Path, required=True)
    parser.add_argument('--exceptions', type=pathlib.Path, required=True)
    parser.add_argument('--shrink-baseline', action='store_true',
                        help='write the smaller sizes and drop the rows that no longer happen; never adds or grows one')
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    try:
        if not args.src.is_dir():
            raise ValueError(f'no source directory at {args.src}')
        baseline = load_baseline(args.baseline)
        exceptions = load_exceptions(args.exceptions)
    except (OSError, ValueError) as error:
        print(error)
        return 1
    found = functions_under(args.src)
    named = {(function.file, function.name) for function in found}
    unknown = sorted(exceptions - named)
    if unknown:
        print(f'{len(unknown)} exceptions name no function; remove them from {args.exceptions.name}:')
        for file, name in unknown:
            print(f'  {file} {name}')
    result = compare(found, baseline, exceptions)
    if args.shrink_baseline:
        write_baseline(args.baseline, {**baseline, **result.shrunk})
        print(f'shrank {len(result.shrunk)} names in {args.baseline}')
    elif result.shrunk:
        print(f'{len(result.shrunk)} names shrank or left; run with --shrink-baseline to write their new sizes:')
        for (file, name), sizes in sorted(result.shrunk.items()):
            print(f'  {file} {name}: {", ".join(map(str, baseline[(file, name)]))} -> '
                  f'{", ".join(map(str, sizes)) or "gone"}')
    longest = sum(len(sizes) for sizes in baseline.values())
    print(f'{len(found)} functions, {longest} in the baseline over {LIMIT} lines, {len(exceptions)} exceptions, '
          f'{len(result.grown)} grown or new')
    for function, bound in result.grown:
        where = f'{function.file}:{function.line}'
        limit = f'its baseline row allows {bound}' if bound is not None else f'the limit is {LIMIT}'
        print(f'  {where} {function.name}: {function.lines} lines; {limit}')
    failed = result.grown or unknown or (result.shrunk and not args.shrink_baseline)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
