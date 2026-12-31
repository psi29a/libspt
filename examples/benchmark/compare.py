#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Compare the library's speed and heap use with an older commit's (docs/library/performance.md).

Usage: uv run examples/benchmark/compare.py [BASE] [HEAD] [--oblivion FOLDER]... [--fallout3 FOLDER]... [--log]

BASE is origin/trunk unless given, and HEAD the files as they are now. Both are built
in release mode and run in turns on this computer. Fails when HEAD costs more.
"""

from __future__ import annotations

import argparse
import csv
import io
import os
import platform
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

from trend import LOG, METRICS, TOLERANCE, find_odd, read_log, write_log

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RUNS_PER_BATCH = 5
MOST_BATCHES = 4

Step = tuple[str, str]  # which trees, and what is done with them
Costs = dict[Step, dict[str, int]]


def git(*arguments: str) -> str:
    return subprocess.run(
        ["git", "-C", ROOT, *arguments], check=True, capture_output=True, text=True, env={**os.environ, "TZ": "UTC"}
    ).stdout.strip()


def unpack(revision: str, folder: Path) -> Path:
    archive = subprocess.run(["git", "-C", ROOT, "archive", revision], check=True, capture_output=True).stdout
    with tarfile.open(fileobj=io.BytesIO(archive)) as files:
        files.extractall(folder, filter="data")
    return folder


def build(source: Path, folder: Path) -> Path:
    for command in (
        ["cmake", "-S", HERE, "-B", folder, "-DCMAKE_BUILD_TYPE=Release", f"-DLIBSPT_SOURCE={source}"],
        ["cmake", "--build", folder, "--target", "sptbenchmark", "--parallel", str(os.cpu_count() or 1)],
    ):
        result = subprocess.run(command, capture_output=True, text=True, check=False)
        if result.returncode != 0:
            sys.exit(f"can't build {source}:\n{result.stdout[-3000:]}{result.stderr[-3000:]}")
    return folder / "sptbenchmark"


def keep_best(best: Costs, program: Path, trees: list[str]) -> None:
    result = subprocess.run([program, *trees], capture_output=True, text=True, check=False)
    if result.returncode != 0:
        sys.exit(result.stderr)
    for row in csv.DictReader(io.StringIO(result.stdout), delimiter="\t"):
        costs = best.setdefault((row["trees"], row["step"]), {})
        for metric in METRICS:
            if row[metric]:
                costs[metric] = min(int(row[metric]), costs.get(metric, sys.maxsize))


def find_worse(base: Costs, head: Costs) -> list[tuple[Step, str]]:
    return [
        (step, metric)
        for step, costs in base.items()
        for metric, cost in costs.items()
        if head[step].get(metric, 0) > cost * (1 + TOLERANCE[metric])
    ]


def describe(base: Costs, head: Costs, worse: list[tuple[Step, str]]) -> str:
    lines = ["| Trees | Step | Measure | Before | After | Change |", "| -- | -- | -- | --: | --: | --: |"]
    for step, costs in base.items():
        for metric, before in costs.items():
            after = head[step].get(metric)
            if after is None or (before == 0 and after == 0):
                continue
            change = f"{(after - before) / before:+.1%}" if before else "new"
            mark = " **worse**" if (step, metric) in worse else ""
            lines.append(f"| {step[0]} | {step[1]} | {metric} | {before:,} | {after:,} | {change}{mark} |")
    return "\n".join(lines)


def get_processor() -> str:
    cpu_info = Path("/proc/cpuinfo")
    if cpu_info.exists():
        for line in cpu_info.read_text().splitlines():
            if line.startswith("model name"):
                return line.partition(":")[2].strip()
    return platform.processor() or platform.machine()


def get_compiler(folder: Path) -> str:
    [settings] = folder.glob("CMakeFiles/*/CMakeCXXCompiler.cmake")
    values = dict(
        line.removeprefix("set(").removesuffix(")").split(" ", 1)
        for line in settings.read_text().splitlines()
        if line.startswith(("set(CMAKE_CXX_COMPILER_ID ", "set(CMAKE_CXX_COMPILER_VERSION "))
    )
    return " ".join(value.strip('"') for value in values.values())


def log(revision: str, folder: Path, costs: Costs) -> Path:
    computer = {"processor": get_processor(), "compiler": get_compiler(folder)}
    rows = [{**computer, "trees": trees, "step": step, **cost} for (trees, step), cost in costs.items()]
    committed = git("show", "--no-patch", "--format=%cd", "--date=format-local:%Y-%m-%dT%H:%M:%SZ", revision)
    return write_log(git("rev-parse", "--short=12", revision), committed, rows)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base", nargs="?", default="origin/trunk")
    parser.add_argument("head", nargs="?")
    parser.add_argument("--oblivion", action="append", default=[], metavar="FOLDER")
    parser.add_argument("--fallout3", action="append", default=[], metavar="FOLDER")
    parser.add_argument("--log", action="store_true", help=f"add HEAD to {LOG.relative_to(ROOT)}")
    arguments = parser.parse_args()
    if arguments.log and arguments.head is None and git("status", "--porcelain", "--", "src", "include"):
        sys.exit("commit the library's changes first: the log names a commit")
    game_trees = [
        word
        for option, folders in (("--oblivion", arguments.oblivion), ("--fallout3", arguments.fallout3))
        for folder in folders
        for word in (option, str(Path(folder).resolve()))
    ]

    base: Costs = {}
    head: Costs = {}
    with tempfile.TemporaryDirectory(prefix="spt-compare-", dir=os.environ.get("TMPDIR", "/var/tmp")) as name:
        folder = Path(name)
        base_program = build(unpack(arguments.base, folder / "base"), folder / "build-base")
        head_source = unpack(arguments.head, folder / "head") if arguments.head else ROOT
        head_program = build(head_source, folder / "build-head")
        # The best of more runs only gets closer to the true cost, so more of them settle a doubt
        for _ in range(MOST_BATCHES):
            for _ in range(RUNS_PER_BATCH):
                for trees in [[], game_trees] if game_trees else [[]]:
                    keep_best(base, base_program, trees)
                    keep_best(head, head_program, trees)
            worse = find_worse(base, head)
            if not any(TOLERANCE[metric] for _, metric in worse):
                break
        print(describe(base, head, worse))
        if arguments.log:
            path = log(arguments.head or "HEAD", folder / "build-head", head)
            print(f"\nlogged in {path.relative_to(ROOT)}\n", *find_odd(read_log()), sep="\n")
    if worse:
        sys.exit(f"\n{len(worse)} costs went up")


if __name__ == "__main__":
    main()
