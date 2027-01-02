# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The choice of lamps in docs/spec/tree-lighting.md agrees with both games' code."""

from __future__ import annotations

import math
from itertools import groupby

import pytest

from libspt_re.oracle import ORACLES, read_cases

GAMES = ("spt", "spt-fo3")


def _cases(name: str) -> list[dict[str, float]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, map(float, row), strict=True)) for row in rows]


def _apart(case: dict[str, float], other: str) -> float:
    return math.dist([case[axis] for axis in "xyz"], [case[f"{other}_{axis}"] for axis in "xyz"])


@pytest.mark.parametrize("game", GAMES)
def test_lamps_fade_with_the_distance_to_their_edge(game: str) -> None:
    seen = set()
    for case in _cases(f"{game}-lamp-fade"):
        distance = _apart(case, "camera") - case["radius"]
        if case["end"] == 0 or distance < case["start"]:
            fade = 1.0
        else:
            fade = max(1 - (distance - case["start"]) / (case["end"] - case["start"]), 0.0)
        assert case["fade"] == pytest.approx(fade, abs=2e-6)
        assert case["lit"] == (case["end"] == 0 or distance <= case["end"])
        seen.add("full" if fade == 1 else "gone" if fade == 0 else "between")
    assert seen == {"full", "gone", "between"}


@pytest.mark.parametrize("game", GAMES)
def test_lamps_outside_the_view_are_left_out(game: str) -> None:
    for case in _cases(f"{game}-lamp-view"):
        inside = sum(case[axis] * case[f"plane_{axis}"] for axis in "xyz") - case["plane_distance"]
        assert case["lit"] == (inside > -case["radius"] + 1e-3)


@pytest.mark.parametrize("game", GAMES)
def test_an_objects_lamps_are_sorted_by_distance_over_radius(game: str) -> None:
    brightest_first = []
    for _, group in groupby(_cases(f"{game}-lamp-order"), key=lambda case: case["object"]):
        lamps = list(group)
        for lamp in lamps:
            to_edge = _apart(lamp, "object") - lamp["object_radius"]
            lamp["score"] = to_edge / lamp["radius"]
            assert lamp["reaches"] == (to_edge < lamp["radius"])
        by_score = sorted(lamps, key=lambda lamp: (lamp["score"], lamp["added"]))
        assert [lamp["place"] for lamp in by_score] == list(range(len(lamps)))
        brightest_first.append(by_score[0]["brightness"] == max(lamp["brightness"] for lamp in lamps))
    assert not all(brightest_first)
