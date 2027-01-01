#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Show how the logged costs changed over time, and what looks odd (docs/library/performance.md).

Usage: uv run examples/benchmark/trend.py [--metric NAME]
"""

from __future__ import annotations

import argparse
import csv
import itertools
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LOG = ROOT / "docs" / "library" / "performance"
METRICS = ["nanoseconds", "instructions", "allocations", "allocated-bytes"]
# How much more may still be noise, as a share. Heap use has none
TOLERANCE = {"nanoseconds": 0.05, "instructions": 0.01, "allocations": 0, "allocated-bytes": 0}
COLUMNS = ["commit", "committed", "processor", "compiler", "trees", "step", *METRICS]
HEADER = "# SPDX-FileCopyrightText: 2026 The libspt contributors\n# SPDX-License-Identifier: GPL-3.0-or-later\n"
BARS = "▁▂▃▄▅▆▇█"


@dataclass(frozen=True)
class Series:
    """Costs that can be compared: from one computer, for the same trees."""

    processor: str
    compiler: str
    trees: str
    step: str
    metric: str


@dataclass(frozen=True)
class Point:
    committed: str
    commit: str
    cost: int


def write_log(commit: str, committed: str, rows: list[dict[str, str]]) -> Path:
    LOG.mkdir(exist_ok=True)
    path = LOG / f"{committed[:10]}-{commit}.tsv"
    with path.open("w", newline="") as file:
        file.write(HEADER)
        writer = csv.DictWriter(file, COLUMNS, delimiter="\t", lineterminator="\n")
        writer.writeheader()
        writer.writerows({"commit": commit, "committed": committed, **row} for row in rows)
    return path


def read_log() -> dict[Series, list[Point]]:
    log: dict[Series, list[Point]] = defaultdict(list)
    for path in LOG.glob("*.tsv"):
        lines = [line for line in path.read_text().splitlines() if not line.startswith("#")]
        for row in csv.DictReader(lines, delimiter="\t"):
            for metric in METRICS:
                if row[metric]:
                    series = Series(row["processor"], row["compiler"], row["trees"], row["step"], metric)
                    log[series].append(Point(row["committed"], row["commit"], int(row[metric])))
    return {series: sorted(points, key=lambda point: point.committed) for series, points in log.items()}


def change(before: int, after: int) -> float:
    if before == 0:
        return 0 if after == 0 else float("inf")
    return (after - before) / before


def find_odd(log: dict[Series, list[Point]]) -> list[str]:
    jumps: list[tuple[str, str]] = []
    creeps: list[str] = []
    newest: dict[tuple[str, str, str], Point] = {}
    for series, points in log.items():
        setup = series.processor, series.compiler, series.trees
        newest[setup] = max(newest.get(setup, points[-1]), points[-1], key=lambda point: point.committed)
    for series, points in log.items():
        name = f"{series.trees} trees, {series.step}, {series.metric}"
        tolerance = TOLERANCE[series.metric]
        for before, after in itertools.pairwise(points):
            share = change(before.cost, after.cost)
            if abs(share) > tolerance:
                kind = "WORSE " if share > 0 else "better"
                jumps.append((after.committed, f"{kind} {after.commit} {share:+.1%}: {name}"))
        best = min(points, key=lambda point: point.cost)
        share = change(best.cost, points[-1].cost)
        # A step that the benchmark no longer has stops at an older commit
        if points[-1].commit == newest[series.processor, series.compiler, series.trees].commit and share > tolerance:
            creeps.append(f"{share:+.1%} since {best.commit}: {name}")
    lines = ["Jumps from one logged commit to the next", *(f"  {text}" for _, text in sorted(jumps))]
    return [
        *lines,
        "",
        "The newest commit against the best one so far",
        *(f"  {text}" for text in creeps or ["as good"]),
    ]


def draw(costs: list[int]) -> str:
    low, high = min(costs), max(costs)
    # A flat line for changes that are only noise
    span = max(high - low, high * 0.05, 1)
    return "".join(BARS[round((cost - low) / span * (len(BARS) - 1))] for cost in costs)


def describe(log: dict[Series, list[Point]], metric: str) -> list[str]:
    lines = [f"{metric}, from the first logged commit to the newest"]
    groups: dict[tuple[str, str], list[tuple[Series, list[Point]]]] = defaultdict(list)
    for series, points in log.items():
        if series.metric == metric:
            groups[series.processor, series.compiler].append((series, points))
    for (processor, compiler), entries in groups.items():
        lines += ["", f"{processor}, {compiler}"]
        for series, points in sorted(entries, key=lambda entry: entry[0].trees):
            costs = [point.cost for point in points]
            total = change(costs[0], costs[-1])
            lines.append(
                f"  {series.trees:>7} {series.step:<22} {draw(costs)}  {costs[0]:,} -> {costs[-1]:,} ({total:+.1%})"
            )
    return lines


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--metric", choices=METRICS, default="nanoseconds")
    log = read_log()
    print("\n".join([*describe(log, parser.parse_args().metric), "", *find_odd(log)]))


if __name__ == "__main__":
    main()
