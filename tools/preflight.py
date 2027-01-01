#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Find problems before a push, the cheapest first (AGENTS.md, "Build and checks").

Usage: uv run tools/preflight.py [--quick]

Stops at the first stage that fails:
  1. the formatters and linters, the role guard, the commit messages and the tools' tests;
  2. clang-tidy on the C++ files changed since origin/trunk. For a changed header, on one source that includes it;
  3. the dev and gcc presets, built and tested. --quick leaves this out.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import time
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

from role_guard import git

ROOT = Path(__file__).resolve().parents[1]
BASE = "origin/trunk"
DEV_BUILD = Path("build/dev")
ATTRIBUTION = re.compile(
    r"^\s*co-authored-by:|^\s*(claude-session|assisted-by|generated-by):|\N{ROBOT FACE}"
    r"|generated (with|by) .*(claude|codex|copilot|cursor|gemini|chatgpt|\bAI\b)",
    re.IGNORECASE,
)
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
NINJA_PROGRESS = re.compile(r"^\[\d+/\d+\] .*\n", re.MULTILINE)

Check = Callable[[], str | None]  # What is wrong, or None


def commands(*to_run: list[str]) -> Check:
    def check() -> str | None:
        for command in to_run:
            try:
                result = subprocess.run(
                    command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False
                )
            except FileNotFoundError as error:
                return str(error)
            if result.returncode != 0:
                return f"{' '.join(command)}\n{NINJA_PROGRESS.sub('', result.stdout)}"
        return None

    return check


def run_stage(checks: dict[str, Check]) -> bool:
    def run(check: Check) -> tuple[str | None, float]:
        start = time.monotonic()
        return check(), time.monotonic() - start

    passed = True
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        names = {pool.submit(run, check): name for name, check in checks.items()}
        for done in as_completed(names):
            problem, seconds = done.result()
            print(f"{'ok  ' if problem is None else 'FAIL'} {names[done]} ({seconds:.1f} s)", flush=True)
            if problem is not None:
                print(problem.rstrip(), flush=True)
                passed = False
    return passed


def find_attribution() -> str | None:
    problems = [
        f"{commit[:10]} has an attribution line, take it out: {line.strip()}"
        for commit in git("rev-list", "--reverse", f"{BASE}..HEAD").split()
        for line in git("log", "-1", "--format=%B", commit).splitlines()
        if ATTRIBUTION.search(line)
    ]
    return "\n".join(problems) or None


def list_cpp_files(*git_arguments: str) -> set[str]:
    return {file for file in git(*git_arguments, "--", "*.cpp", "*.hpp").splitlines() if Path(file).exists()}


def find_changed_cpp_files() -> set[str]:
    fork = git("merge-base", BASE, "HEAD").strip()
    return list_cpp_files("diff", "--name-only", "--diff-filter=d", fork) | list_cpp_files(
        "ls-files", "--others", "--exclude-standard"
    )


def read_includes(files: set[str], include_folders: set[str]) -> dict[str, set[str]]:
    """Return which of the files each of them includes."""
    includes: dict[str, set[str]] = {}
    for file in files:
        includes[file] = set()
        for name in INCLUDE.findall(Path(file).read_text(encoding="utf-8")):
            beside = os.path.normpath(Path(file).parent / name)
            includes[file] |= {beside} & files or {os.path.join(folder, name) for folder in include_folders} & files
    return includes


def find_source_including(header: str, includes: dict[str, set[str]], built: set[str]) -> str | None:
    seen = {header}
    level = [header]
    while level:
        level = sorted(file for file in includes if file not in seen and not includes[file].isdisjoint(level))
        seen.update(level)
        sources = [file for file in level if file in built]
        if sources:
            return min(sources, key=lambda source: Path(source).stem != Path(header).stem)
    return None


def find_include_folders(compile_command: str) -> set[str]:
    return {
        os.path.relpath(argument.removeprefix("-I"))
        for argument in shlex.split(compile_command)
        if argument.startswith("-I")
    }


def prepare_clang_tidy(changed: set[str]) -> dict[str, Check]:
    compiled = json.loads((DEV_BUILD / "compile_commands.json").read_text(encoding="utf-8"))
    built = {os.path.relpath(entry["file"]) for entry in compiled}
    include_folders = {folder for entry in compiled for folder in find_include_folders(entry["command"])}
    includes = read_includes(list_cpp_files("ls-files", "--cached", "--others", "--exclude-standard"), include_folders)
    sources = set()
    for file in sorted(changed):
        source = file if file in built else find_source_including(file, includes, built)
        if source is None:
            print(f"note: the dev preset doesn't build {file}, so clang-tidy doesn't check it")
        else:
            sources.add(source)
    cache = (DEV_BUILD / "CMakeCache.txt").read_text(encoding="utf-8")
    [clang_tidy] = re.findall(r"^LIBSPT_CLANG_TIDY_COMMAND:INTERNAL=(.+)$", cache, re.MULTILINE)
    return {
        f"clang-tidy {source}": commands([*clang_tidy.split(";"), "--quiet", "-p", str(DEV_BUILD), source])
        for source in sorted(sources)
    }


def check_changed_cpp_files() -> bool:
    changed = find_changed_cpp_files()
    if not changed:
        return True
    return run_stage({"configure the dev preset": commands(["cmake", "--preset", "dev"])}) and run_stage(
        prepare_clang_tidy(changed)
    )


def build_and_test(preset: str) -> Check:
    return commands(
        ["cmake", "--preset", preset], ["cmake", "--build", "--preset", preset], ["ctest", "--preset", preset]
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--quick", action="store_true", help="don't build and test the presets")
    arguments = parser.parse_args()
    os.chdir(ROOT)
    if git("status", "--porcelain"):
        print("warning: there are uncommitted changes, and the role guard only sees commits")

    passed = (
        run_stage(
            {
                "formatters and linters": commands(["uvx", "pre-commit", "run", "--all-files"]),
                "role guard": commands(["uv", "run", "tools/role_guard.py"]),
                "commit messages": find_attribution,
                "tests of the tools": commands(
                    ["uv", "run", "--no-project", "--with", "pytest", "pytest", "-q", "tools"]
                ),
            }
        )
        and check_changed_cpp_files()
        and (arguments.quick or run_stage({f"{preset} preset": build_and_test(preset) for preset in ("dev", "gcc")}))
    )
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
