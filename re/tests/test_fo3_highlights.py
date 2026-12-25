# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The highlight's fade and the alpha reference of docs/spec/tree-lighting.md agree with Fallout 3's code."""

import math

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import rounded


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _distance(case: dict[str, float]) -> float:
    x, y, z = (rounded(rounded(case[f"centre_{axis}"]) - rounded(case[f"camera_{axis}"])) for axis in "xyz")
    squared = rounded(rounded(rounded(y * y) + rounded(x * x)) + rounded(z * z))
    return rounded(rounded(math.sqrt(squared)) - rounded(case["radius"]))


def _fade(distance: float, start: float, end: float) -> float:
    if end <= 0 or distance < start:
        return 1.0
    if distance >= end:
        return 0.0
    return rounded(1 - min(rounded(rounded(distance - start) / rounded(end - start)), 1.0))


def test_highlights_fade_with_distance() -> None:
    seen = set()
    for row in _cases("spt-fo3-highlight-fade"):
        measured = row.pop("distance")
        case = {name: float(value) for name, value in row.items()}
        distance = _distance(case)
        assert (
            measured == "not measured" if case["start"] + case["range"] <= 0 else rounded(float(measured)) == distance
        )
        fade = _fade(distance, case["start"], case["start"] + case["range"])
        assert rounded(case["fade"]) == fade
        for factor in ("sun_in_one_pass", "sun_apart", "point_apart"):
            assert case[factor] == case["fade"], factor
        assert case["point_in_one_pass"] == 1
        seen.add("none" if fade == 1 else "gone" if fade == 0 else "between")
    assert seen == {"none", "gone", "between"}


def test_highlights_stop_at_the_end_of_the_fade() -> None:
    seen = set()
    for row in _cases("spt-fo3-highlight-passes"):
        case = {name: float(value) for name, value in row.items()}
        end = case["start"] + case["range"]
        drawn = end == 0 or rounded(case["distance"]) < end
        assert case["highlights_drawn"] == drawn, case
        in_one_pass = case["points"] < 2
        assert (case["passes_without_highlights"] == 1) == in_one_pass
        assert (case["passes"] > case["passes_without_highlights"]) == (drawn and not in_one_pass)
        seen.add((drawn, in_one_pass))
    assert len(seen) == 4


def test_a_fading_branch_keeps_only_opaque_pixels() -> None:
    for case in _cases("spt-fo3-fading-branches"):
        assert case["alpha_reference"] == "1"
        drops = float(case["fade"]) < 1 and int(case["texture_alpha_byte"]) < 255
        assert case["dropped"] == str(int(drops)), case
