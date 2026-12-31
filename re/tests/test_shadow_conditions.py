# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""When docs/spec/tree-shadows.md says there is a shadow, Oblivion's code draws it."""

import pytest

from libspt_re.oracle import ORACLES, read_cases

CLOSE = 1e-6


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def test_missing_pattern_is_white() -> None:
    assert _cases("spt-canopy-missing-pattern") == [
        {"width": "16", "height": "16", "darkest": "255", "brightest": "255"}
    ]


def test_random_numbers_are_seeded_once_with_the_time() -> None:
    first, *others = _cases("spt-canopy-seeding")
    assert first["seeded_with"] == first["seconds_on_the_clock"]
    assert all(case["seeded_with"] == "" for case in others)


def test_grass_strength_is_the_limited_setting() -> None:
    for case in _cases("spt-canopy-grass-strength"):
        assert float(case["strength"]) == min(max(float(case["setting"]), 0.0), 1.0)


def test_grass_has_the_shadow_when_branches_do() -> None:
    branches = [case for case in _cases("spt-canopy-chosen") if case["what"] == "tree branch"]
    grass = _cases("spt-canopy-grass-chosen")
    assert grass == [{name: value for name, value in case.items() if name != "what"} for case in branches]


def test_drawn_mask() -> None:
    cells_on_a_side = 3
    places = {
        "the south-west cell": [(0, 0)],
        "the south-east cell": [(2, 0)],
        "the north-west cell": [(0, 2)],
        "three cells": [(0, 1), (1, 1), (2, 2)],
    }
    drawn: dict[str, list[tuple[int, int]]] = {name: [] for name in places}
    for case in _cases("spt-canopy-drawn-mask"):
        assert case["still_to_be_drawn"] == "0"
        assert case["shadow_on"] == str(int(case["masks_in"] != "no cell"))
        if case["masks_in"] == "no cell":
            assert case["squares_drawn"] == "0"
            continue
        assert [float(case[f"background_{colour}"]) for colour in ("red", "green", "blue")] == [0, 0, 0]
        west, east, south, north = (float(case[at]) for at in ("u_west", "u_east", "v_south", "v_north"))
        column, row = round(west * cells_on_a_side), round((1 - south) * cells_on_a_side)
        assert [west, east] == pytest.approx([column / cells_on_a_side, (column + 1) / cells_on_a_side], abs=CLOSE)
        assert [south, north] == pytest.approx([1 - row / cells_on_a_side, 1 - (row + 1) / cells_on_a_side], abs=CLOSE)
        drawn[case["masks_in"]].append((column, row))
    assert drawn == places


def test_mask_is_drawn_when_asked_for_outdoors() -> None:
    for case in _cases("spt-canopy-redraw"):
        assert case["drawn"] == str(int(case["asked_for"] == "1" and case["indoors"] == "0"))


def test_main_thread_marks_the_mask_without_asking_for_it_again() -> None:
    for case in _cases("spt-canopy-placing"):
        on_main_thread = case["main_thread"] == "1"
        assert (int(case["texels_marked"]) > 0) == on_main_thread
        assert case["queued_for_later"] == str(int(not on_main_thread))
        assert case["mask_asked_for_again"] == "0"


def test_everything_is_filtered_linearly() -> None:
    for case in _cases("spt-canopy-filtering"):
        assert {case[part] for part in ("magnified", "minified", "mipmaps")} == {"linear"}


def test_setting_turns_the_shadow_off() -> None:
    for case in _cases("spt-canopy-setting"):
        assert case["shadow_on"] == str(int(case["setting"] == "1" and int(case["card_tier"]) > 1))


def test_trees_cast_nothing() -> None:
    architecture, actors = {"ACTI", "DOOR", "STAT"}, {"NPC_", "CREA"}
    cases = _cases("spt-shadow-casters")
    assert "TREE" in {case["record"] for case in cases}
    for case in cases:
        is_architecture, is_actor = case["record"] in architecture, case["record"] in actors
        assert case["neither_setting"] == "0"
        assert case["actors_only"] == str(int(is_actor))
        assert case["architecture_only"] == str(int(is_architecture))
        assert case["both"] == str(int(is_actor or is_architecture))


def test_received_shadow() -> None:
    for case in _cases("spt-received-shadow-chosen"):
        received = case["part"] == "branches" and int(case["card_tier"]) > 2 and case["shadows_on"] == "1"
        assert int(case["shadow_passes"]) == received * int(case["shadow_lights"])


def test_received_shadow_multiplies() -> None:
    states = {case["state"]: case["value"] for case in _cases("spt-received-shadow-states")}
    assert states["blending"] == "1"
    assert states["source_factor"] == "destination colour"
    assert states["destination_factor"] == "zero"
    assert states["alpha_test"] == states["depth_written"] == "0"
    assert states["depth_test"] == "1"


def test_first_lamp_that_shines() -> None:
    for case in _cases("spt-first-lamp"):
        kinds = case["lamps_in_the_list"].split()
        assert case["taken"] == str(kinds.index("plain") + 1 if "plain" in kinds else 0)
