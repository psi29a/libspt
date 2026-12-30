#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Check that every commit stays on its side of the clean room (CLEANROOM.md).

Usage: uv run tools/role_guard.py [BASE [HEAD]]   (default: origin/trunk HEAD)

Each commit in BASE..HEAD needs a `Role:` trailer: research, implementation or
maintenance. It fails when a commit
  - has no Role trailer, or an unknown one;
  - touches a path its role may not touch;
  - adds a file that must stay local (executables, .spt files, the Ghidra
    project, decompiled output, anything under re/work/);
  - adds an address to docs/spec/ (addresses stay in re/notes/).

A merge counts only for the files git didn't merge by itself: conflicts, and
edits made in the merge. A merge that can't be redone to find them fails, and so does a shallow clone.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
from collections.abc import Callable

LOCAL_ONLY = re.compile(r"(^|/)re/work/|\.(exe|dll|spt|gpr|rep|c)$|(^|/)[^/]*\.rep/", re.IGNORECASE)
ADDRESS = re.compile(r"\b(0x[0-9a-fA-F]{6,8}|(FUN|LAB|DAT)_[0-9a-fA-F]{8})\b")
SPEC_CONVENTIONS = {"docs/spec/README.md", "docs/spec/TEMPLATE.md"}
ORACLE_README = "tests/oracles/README.md"


def is_spec(path: str) -> bool:
    return path.startswith("docs/spec/") and path not in SPEC_CONVENTIONS


def is_oracle(path: str) -> bool:
    return path.startswith("tests/oracles/") and path != ORACLE_README


def is_library(path: str) -> bool:
    return path.startswith(("include/", "src/", "examples/", "docs/library/"))


def research_may(path: str) -> bool:
    return path.startswith(("re/", "provenance/")) or is_spec(path) or is_oracle(path)


def implementation_may(path: str) -> bool:
    if is_oracle(path):
        return False
    return is_library(path) or path.startswith(("tests/", "provenance/")) or path == "CMakeLists.txt"


def maintenance_may(path: str) -> bool:
    return not (is_library(path) or is_spec(path) or is_oracle(path))


RULES: dict[str, Callable[[str], bool]] = {
    "research": research_may,
    "implementation": implementation_may,
    "maintenance": maintenance_may,
}


def git(*args: str) -> str:
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout


def split_names(output: bytes) -> list[str]:
    """Split the output of git's -z, the only form in which it doesn't quote unusual names."""
    return [os.fsdecode(name) for name in output.split(b"\0") if name]


def git_names(*args: str) -> list[str]:
    return split_names(subprocess.run(["git", *args], check=True, capture_output=True).stdout)


def printable(path: str) -> str:
    return path if path.isprintable() else ascii(path)


class UncheckableMergeError(Exception):
    pass


def paths_merged_by_hand(merge: str, parents: list[str]) -> set[str]:
    """Redo the merge: what conflicts, or comes out different from the commit, is a person's work."""
    if len(parents) != 2:
        raise UncheckableMergeError("merges more than two branches")
    redone = subprocess.run(
        ["git", "merge-tree", "--write-tree", "--name-only", "--no-messages", "-z", *parents],
        check=False,
        capture_output=True,
    )
    if redone.returncode not in (0, 1):
        raise UncheckableMergeError(os.fsdecode(redone.stderr).strip())
    tree, *conflicts = split_names(redone.stdout)
    # A conflict settled by keeping what git left in the tree shows no difference, so both are needed
    edits = git_names("diff-tree", "-r", "--no-renames", "--name-only", "-z", tree, merge)
    return {*conflicts, *edits}


def changed_paths(commit: str) -> list[tuple[str, str]] | None:
    """Statuses and paths; for a merge, only what git didn't merge by itself (None when that's nothing)."""
    parents = git("rev-list", "--parents", "-n", "1", commit).split()[1:]
    if len(parents) < 2:
        fields = git_names("diff-tree", "--no-commit-id", "--root", "-r", "--no-renames", "--name-status", "-z", commit)
        return list(zip(fields[::2], fields[1::2], strict=True))
    return [("M", path) for path in sorted(paths_merged_by_hand(commit, parents))] or None


def check_commit(commit: str) -> list[str]:
    subject = git("log", "-1", "--format=%s", commit).strip()
    where = f"{commit[:10]} {subject}"
    try:
        changes = changed_paths(commit)
    except UncheckableMergeError as error:
        return [f"{where}: can't check this merge: {error}"]
    if changes is None:
        return []
    roles = [
        line.strip().lower()
        for line in git("log", "-1", "--format=%(trailers:key=Role,valueonly)", commit).splitlines()
        if line.strip()
    ]
    if len(roles) != 1 or roles[0] not in RULES:
        return [f"{where}: needs exactly one `Role:` trailer ({', '.join(RULES)}), has {roles or 'none'}"]
    role = roles[0]
    problems = []
    for status, path in changes:
        if status.startswith("D"):
            continue
        if LOCAL_ONLY.search(path):
            problems.append(f"{where}: {printable(path)} must stay local (LEGAL.md)")
        if not RULES[role](path):
            problems.append(f"{where}: a {role} commit may not touch {printable(path)} (CLEANROOM.md)")
    for path in (path for _, path in changes if is_spec(path)):
        diff = git("--literal-pathspecs", "show", "--format=", "--unified=0", commit, "--", path)
        for line in diff.splitlines():
            if line.startswith("+") and not line.startswith("+++") and ADDRESS.search(line):
                problems.append(
                    f"{where}: {printable(path)} adds an address; addresses stay in re/notes/: {line[1:].strip()}"
                )
    return problems


def main() -> int:
    base = sys.argv[1] if len(sys.argv) > 1 else "origin/trunk"
    head = sys.argv[2] if len(sys.argv) > 2 else "HEAD"
    # A shallow clone hides commits, and shows a merge at its edge as a commit without parents
    if git("rev-parse", "--is-shallow-repository").strip() != "false":
        print("FAIL needs the full history (git fetch --unshallow)")
        return 1
    commits = git("rev-list", "--reverse", f"{base}..{head}").split()
    problems = [problem for commit in commits for problem in check_commit(commit)]
    for problem in problems:
        print(f"FAIL {problem}")
    print(f"{len(commits)} commits checked, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
