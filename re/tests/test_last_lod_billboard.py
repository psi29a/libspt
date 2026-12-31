# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The billboard a grown tree becomes faces the camera as docs/spec/spt-in-play.md says, in both games."""

import math

import pytest

from libspt_re.oracle import ORACLES, read_cases

NORTH = (0.0, 1.0)
QUARTER_TURN_ERROR = 1e-7  # the games' single-precision quarter turn: it shows when the camera is almost overhead


@pytest.mark.parametrize("name", ["spt-last-lod-turning", "spt-fo3-last-lod-turning"])
def test_faces_the_cameras_position_about_the_trees_own_up(name):
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    for row in rows:
        case = dict(zip(columns, map(float, row), strict=True))
        camera, tree, normal = ([case[f"{of}_{axis}"] for axis in "xyz"] for of in ("camera", "tree", "normal"))
        axes = [[case[f"rotation_{row}{column}"] for row in "xyz"] for column in "xyz"]
        to_camera = [a - b for a, b in zip(camera, tree, strict=True)]
        x, y = (sum(a * b for a, b in zip(axis, to_camera, strict=True)) for axis in axes[:2])
        length = math.hypot(x, y)
        facing = (x / length, y / length) if length > 1e-3 else NORTH
        left_seen_from_camera = (facing[1], -facing[0])
        side = case["side"] * case["scale"]
        tolerance = 1e-3 + side * QUARTER_TURN_ERROR * math.hypot(*to_camera) / max(length, 1)
        for index, (left, up) in enumerate(((0.5, 0), (0.5, 1), (-0.5, 1), (-0.5, 0))):
            in_tree = [left * side * left_seen_from_camera[0], left * side * left_seen_from_camera[1], up * side]
            expected = [
                base + sum(axis[i] * part for axis, part in zip(axes, in_tree, strict=True))
                for i, base in enumerate(tree)
            ]
            assert [case[f"corner{index}_{axis}"] for axis in "xyz"] == pytest.approx(expected, abs=tolerance)
            assert (case[f"corner{index}_u"], case[f"corner{index}_v"]) == (float(left > 0), 1.0 - up)
        assert normal == pytest.approx(axes[2], abs=1e-6)
