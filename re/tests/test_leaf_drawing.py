# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""docs/spec/spt-in-play.md (Drawing leaves, Textures) gives the vertices the games' own leaf meshes hold."""

import hashlib
import os
import re
import struct
from pathlib import Path

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import (
    GrowthOrder,
    branch_lod_keys,
    branch_weight,
    leaf_lod_scale,
    leaf_lods,
    leaf_texcoords,
    leaf_wind_matrix,
    read_spt,
    rounded,
)
from libspt_re.spt_oracles import CHOSEN_MATRIX_COUNT, CHOSEN_MATRIX_START

SPT_DIR = os.environ.get("LIBSPT_SPT_DIR")
BRIGHTEST = rounded(0.99)

Case = dict[str, str]


def _rows(name: str) -> list[Case]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16]


@pytest.mark.parametrize("name", ["spt-leaf-drawing", "spt-fo3-leaf-drawing"])
def test_only_names_that_differ_turn_the_texture_over(name: str):
    by_names = {row["texture_names"]: row for row in _rows(name) if row["file"].endswith("elderberrysu.spt")}
    upright = by_names["as shipped"]["texcoords_sha256"]
    turned = {names for names, row in by_names.items() if row["texcoords_sha256"] != upright}
    assert turned == {"last one in capitals", "last one with another extension"}


def _expected(order: GrowthOrder, level: int, turned: bool) -> dict[str, bytes]:
    leaves = leaf_lods(order)[level]
    scale = leaf_lod_scale(order.tree, level)
    out = {name: b"" for name in ("positions", "normals", "texcoords", "wind_and_corner", "indices")}
    for number, leaf in enumerate(leaves):
        uv = leaf_texcoords(order.tree, leaf.entry)
        green = rounded((leaf.colour >> 8 & 0xFF) / 255.0)
        shade = BRIGHTEST if green >= 1.0 else green
        matrix = leaf_wind_matrix(leaf, CHOSEN_MATRIX_START, CHOSEN_MATRIX_COUNT)
        card = order.leaf_groups * leaf.entry + leaf.group
        for vertex in range(4):
            out["positions"] += struct.pack("<3f", *leaf.centre)
            out["normals"] += struct.pack("<3f", *leaf.normal)
            out["texcoords"] += struct.pack("<2f", uv[2 * vertex], uv[2 * (3 - vertex if turned else vertex) + 1])
            corner = (vertex + 2) % 4 + 4 * card + shade
            out["wind_and_corner"] += struct.pack("<4f", rounded(1.0 - leaf.wind_weight), 4 * matrix, corner, scale)
        first = 4 * number
        out["indices"] += struct.pack("<6H", *(first + i for i in (3, 1, 2, 0, 1, 3)))
    return out


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize(("name", "single"), [("spt-leaf-drawing", False), ("spt-fo3-leaf-drawing", True)])
def test_leaf_meshes(name: str, single: bool):
    mismatches, orders = [], {}
    for row in _rows(name):
        if row["texture_names"] != "as shipped":
            continue
        file = row["file"]
        if file not in orders:
            tree = read_spt((Path(SPT_DIR) / file.replace("/", "/trees/")).read_bytes())
            tree.lighting[8004] = 0
            orders[file] = tree
        order = GrowthOrder(orders[file], single_precision=single)
        order.grow(order.tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        names = {re.split(r"[\\/]", leaf_map[4003])[-1] for leaf_map in order.tree.leaf_maps}
        expected = _expected(order, int(row["lod"]), turned=len(names) > 1)
        mismatches += [
            (file, row["lod"], array) for array, data in expected.items() if _digest(data) != row[f"{array}_sha256"]
        ]
    assert not mismatches
