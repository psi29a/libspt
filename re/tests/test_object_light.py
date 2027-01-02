# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Ordinary objects in Oblivion are lit as docs/spec/object-lighting.md says."""

import pytest

from libspt_re.object_light import BRANCH, PLAIN
from libspt_re.oracle import ORACLES, read_cases


def cases(name):
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def expected_passes(lamps, highlights, fade, sun_colour, sun_highlight_colour):
    sun_is_shiny = highlights and fade > 0 and sun_highlight_colour > 0
    in_one_go = sun_is_shiny and fade == 1 and lamps < 2
    if in_one_go:
        return ["lit with highlights" if not lamps else "lit by a lamp with highlights"]
    passes = ["lit"] if not lamps else ["lit by a lamp"]
    if lamps >= 2:
        passes = ["light of two lamps", *["more lamps"] * (lamps > 2), "texture"]
    if highlights and fade > 0:
        passes += ["highlight of one light"] * (lamps + (sun_is_shiny and sun_colour > 0))
    return passes + ["fog"] * (lamps >= 2 or (highlights and fade > 0))


def test_passes_follow_the_rule_and_are_those_of_a_branch():
    for case in cases("object-light-passes"):
        given = expected_passes(
            int(case["lamps"]),
            bool(int(case["highlights"])),
            *(float(case[of]) for of in ("highlight_fade", "sun_colour", "sun_highlight_colour")),
        )
        assert case["passes"] == "; ".join(given), case


def test_every_case_is_there_for_both():
    lamps, highlights, fades, suns = 5, 2, 3, 4
    whats = [case["what"] for case in cases("object-light-passes")]
    assert whats.count(PLAIN) == whats.count(BRANCH) == lamps * highlights * fades * suns


def test_emissive_is_added_to_the_ambient_light():
    for case in cases("object-light-material"):
        value = {of: float(number) for of, number in case.items()}
        factor = value["emissive_factor_indoors" if value["indoors"] else "emissive_factor_outdoors"]
        light = value["ambient_light"] + value["emissive"] * (factor if value["high_range"] else 1)
        if value["emissive"] and not value["high_range"]:
            light = min(light, 1.0)
        assert value["ambient_given"] == pytest.approx(light)
        assert value["glossiness_given"] == value["glossiness"]
        assert value["colours_used"] == value["has_colours"]


def test_a_rooms_fog_is_the_colour_that_switches_the_suns_highlight():
    for case in cases("object-light-room-highlight"):
        for channel in "rgb":
            assert float(case[f"light_{channel}"]) == pytest.approx(int(case[f"record_sun_{channel}"]) / 255)
            assert float(case[f"light_highlight_{channel}"]) == pytest.approx(int(case[f"record_fog_{channel}"]) / 255)
