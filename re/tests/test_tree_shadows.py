# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The formulas and rules of docs/spec/tree-shadows.md give what Oblivion's code gave."""

import itertools
import math
from collections import defaultdict

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import rounded

TEXEL = 64
CLOSE = 1e-6


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _numbers(case: dict[str, str], *names: str) -> list[float]:
    return [float(case[name]) for name in names]


def test_radius() -> None:
    for case in _cases("spt-canopy-radius"):
        width, height, value, scale = _numbers(case, "width", "height", "sixth_value", "scale")
        assert case["stamps"] == str(int(width > 200 and height > 200))
        if case["stamps"] == "1":
            radius = rounded(value * scale) if case["x87_bits"] == "24" else value * scale
            assert int(case["radius"]) == int(radius) % 2**32


def _stamped(trees: list[list[float]], random_number: int) -> dict[tuple[int, int], int]:
    texels: dict[tuple[int, int], int] = {}
    for x, y, radius in trees:
        reach = int(radius if 0 < radius <= 1024 else 300) // TEXEL
        centre = (x / TEXEL, y / TEXEL)
        columns, rows = (
            itertools.takewhile(lambda i, end=along + reach: i < end, itertools.count(int(along - reach)))
            for along in centre
        )
        for texel in itertools.product(columns, rows):
            distance = math.dist(texel, centre)
            if reach and distance <= reach:
                value = int(255 - 55 * random_number / 32767 - 60 * distance / reach)
                texels[texel] = 255 if texel in texels else value
    return texels


def test_stamps() -> None:
    found: dict[str, dict[tuple[int, int], int]] = defaultdict(dict)
    asked: dict[str, dict[str, str]] = {}
    for case in _cases("spt-canopy-stamps"):
        column, row = (TEXEL * int(case[f"cell_{a}"]) + int(case[b]) for a, b in (("x", "column"), ("y", "row")))
        found[case["case"]][column, row] = int(case["value"])
        asked[case["case"]] = case
    assert len(found) == 17
    for name, case in asked.items():
        columns = [map(float, case[column].split()) for column in ("tree_x", "tree_y", "radius")]
        trees = [list(tree) for tree in zip(*columns, strict=True)]
        expected = _stamped(trees, int(case["random_number"]))
        if name == "west cell not loaded":
            assert any(column < 0 for column, _ in expected)
            expected = {texel: value for texel, value in expected.items() if texel[0] >= 0}
        assert found[name] == expected, name


def test_every_outdoor_cell_is_marked() -> None:
    found = {case["cell"]: (case["masks_made"], case["marked"]) for case in _cases("spt-canopy-cells")}
    assert found == {
        "outdoors, no worldspace": ("1", "1"),
        "outdoors, worldspace with every field 0": ("1", "1"),
        "indoors": ("0", "0"),
    }


def test_area() -> None:
    for case in _cases("spt-canopy-area"):
        width, x, y, west, south, size = _numbers(
            case, "grids_to_load", "centre_cell_x", "centre_cell_y", "west_edge", "south_edge", "size"
        )
        assert size == 4096 * width
        assert (west, south) == tuple(4096 * cell + 2048 - size / 2 for cell in (x, y))
        assert case["texels_across"] == case["texels_up"] == "256"


def test_motion() -> None:
    for case in _cases("spt-canopy-motion"):
        hour, x, y = _numbers(case, "game_hour", "offset_x", "offset_y")
        angle = 15 * 2 * math.pi * hour
        assert x == pytest.approx(15 * math.sin(angle), abs=0.02)
        assert y == pytest.approx(15 * math.cos(0.7 * angle), abs=0.02)


def test_coordinates() -> None:
    before_wind = {"light only", "sun specular"}
    for case in _cases("spt-canopy-coordinates"):
        position = _numbers(case, "position_x", "position_y", "position_z")
        if case["pass"] not in before_wind:
            position = [a + b for a, b in zip(position, _numbers(case, "blown_x", "blown_y", "blown_z"), strict=True)]
        tree, edge = _numbers(case, "tree_x", "tree_y"), _numbers(case, "west_edge", "south_edge")
        turned = [
            math.sumprod(_numbers(case, *(f"rotation_{row}{column}" for column in range(3))), position) + tree[row]
            for row in range(2)
        ]
        scale, size, pattern = _numbers(case, "scale", "area_size", "pattern_size")
        offset = _numbers(case, "offset_x", "offset_y")
        for along, moved, name in zip(turned, offset, "uv", strict=True):
            assert float(case[f"pattern_{name}"]) == pytest.approx((along / scale + moved) / pattern, abs=1e-5)
        u, v = ((along - start) / size for along, start in zip(turned, edge, strict=True))
        assert _numbers(case, "mask_u", "mask_v") == pytest.approx([u, 1 - v], abs=CLOSE)


def test_choice() -> None:
    for case in _cases("spt-canopy-chosen"):
        able = case["pattern_loaded"] == case["mask_drawn"] == "1" and int(case["card_tier"]) > 1
        assert case["shadowed"] == str(int(able and int(float(case["pattern_size"])) != 0))


def test_pattern_repeats() -> None:
    cases = _cases("spt-canopy-samplers")
    assert all(case["addressing"] == "wrap" for case in cases if case["texture"] == "pattern")
    assert {case["pass"] for case in cases if case["texture"] == "mask" and case["addressing"] == "wrap"} == {
        "sun specular"
    }


def _clamped(value: float) -> float:
    return min(max(value, 0.0), 1.0)


def test_received_shadow() -> None:
    lit_cases = 0
    cases = _cases("spt-received-shadow-pixels")
    for case in cases:
        position, light, eye = (
            _numbers(case, *(f"{of}_{axis}" for axis in "xyz")) for of in ("position", "light", "eye")
        )
        nearness = _clamped(2 * math.dist(position, light) / float(case["radius"]))
        step = 1 / (1500 * (1 - math.sqrt(nearness))) if nearness < 1 else math.inf
        first = [_clamped(value) for value in _numbers(case, "u", "v")]
        assert _numbers(case, "first_u", "first_v") == pytest.approx(first, abs=CLOSE)
        second = [_clamped(value + step) for value in _numbers(case, "u", "v")]
        if nearness < 1:
            assert _numbers(case, "second_u", "second_v") == pytest.approx(second, abs=1e-5)
        depth, *depths = _numbers(case, "depth", "map_depth", "moved_map_depth")
        lit = any(depth - stored < 1 / 5120 for stored in depths)
        lit_cases += lit
        start, end, strength = _numbers(case, "fog_start", "fog_end", "strength")
        fog = 1 - _clamped((end - math.dist(position, eye)) / (end - start))
        for channel in "rgb":
            darkened = 1 - 0.6 * strength * (not lit) * float(case[f"light_{channel}"])
            faded = darkened + nearness**2 * (1 - darkened)
            name = {"r": "red", "g": "green", "b": "blue"}[channel]
            assert float(case[name]) == pytest.approx(faded + fog * (1 - faded), abs=1e-5)
    assert 20 < lit_cases < len(cases) - 20


def test_trees_are_not_environment_mapped() -> None:
    mapped = {case["texturing"] for case in _cases("spt-environment-map-flag") if case["environment_mapped"] == "1"}
    assert mapped == {"highlight"}


def test_billboards_go_before_trees_are_queued() -> None:
    steps = [case["what"] for case in _cases("spt-billboard-hand-over")]
    assert steps == [
        "billboards updated",
        *["cell loaded"] * 9,
        *["tree queued"] * 9,
        "canopy mask to be drawn again",
    ]


def test_savegames_keep_visible_when_distant() -> None:
    for case in _cases("spt-saved-reference-flags"):
        source = "in_savegame" if case["flag"] in ("deleted", "disabled") else "before"
        assert case["after"] == case[source]


def test_grass() -> None:
    for case in _cases("spt-canopy-grass"):
        x, y = _numbers(case, "blown_x", "blown_y")
        offset_x, offset_y, size = _numbers(case, "offset_x", "offset_y", "pattern_size")
        west, south, area = _numbers(case, "west_edge", "south_edge", "area_size")
        strength, mask, *attenuations = _numbers(case, "strength", "mask", "attenuation_1", "attenuation_2")
        places = [(x + offset_x) / size, (y + offset_y) / size, (x - west) / area, 1 - (y - south) / area]
        assert _numbers(case, "pattern_u", "pattern_v", "mask_u", "mask_v") == pytest.approx(places, abs=1e-4)
        has_point_light = int(case["vertex_shader"]) >= 2032
        reach = 0.4 * max(1 - sum(attenuations), 0) if has_point_light else 0
        for channel, colour in zip("rgb", ("red", "green", "blue"), strict=True):
            pattern, sun, ambient, texture, point = _numbers(
                case, *(f"{of}_{channel}" for of in ("pattern", "sun", "ambient", "texture", "point"))
            )
            light = ambient + sun * (1 + strength * mask * (pattern - 1)) + reach * point
            if has_point_light and int(case["first_package"]) < 10:
                light = min(light, 1)
            assert float(case[colour]) == pytest.approx(light * texture, abs=1e-6)
