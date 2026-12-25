# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""docs/spec/spt-growth.md (Texture coordinates, the 7000 block) and spt-in-play.md (The shade), against both games."""

from __future__ import annotations

import functools

import pytest

from libspt_re.made_up import edited, made_up_file
from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import (
    GrowthOrder,
    Tree,
    leaf_corners,
    leaf_texcoords,
    read_spt,
    rounded,
    with_starting_values,
)

GAMES = ("spt", "spt-fo3")


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


@functools.cache
def _grown(edits: str) -> Tree:
    changes = (edit.split(":") for edit in edits.split(" "))
    data = edited(
        made_up_file().data, tuple((int(at), int(removed), bytes.fromhex(put)) for at, removed, put in changes)
    )
    order = GrowthOrder(with_starting_values(read_spt(data)))
    order.grow(order.tree.properties[2005])
    return order.tree


def _floats(text: str) -> tuple[float, ...]:
    return tuple(rounded(float(value)) for value in text.split())


@pytest.mark.parametrize("game", GAMES)
def test_leaves_take_the_quad_of_their_map_and_the_corners_of_their_card(game: str) -> None:
    for row in _rows(f"{game}-leaf-textures"):
        tree = _grown(row["edits"])
        assert (len(tree.leaf_maps), len(tree.composite[10002])) == (int(row["leaf_maps"]), int(row["quads"]))
        entry, groups, card = int(row["7011"]), int(row["groups"]), int(row["card"])
        assert card == groups * entry + int(row["7007"])
        assert _floats(row["texcoords"]) == leaf_texcoords(tree, entry, flip=row["flip"] == "1"), row
        past_the_maps = card // groups >= 2 * len(tree.leaf_maps)
        assert row["undefined"] == ("corners" if past_the_maps else "")
        if not past_the_maps:
            corners = leaf_corners(tree, card // groups, 1.0, single=game == "spt-fo3")
            assert _floats(row["corners"]) == corners, row


@pytest.mark.parametrize("game", GAMES)
def test_only_extra_quads_need_room(game: str) -> None:
    for row in _rows(f"{game}-leaf-textures"):
        assert (row["without_room"] == "crash") == (int(row["quads"]) > int(row["leaf_maps"]))


@pytest.mark.parametrize("game", GAMES)
def test_only_a_green_of_255_becomes_099(game: str) -> None:
    rows = _rows(f"{game}-leaf-shades")
    for row in rows:
        green = int(row["green"])
        shade = rounded(0.99) if green == 255 else rounded(green / 255.0)
        thirds = tuple(rounded(corner + 4 * int(row["card"]) + shade) for corner in (2, 3, 0, 1))
        assert _floats(row["third_numbers"]) == thirds, row
    assert {(row["card"], int(row["green"])) for row in rows} == {(c, g) for c in ("0", "11") for g in range(256)}
