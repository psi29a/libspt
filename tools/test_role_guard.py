# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import os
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


LINES = "".join(f"line {number}\n" for number in range(9))


@pytest.fixture
def merging(repo: Path):
    """Start merging a topic branch into trunk, and commit it with whatever the test did meanwhile."""

    def start(before: dict[str, str], topic: dict[str, str], trunk: dict[str, str]) -> None:
        commit(repo, before, None)
        run(repo, "git", "tag", "-f", "base")
        run(repo, "git", "switch", "-q", "-c", "topic")
        commit(repo, topic, "implementation")
        run(repo, "git", "switch", "-q", "trunk")
        commit(repo, trunk, "implementation")
        subprocess.run(
            ["git", "merge", "-q", "--no-ff", "--no-commit", "topic"], check=False, cwd=repo, capture_output=True
        )

    return start


def finish_merge(repo: Path, role: str | None = None) -> subprocess.CompletedProcess[str]:
    run(repo, "git", "add", "-A")
    run(repo, "git", "commit", "-q", "-m", "Merge topic" + (f"\n\nRole: {role}" if role else ""))
    return guard(repo)


def assert_checked(repo: Path, path: str) -> None:
    """The merge needs a role, and one that may touch the path."""
    result = finish_merge(repo)
    assert result.returncode == 1
    assert "Merge topic: needs exactly one `Role:` trailer" in result.stdout
    run(repo, "git", "commit", "-q", "--amend", "-m", "Merge topic\n\nRole: research")
    result = guard(repo)
    assert result.returncode == 1
    assert f"Merge topic: a research commit may not touch {path}" in result.stdout
    run(repo, "git", "commit", "-q", "--amend", "-m", "Merge topic\n\nRole: implementation")
    assert guard(repo).returncode == 0


def both_sides_of(path: str) -> tuple[dict[str, str], dict[str, str], dict[str, str]]:
    return {path: LINES}, {path: LINES + "topic\n"}, {path: "trunk\n" + LINES}


def test_file_changed_on_both_sides_and_merged_by_git_needs_no_role(repo, merging):
    merging(*both_sides_of("src/a.cpp"))
    assert finish_merge(repo).returncode == 0
    assert run(repo, "git", "diff-tree", "--cc", "--name-only", "--no-commit-id", "HEAD") == "src/a.cpp\n"


def test_edit_in_a_file_git_merged_is_checked(repo, merging):
    merging(*both_sides_of("src/a.cpp"))
    (repo / "src/a.cpp").write_text("trunk\n" + LINES + "topic\nslipped in\n")
    assert_checked(repo, "src/a.cpp")


@pytest.mark.parametrize("resolution", ["ours\n", "theirs\n", "both\n"])
def test_resolved_conflict_is_checked(repo, merging, resolution):
    merging({"src/a.cpp": "base\n"}, {"src/a.cpp": "theirs\n"}, {"src/a.cpp": "ours\n"})
    (repo / "src/a.cpp").write_text(resolution)
    assert_checked(repo, "src/a.cpp")


@pytest.mark.parametrize("resolution", ["\0ours", "\0theirs"])
def test_resolved_binary_conflict_is_checked(repo, merging, resolution):
    merging({"src/a.bin": "\0base"}, {"src/a.bin": "\0theirs"}, {"src/a.bin": "\0ours"})
    (repo / "src/a.bin").write_text(resolution)
    assert_checked(repo, "src/a.bin")


def test_binary_file_edited_in_the_merge_is_checked(repo, merging):
    merging({"src/a.bin": "\0base"}, {"src/a.bin": "\0theirs"}, {"src/b.cpp": "\n"})
    (repo / "src/a.bin").write_text("\0slipped in")
    assert_checked(repo, "src/a.bin")


def test_file_added_only_in_the_merge_is_checked(repo, merging):
    merging(*both_sides_of("src/a.cpp"))
    (repo / "src/new.cpp").write_text("slipped in\n")
    assert_checked(repo, "src/new.cpp")


def test_file_deleted_only_in_the_merge_is_checked(repo, merging):
    merging({"src/a.cpp": LINES, "src/gone.cpp": "x\n"}, {"src/a.cpp": "topic\n"}, {"src/b.cpp": "\n"})
    (repo / "src/gone.cpp").unlink()
    assert_checked(repo, "src/gone.cpp")


def test_one_side_dropped_in_the_merge_is_checked(repo, merging):
    merging({"src/a.cpp": LINES}, {"src/a.cpp": LINES + "topic\n"}, {"src/b.cpp": "\n"})
    (repo / "src/a.cpp").write_text(LINES)
    assert_checked(repo, "src/a.cpp")


@pytest.fixture
def merging_a_rename(repo):
    commit(repo, {"src/old.cpp": LINES}, None)
    run(repo, "git", "tag", "-f", "base")
    run(repo, "git", "switch", "-q", "-c", "topic")
    run(repo, "git", "mv", "src/old.cpp", "src/new.cpp")
    commit(repo, {}, "implementation")
    run(repo, "git", "switch", "-q", "trunk")
    commit(repo, {"src/old.cpp": LINES + "trunk\n"}, "implementation")
    run(repo, "git", "merge", "-q", "--no-ff", "--no-commit", "topic")


@pytest.mark.usefixtures("merging_a_rename")
def test_file_renamed_on_one_side_and_changed_on_the_other_needs_no_role(repo):
    assert finish_merge(repo).returncode == 0
    assert (repo / "src/new.cpp").read_text() == LINES + "trunk\n"


@pytest.mark.usefixtures("merging_a_rename")
def test_file_renamed_in_the_merge_is_checked(repo):
    run(repo, "git", "mv", "src/new.cpp", "src/newer.cpp")
    assert_checked(repo, "src/newer.cpp")


UNUSUAL_NAMES = ["é", "a b", 'a"b', "a\tb", "a\nb", "a\rb", "a\\b", "[a]", os.fsdecode(b"\xff")]


@pytest.mark.parametrize("name", UNUSUAL_NAMES, ids=ascii)
def test_unusual_names_are_checked(repo, name):
    commit(repo, {f"src/{name}.cpp": "\n", f"docs/spec/{name}.md": "\n"}, "maintenance")
    result = guard(repo)
    assert result.returncode == 1
    assert result.stdout.count("maintenance commit may not touch") == 2


@pytest.mark.parametrize("name", UNUSUAL_NAMES, ids=ascii)
def test_unusual_names_belong_to_their_side(repo, name):
    commit(repo, {f"docs/spec/{name}.md": "facts\n"}, "research")
    assert guard(repo).returncode == 0
    commit(repo, {f"docs/spec/{name}.md": "see FUN_00a1b2c3\n"}, "research")
    result = guard(repo)
    assert result.returncode == 1
    assert "adds an address" in result.stdout


@pytest.mark.parametrize("name", UNUSUAL_NAMES, ids=ascii)
def test_unusual_names_that_must_stay_local_are_rejected(repo, name):
    commit(repo, {f"re/samples/{name}.spt": "x"}, "research")
    assert "must stay local" in guard(repo).stdout


@pytest.mark.parametrize("name", UNUSUAL_NAMES, ids=ascii)
def test_unusual_names_are_checked_in_merges(repo, merging, name):
    merging({f"src/{name}.cpp": "base\n"}, {f"src/{name}.cpp": "theirs\n"}, {f"src/{name}.cpp": "ours\n"})
    (repo / f"src/{name}.cpp").write_text("both\n")
    (repo / f"docs/spec/{name}.md").parent.mkdir(parents=True)
    (repo / f"docs/spec/{name}.md").write_text("slipped in\n")
    assert finish_merge(repo, "maintenance").stdout.count("maintenance commit may not touch") == 2


def test_a_name_cannot_write_a_line_of_the_report(repo):
    commit(repo, {"src/a\n::notice::fine": "\n"}, "maintenance")
    result = guard(repo)
    assert result.returncode == 1
    assert "\n::notice::" not in result.stdout


def test_merge_of_more_than_two_branches_fails(repo):
    for branch in ("one", "two"):
        run(repo, "git", "switch", "-q", "-c", branch, "base")
        commit(repo, {f"src/{branch}.cpp": "\n"}, "implementation")
    run(repo, "git", "switch", "-q", "trunk")
    commit(repo, {"src/trunk.cpp": "\n"}, "implementation")
    run(repo, "git", "merge", "-q", "-m", "Merge topic", "one", "two")
    result = guard(repo)
    assert result.returncode == 1
    assert "Merge topic: can't check this merge" in result.stdout


def shallow_clone(repo: Path, folder: Path, depth: int) -> Path:
    run(folder, "git", "clone", "-q", "--depth", str(depth), repo.as_uri(), ".")
    run(folder, "git", "fetch", "-q", "--depth", "1", "origin", "tag", "base")
    return folder


def assert_needs_full_history(repo: Path) -> None:
    result = guard(repo)
    assert result.returncode == 1
    assert "needs the full history" in result.stdout


@pytest.mark.parametrize("depth", [1, 2])
def test_merge_in_a_shallow_clone_fails(repo, merging, tmp_path_factory, depth):
    run(repo, "git", "rm", "-q", "README.md")
    merging(*both_sides_of("src/a.cpp"))
    assert finish_merge(repo, "implementation").returncode == 0
    assert_needs_full_history(shallow_clone(repo, tmp_path_factory.mktemp("shallow"), depth))


def test_commits_hidden_by_a_shallow_clone_fail(repo, tmp_path_factory):
    run(repo, "git", "rm", "-q", "README.md")
    commit(repo, {"src/a.cpp": "\n"}, "research")
    commit(repo, {"src/b.cpp": "\n"}, "implementation")
    assert guard(repo).returncode == 1
    assert_needs_full_history(shallow_clone(repo, tmp_path_factory.mktemp("shallow"), 1))


def test_merge_with_a_missing_parent_fails(repo, merging):
    merging(*both_sides_of("src/a.cpp"))
    assert finish_merge(repo).returncode == 0
    parent = run(repo, "git", "rev-parse", "HEAD^2").strip()
    (repo / ".git/objects" / parent[:2] / parent[2:]).unlink()
    assert guard(repo).returncode != 0


def test_merge_of_unrelated_histories_fails(repo):
    run(repo, "git", "switch", "-q", "--orphan", "topic")
    commit(repo, {"src/a.cpp": "\n"}, "implementation")
    run(repo, "git", "switch", "-q", "trunk")
    run(repo, "git", "merge", "-q", "--allow-unrelated-histories", "-m", "Merge topic", "topic")
    result = guard(repo)
    assert result.returncode == 1
    assert "can't check this merge" in result.stdout
