# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The formulas in docs/spec/spt-in-play.md (Distant billboards) agree with the game's code and shaders."""

import math
import struct

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.shaders import run_shader

ALPHA_THRESHOLD = 0.45


def _single(text: str) -> float:
    return struct.unpack("<f", struct.pack("<f", float(text)))[0]


def _cases() -> list[dict[str, float]]:
    _, columns, rows = read_cases(ORACLES / "spt-billboard-light.tsv")
    return [dict(zip(columns, map(_single, row), strict=True)) for row in rows]


def _clamp(value: float) -> float:
    return min(max(value, 0.0), 1.0)


def _fraction(value: float) -> float:
    return value - math.floor(value)


def _vector(case: dict[str, float], name: str, parts: str = "xyz") -> list[float]:
    return [case[f"{name}_{part}"] for part in parts]


@pytest.mark.parametrize("case", _cases())
def test_billboard(case: dict[str, float]):
    position = [case[axis] for axis in "xyz"]
    size, shade = case["scale"] * 0.01, _fraction(case["scale"])
    view_length = math.hypot(case["view_x"], case["view_y"])
    view_x, view_y = case["view_x"] / view_length, case["view_y"] / view_length
    across = case["across"] * size
    placed = [position[0] + across * view_y, position[1] - across * view_x, position[2] + case["up"] * size]
    assert _vector(case, "placed") == pytest.approx(placed, rel=1e-6, abs=0.02)

    direction = [2 * (_fraction(axis) - 0.5) for axis in position]
    travel = _vector(case, "light_travel")
    towards = -math.fsum(a * b for a, b in zip(direction, travel, strict=True)) / math.hypot(*travel)
    light = [
        towards * shade * diffuse + ambient
        for diffuse, ambient in zip(_vector(case, "diffuse", "rgb"), _vector(case, "ambient", "rgb"), strict=True)
    ]
    assert _vector(case, "light", "rgb") == pytest.approx(light, abs=1e-6)

    fog = 1 - _clamp((case["fog_end"] - case["fog_distance"]) / (case["fog_end"] - case["fog_start"]))
    assert case["fog_amount"] == pytest.approx(fog, abs=1e-6)
    distance = math.dist(position, _vector(case, "camera"))
    fade = 1.0 if distance <= case["fade_start"] else _clamp(1 - (distance - case["fade_start"]) / case["fade_length"])
    assert case["fade"] == pytest.approx(fade, abs=1e-6)

    colour = [
        lit * texel * (1 - fog) + foggy * fog
        for lit, texel, foggy in zip(light, _vector(case, "texel", "rgb"), _vector(case, "fog", "rgb"), strict=True)
    ]
    assert _vector(case, "colour", "rgb") == pytest.approx(colour, abs=1e-6)
    kept = case["texel_a"] > ALPHA_THRESHOLD
    assert case["alpha"] == pytest.approx(fade if kept else 0.0, abs=1e-6)
    assert case["alpha_older_cards"] == float(kept and fade > 0)


def test_cases_cover_every_branch():
    cases = _cases()
    assert any(0 < case["fade"] < 1 for case in cases)
    assert any(case["fade"] == 0 for case in cases)
    assert any(case["fade"] == 1 for case in cases)
    assert any(0 < case["fog_amount"] < 1 for case in cases)
    assert any(case["light_r"] < case["ambient_r"] for case in cases)
    assert any(case["light_r"] > case["ambient_r"] for case in cases)


@pytest.mark.parametrize("name", ["spt-lod-alpha-test", "spt-fo3-lod-alpha-test"])
def test_grown_tree_alpha_test(name: str):
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    for row in rows:
        case = dict(zip(columns, row, strict=True))
        assert case["drawn"] == str(int(case["lod_alpha"] != "255"))
        assert (case["blending"], case["alpha_test"], case["comparison"]) == ("0", "1", "greater")
        if case["drawn"] == "1":
            assert case["reference"] == case["lod_alpha"]


def test_shader_modifiers_and_masks():
    version, constant_0, output = 0xFFFF0200, 0xA0E40000, 0x000F0800
    negated_saturated_move = [version, 0x02000001, output | 1 << 20, constant_0 | 1 << 24, 0x0000FFFF]
    bytecode = struct.pack("<5I", *negated_saturated_move)
    assert run_shader(bytecode, {0: [-0.5, 0.5, -2.0, 0.0]}, {})["oC0"] == [0.5, 0.0, 1.0, 0.0]


def test_other_shader_models_are_refused():
    with pytest.raises(ValueError, match="neither model 2"):
        run_shader(struct.pack("<2I", 0xFFFE0300, 0x0000FFFF), {}, {})


def test_fade_distances():
    _, columns, rows = read_cases(ORACLES / "spt-billboard-fade.tsv")
    for row in rows:
        case = {column: _single(text) for column, text in zip(columns, row, strict=True) if text}
        end = 4096 * (case["distant_count"] + case["grids_to_load"] / 2)
        start = end - case["fade_distance"]
        if "fog_end" in case:
            start = min(start, (case["fog_start"] + case["fog_end"]) / 2)
            end = min(end, case["fog_end"])
        assert (case["start"], case["length"]) == (start, end - start)


def test_cells_with_billboards():
    _, columns, rows = read_cases(ORACLES / "spt-billboard-cells.tsv")
    for row in rows:
        case = dict(zip(columns, map(int, row), strict=True))
        farthest = max(abs(case["cells_from_centre_x"]), abs(case["cells_from_centre_y"]))
        around = case["grids_to_load"] // 2
        assert case["after"] == (around < farthest <= around + case["tree_range"]), case
