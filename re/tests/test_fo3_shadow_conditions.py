# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""When docs/spec/fo3-tree-shadows.md says there is a shadow, Fallout 3's code draws it."""

import pytest

from libspt_re.oracle import ORACLES, read_cases


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"spt-fo3-{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def test_missing_texture_is_white() -> None:
    assert _cases("canopy-missing-texture") == [{"width": "16", "height": "16", "darkest": "255", "brightest": "255"}]


def test_random_numbers_are_seeded_with_the_clock() -> None:
    cases = _cases("canopy-seeding")
    assert all(case["same_as_seeded_with_it"] == "1" for case in cases)
    assert len({case["first"] for case in cases}) == len(cases)


def test_mask_map_is_drawn_when_asked_for() -> None:
    for case in _cases("canopy-redraw"):
        outdoors_with_path = case["indoors"] == "0" and case["worldspace_has_path"] == "1"
        assert case["drawn"] == str(int(outdoors_with_path and case["asked_for"] == "1"))


def test_moving_the_loaded_square_asks_for_the_mask_map() -> None:
    for case in _cases("canopy-moves"):
        cells = int(case["cells_wide"]) ** 2
        assert int(case["cells_loaded"]) == int(case["cells_attached"]) == cells
        assert case["mask_asked_for"] == "1"


def test_setting_stops_the_drawing_only() -> None:
    for case in _cases("canopy-setting"):
        assert case["quads"] == case["setting"]
        assert case["used_after"] == ("1" if case["setting"] == "1" else case["used_before"])


@pytest.mark.parametrize("name", ["canopy-filtering", "canopy-mask-filtering"])
def test_filtering_is_anisotropic_where_the_card_can(name: str) -> None:
    names = {"0": "linear", "1": "anisotropic"}
    for case in _cases(name):
        assert case["magnified"] == names[case["card_magnifies_anisotropic"]]
        assert case["minified"] == names[case["card_minifies_anisotropic"]]
        assert case["mipmaps"] == "linear"


def test_grass_strength_is_the_limited_setting() -> None:
    for case in _cases("canopy-grass-strength"):
        assert float(case["strength"]) == min(max(float(case["setting"]), 0.0), 1.0)


def test_only_the_players_body_turns_the_shadow_off() -> None:
    for case in _cases("canopy-new-properties"):
        assert case["non_projective_shadows"] == case["players_body_being_built"]


def test_a_placed_light_would_draw_branches() -> None:
    (branches,) = [case for case in _cases("placed-light-casters") if case["is_branches"] == "1"]
    assert branches["drawn_into_shadow_map"] == "1"


def test_one_drawing_mode_leaves_out_actors_shadows() -> None:
    assert [case["drawing_mode"] for case in _cases("actor-shadow-modes") if case["actor_shadow_passes"] == "0"] == [
        "2"
    ]
