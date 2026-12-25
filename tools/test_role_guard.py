# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import subprocess
import sys
from pathlib import Path

import pytest

GUARD = Path(__file__).with_name("role_guard.py")


def run(repo: Path, *args: str) -> str:
    return subprocess.run(args, cwd=repo, check=True, capture_output=True, text=True).stdout


@pytest.fixture
def repo(tmp_path: Path) -> Path:
    run(tmp_path, "git", "init", "-q", "-b", "trunk")
    run(tmp_path, "git", "config", "user.name", "Test")
    run(tmp_path, "git", "config", "user.email", "test@example.invalid")
    (tmp_path / "README.md").write_text("base\n")
    run(tmp_path, "git", "add", ".")
    run(tmp_path, "git", "commit", "-q", "-m", "base")
    run(tmp_path, "git", "tag", "base")
    return tmp_path


def commit(repo: Path, files: dict[str, str], role: str | None) -> None:
    for name, text in files.items():
        path = repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
    run(repo, "git", "add", ".")
    message = "change" + (f"\n\nRole: {role}" if role else "")
    run(repo, "git", "commit", "-q", "-m", message)


def guard(repo: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(GUARD), "base", "HEAD"], check=False, cwd=repo, capture_output=True, text=True
    )


def test_research_writes_spec_and_oracles(repo):
    commit(
        repo,
        {"docs/spec/curves.md": "a fact\n", "tests/oracles/curves.tsv": "1\t2\n", "re/notes/x.md": "0x00401000\n"},
        "research",
    )
    assert guard(repo).returncode == 0


def test_research_may_not_write_library(repo):
    commit(repo, {"src/curve.cpp": "int x;\n"}, "research")
    result = guard(repo)
    assert result.returncode == 1
    assert "research commit may not touch src/curve.cpp" in result.stdout


def test_implementation_may_not_write_spec_or_oracles(repo):
    commit(repo, {"docs/spec/curves.md": "x\n", "tests/oracles/curves.tsv": "1\n"}, "implementation")
    result = guard(repo)
    assert "may not touch docs/spec/curves.md" in result.stdout
    assert "may not touch tests/oracles/curves.tsv" in result.stdout


def test_implementation_writes_library_and_tests(repo):
    commit(repo, {"src/curve.cpp": "int x;\n", "tests/test_curve.cpp": "\n", "CMakeLists.txt": "\n"}, "implementation")
    assert guard(repo).returncode == 0


def test_implementation_writes_examples(repo):
    commit(repo, {"examples/viewer/main.cpp": "int x;\n", "examples/CMakeLists.txt": "\n"}, "implementation")
    assert guard(repo).returncode == 0


@pytest.mark.parametrize("role", ["research", "maintenance"])
def test_other_roles_may_not_write_examples(repo, role):
    commit(repo, {"examples/viewer/main.cpp": "int x;\n"}, role)
    result = guard(repo)
    assert result.returncode == 1
    assert f"{role} commit may not touch examples/viewer/main.cpp" in result.stdout


def test_maintenance_may_not_write_library_or_spec(repo):
    commit(repo, {"include/spt/curve.hpp": "\n", "docs/spec/curves.md": "\n"}, "maintenance")
    assert guard(repo).stdout.count("maintenance commit may not touch") == 2


def test_maintenance_writes_conventions(repo):
    commit(repo, {"docs/spec/README.md": "\n", "tests/oracles/README.md": "\n", ".github/x.yml": "\n"}, "maintenance")
    assert guard(repo).returncode == 0


def test_role_trailer_required(repo):
    commit(repo, {"README.md": "changed\n"}, None)
    assert "needs exactly one `Role:` trailer" in guard(repo).stdout


def test_local_only_files_rejected(repo):
    commit(repo, {"re/work/0040.c": "int f();\n", "re/samples/tree.spt": "x"}, "research")
    result = guard(repo)
    assert "re/work/0040.c must stay local" in result.stdout
    assert "re/samples/tree.spt must stay local" in result.stdout


def test_addresses_stay_out_of_spec(repo):
    commit(repo, {"docs/spec/curves.md": "see FUN_00a1b2c3\n"}, "research")
    assert "adds an address" in guard(repo).stdout


def merge(repo: Path, branch_files: dict[str, str], role: str, *, resolve: dict[str, str] | None = None) -> None:
    run(repo, "git", "switch", "-q", "-c", "topic")
    commit(repo, branch_files, role)
    run(repo, "git", "switch", "-q", "trunk")
    commit(repo, {"tools/other.py": "x\n"}, "maintenance")
    run(repo, "git", "merge", "-q", "--no-ff", "--no-commit", "topic")
    for name, text in (resolve or {}).items():
        (repo / name).parent.mkdir(parents=True, exist_ok=True)
        (repo / name).write_text(text)
        run(repo, "git", "add", name)
    run(repo, "git", "commit", "-q", "-m", "Merge topic")


def test_plain_merge_needs_no_role(repo):
    merge(repo, {"docs/spec/format.md": "facts\n"}, "research")
    assert guard(repo).returncode == 0


def test_merge_with_its_own_changes_is_checked(repo):
    merge(repo, {"docs/spec/format.md": "facts\n"}, "research", resolve={"src/reader.cpp": "code\n"})
    result = guard(repo)
    assert result.returncode == 1
    assert "Merge topic" in result.stdout
