#!/usr/bin/env python3

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.12"
# ///
"""Record a finished session in provenance/sessions.tsv (CLEANROOM.md, "Records").

Usage: uv run tools/record_session.py ROLE LOG COMMIT... [--agent NAME] [--model NAME]

LOG is the session's exported log. Only its SHA-256 is recorded: a research
log holds decompiled output and stays with the person who ran the session.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import subprocess
from pathlib import Path

TABLE = Path(__file__).resolve().parents[1] / "provenance" / "sessions.tsv"
COLUMNS = ["date", "role", "agent", "model", "person", "log-sha256", "commits"]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("role", choices=["research", "implementation"])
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
    row = [
        datetime.date.today().isoformat(),
        arguments.role,
        arguments.agent,
        arguments.model,
        person,
        hashlib.sha256(arguments.log.read_bytes()).hexdigest(),
        ",".join(commits),
    ]
    if not TABLE.exists():
        TABLE.write_text("\t".join(COLUMNS) + "\n", encoding="utf-8")
    with TABLE.open("a", encoding="utf-8") as table:
        table.write("\t".join(row) + "\n")
    print("\t".join(row))


if __name__ == "__main__":
    main()
