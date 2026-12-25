# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What docs/spec/spt-format.md says about the library's own billboards (10003), against both games."""

from __future__ import annotations

import struct
from pathlib import Path

import pytest

from libspt_re.billboard_model import Shape
from libspt_re.library_billboards import MOST_VIEWS, Camera, Handed, expected
from libspt_re.oracle import read_cases

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
GAMES = [("spt", False), ("spt-fo3", True)]
UNTURNED = (1.0, 0.0, 0.0)


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _value(bits: str) -> float:
    return struct.unpack(">f", bytes.fromhex(bits))[0]


def _shape(row: dict[str, str], fade_offset: float | None = None) -> Shape:
    return Shape(
        [_value(row[f"{end}_{axis}"]) for end in ("min", "max") for axis in "xyz"],
        _value(row["diameter"]),
        int(row["9011"]),
        int(row["9002"]),
        _value(row["9003"]),
        _value(row["9004"]),
        _value(row["16014"]) if fade_offset is None else fade_offset,
    )


def _handed(row: dict[str, str], which: str) -> Handed | None:
    corners = row[f"{which}corners"]
    return Handed(corners, row[f"{which}alpha"], row.get(f"{which}view", str(MOST_VIEWS - 1))) if corners else None


@pytest.mark.parametrize(("game", "single"), GAMES)
def test_billboards_around_the_tree(game: str, single: bool) -> None:
    different = []
    for number, row in enumerate(_rows(f"{game}-camera-billboards")):
        direction = tuple(_value(row[f"direction_{axis}"]) for axis in "xyz")
        camera = Camera(direction, _value(row["lod_level"]), int(row["views"]), row["ask_for"])
        want = [_handed(row, which) for which in ("", "second_", "flat_")]
        got = expected(_shape(row), camera, single=single)
        if got != want:
            different.append((number, camera, got, want))
    assert not different, "\n".join([str(len(different)), *map(str, different[:10])])


@pytest.mark.parametrize(("game", "single"), GAMES)
def test_before_a_camera_is_set(game: str, single: bool) -> None:
    """The older oracle never set a camera: unturned corners, a visible flat billboard; its views had a direction."""
    shape = _shape(_rows(f"{game}-camera-billboards")[0], fade_offset=_value("3d4ccccd"))
    for row in _rows(f"{game}-library-billboards"):
        facing = expected(shape, Camera(UNTURNED), single=single)[0]
        direction = (_value(row["direction_x"]), _value(row["direction_y"]), 0.0)
        camera = Camera(
            direction, views=int(row["views"]), ask_for="nearest" if row["nearest_only"] == "1" else "blend"
        )
        first, second, flat = expected(shape, camera, single=single)
        assert (row["corners"], row["alpha"]) == (facing.corners, first.alpha)
        assert (row["second_corners"], row["second_alpha"]) == ((facing.corners, second.alpha) if second else ("", ""))
        if row["20003"] == "1":
            assert (row["flat_corners"], _value(row["flat_alpha"])) == (flat.corners, 84.0)
        if camera.views:
            for column, one in (("quad", first), ("second_quad", second)):
                number = int(float(row[column].split()[0])) - 1 if row[column] else None
                assert number == (int(one.view) if one else None)
