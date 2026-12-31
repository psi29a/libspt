#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Check that a pull request shows its performance (AGENTS.md, "Performance").

Usage: uv run tools/performance_check.py [BASE [HEAD]] < DESCRIPTION   (default: origin/trunk HEAD)

For a pull request that is already open:
  gh pr view NUMBER --json body --jq .body | uv run tools/performance_check.py

It fails when
  - the description's Performance section doesn't have the table of examples/benchmark/compare.py;
  - a row of the table is marked worse, and the section has no text that explains it;
  - an implementation commit in BASE..HEAD changes more than provenance/, and no log file is added.
"""

from __future__ import annotations

import re
import sys

from role_guard import changed_paths, git

HEADER = ["Trees", "Step", "Measure", "Before", "After", "Change"]
LOG = "docs/library/performance/"
COMPARE = "uv run examples/benchmark/compare.py"

COMMENT = re.compile(r"<!--.*?(-->|\Z)", re.DOTALL)
SUMMARY = re.compile(r"<summary\b.*?</summary>", re.DOTALL | re.IGNORECASE)
TAG = re.compile(r"</?[a-z][^>]*>", re.IGNORECASE)
HEADING = re.compile(r" {0,3}(#{1,6})\s+(.*?)[\s#]*$")
FENCE = re.compile(r" {0,3}(```|~~~)")
NUMBER = re.compile(r"\d[\d,]*")
PRINTED_BY_COMPARE = re.compile(r"\d+ costs went up|logged in \S+")


def find_performance_section(description: str) -> list[str] | None:
    lines: list[str] | None = None
    section_level = 0
    fenced = False
    for line in COMMENT.sub("", description).splitlines():
        if FENCE.match(line):
            fenced = not fenced
            continue
        heading = None if fenced else HEADING.match(line)
        if heading:
            level = len(heading[1])
            if lines is not None and level <= section_level:
                break
            if lines is None and heading[2].lower() == "performance":
                lines, section_level = [], level
            continue
        if lines is not None:
            lines.append(line)
    return lines


def split_tables_from_text(section: list[str]) -> tuple[list[list[str]], list[str]]:
    """Return the rows of the comparison's tables, and all other lines."""
    rows: list[list[str]] = []
    text: list[str] = []
    in_table = False
    for line in section:
        is_row = line.strip().startswith("|")
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        in_table = is_row and (in_table or cells == HEADER)
        if in_table:
            rows.append(cells)
        else:
            text.append(line)
    return rows, text


def is_measurement(row: list[str]) -> bool:
    return len(row) == len(HEADER) and all(NUMBER.fullmatch(cell) for cell in row[3:5])


def has_explanation(text: list[str]) -> bool:
    prose = TAG.sub("", SUMMARY.sub("", "\n".join(text)))
    return any(re.search(r"\w", line) and not PRINTED_BY_COMPARE.fullmatch(line.strip()) for line in prose.splitlines())


def check_description(description: str) -> list[str]:
    section = find_performance_section(description)
    if section is None:
        return [f"the description has no `## Performance` section. Add it, with the table that `{COMPARE}` prints"]
    rows, text = split_tables_from_text(section)
    if not any(row[0] == "made-up" and is_measurement(row) for row in rows):
        return [
            f"the Performance section doesn't have the comparison's table. Run `{COMPARE}` "
            f"and paste all of its table, from the line `| {' | '.join(HEADER)} |` on"
        ]
    if any("**worse**" in row[-1] for row in rows) and not has_explanation(text):
        return [
            "the table has rows marked worse, and the Performance section doesn't explain them. "
            "Make the change cheaper, or write under the heading what got worse, by how much and what for"
        ]
    return []


def is_implementation(commit: str) -> bool:
    roles = git("log", "-1", "--format=%(trailers:key=Role,valueonly)", commit).split()
    return "implementation" in [role.lower() for role in roles]


def check_log(base: str, head: str) -> list[str]:
    to_log = [
        commit
        for commit in git("rev-list", "--reverse", f"{base}..{head}").split()
        if is_implementation(commit)
        and any(not path.startswith("provenance/") for _, path in changed_paths(commit) or [])
    ]
    added = git("diff", "--no-renames", "--diff-filter=A", "--name-only", f"{base}...{head}", "--", f"{LOG}*.tsv")
    if not to_log or added:
        return []
    return [
        f"implementation commit {to_log[0][:12]} is in this pull request, but no new file in {LOG}. "
        f"Commit the change, run `{COMPARE} --log` and commit the file it writes"
    ]


def main() -> int:
    base = sys.argv[1] if len(sys.argv) > 1 else "origin/trunk"
    head = sys.argv[2] if len(sys.argv) > 2 else "HEAD"
    problems = check_description(sys.stdin.read()) + check_log(base, head)
    for problem in problems:
        print(f"FAIL {problem}")
    if problems:
        print('The rule is in AGENTS.md, "Performance". Editing the description runs this check again.')
        return 1
    print("The pull request shows its performance")
    return 0


if __name__ == "__main__":
    sys.exit(main())
