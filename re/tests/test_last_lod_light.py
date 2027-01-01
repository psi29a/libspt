# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The billboard a grown tree becomes is lit as docs/spec/spt-in-play.md says, in both games."""

import math

import pytest

from libspt_re.oracle import ORACLES, read_cases

FLAT_NORMAL_MAP_ERROR = 0.005  # its red and green are 128, not 127.5, so it leans 0.3 degrees


@pytest.mark.parametrize("name", ["spt-last-lod-light", "spt-fo3-last-lod-light"])
def test_gets_less_sun_only_without_lamps(name):
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    for row in rows:
        case = dict(zip(columns, row, strict=True))
        lamps, height, ambient, sun = (float(case[of]) for of in ("black_lamps", "height", "ambient", "sun"))
        share = 0.85 if case["what"] == "billboard" and not lamps else 1.0
        light = ambient + share * max(math.sin(math.radians(height)), 0.0) * sun
        assert float(case["light_high_range"]) == pytest.approx(light, abs=FLAT_NORMAL_MAP_ERROR)
        assert float(case["light_clamped"]) == pytest.approx(min(light, 1.0), abs=FLAT_NORMAL_MAP_ERROR)
