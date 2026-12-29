# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""docs/spec/fo3-tree-shadows.md agrees with Fallout 3's code."""

import math
from collections import defaultdict

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import rounded

TEXEL, MASK_TEXELS = 64, 64
RGB = ("r", "g", "b")


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"spt-fo3-{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _numbers(name: str) -> list[dict[str, float]]:
    return [{column: float(value) for column, value in case.items()} for case in _cases(name)]


def test_only_wide_and_high_trees_are_stamped() -> None:
    for case in _cases("canopy-trees"):
        stamped = min(float(case["billboard_width"]), float(case["billboard_height"])) > 200
        assert case["stamped"] == str(int(stamped))
        if stamped:
            radius = math.trunc(rounded(rounded(float(case["scale"])) * int(case["canopy_radius"])))
            assert int(case["radius"]) == radius


def test_only_outdoors_in_a_worldspace_with_a_canopy_texture() -> None:
    for case in _cases("canopy-cells"):
        assert case["stamped"] == str(int(case["indoors"] == "0" and case["canopy_texture_name"] == "given"))


def _stamp(mask: dict[tuple[int, int], int], x: float, y: float, radius: int, random: int) -> None:
    texels = (radius if 0 < radius <= 1024 else 300) // TEXEL
    across, up = x / TEXEL, y / TEXEL
    if min(math.trunc(across), math.trunc(up)) < texels:
        return
    for row in range(math.trunc(up) - texels, math.trunc(up) + texels):
        for column in range(math.trunc(across) - texels, math.trunc(across) + texels):
            distance = rounded(math.hypot(across - column, up - row))
            if distance > texels:
                continue
            darkness = rounded(random * 55 / 2**32)
            value = math.trunc(rounded(rounded(255 - darkness) - rounded(rounded(distance / texels) * 60)))
            mask[column, row] = 255 if mask.get((column, row)) else value


def test_the_mask_around_a_tree() -> None:
    expected: dict[tuple[str, ...], dict[tuple[int, int], int]] = {}
    found: dict[tuple[str, ...], dict[tuple[int, int], int]] = defaultdict(dict)
    for case in _cases("canopy-mask"):
        *stamps, x, y, value = case.values()
        found[tuple(stamps)]
        if value != "none":
            found[tuple(stamps)][int(x), int(y)] = int(value)
    for stamps in found:
        random = int(stamps[6])
        mask: dict[tuple[int, int], int] = {}
        for x, y, radius in (stamps[:3], stamps[3:6]):
            if x != "none":
                _stamp(mask, float(x), float(y), int(radius), random)
        expected[stamps] = {texel: value for texel, value in mask.items() if not _is_in_missing_cell(texel)}
    assert found == expected
    assert any(not mask for mask in found.values())
    assert any(255 in mask.values() for mask in found.values())
    assert any(max(max(texel) for texel in mask) >= MASK_TEXELS for mask in found.values() if mask)


def _is_in_missing_cell(texel: tuple[int, int]) -> bool:
    return min(texel) >= MASK_TEXELS


def test_the_mask_map_covers_the_loaded_cells() -> None:
    for case in _cases("canopy-map"):
        cells, size = int(case["cells"]), float(case["size"])
        assert size == cells * 4096
        for axis in "xy":
            assert float(case[f"origin_{axis}"]) == float(case[f"middle_{axis}"]) + 2048 - size / 2
        with_trees = [] if case["cells_with_trees"] == "none" else case["cells_with_trees"].split()
        assert case["used"] == str(int(bool(with_trees)))
        places = [",".join(f"{int(index) - cells / 2:g}" for index in cell.split(",")) for cell in with_trees]
        assert case["quads"] == (" ".join(places) or "none")
        assert (case["texture_width"], case["texture_height"]) == ("256", "256")


def test_the_canopy_sways_with_the_time_of_day() -> None:
    for case in _numbers("canopy-sway"):
        angle = case["game_seconds"] / 3600 * 6.28318 * 15
        step = 2 * math.pi / 512
        assert case["sway_x"] == pytest.approx(15 * math.sin(angle), abs=15 * step * 1.1)
        assert case["sway_y"] == pytest.approx(15 * math.cos(0.7 * angle), abs=15 * step * 1.1)


def test_where_a_branch_reads_the_canopy() -> None:
    scales = set()
    for case in _numbers("canopy-coordinates"):
        x = case["cosine"] * case["vertex_x"] - case["sine"] * case["vertex_y"] + case["tree_x"]
        y = case["sine"] * case["vertex_x"] + case["cosine"] * case["vertex_y"] + case["tree_y"]
        scale = case["scale"]
        assert case["canopy_u"] == pytest.approx((x / scale + case["sway_x"]) / case["canopy_scale"], abs=2e-5)
        assert case["canopy_v"] == pytest.approx((y / scale + case["sway_y"]) / case["canopy_scale"], abs=2e-5)
        assert case["mask_u"] == pytest.approx((x - case["origin_x"]) / case["size"], abs=1e-6)
        assert case["mask_v"] == pytest.approx(1 - (y - case["origin_y"]) / case["size"], abs=1e-6)
        scales.add(scale == 1)
    assert scales == {True, False}


def test_the_canopy_on_grass() -> None:
    for case in _numbers("canopy-grass"):
        assert case["canopy_u"] == pytest.approx((case["x"] + case["sway_x"]) / case["canopy_scale"], abs=2e-5)
        assert case["canopy_v"] == pytest.approx((case["y"] + case["sway_y"]) / case["canopy_scale"], abs=2e-5)
        assert case["mask_u"] == pytest.approx((case["x"] - case["origin_x"]) / case["size"], abs=1e-6)
        assert case["mask_v"] == pytest.approx(1 - (case["y"] - case["origin_y"]) / case["size"], abs=1e-6)
        for channel, colour in zip(RGB, ("red", "green", "blue"), strict=True):
            shadow = 1 + case["strength"] * case["mask"] * (case[f"canopy_{channel}"] - 1)
            light = case[f"ambient_{channel}"] + case[f"sun_{channel}"] * shadow
            assert case[colour] == pytest.approx(light * case[f"texture_{channel}"], abs=1e-6)


def test_when_shadows_are_drawn_on_a_tree() -> None:
    seen = set()
    for case in _cases("shadow-passes"):
        is_branch = case["part"] == "branch"
        canopy = (
            is_branch
            and case["indoors"] == "0"
            and case["canopy_loaded"] == "1"
            and case["mask_map_used"] == "1"
            and int(case["tier"]) >= 2
            and case["no_canopy_flag"] == "0"
            and abs(float(case["canopy_scale"])) >= 1
            and case["scene_mode"] not in ("1", "3")
        )
        actors = is_branch and case["actor_shadows_on"] == "1" and int(case["tier"]) >= 3
        assert case["canopy_shadow"] == str(int(canopy)), case
        assert int(case["actor_shadow_passes"]) == (int(case["actor_lights"]) if actors else 0), case
        seen.add((is_branch, canopy, actors))
    assert len(seen) == 5


def test_an_actors_shadow_multiplies_the_picture() -> None:
    states = {case["state"]: case["value"] for case in _cases("actor-shadow-states")}
    assert states == {
        "blending": "1",
        "source_factor": "destination colour",
        "destination_factor": "zero",
        "alpha_test": "0",
        "depth_test": "1",
        "depth_comparison": "less or equal",
        "depth_written": "0",
    }


BIASES = {"small": 0.0001953125, "large": 0.001171875}


def _clamped(value: float) -> float:
    return min(max(value, 0.0), 1.0)


def test_what_an_actors_shadow_does_to_a_branch() -> None:
    seen = set()
    for case in _numbers("actor-shadow-pixels"):
        u, v = 0.5 + 0.5 * case["projected_x"], 0.5 - 0.5 * case["projected_y"]
        away = math.dist([case[axis] for axis in "xyz"], [case[f"light_{axis}"] for axis in "xyz"])
        far = _clamped(away / (case["radius"] / 2))
        beside = 0.01 / (15 * (1 - math.sqrt(far))) if far < 1 else 1.0
        assert [case["first_u"], case["first_v"]] == pytest.approx([u, v], abs=1e-6)
        assert [case["second_u"], case["second_v"]] == pytest.approx(
            [_clamped(u + beside), _clamped(v + beside)], abs=1e-5
        )
        for name, bias in BIASES.items():
            in_shadow = all(case["depth"] - case[f"{read}_stored"] >= bias for read in ("first", "second"))
            strength = case["strength"] if in_shadow else 0.0
            for channel, colour in zip(RGB, ("red", "green", "blue"), strict=True):
                shadow = 0.6 * strength * case[f"light_{channel}"]
                shadow *= (1 - far * far) * (1 - _clamped(case["facing_away"])) * case["texture_alpha"]
                assert case[f"{colour}_{name}_bias"] == pytest.approx(1 - shadow, abs=1e-5)
            seen.add((name, in_shadow))
    assert len(seen) == 4


def test_only_actors_cast_projected_shadows() -> None:
    assert [case["casts_projected_shadow"] for case in _cases("shadow-casters")] == ["0", "1"]


ENVIRONMENT_MAPPING, EYE_ENVIRONMENT_MAPPING = "7", "17"


def test_one_flag_turns_highlights_on_and_no_new_branch_has_it() -> None:
    for case in _cases("highlight-flags"):
        assert case["set_on_a_new_branch"] == "0"
        if case["normal_map_format"] == "DXT1":
            assert case["highlights"] == str(int(case["flag_bit"] == ENVIRONMENT_MAPPING))
        else:
            assert case["highlights"] == str(int(case["flag_bit"] != EYE_ENVIRONMENT_MAPPING))
