# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The per-tree rules in docs/spec/spt-in-play.md and spt-growth.md give the games' own answers."""

import math
from collections.abc import Callable

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import approximate_root, float_bits, rounded

Case = dict[str, str]


def _rows(name: str) -> list[Case]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _level(case: Case, step: Callable[[float], float]) -> float:
    tree, camera = ([rounded(float(case[f"{of}_{axis}"])) for axis in "xyz"] for of in ("tree", "camera"))
    near, far = rounded(float(case["near"])), rounded(float(case["far"]))
    x, y, z = (step(step(a - b) * step(a - b)) for a, b in zip(tree, camera, strict=True))
    beyond = step(approximate_root(rounded(step(step(x + y) + z))) - near)
    depth = step(far - near)
    if depth == 0:
        return math.nan if beyond == 0 else float(beyond < 0)
    return min(max(rounded(step(1.0 - step(beyond / depth))), 0.0), 1.0)


@pytest.mark.parametrize("name", ["spt-lod-level", "spt-fo3-lod-level"])
def test_lod_level(name: str):
    for case in _rows(name):
        level = _level(case, float if case.get("x87_bits") == "53" else rounded)
        if math.isnan(level):
            assert int(case["level_bits"], 16) & 0x7FFFFFFF > 0x7F800000
        else:
            assert float_bits(level) == case["level_bits"], case


@pytest.mark.parametrize("name", ["spt-seed-choice", "spt-fo3-seed-choice"])
def test_seed_choice(name: str):
    for case in _rows(name):
        seeds = case["record_seeds"].split()
        number = case["random_number"] if case["reference_byte"] == "255" else case["reference_byte"]
        assert case["seed"] == (seeds[int(number) % len(seeds)] if seeds else "0"), case


def test_billboard_size():
    for case in _rows("spt-billboard-size"):
        width, height = float(case["width"]), float(case["height"])
        assert case["billboard"] == str(int(not 0 < width <= 200 and not 0 < height <= 350)), case
        if case["billboard"] == "1":
            side = height if height > 0 else 1400.0
            corners = [(-side / 2, 0, 0), (-side / 2, 0, side), (side / 2, 0, side), (side / 2, 0, 0)]
            for i, corner in enumerate(corners):
                got = [rounded(float(case[f"corner{i}_{axis}"])) for axis in "xyz"]
                assert got == [rounded(value) for value in corner]


def test_last_lod_billboard_has_no_size_limit():
    cases = _rows("spt-last-lod-billboard")
    assert len(cases) == len(_rows("spt-billboard-size"))
    for case in cases:
        side = float(case["height"]) if float(case["height"]) > 0 else 1400.0
        corners = [(-side / 2, 0, 0), (-side / 2, side, 0), (side / 2, side, 0), (side / 2, 0, 0)]
        for i, corner in enumerate(corners):
            got = [rounded(float(case[f"corner{i}_{axis}"])) for axis in "xyz"]
            assert got == [rounded(value) for value in corner]


def test_distant_tree_corners():
    for case in _rows("spt-fo3-distant-tree-corners"):
        value = {column: rounded(float(number)) for column, number in case.items()}
        across = (-1, 1)[int(case["corner"]) % 2] * value["width"] / 2
        up = 0.0 if int(case["corner"]) % 4 >= 2 else value["height"]
        x, y = (across, 0.0) if int(case["corner"]) < 4 else (0.0, across)
        assert [value[f"corner_{axis}"] for axis in "xyz"] == [x, y, up]
        assert (value["u"], value["v"]) == ((0.25, 0.75)[across > 0], (0.5, 1.0)[up == 0])
        cosine, sine = (rounded(turn(value["rotation"])) for turn in (math.cos, math.sin))
        placed = (cosine * x - sine * y, sine * x + cosine * y, up)
        for axis, offset in zip("xyz", placed, strict=True):
            assert value[f"placed_{axis}"] == pytest.approx(value[axis] + value["scale"] * offset, rel=2e-7, abs=2e-4)


def test_distant_tree_loading():
    blocks_loaded = set()
    for case in _rows("spt-fo3-distant-tree-loading"):
        value = {column: float(number) for column, number in case.items()}
        if value["trees_of_level"] != 8:
            assert case["loaded_after"] == case["loaded_before"], case
            continue
        outside = []
        for axis in "xy":
            low = value[f"corner_cell_{axis}"] * 4096
            outside.append(max(low - value[f"viewer_{axis}"], value[f"viewer_{axis}"] - (low + 8 * 4096), 0.0))
        assert value["loaded_after"] == (math.hypot(*outside) < value["load_distance"]), case
        blocks_loaded.add(case["loaded_after"])
    assert blocks_loaded == {"0", "1"}
