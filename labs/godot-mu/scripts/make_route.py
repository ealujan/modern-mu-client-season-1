"""The route of MuRet's video for the Godot one: the walks GodotMuFakeServer logged, timed from the video's start.

Usage: make_route.py <server.log> <video start, Unix time> <start x> <start y> <seconds>

The walk speed is measured on the same walks: a walk that starts before the previous one ends starts where the hero
had got to, so the cells covered between two such walks over the time between them is the speed.
"""

import itertools
import json
import math
import sys

WALK_PREFIX = "walk "
DEFAULT_CELLS_PER_SECOND = 3.29


def read_walks(log_path: str, video_start: float) -> list[dict]:
    walks = []
    with open(log_path, encoding="utf-8") as log:
        for line in log:
            if not line.startswith(WALK_PREFIX):
                continue
            walk = json.loads(line[len(WALK_PREFIX) :])
            walks.append({"t": round(walk["epoch"] - video_start, 3), "cells": walk["cells"]})
    return walks


def path_length(cells: list[list[int]], until: list[int]) -> float | None:
    length = 0.0
    for previous, cell in itertools.pairwise(cells):
        length += math.dist(previous, cell)
        if cell == until:
            return length
    return None


def cells_per_second(walks: list[dict]) -> float:
    speeds = []
    for previous, walk in itertools.pairwise(walks):
        covered = path_length(previous["cells"], walk["cells"][0])
        elapsed = walk["t"] - previous["t"]
        if covered and elapsed > 0:
            speeds.append(covered / elapsed)
    if not speeds:
        return DEFAULT_CELLS_PER_SECOND
    speeds.sort()
    return round(speeds[len(speeds) // 2], 3)


def main() -> None:
    log_path, video_start, start_x, start_y, seconds = sys.argv[1:6]
    walks = read_walks(log_path, float(video_start))
    route = {
        "start": [int(start_x), int(start_y)],
        "seconds": float(seconds),
        "cells_per_second": cells_per_second(walks),
        "walks": walks,
    }
    json.dump(route, sys.stdout, indent=1)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
