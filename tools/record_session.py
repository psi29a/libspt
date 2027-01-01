#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Record a finished session in a file of its own in provenance/sessions/ (CLEANROOM.md, "Records").

Usage: uv run tools/record_session.py ROLE LOG COMMIT... [--agent NAME] [--model NAME]

ROLE is research, implementation or maintenance.
LOG is the session's exported log. Only its SHA-256 is recorded: a research
log holds decompiled output and stays with the person who ran the session.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import subprocess
import sys
from pathlib import Path

SESSIONS = Path(__file__).resolve().parents[1] / "provenance" / "sessions"
COLUMNS = ["date", "role", "agent", "model", "person", "log-sha256", "commits"]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("role", choices=["research", "implementation", "maintenance"])
    parser.add_argument("log", type=Path)
    parser.add_argument("commits", nargs="+")
    parser.add_argument("--agent", default="none")
    parser.add_argument("--model", default="-")
    arguments = parser.parse_args()
    person = subprocess.run(["git", "config", "user.name"], capture_output=True, text=True, check=True).stdout.strip()
    commits = [
        subprocess.run(["git", "rev-parse", "--short=12", c], capture_output=True, text=True, check=True).stdout.strip()
        for c in arguments.commits
    ]
    date = datetime.date.today().isoformat()
    log_hash = hashlib.sha256(arguments.log.read_bytes()).hexdigest()
    row = [
        date,
        arguments.role,
        arguments.agent,
        arguments.model,
        person,
        log_hash,
        ",".join(commits),
    ]
    path = SESSIONS / f"{date}-{arguments.role}-{log_hash[:12]}.tsv"
    SESSIONS.mkdir(exist_ok=True)
    try:
        with path.open("x", encoding="utf-8") as file:
            file.write("\t".join(COLUMNS) + "\n" + "\t".join(row) + "\n")
    except FileExistsError:
        sys.exit(f"{path} exists: this log is already recorded. If the session went on, export its log again")
    print(path)
    print("\t".join(row))


if __name__ == "__main__":
    main()
