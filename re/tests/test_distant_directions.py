# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The light of Fallout 3's distant trees and the turn of Oblivion's billboards, as docs/spec says."""

import math

import pytest

from libspt_re.oracle import ORACLES, read_cases


def _cases(name: str) -> list[dict[str, float]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, map(float, row), strict=True)) for row in rows]


def _vector(case: dict[str, float], name: str, parts: str = "xyz") -> list[float]:
    return [case[f"{name}_{part}"] for part in parts]


@pytest.mark.parametrize("case", _cases("spt-fo3-distant-tree-light"))
def test_light(case: dict[str, float]):
    travel = _vector(case, "travel")
    length = math.hypot(*travel)
    towards = [-axis / length if length else 0.0 for axis in travel]
    assert _vector(case, "towards") == pytest.approx(towards, abs=1e-6)
    light = [
        ambient + diffuse * towards[2]
        for ambient, diffuse in zip(_vector(case, "ambient", "rgb"), _vector(case, "diffuse", "rgb"), strict=True)
    ]
    assert _vector(case, "light", "rgb") == pytest.approx(light, abs=1e-6)


def test_light_from_below_and_too_bright_are_covered():
    lights = [value for case in _cases("spt-fo3-distant-tree-light") for value in _vector(case, "light", "rgb")]
    assert min(lights) < 0
    assert max(lights) > 1


@pytest.mark.parametrize("case", _cases("spt-billboard-view"))
def test_only_the_heading_turns_a_billboard(case: dict[str, float]):
    length = math.hypot(case["view_x"], case["view_y"])
    heading_x, heading_y = case["view_x"] / length, case["view_y"] / length
    placed = [case["across"] * heading_y, -case["across"] * heading_x, case["up"]]
    assert _vector(case, "placed") == pytest.approx(placed, abs=1e-4)
