"""Checks that no client function is longer than the size limit.

A function is a body in the client's Allman style: a line holding only "{" after a signature with its parameters,
and the next line that holds only "}" at the same indentation. Its size is the lines from the first line of its
signature to its closing brace, comments and blank lines included. A lambda or a local block counts with the function
around it. A function over the limit (60 lines) fails unless the exceptions file lists it: a switch transcribed from
the original, which grows with the cases the port adds, is not measured.

    python3 -I Client/tools/architecture/check_function_size.py --src Client/src \\
        --exceptions Client/tools/architecture/function-size-exceptions.tsv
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


def load_exceptions(path: pathlib.Path) -> set[tuple[str, str]]:
    exceptions = set()
    for row in _rows(path, EXCEPTION_COLUMNS):
        if not row['why'].strip():
            raise ValueError(f'{path}: {row["file"]} {row["function"]} needs a why')
        exceptions.add((row['file'], row['function']))
    return exceptions


def too_long(found: list[Function], exceptions: set[tuple[str, str]]) -> list[Function]:
    return [function for function in found
            if function.lines > LIMIT and (function.file, function.name) not in exceptions]


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--src', type=pathlib.Path, required=True)
    parser.add_argument('--exceptions', type=pathlib.Path, required=True)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    try:
        if not args.src.is_dir():
            raise ValueError(f'no source directory at {args.src}')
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
    long = too_long(found, exceptions)
    print(f'{len(found)} functions, {len(exceptions)} exceptions, {len(long)} over {LIMIT} lines')
    for function in long:
        print(f'  {function.file}:{function.line} {function.name}: {function.lines} lines; the limit is {LIMIT}')
    return 1 if long or unknown else 0


if __name__ == '__main__':
    sys.exit(main())
