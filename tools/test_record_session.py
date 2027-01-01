# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import csv
import datetime
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent
SESSIONS = TOOLS.parent / "provenance" / "sessions"
COLUMNS = ["date", "role", "agent", "model", "person", "log-sha256", "commits"]


def git(repo: Path, *arguments: str) -> str:
    return subprocess.run(["git", *arguments], cwd=repo, check=True, capture_output=True, text=True).stdout.strip()


@pytest.fixture
def repo(tmp_path: Path) -> Path:
    (tmp_path / "tools").mkdir()
    (tmp_path / "provenance").mkdir()
    shutil.copy(TOOLS / "record_session.py", tmp_path / "tools")
    git(tmp_path, "init", "-q")
    git(tmp_path, "config", "user.name", "Test Person")
    git(tmp_path, "config", "user.email", "test@example.invalid")
    git(tmp_path, "commit", "-q", "--allow-empty", "-m", "first")
    git(tmp_path, "commit", "-q", "--allow-empty", "-m", "second")
    return tmp_path


def record(repo: Path, log_text: str, role: str = "implementation") -> subprocess.CompletedProcess[str]:
    log = repo / "session.log"
    log.write_text(log_text)
    arguments = [role, log, "HEAD~1", "HEAD", "--agent", "Some Agent", "--model", "Some Model"]
    return subprocess.run(
        [sys.executable, repo / "tools" / "record_session.py", *arguments],
        cwd=repo,
        capture_output=True,
        text=True,
        check=False,
    )


def read(path: Path) -> list[list[str]]:
    with path.open(encoding="utf-8", newline="") as file:
        return list(csv.reader(file, delimiter="\t"))


def test_writes_one_file_per_session(repo: Path) -> None:
    for log_text in ("one", "two"):
        result = record(repo, log_text)
        assert result.returncode == 0, result.stderr
    assert len(list((repo / "provenance" / "sessions").iterdir())) == 2

    log_hash = hashlib.sha256(b"one").hexdigest()
    today = datetime.date.today().isoformat()
    commits = ",".join(git(repo, "rev-parse", "--short=12", commit) for commit in ("HEAD~1", "HEAD"))
    path = repo / "provenance" / "sessions" / f"{today}-implementation-{log_hash[:12]}.tsv"
    row = [today, "implementation", "Some Agent", "Some Model", "Test Person", log_hash, commits]
    assert read(path) == [COLUMNS, row]


@pytest.mark.parametrize("role", ["research", "implementation", "maintenance"])
def test_records_every_role(repo: Path, role: str) -> None:
    result = record(repo, "one", role)
    assert result.returncode == 0, result.stderr
    [path] = (repo / "provenance" / "sessions").iterdir()
    assert read(path)[1][1] == role


def test_never_overwrites(repo: Path) -> None:
    record(repo, "one")
    [path] = (repo / "provenance" / "sessions").iterdir()
    path.write_text("kept")
    result = record(repo, "one")
    assert result.returncode != 0
    assert "already recorded" in result.stderr
    assert path.read_text() == "kept"


def test_recorded_sessions_match_their_names() -> None:
    for path in SESSIONS.iterdir():
        header, row = read(path)
        assert header == COLUMNS
        assert len(row) == len(COLUMNS)
        session = dict(zip(header, row, strict=True))
        assert path.name == f"{session['date']}-{session['role']}-{session['log-sha256'][:12]}.tsv"
