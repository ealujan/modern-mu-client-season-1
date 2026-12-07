"""Checks that every per-step amount of the client has its row in the step-scaling audit (ADR 0030).

At 60 steps a second, what the original advances once per 40 ms step or once per 46.875 ms drawn frame converts by its
class through Kernel::StepTime. The audit lists each place, one row per amount, with the columns address, file (from
Client/src), function, what, class and test. The classes:

    rate             an amount or a time added per step or per drawn frame: Rate, FrameRate, EvenFrameSteps, Length,
                     Spread, SpreadSoFar, SinceTheMark for a place a step's own life puts it, FlickerSoFar, and
                     MuRet's own CalmRate, LastCellReach and StrideLeft
    decay            a factor applied per step or per drawn frame: Decay, FrameDecay
    chance           a rand() roll per step or per drawn frame: Chance, FrameChance
    hidden-counter   something that runs on the original's 40 ms or 46.875 ms marks: ReferenceStep, ReferenceFrame,
                     DrawnFrame for what a draw emits, sounds or counts once per drawn frame, and FlickerTurn
    visible-counter  a counter people see, kept as a float that advances by Rate
    tail             a buffer of one point per step: TailPoints
    stage            a stage or a branch whose amounts are rows of their own
    none             a stage or a branch with nothing to convert

It fails when a stage of a step table (a FrameStage table of StepFrame, or any table of a *StepStages.cpp) has no row
for its function, when a function that branches on originalFrame or on a count of drawn frames has no row, when a line
calling StepTime cites no address or one with no row in its file, when a row of the first six classes has no line
calling StepTime that cites it, and when a row names a function its file does not have. It also fails when code outside
the time base and the composition (app/, game/Scenes/) compares StepsPerSecond(): a module never asks which pace runs,
a conversion of StepTime answers it, so the original pace keeps its code and the 60 FPS pace stays in one place.

    python3 -I Client/tools/architecture/check_step_scaling.py --src Client/src \\
        --audit Client/docs/research/coverage/step-scaling.tsv
"""
import argparse
import bisect
import csv
import pathlib
import re
import sys
from dataclasses import dataclass

# Isolated script execution omits the script directory from the import path.
if sys.flags.isolated:
    sys.path.append(str(pathlib.Path(__file__).resolve().parent))

from check_function_size import functions
from check_rounded_math import code_of

SOURCE_SUFFIXES = ('.h', '.cpp')
COLUMNS = ('address', 'file', 'function', 'what', 'class', 'test')
CALLING_CLASSES = ('rate', 'decay', 'chance', 'hidden-counter', 'visible-counter', 'tail')
CLASSES = CALLING_CLASSES + ('stage', 'none')
TIME_BASE = re.compile(r'(?:^|/)Kernel/StepTime\.(?:h|cpp)$')
TABLE = re.compile(r'std::array<FrameStage<(\w+)>,\s*\d+>\s*\w+\s*\{\{(.*?)\}\};', re.DOTALL)
STAGE = re.compile(r'\{\s*"([^"]*)"\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*&(?:\w+<&)*((?:\w+::)*\w+)>*\s*\}')
FLAG = re.compile(r'\boriginalFrame\b')
SETS_THE_FLAG = re.compile(r'\boriginalFrame\s*=(?!=)')
FRAME_COUNT = re.compile(r'\b(?:frames|originalFrames)\s*(?:==|!=|>=?|<=?)\s*0\b')
CONDITION = re.compile(r'\bif\s*\(|\?|&&|\|\||![\s\w.>-]*\boriginalFrame\b')
CALL = re.compile(r'(?:\b\w*[tT]ime\b|\b\w*Time\w*\([^()]*\))\s*(?:\.|->)\s*(?:Rate|FrameRate|Decay|FrameDecay|Chance|FrameChance'
                  r'|ReferenceStep|ReferenceFrame|DrawnFrame|EvenFrameSteps|TailPoints|Approach|FrameApproach'
                  r'|Whole|Length|Spread|SpreadSoFar|SinceTheMark|FlickerTurn|FlickerSoFar|CalmRate|LastCellReach'
                  r'|StrideLeft)\s*\(')
CITATION = re.compile(r'//.*?\b(0x[0-9a-f]+)\b')
PACE_QUESTION = re.compile(r'\bStepsPerSecond\(\)\s*[!=]=')
COMPOSITION = re.compile(r'^(?:app/|game/Scenes/)')


@dataclass(frozen=True)
class Stage:
    file: str
    name: str
    address: int
    function: str


@dataclass(frozen=True)
class Branch:
    file: str
    function: str
    line: int


@dataclass(frozen=True)
class Call:
    file: str
    line: int
    address: str | None


def _is_step_table(frame: str, file: str) -> bool:
    return frame == 'StepFrame' or file.endswith('StepStages.cpp')


def stages(text: str, file: str) -> list[Stage]:
    """The stages of the source's step tables, in order."""
    found = []
    for table in TABLE.finditer(text):
        if _is_step_table(table.group(1), file):
            found += [Stage(file, stage.group(1), int(stage.group(2), 0), stage.group(3))
                      for stage in STAGE.finditer(table.group(2))]
    return found


def _enclosing(text: str, file: str):
    """The function around each line, as check_function_size names it."""
    spans = sorted((function.line, function.line + function.lines - 1, function.name)
                   for function in functions(text, file))
    starts = [start for start, _, _ in spans]

    def at(line: int) -> str | None:
        index = bisect.bisect_right(starts, line) - 1
        return spans[index][2] if index >= 0 and spans[index][1] >= line else None

    return at


def branches(text: str, file: str) -> list[Branch]:
    """Each line that branches on the original frame flag or on the count of drawn frames, with its function."""
    enclosing = _enclosing(text, file)
    found = []
    for number, line in enumerate(code_of(text).split('\n'), start=1):
        if SETS_THE_FLAG.search(line):
            continue
        if FRAME_COUNT.search(line) or (FLAG.search(line) and CONDITION.search(line)):
            found.append(Branch(file, enclosing(number) or '', number))
    return found


def calls(text: str, file: str) -> list[Call]:
    """Each line that calls StepTime, with the address its comment cites."""
    if TIME_BASE.search(file):
        return []
    found = []
    for number, (code, raw) in enumerate(zip(code_of(text).split('\n'), text.split('\n')), start=1):
        if CALL.search(code):
            citation = CITATION.search(raw)
            found.append(Call(file, number, citation.group(1) if citation else None))
    return found


def pace_questions(text: str) -> list[int]:
    """The lines that compare the steps per second, which only the time base and the composition may do."""
    return [number for number, line in enumerate(code_of(text).split('\n'), start=1) if PACE_QUESTION.search(line)]


@dataclass(frozen=True)
class Row:
    address: str
    file: str
    function: str
    kind: str


def load_audit(path: pathlib.Path) -> list[Row]:
    with path.open(encoding='utf-8', newline='') as file:
        reader = csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE)
        if tuple(reader.fieldnames or ()) != COLUMNS:
            raise ValueError(f'{path}: the columns must be {", ".join(COLUMNS)}')
        return [Row(entry['address'], entry['file'], entry['function'], entry['class']) for entry in reader]


@dataclass
class Source:
    stages: list[Stage]
    branches: list[Branch]
    calls: list[Call]
    functions: set[str]
    questions: list[int]


def read_sources(src: pathlib.Path) -> dict[str, Source]:
    sources = {}
    for path in sorted(src.rglob('*')):
        if path.suffix not in SOURCE_SUFFIXES or not path.is_file():
            continue
        file = path.relative_to(src).as_posix()
        text = path.read_text(encoding='utf-8', errors='replace')
        questions = [] if TIME_BASE.search(file) or COMPOSITION.search(file) else pace_questions(text)
        sources[file] = Source(stages(text, file), branches(text, file), calls(text, file),
                               {function.name for function in functions(text, file)}, questions)
    return sources


def _missing(sources: dict[str, Source], rows: list[Row]) -> list[str]:
    covered = {(row.file, row.function) for row in rows}
    cited = {(row.file, row.address) for row in rows}
    missing = []
    for file, source in sources.items():
        missing += [f'{file}: the stage "{stage.name}" (0x{stage.address:x}, {stage.function}) has no row'
                    for stage in source.stages if (file, stage.function) not in covered]
        reported = set()
        for branch in source.branches:
            if (file, branch.function) not in covered and branch.function not in reported:
                reported.add(branch.function)
                missing.append(f'{file}:{branch.line}: an original frame branch of {branch.function} has no row')
        for call in source.calls:
            if call.address is None:
                missing.append(f'{file}:{call.line}: the call to StepTime cites no address')
            elif (file, call.address) not in cited:
                missing.append(f'{file}:{call.line}: the call to StepTime cites {call.address}, which has no row')
        missing += [f'{file}:{line}: asks which pace runs; a conversion of Kernel::StepTime answers it'
                    for line in source.questions]
    return missing


def _wrong_rows(sources: dict[str, Source], rows: list[Row]) -> list[str]:
    wrong = []
    for row in rows:
        source = sources.get(row.file)
        if row.kind not in CLASSES:
            wrong.append(f'{row.file}: the row of {row.function} has the class "{row.kind}"; '
                         f'it is one of {", ".join(CLASSES)}')
        elif source is None:
            wrong.append(f'{row.file}: the row of {row.function} names a file that does not exist')
        elif row.function not in source.functions | {stage.function for stage in source.stages}:
            wrong.append(f'{row.file}: the row of {row.function} names no function there')
        elif row.kind in CALLING_CLASSES and row.address not in {call.address for call in source.calls}:
            wrong.append(f'{row.file}: the {row.kind} row of {row.address} has no line calling StepTime that cites it')
    return wrong


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--src', type=pathlib.Path, required=True)
    parser.add_argument('--audit', type=pathlib.Path, required=True)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    try:
        if not args.src.is_dir():
            raise ValueError(f'no source directory at {args.src}')
        rows = load_audit(args.audit)
    except (OSError, ValueError) as error:
        print(error)
        return 1
    sources = read_sources(args.src)
    missing = _missing(sources, rows)
    wrong = _wrong_rows(sources, rows)
    print(f'{len(rows)} rows, {len(missing)} missing, {len(wrong)} wrong')
    for finding in missing + wrong:
        print(f'  {finding}')
    return 1 if missing or wrong else 0


if __name__ == '__main__':
    sys.exit(main())
