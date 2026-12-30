"""Checks that the client's #include graph respects the module layers of Client/modules.tsv.

A file's module comes from its row in the module map or, for a file the map does not have yet, from the longest
matching glob in folders_today. An include may stay inside its module or go to a module that the includer's may_use
names, directly or as *layer<N. Any other include is a violation and fails the check: since AR7.1 there is no
baseline. The cycles the includes make are printed and do not fail the check. A cycle that may_use allows (declared),
by name or by layer bound, fails the check, whether an include uses it yet or not. A named may_use entry that no
include uses is printed and does not fail.

The game holds its texts as UTF-8 and decodes at their source with Core/TextCodec.h, so a file under game/ that names
one of the conversions that did it at each use (ADR 0040) fails the check too.

    python3 -I Client/tools/architecture/check_layers.py --src Client/src --modules Client/modules.tsv \\
        --map <module-map.tsv>
"""
import argparse
import csv
import fnmatch
import pathlib
import posixpath
import re
import sys
from dataclasses import dataclass

INCLUDE = re.compile(r'^\s*#\s*include\s*(?:"([^"]+)"|<([^>]+)>)', re.MULTILINE)
SOURCE_SUFFIXES = ('.h', '.cpp')
LAYER_BOUND = re.compile(r'\*layer<(\d+)')
OLD_TEXT_CONVERSION = re.compile(r'\b(?:ReadMixed|DecodeWindows1252|EncodeWindows1252Xp)\b')


@dataclass(frozen=True)
class Module:
    name: str
    layer: int
    folders_today: tuple[str, ...]
    may_use: tuple[str, ...]

    def may_include(self, other: 'Module') -> bool:
        if other.name == self.name or other.name in self.may_use:
            return True
        bounds = (LAYER_BOUND.fullmatch(entry) for entry in self.may_use)
        return any(other.layer < int(bound.group(1)) for bound in bounds if bound)


@dataclass(frozen=True)
class ModuleMap:
    targets: dict[str, str]
    modules: dict[str, Module]


def _read_tsv(path: pathlib.Path) -> list[dict[str, str]]:
    with open(path, encoding='utf-8', newline='') as handle:
        return list(csv.DictReader(handle, delimiter='\t', quoting=csv.QUOTE_NONE))


def _split_list(cell: str) -> tuple[str, ...]:
    return tuple(item.strip() for item in cell.split(';') if item.strip())


def modules_from_rows(rows: list[dict[str, str]]) -> dict[str, Module]:
    return {row['module']: Module(row['module'], int(row['layer']), _split_list(row['folders_today']),
                                  _split_list(row['may_use']))
            for row in rows}


def load_modules(path: pathlib.Path) -> dict[str, Module]:
    return modules_from_rows(_read_tsv(path))


def module_map_from_rows(rows: list[dict[str, str]], modules: dict[str, Module]) -> ModuleMap:
    return ModuleMap({row['file']: row['target'] for row in rows}, modules)


def load_module_map(path: pathlib.Path, modules: dict[str, Module]) -> ModuleMap:
    return module_map_from_rows(_read_tsv(path), modules)


def _resolve(quoted: str, angled: str, folder: str, src: pathlib.Path, roots: tuple[str, ...]) -> str | None:
    """Where the compiler finds the include: a quoted one first next to its includer, then src, then each root."""
    include = quoted or angled
    nearby = (posixpath.join(folder, include),) if quoted else ()
    for candidate in (*nearby, include, *(f'{root}/{include}' for root in roots)):
        normal = posixpath.normpath(candidate)
        if not normal.startswith(('../', '/')) and (src / normal).is_file():
            return normal
    return None


def include_graph(src: pathlib.Path, roots: tuple[str, ...] = ()) -> dict[str, set[str]]:
    """Each file's includes that resolve to a file under src, as paths under src, however they are spelled."""
    graph = {}
    for file in sorted(src.rglob('*')):
        if file.suffix not in SOURCE_SUFFIXES or not file.is_file():
            continue
        text = file.read_text(encoding='utf-8', errors='replace')
        path = file.relative_to(src).as_posix()
        folder = posixpath.dirname(path)
        resolved = (_resolve(quoted, angled, folder, src, roots) for quoted, angled in INCLUDE.findall(text))
        graph[path] = {include for include in resolved if include}
    return graph


def roots_of(modules: dict[str, Module]) -> tuple[str, ...]:
    return tuple(sorted({name.split('/')[0] for name in modules}))


def _module_owning(target: str, modules: dict[str, Module]) -> str | None:
    owners = [name for name in modules if target == name or target.startswith(name + '/')]
    return max(owners, key=len, default=None)


def _module_by_folder(path: str, modules: dict[str, Module]) -> str | None:
    matches = [(len(glob), name) for name, module in modules.items() for glob in module.folders_today
               if fnmatch.fnmatchcase(path, glob)]
    return max(matches, default=(0, None))[1]


def module_of(path: str, module_map: ModuleMap) -> str | None:
    target = module_map.targets.get(path)
    if target is not None:
        return _module_owning(target, module_map.modules)
    return _module_by_folder(path, module_map.modules)


def unmapped(graph: dict[str, set[str]], module_map: ModuleMap) -> list[str]:
    files = set(graph).union(*graph.values())
    return sorted(file for file in files if module_of(file, module_map) is None)


def violations(graph: dict[str, set[str]], module_map: ModuleMap) -> list[tuple[str, str, str, str]]:
    found = []
    for file in sorted(graph):
        source = module_of(file, module_map)
        for include in sorted(graph[file]):
            target = module_of(include, module_map)
            if source and target and not module_map.modules[source].may_include(module_map.modules[target]):
                found.append((file, include, source, target))
    return found


def _module_edges(graph: dict[str, set[str]], module_map: ModuleMap) -> dict[str, set[str]]:
    edges = {}
    for file, includes in graph.items():
        source = module_of(file, module_map)
        for include in includes:
            target = module_of(include, module_map)
            if source and target and target != source:
                edges.setdefault(source, set()).add(target)
                edges.setdefault(target, set())
    return edges


def _reachable(start: str, edges: dict[str, set[str]]) -> set[str]:
    seen, pending = set(), [start]
    while pending:
        for target in edges[pending.pop()]:
            if target not in seen:
                seen.add(target)
                pending.append(target)
    return seen


def _cycles_of(edges: dict[str, set[str]]) -> list[list[str]]:
    reach = {name: _reachable(name, edges) for name in edges}
    components = {tuple(sorted({name} | {other for other in reach[name] if name in reach[other]})) for name in reach}
    return sorted(list(component) for component in components if len(component) > 1)


def cycles(graph: dict[str, set[str]], module_map: ModuleMap) -> list[list[str]]:
    return _cycles_of(_module_edges(graph, module_map))


def declared_cycles(modules: dict[str, Module]) -> list[list[str]]:
    """The cycles that may_use allows, by name or by layer bound, whether an include uses them yet or not."""
    return _cycles_of({name: {other for other in modules if other != name and module.may_include(modules[other])}
                       for name, module in modules.items()})


def unused_may_use(graph: dict[str, set[str]], module_map: ModuleMap) -> list[tuple[str, str]]:
    """The named may_use entries, not the layer bounds, that no include of the module uses."""
    edges = _module_edges(graph, module_map)
    return [(name, other) for name, module in sorted(module_map.modules.items()) for other in module.may_use
            if not LAYER_BOUND.fullmatch(other) and other not in edges.get(name, set())]


def old_text_conversions(src: pathlib.Path) -> list[tuple[str, int, str]]:
    """Each line of the game that names a conversion ADR 0040 removed: its file, its number and the name."""
    found = []
    for file in sorted((src / 'game').rglob('*')):
        if file.suffix not in SOURCE_SUFFIXES or not file.is_file():
            continue
        lines = file.read_text(encoding='utf-8', errors='replace').splitlines()
        found += [(file.relative_to(src).as_posix(), number, name.group())
                  for number, line in enumerate(lines, start=1) for name in OLD_TEXT_CONVERSION.finditer(line)]
    return found


def _print_violations(rows: list[tuple[str, str, str, str]]) -> None:
    for file, include, source, target in rows:
        print(f'  {file} -> {include} ({source} -> {target})')


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--src', type=pathlib.Path, required=True)
    parser.add_argument('--modules', type=pathlib.Path, required=True)
    parser.add_argument('--map', type=pathlib.Path, required=True)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    modules = load_modules(args.modules)
    module_map = load_module_map(args.map, modules)
    graph = include_graph(args.src, roots_of(modules))

    missing = unmapped(graph, module_map)
    if missing:
        print(f'{len(missing)} files have no module (add a row to the map or a glob to folders_today):')
        for file in missing:
            print(f'  {file}')
        return 1

    conversions = old_text_conversions(args.src)
    if conversions:
        print(f'{len(conversions)} old text conversions in the game (decode at the source with Core/TextCodec.h):')
        for file, number, name in conversions:
            print(f'  {file}:{number} {name}')
        return 1

    declared = declared_cycles(modules)
    if declared:
        print(f'{len(declared)} declared cycles: two modules of each may use each other; drop the may_use entry that '
              'goes against the order of its layer:')
        for component in declared:
            print(f'declared cycle of {len(component)} modules: {", ".join(component)}')
        return 1

    for component in cycles(graph, module_map):
        print(f'cycle of {len(component)} modules: {", ".join(component)}')
    for name, other in unused_may_use(graph, module_map):
        print(f'unused may_use: {name} -> {other}')
    found = violations(graph, module_map)
    print(f'{len(found)} layer violations')
    _print_violations(found)
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
