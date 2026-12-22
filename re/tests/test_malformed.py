# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The model against both games on a made-up file, broken or changed in one way per case."""

from __future__ import annotations

import csv
import hashlib
import struct
from pathlib import Path

import pytest

from libspt_re.made_up import edited, made_up_file
from libspt_re.spt_models import (
    GrowthOrder,
    SptError,
    branch_colours,
    branch_lod_keys,
    branch_strip,
    branch_weight,
    branch_wind_arrays,
    frond_geometry,
    frond_lods,
    leaf_arrays,
    leaf_lods,
    leaf_wind_matrix,
    lod_branches,
    read_spt,
    with_starting_values,
    x87,
)

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
TABLES = [("spt-malformed", False), ("spt-fo3-malformed", True)]
PARTS = 6  # of the slowest test, to run side by side
NOT_A_NUMBER = [f"{tag} of level 1: 1 point" for tag in (6000, 6001, 6007, 6017)]  # nothing there to agree on
READ_PAST_THE_END = [  # the games take whatever is in memory behind the file
    f"the file ends inside {name}" for name in ("a float", "an int", "the last flag", "the last tag")
]
OUTSIDE_THE_MAPS = "7000: a map entry past the maps, no 9011"
WIND_MATRICES = (2, 5)  # the first and the number of them, as the oracle set them


def _rows(name: str) -> list[dict[str, str]]:
    with (ORACLES / f"{name}.tsv").open(encoding="utf-8") as lines:
        return list(csv.DictReader((line for line in lines if not line.startswith("#")), delimiter="\t"))


def _edited(row: dict[str, str]) -> bytes:
    base = bytes.fromhex(_rows("spt-made-up-file")[0]["file"])
    edits = (edit.split(":") for edit in row["edits"].split(" ") if edit)
    return edited(base, tuple((int(at), int(removed), bytes.fromhex(put)) for at, removed, put in edits))


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16] if data else ""


def _floats(values) -> str:
    return _digest(b"".join(struct.pack(f"<{len(value)}f", *(x87(c) for c in value)) for value in values))


def _branch_indices(order: GrowthOrder, chosen: list[list[int]], shown: list[int]) -> list[list[int]]:
    first_vertices, count = [], 0
    for index in shown:
        first_vertices.append(count)
        count += len(order.sections[index]) * (order.tree.levels[order.branch_levels[index]][6008] + 1)
    lods = []
    for lod in chosen:
        joined: list[int] = []
        for i in lod:
            around = order.tree.levels[order.branch_levels[shown[i]]][6008]
            if around < 2:
                continue
            strip = branch_strip(first_vertices[i], around, len(order.sections[shown[i]]))
            joined += [joined[-1], strip[0]] if joined else []
            joined += strip
        lods.append(joined)
    return lods


def grown(data: bytes, single: bool) -> dict[str, str]:
    tree = with_starting_values(read_spt(data))
    order = GrowthOrder(tree, single_precision=single)
    order.grow(tree.properties[2005])
    shown = [index for index, frond in enumerate(order.fronds_grown) if not frond]
    weights = [branch_weight(order.sections[index], single=single) for index in shown]
    indices = _branch_indices(order, lod_branches(weights, tree.lod, branch_lod_keys(order, weights)), shown)
    colours = branch_colours(order, 0.0)
    wind_weights, wind_matrices = branch_wind_arrays(order, *WIND_MATRICES)
    lods = leaf_lods(order)
    arrays = [leaf_arrays(order, leaves, lod) for lod, leaves in enumerate(lods)]
    found = {
        "vertices": str(len(order.vertices)),
        "positions_sha256": _floats(vertex.position for vertex in order.vertices),
        "normals_sha256": _floats(order.normals),
        "colours_sha256": _digest(struct.pack(f"<{len(colours)}I", *colours)),
        "texcoords_sha256": _floats(vertex.texture for vertex in order.vertices),
        "wind_weights_sha256": _floats((weight,) for weight in wind_weights),
        "wind_matrices_sha256": _digest(wind_matrices),
        "branch_lod_indices": " ".join(str(len(lod)) for lod in indices),
        "branch_indices_sha256": _digest(b"".join(struct.pack(f"<{len(lod)}H", *lod) for lod in indices)),
        "leaves": " ".join(str(len(leaves)) for leaves in lods),
        "leaf_wind_matrices_sha256": _digest(
            bytes(leaf_wind_matrix(leaf, *WIND_MATRICES) for leaves in lods for leaf in leaves)
        ),
    }
    for name in ("centres", "cards", "texcoords", "corners", "colours", "normals", "wind_weights"):
        found[f"leaf_{name}_sha256"] = _digest(b"".join(lod[name] for lod in arrays))
    if not tree.fronds[13007] or (tree.fronds[13006] >= 2 and tree.fronds[14008] >= 1):
        fronds = frond_geometry(order, frond_lods(order))[0] if tree.fronds[13007] else []
        found["frond_vertices"] = str(len(fronds))
        found["frond_positions_sha256"] = _floats(vertex.position for vertex in fronds)
    return found


def test_the_made_up_file_is_the_oracles():
    assert made_up_file().data.hex() == _rows("spt-made-up-file")[0]["file"]


@pytest.mark.parametrize("part", range(PARTS))
@pytest.mark.parametrize(("table", "single"), TABLES)
def test_growth_of_files_no_game_ships(table: str, single: bool, part: int):
    different = []
    for row in _rows(table)[part::PARTS]:
        if (row["loading"], row["growth"]) != ("ok", "ok"):
            continue
        if row["case"] in (*NOT_A_NUMBER, *READ_PAST_THE_END, OUTSIDE_THE_MAPS):
            continue
        try:
            got = grown(_edited(row), single)
        except (SptError, ArithmeticError, LookupError, ValueError, TypeError, struct.error) as error:
            different.append((row["case"], repr(error)))
            continue
        undefined = row["undefined"].split()
        if row["leaves"] == "crash":
            undefined += [name for name in row if name.startswith("lea")]
        wrong = [name for name, value in got.items() if name not in undefined and row[name] != value]
        if wrong:
            different.append((row["case"], wrong))
    assert not different, "\n".join([str(len(different)), *map(str, different)])


@pytest.mark.parametrize(("table", "single"), TABLES)
def test_files_the_games_refuse(table: str, single: bool):
    read_all_the_same = []
    for row in _rows(table):
        if row["loading"] == "ok":
            continue
        try:
            read_spt(_edited(row))
        except SptError:
            continue
        read_all_the_same.append((row["case"], row["loading"]))
    assert not read_all_the_same, "\n".join(map(str, read_all_the_same))
