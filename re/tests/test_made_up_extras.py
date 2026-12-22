# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The model on the made-up file: LOD fades at the edges, the self-shadow rectangle, seeds that name no seed."""

from __future__ import annotations

import hashlib
import struct
from pathlib import Path

import pytest

from libspt_re.made_up import edited, made_up_file, valued
from libspt_re.oracle import read_cases
from libspt_re.spt_models import (
    GrowthOrder,
    Tree,
    branch_and_frond_choice,
    branch_lod_keys,
    branch_weight,
    leaf_lod_choice,
    leaf_lods,
    read_spt,
    self_shadow_coordinates,
    tree_bounds,
    with_starting_values,
    x87,
)

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
GAMES = [("spt", False), ("spt-fo3", True)]


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _value(bits: str) -> float:
    return struct.unpack(">f", bytes.fromhex(bits))[0]


def _bits(value: float) -> str:
    return struct.pack(">f", x87(value)).hex()


def _made_up(edits: str = "") -> Tree:
    given = (edit.split(":") for edit in edits.split())
    data = edited(made_up_file().data, tuple((int(at), int(cut), bytes.fromhex(put)) for at, cut, put in given))
    return with_starting_values(read_spt(data))


@pytest.mark.parametrize(("game", "single"), GAMES)
def test_lod_fades(game: str, single: bool):
    tree, different = _made_up(), []
    for row in _rows(f"{game}-lod-fades"):
        tree.lod |= {9003: _value(row["9003"]), 9004: _value(row["9004"]), 9011: int(row["9011"])}
        tree.properties[16014] = _value(row["16014"])
        level, billboard = _value(row["lod_level"]), row["billboard"] == "1"
        branch, frond = branch_and_frond_choice(tree, level, tree.fronds[13009], billboard=billboard, single=single)
        leaves = leaf_lod_choice(tree, level, billboard=billboard, single=single)
        got = [text for lod, alpha in (branch, frond, *leaves) for text in (str(lod), _bits(alpha))]
        want = list(row.values())[6:]
        if got + [""] * (8 - len(got)) != want:
            different.append((*list(row.values())[:6], got, want))
    assert not different, "\n".join([str(len(different)), *map(str, different[:20])])


@pytest.mark.parametrize(("game", "single"), GAMES)
def test_self_shadow_rectangle(game: str, single: bool):
    for row in _rows(f"{game}-self-shadow-rectangle"):
        tree = _made_up(row["edits"])
        order = GrowthOrder(tree, single_precision=single)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections, single=single) for sections in order.sections])
        coordinates = self_shadow_coordinates(
            [vertex.position for vertex in order.vertices],
            tree_bounds(order, leaf_lods(order)),
            tree.shadow,
            single=single,
            rectangle=tree.global_composite.get(20005),
            flip=row["flip"] == "1",
        )
        assert [_bits(value) for value in coordinates[:8]] == row["first_coordinates"].split(), row["case"]
        packed = struct.pack(f"<{len(coordinates)}f", *coordinates)
        assert hashlib.sha256(packed).hexdigest()[:16] == row["coordinates_sha256"], row["case"]


@pytest.mark.parametrize(("game", "single"), GAMES)
def test_kept_seeds(game: str, single: bool):
    """A seed given to growth wins over the file's; 1 keeps what is there: at last the starting seed, 1200."""
    for row in _rows(f"{game}-kept-seeds"):
        file_seed, growth_seed = int(row["file_seed"]), int(row["growth_seed"])
        seed = growth_seed if growth_seed != 1 else file_seed if file_seed != 1 else 1200
        if seed == 0:
            assert row["positions_sha256"] == "by the clock"
            continue
        made = made_up_file()
        data = edited(made.data, (made.replaced("1002/2005", valued(2005, file_seed)),))
        order = GrowthOrder(with_starting_values(read_spt(data)), single_precision=single)
        order.grow(seed)
        positions = b"".join(struct.pack("<3f", *vertex.position) for vertex in order.vertices)
        assert hashlib.sha256(positions).hexdigest()[:16] == row["positions_sha256"], row
