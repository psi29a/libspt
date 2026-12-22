# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What docs/spec/spt-format.md says about the fields growth doesn't read, against both games."""

from __future__ import annotations

import struct
from pathlib import Path

import pytest

from libspt_re.oracle import read_cases
from libspt_re.spt_models import pack_colour, rounded, unpack_colour
from libspt_re.unread_fields import FROND_QUADS, _numbered_quads

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
GAMES = ("spt", "spt-fo3")
DYNAMIC = {  # everything else changes nothing
    "10003 = another": "billboard flat_billboard",
    "10004 = another": "frond_texcoords",
    "10005 = another": "composite_name",
    "10006 = 0": "flat_billboard",
    "18005 = another": "shadow_name",
    "20002": "composite_name",
    "20003 = 0": "flat_billboard",
    "7006 of the first card": "leaf_colours",
}
STATIC = DYNAMIC | {
    "8005 = another": "leaf_colours",
    "8005, only its ambient": "leaf_colours",
    "8005, only its emissive": "leaf_colours",
    "7008 of the first card": "leaf_colours",
}


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


@pytest.mark.parametrize("game", GAMES)
def test_only_these_fields_change_an_output(game: str) -> None:
    rows = _rows(f"{game}-field-effects")
    for row in rows:
        expected = (STATIC if row["leaf_light"] == "1" else DYNAMIC).get(row["case"], "")
        assert row["changed"] == expected, row["case"]
    assert {(row["leaf_light"], row["leaves_from"]) for row in rows} == {
        (light, leaves) for light in "01" for leaves in ("growth", "the 7000 block")
    }


@pytest.mark.parametrize("game", GAMES)
def test_a_card_without_a_shade_has_shade_0(game: str) -> None:
    for row in _rows(f"{game}-card-shades"):
        shade = 0 if row["7008"] == "none" else int(row["7008"])
        colour = unpack_colour(int.from_bytes(bytes((10, 20, 30, 255)), "little"))
        assert pack_colour(colour, shade).to_bytes(4, "little").hex() == row["first_card_colour"]


@pytest.mark.parametrize("game", GAMES)
def test_library_billboards_take_the_first_and_the_last_quad(game: str) -> None:
    for row in _rows(f"{game}-library-billboards"):
        quads = [
            " ".join(f"{-value if index % 2 and row['flip'] == '1' else value:g}" for index, value in enumerate(quad))
            for quad in _numbered_quads(int(row["10003"]))
        ]
        if row["views"] == "0":
            assert row["quad"] == (quads[0] if quads else "none")
            assert not row["second_quad"]
        else:
            views = quads[: int(row["views"])]
            assert row["quad"] in views
            assert (row["second_quad"] in views) == (row["nearest_only"] == "0")
        flat = quads[-1] if quads else "outside the list"
        assert row["flat_quad"] == (flat if row["20003"] == "1" else "")


def _texcoords(row: dict[str, str]) -> list[tuple[float, float]]:
    return list(struct.iter_unpack("<2f", bytes.fromhex(row["texcoords"])))


@pytest.mark.parametrize("game", GAMES)
def test_frond_quads_place_the_texture_coordinates(game: str) -> None:
    rows = {(row["10004"], row["flip"]): _texcoords(row) for row in _rows(f"{game}-frond-quads")}
    step = rounded if game == "spt-fo3" else float
    for flip, sign in (("0", 1.0), ("1", -1.0)):
        used = set()
        for (u, v), with_two, with_one in zip(rows["0", flip], rows["2", flip], rows["1", flip], strict=True):
            placed = [
                (rounded(k[2] + step(u * (k[0] - k[2]))), sign * rounded(k[5] + step(sign * v * (k[1] - k[5]))))
                for k in FROND_QUADS
            ]
            texture = placed.index(with_two)
            assert with_one == (with_two if texture == 0 else (u, v))
            used.add(texture)
        assert used == {0, 1}
