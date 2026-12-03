"""Lists the original's functions that more than one MuRet function says it ports.

A function ports an address of main.exe when the comment right above it starts with that address (`// 0x4eac00 ...`)
and the roadmap lists the address as a function's entry. A comment that starts with a range (`// 0x637cf3..0x637d10`)
names a part of a function and does not count. An address with two or more definitions is either a thin wrapper of the
one port, a caller that cites the function it calls, or a second port: a person reads each row. Bodies that are the same
token for token are marked as identical.

    python3 -I Client/tools/architecture/find_double_ports.py --src Client/src \\
        --roadmap Client/docs/research/coverage/mainexe-roadmap.tsv
"""
import argparse
import csv
import dataclasses
import pathlib
import re
import sys

SOURCE_SUFFIXES = ('.h', '.cpp')
CITED_ADDRESS = re.compile(r'//\s*0x([0-9a-f]{6,8})\b(\.\.)?')
COMMENTS = re.compile(r'//[^\n]*|/\*.*?\*/', re.DOTALL)
TEMPLATE_ARGUMENTS = re.compile(r'<[^<>]*>')
CALL_OPERATOR = re.compile(r'\boperator\s*\(\s*\)')
NAME_BEFORE_PARENTHESIS = re.compile(r'((?:[A-Za-z_~]\w*::)*[A-Za-z_~]\w*)\s*\($')
NOT_A_FUNCTION = re.compile(r'(namespace|struct|class|enum|union)\b')


@dataclasses.dataclass(frozen=True)
class Definition:
    file: str
    line: int
    name: str
    lines: int
    body: str


def entry_addresses(roadmap: pathlib.Path) -> set[int]:
    with roadmap.open(encoding='utf-8', newline='') as source:
        return {int(row['address'], 16) for row in csv.DictReader(source, delimiter='\t')}


def function_name(signature: str) -> str | None:
    """The function's name in a signature joined on one line, or None when it is not a function."""
    if NOT_A_FUNCTION.match(signature) or '(' not in signature:
        return None
    while TEMPLATE_ARGUMENTS.search(signature):
        signature = TEMPLATE_ARGUMENTS.sub('', signature)
    signature = CALL_OPERATOR.sub('operator__call', signature)
    depth = 0
    for index, character in enumerate(signature):
        if character == '(' and depth == 0:
            match = NAME_BEFORE_PARENTHESIS.search(signature[:index + 1])
            return re.sub(r'\s+', '', match.group(1)).replace('operator__call', 'operator()') if match else None
        depth += character == '('
        depth -= character == ')'
    return None


def _comment_above(lines: list[str], first: int) -> list[str]:
    """The block of `//` lines that ends right above line first."""
    block = []
    index = first - 1
    while index >= 0 and lines[index].lstrip().startswith('//'):
        block.insert(0, lines[index].strip())
        index -= 1
    return block


def _ends_a_signature(line: str) -> bool:
    """Whether a line above a signature is not part of it: a blank line, a comment, a directive or a line that ends a
    statement or a block."""
    stripped = line.strip()
    return not stripped or stripped.startswith(('//', '#')) or stripped.endswith((';', '{', '}', ':'))


def _signature_start(lines: list[str], brace: int) -> int:
    """The first line of the signature that ends above the brace."""
    index = brace
    while index > 0 and not _ends_a_signature(lines[index - 1]):
        index -= 1
    return index


def _body_end(lines: list[str], brace: int) -> int:
    index = brace + 1
    while index < len(lines) and lines[index] != '}':
        index += 1
    return index


def definitions(text: str, file: str, entries: set[int]) -> list[tuple[int, Definition]]:
    """Each function of a file that starts at column 0 with the address of an entry it cites."""
    found = []
    lines = text.split('\n')
    for brace, line in enumerate(lines):
        if line != '{' or brace == 0:
            continue
        start = _signature_start(lines, brace)
        name = function_name(' '.join(part.strip() for part in lines[start:brace]))
        block = _comment_above(lines, start)
        if name is None or not block:
            continue
        cited = CITED_ADDRESS.match(block[0])
        if cited is None or cited.group(2) or int(cited.group(1), 16) not in entries:
            continue
        end = _body_end(lines, brace)
        body = ' '.join(COMMENTS.sub(' ', '\n'.join(lines[brace + 1:end])).split())
        found.append((int(cited.group(1), 16), Definition(file, start + 1, name, end - brace - 1, body)))
    return found


def double_ports(root: pathlib.Path, folders: list[str], entries: set[int]) -> dict[int, list[Definition]]:
    by_address: dict[int, list[Definition]] = {}
    for folder in folders:
        for path in sorted((root / folder).rglob('*')):
            if path.suffix not in SOURCE_SUFFIXES:
                continue
            relative = path.relative_to(root / folder).as_posix()
            for address, definition in definitions(path.read_text(encoding='utf-8'), relative, entries):
                by_address.setdefault(address, []).append(definition)
    return {address: found for address, found in sorted(by_address.items()) if len(found) > 1}


def report(doubles: dict[int, list[Definition]]) -> str:
    rows = []
    for address, found in doubles.items():
        bodies = [definition.body for definition in found]
        rows.append(f'0x{address:x}: {len(found)} definitions')
        for definition in found:
            same = ' (identical body)' if bodies.count(definition.body) > 1 else ''
            rows.append(f'    {definition.file}:{definition.line} {definition.name}, {definition.lines} lines{same}')
    rows.append(f'{len(doubles)} addresses with more than one definition')
    return '\n'.join(rows) + '\n'


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--root', type=pathlib.Path, default=pathlib.Path('.'))
    parser.add_argument('--src', nargs='+', required=True, help='source folders, relative to the root')
    parser.add_argument('--roadmap', type=pathlib.Path, required=True, help="the TSV of main.exe's functions")
    arguments = parser.parse_args(argv)
    entries = entry_addresses(arguments.roadmap)
    sys.stdout.write(report(double_ports(arguments.root, arguments.src, entries)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
