# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The physics shapes of docs/spec/spt-in-play.md against what both games' code built."""

from __future__ import annotations

import csv
import struct
from collections.abc import Callable
from pathlib import Path

import pytest

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
PHYSICS_UNIT = 0.14287672936916351
SIZE_CONVERSION = 10.0
SPHERE, CAPSULE, BOX = range(3)
SIZES = (1, 2, 3)

Scale = Callable[[float], float]


def single(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def bits(*values: float) -> str:
    return ",".join(struct.pack(">f", value).hex() for value in values)


def shape(kind: int, position: list[float], sizes: list[float], scaled: Scale, rounded: Scale) -> tuple[str, str]:
    x, y, z = map(scaled, position)
    if kind == SPHERE:
        return "sphere", bits(x, y, z, scaled(sizes[0]))
    if kind == CAPSULE:
        radius, length = map(scaled, sizes)
        top = single(rounded(length + z) - radius)
        return "capsule", bits(x, y, single(z + radius), x, y, top, radius)
    half = [single(scaled(size) * 0.5) for size in sizes]
    return "box", bits(x, y, single(z + half[2]), *half)


@pytest.mark.parametrize("table", ["spt-physics-shapes", "spt-fo3-physics-shapes"])
def test_physics_shapes(table: str):
    unit = single(PHYSICS_UNIT) if "fo3" in table else PHYSICS_UNIT
    with (ORACLES / f"{table}.tsv").open(encoding="utf-8") as lines:
        rows = list(csv.DictReader((line for line in lines if not line.startswith("#")), delimiter="\t"))
    assert rows
    mismatches = []
    for row in rows:
        scale = single(SIZE_CONVERSION * single(float(row["reference_scale"])))

        def scaled(value: float, scale: float = scale) -> float:
            return single(single(single(value) * unit) * scale)

        # Oblivion rounds a sum to the x87's precision before going on with it, Fallout 3 to a float.
        rounded = float if row.get("x87_bits") == "53" else single
        positions, sizes = ([float(value) for value in row[name].split()] for name in ("positions", "sizes"))
        objects = []
        for index, kind in enumerate(map(int, row["types"].split())):
            objects.append((kind, positions[3 * index : 3 * index + 3], sizes[: SIZES[kind]]))
            sizes = sizes[SIZES[kind] :]
        if row["tree_tops"] == "0":
            expected = ("none", "")
        elif len(objects) == 1:
            expected = shape(*objects[0], scaled, rounded)
        else:
            spheres = [found for found in objects if found[0] == SPHERE]
            expected = ("spheres", ";".join(shape(*sphere, scaled, rounded)[1] for sphere in spheres))
        if expected != (row["shape"], row["shape_numbers"]):
            mismatches.append((row["objects"], row["reference_scale"], row["shape_numbers"], expected))
    assert not mismatches, (len(mismatches), len(rows), mismatches[:4])
