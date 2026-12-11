# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Oracle case files: what the original returned for inputs we chose.

They cross to the clean side (CLEANROOM.md), so they hold numbers only: one
row per case, tab-separated, with a header naming the generator and the
executable it ran. The format is in tests/oracles/README.md.
"""

from __future__ import annotations

import math
from collections.abc import Iterable, Sequence
from pathlib import Path

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"

Value = int | float | str


def format_value(value: Value) -> str:
    if isinstance(value, bool):
        return str(int(value))
    if isinstance(value, int):
        return str(value)
    if isinstance(value, float):
        if math.isnan(value) or math.isinf(value):
            return str(value)
        return f"{value:.9g}"  # nine significant digits round-trip a 32-bit float exactly
    if "\t" in value or "\n" in value:
        raise ValueError(f"a value may not contain tabs or newlines: {value!r}")
    return value


def write_cases(
    name: str,
    *,
    generator: str,
    exe_sha256: str,
    columns: Sequence[str],
    rows: Iterable[Sequence[Value]],
    directory: Path = ORACLES,
) -> Path:
    path = directory / f"{name}.tsv"
    lines = [
        "# libspt oracle cases",
        f"# generator: {generator}",
        f"# exe-sha256: {exe_sha256}",
        "\t".join(columns),
    ]
    for row in rows:
        if len(row) != len(columns):
            raise ValueError(f"row has {len(row)} values, expected {len(columns)}")
        lines.append("\t".join(format_value(value) for value in row))
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


def read_cases(path: Path) -> tuple[dict[str, str], list[str], list[list[str]]]:
    header: dict[str, str] = {}
    columns: list[str] = []
    rows: list[list[str]] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            key, _, value = line[1:].partition(":")
            if value:
                header[key.strip()] = value.strip()
        elif not columns:
            columns = line.split("\t")
        elif line:
            rows.append(line.split("\t"))
    return header, columns, rows
