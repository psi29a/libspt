# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The trunk's collision capsule of docs/spec/spt-in-play.md against what both games' code made."""

from __future__ import annotations

import csv
import struct
from pathlib import Path

import pytest

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
PHYSICS_UNIT = 0.14287672936916351


def single(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def number(bits: str) -> float:
    return struct.unpack(">f", bytes.fromhex(bits))[0]


def cases(table: str) -> list[dict[str, str]]:
    with (ORACLES / f"{table}.tsv").open(encoding="utf-8") as lines:
        rows = list(csv.DictReader((line for line in lines if not line.startswith("#")), delimiter="\t"))
    assert rows
    return rows


@pytest.mark.parametrize("table", ["spt-trunk-measures", "spt-fo3-trunk-measures"])
def test_height_is_the_bare_part_of_the_trunk(table: str):
    for row in cases(table):
        assert number(row["height"]) == single(number(row["branches_from"]) * number(row["trunk_length"])), row
        assert number(row["thickness"]) == single(2 * number(row["first_radius"])), row


@pytest.mark.parametrize("table", ["spt-trunk-capsules", "spt-fo3-trunk-capsules"])
def test_capsule_reaches_from_the_ground_to_the_height(table: str):
    unit = single(PHYSICS_UNIT) if "fo3" in table else PHYSICS_UNIT
    for row in cases(table):
        # Oblivion keeps the raised height at the x87's precision, Fallout 3 rounds each step.
        step = float if row.get("x87_bits") == "53" else single
        height, radius = number(row["height"]), number(row["radius"])
        if height <= 2 * radius:
            height = single(step(2 * radius) + 1)
        expected = [0, 0, single(radius * unit), 0, 0, single(single(height - radius) * unit), single(radius * unit)]
        assert [number(bits) for bits in row["capsule"].split(",")] == expected, row
