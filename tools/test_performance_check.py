# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import subprocess
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent
sys.path[:0] = [str(TOOLS), str(TOOLS.parent / "examples" / "benchmark")]

from compare import describe  # noqa: E402
from performance_check import check_description  # noqa: E402

READ = ("made-up", "read")
SAME = describe({READ: {"allocations": 1222}}, {READ: {"allocations": 1222}}, [])
WORSE = describe({READ: {"allocations": 1222}}, {READ: {"allocations": 1300}}, [(READ, "allocations")])


def fold(table: str) -> str:
    return f"<details><summary>Trunk and this one</summary>\n\n{table}\n\n</details>\n"


def performance(text: str) -> str:
    return f"## Role\n\nresearch\n\n## Performance\n\n{text}\n\n## Sessions\n\nOne session.\n"


@pytest.mark.parametrize(
    "description",
    [
        performance(SAME),
        performance(fold(SAME)),
        performance(fold(SAME)).replace("\n", "\r\n"),
        performance(f"```\n# printed by compare.py\n{SAME}\n```"),
        performance(f"### This computer\n\n{SAME}"),
        performance(f"{fold(WORSE)}\nReading keeps the names now, for the viewer."),
        performance(f"One more allocation, for the names.\n\n{WORSE}"),
    ],
)
def test_accepts(description: str) -> None:
    assert check_description(description) == []


@pytest.mark.parametrize(
    ("description", "message"),
    [
        ("", "no `## Performance` section"),
        (f"## What changes\n\n{SAME}\n", "no `## Performance` section"),
        (f"<!--\n{performance(SAME)}\n-->", "no `## Performance` section"),
        (performance("Nothing changes."), "doesn't have the comparison's table"),
        (performance(f"<!-- {SAME} -->"), "doesn't have the comparison's table"),
        (performance(f"<!-- never closed\n{SAME}"), "doesn't have the comparison's table"),
        (performance("\n".join(SAME.splitlines()[:2])), "doesn't have the comparison's table"),
        (performance("") + f"\n## Notes\n\n{SAME}", "doesn't have the comparison's table"),
        (performance(SAME.replace("made-up", "149")), "doesn't have the comparison's table"),
        (performance(fold(WORSE)), "doesn't explain them"),
        (performance(fold(WORSE)).replace("\n", "\r\n"), "doesn't explain them"),
        (performance(f"```\n{WORSE}\n\n1 costs went up\n```"), "doesn't explain them"),
        (performance(f"<!-- If anything got worse: what -->\n{WORSE}"), "doesn't explain them"),
    ],
)
def test_rejects(description: str, message: str) -> None:
    [problem] = check_description(description)
    assert message in problem


def git(repo: Path, *arguments: str) -> None:
    subprocess.run(["git", *arguments], cwd=repo, check=True, capture_output=True)


@pytest.fixture
def repo(tmp_path: Path) -> Path:
    git(tmp_path, "init", "-q", "-b", "trunk")
    git(tmp_path, "config", "user.name", "Test")
    git(tmp_path, "config", "user.email", "test@example.invalid")
    commit(tmp_path, "docs/library/performance/old.tsv", "implementation")
    git(tmp_path, "tag", "base")
    return tmp_path


def commit(repo: Path, name: str, role: str) -> None:
    path = repo / name
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a") as file:
        file.write("line\n")
    git(repo, "add", ".")
    git(repo, "commit", "-q", "-m", f"change\n\nRole: {role}")


def check(repo: Path, description: str = performance(SAME)) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, TOOLS / "performance_check.py", "base"],
        cwd=repo,
        input=description,
        capture_output=True,
        text=True,
        check=False,
    )


@pytest.mark.parametrize(
    ("commits", "passes"),
    [
        ([("src/a.cpp", "implementation"), ("docs/library/performance/new.tsv", "implementation")], True),
        ([("provenance/a.tsv", "implementation")], True),
        ([("docs/spec/a.md", "research")], True),
        ([("tools/a.py", "maintenance")], True),
        ([("src/a.cpp", "implementation")], False),
        ([("src/a.cpp", "implementation"), ("provenance/a.tsv", "implementation")], False),
        ([("src/a.cpp", "implementation"), ("docs/library/performance/old.tsv", "implementation")], False),
    ],
)
def test_implementation_adds_a_log_file(repo: Path, commits: list[tuple[str, str]], passes: bool) -> None:
    for name, role in commits:
        commit(repo, name, role)
    result = check(repo)
    assert (result.returncode == 0) == passes, result.stdout + result.stderr
    assert ("no new file in docs/library/performance/" in result.stdout) != passes


def test_ignores_what_trunk_changed_since(repo: Path) -> None:
    git(repo, "checkout", "-q", "-b", "work")
    commit(repo, "tools/a.py", "maintenance")
    git(repo, "checkout", "-q", "trunk")
    commit(repo, "src/a.cpp", "implementation")
    git(repo, "tag", "-f", "base")
    git(repo, "checkout", "-q", "work")
    git(repo, "merge", "-q", "--no-edit", "trunk")
    assert check(repo).returncode == 0


def test_reports_everything_at_once(repo: Path) -> None:
    commit(repo, "src/a.cpp", "implementation")
    result = check(repo, "")
    assert result.returncode == 1
    assert result.stdout.count("FAIL") == 2
