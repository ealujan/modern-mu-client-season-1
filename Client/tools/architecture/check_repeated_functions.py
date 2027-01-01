"""Checks that no free function of the client is written twice.

Two free functions are the same when their signatures and bodies match token for token, whatever their names, comments,
specifiers and namespace qualifiers. A second copy fails: the function gets one home that both callers include. The
exceptions file lists the copies that stay, each with its why, such as two functions of the original with the same body.

    python3 -I Client/tools/architecture/check_repeated_functions.py --src Client/src \\
        --exceptions Client/tools/architecture/repeated-functions-exceptions.tsv
"""
import argparse
import collections
import pathlib
import re
import sys
from dataclasses import dataclass

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

from check_function_size import SOURCE_SUFFIXES, Function, functions, load_exceptions
from check_rounded_math import NOT_READ, code_of

NAMESPACE = re.compile(r'^\s*(?:inline\s+)?namespace\s+([A-Za-z_][\w:]*)', re.MULTILINE)
SPECIFIERS = re.compile(r'\[\[\w+\]\]|\b(?:constexpr|inline|static|[A-Z]+_API)\b')
LITERAL = r'''"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*\''''
TOKEN = re.compile(rf'{LITERAL}|[A-Za-z_]\w*|\d[\w.]*|[^\s\w]')


@dataclass(frozen=True)
class Copies:
    lines: int
    where: tuple[Function, ...]

    @property
    def repeated(self) -> int:
        return self.lines * (len(self.where) - 1)


def without_comments(text: str) -> str:
    return NOT_READ.sub(lambda skipped: re.sub(r'[^\n]', ' ', skipped.group()) if skipped.group().startswith('/')
                        else skipped.group(), text)


def namespaces_of(text: str) -> set[str]:
    return {name for path in NAMESPACE.findall(text) for name in path.split('::') if name}


def text_of(function: Function, lines: list[str], namespaces: set[str]) -> str:
    """The function's tokens without its own name, its specifiers and the namespaces it names."""
    code = SPECIFIERS.sub(' ', '\n'.join(lines[function.line - 1:function.line - 1 + function.lines]))
    code = re.sub(rf'\b(?:{"|".join(sorted(namespaces)) or "(?!)"})\s*::\s*', '', code)
    return re.sub(rf'\b{re.escape(function.name)}(?= \()', 'F', ' '.join(TOKEN.findall(code)), count=1)


def copies_in(sources: dict[str, str], exceptions: set[tuple[str, str]]) -> list[Copies]:
    """The groups of equal free functions in `sources` (file to text), the most repeated lines first."""
    namespaces = set().union(*(namespaces_of(code_of(text)) for text in sources.values()))
    groups = collections.defaultdict(list)
    for file, text in sources.items():
        lines = without_comments(text).split('\n')
        for function in functions(text, file):
            if '::' in function.name or lines[function.line - 1][:1].isspace() or (file, function.name) in exceptions:
                continue
            groups[text_of(function, lines, namespaces)].append(function)
    found = [Copies(group[0].lines, tuple(group)) for group in groups.values() if len(group) > 1]
    return sorted(found, key=lambda copies: (-copies.repeated, copies.where[0].file, copies.where[0].line))


def sources_under(src: pathlib.Path) -> dict[str, str]:
    return {path.relative_to(src).as_posix(): path.read_text(encoding='utf-8', errors='replace')
            for path in sorted(src.rglob('*')) if path.suffix in SOURCE_SUFFIXES and path.is_file()}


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
    sources = sources_under(args.src)
    named = {(function.file, function.name) for file, text in sources.items() for function in functions(text, file)}
    unknown = sorted(exceptions - named)
    if unknown:
        print(f'{len(unknown)} exceptions name no function; remove them from {args.exceptions.name}:')
        for file, name in unknown:
            print(f'  {file} {name}')
    found = copies_in(sources, exceptions)
    print(f'{len(found)} functions written more than once, {sum(copies.repeated for copies in found)} lines to save')
    for copies in found:
        print(f'  {copies.where[0].name}: ' + ', '.join(f'{one.file}:{one.line}' for one in copies.where))
    return 1 if found or unknown else 0


if __name__ == '__main__':
    sys.exit(main())
