# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The point light on grass in docs/spec/tree-shadows.md is what Oblivion's code and shaders give."""

import pytest

from libspt_re.oracle import ORACLES, read_cases

SHADERS_OWN_FACTOR = 0.4


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def test_grass_has_a_lamp_only_with_the_setting():
    for case in _rows("spt-grass-lamp-choice"):
        drawn = case["bGrassPointLighting"] == "1" and case["lamps"] == "1"
        assert case["lamp_drawn"] == str(int(drawn))


def test_lamp_on_grass():
    lit = 0
    for case in _rows("spt-grass-lamp"):
        lamp, tip = ([float(case[f"{of}_{axis}"]) for axis in "xyz"] for of in ("lamp", "tip"))
        squared = sum((a - b) ** 2 for a, b in zip(lamp, tip, strict=True)) / float(case["radius"]) ** 2
        reach = SHADERS_OWN_FACTOR * max(1 - squared, 0)
        lit += reach > 0
        for channel in "rgb":
            expected = reach * float(case[f"lamp_{channel}"])
            assert float(case[f"light_{channel}"]) == pytest.approx(expected, abs=1e-5)
    assert lit > 20
