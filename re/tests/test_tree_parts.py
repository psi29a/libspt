# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What docs/spec says of a grown tree's parts agrees with both games' code."""

import math

import pytest

from libspt_re.oracle import ORACLES, read_cases

GAMES = ("spt", "spt-fo3")
FORMATS_WITH_FULL_ALPHA = {"A8R8G8B8", "A8B8G8R8", "A1R5G5B5", "A4R4G4B4", "DXT3", "DXT5"}


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


@pytest.mark.parametrize("game", GAMES)
def test_only_leaves_are_alpha_tested(game: str) -> None:
    cases = _cases(f"{game}-part-alpha-test")
    assert {case["part"] for case in cases} == {"branch", "leaf"}
    for case in cases:
        assert case["alpha_test"] == str(int(case["part"] == "leaf"))
        assert case["blending"] == "0"
        assert case["drawn"] == str(int(case["lod_alpha"] != "255"))
        if case["drawn"] == "1":
            assert case["reference"] == case["lod_alpha"]


@pytest.mark.parametrize("game", GAMES)
def test_dxt1_normal_maps_bring_no_highlights(game: str) -> None:
    highlights = {
        case["normal_map_format"] for case in _cases(f"{game}-highlight-formats") if case["highlights"] == "1"
    }
    assert highlights == FORMATS_WITH_FULL_ALPHA


@pytest.mark.parametrize("game", GAMES)
def test_only_nan_normals_are_replaced(game: str) -> None:
    cases = _cases(f"{game}-spoilt-branch-vertices")
    assert len(cases) == 9
    for case in cases:
        nans = {name for name, value in case.items() if name[-2:] in ("_x", "_y", "_z") and math.isnan(float(value))}
        if case["nan_vector"] == "normal":
            assert not nans
            assert [float(case[f"normal_{axis}"]) for axis in "xyz"] == [0, 0, 1]
        else:
            assert nans == {f"{case['nan_vector']}_{case['nan_component']}"}


def test_no_shipped_tree_has_nan_tangents() -> None:
    cases = _cases("spt-branch-nans")
    assert len(cases) == 149
    assert all(case["nan_tangents"] == case["nan_binormals"] == "0" for case in cases)


def test_a_stand_in_without_its_flag_keeps_the_grown_tree_away() -> None:
    for case in _cases("spt-stand-in-replaced"):
        stays = case["stand_in"] == "1" and case["visible_when_distant"] == "0"
        assert case["attached"] == ("stand-in" if stays else "grown tree")
        assert case["asked_for_again"] == str(int(stays))


@pytest.mark.parametrize("game", GAMES)
def test_the_flip_setting_negates_v_of_drawn_branches(game: str) -> None:
    cases = _cases(f"{game}-branch-texture-flip")
    without, flipped = ([case for case in cases if case["flip"] == flip] for flip in "01")
    assert len(without) == len(flipped) == 190
    assert any(float(case["grown_v"]) == 0 for case in without)
    for before, after in zip(without, flipped, strict=True):
        assert after["grown_u"] == before["grown_u"]
        v, negated = float(before["grown_v"]), float(after["grown_v"])
        assert negated == -v
        assert math.copysign(1, negated) == -math.copysign(1, v)
        for case in (before, after):
            assert (case["drawn_u"], case["drawn_v"]) == (case["grown_u"], case["grown_v"])
