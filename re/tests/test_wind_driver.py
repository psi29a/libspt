# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The formulas in docs/spec/spt-in-play.md (Wind in the engine) give the games' own numbers."""

import math
from collections.abc import Callable
from itertools import groupby

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import rounded

FREQUENCIES = ((0.15, 0.17), (0.25, 0.15), (0.19, 0.05), (0.15, 0.22))
SWAYING_MATRIX = 2
TABLE_SIZE = 512
TABLE_STEP, TABLE_SCALE = rounded(0.012271846644580364), rounded(81.4873275756836)

Case = dict[str, float]
Rounding = Callable[[float], float]


def _runs(name: str) -> list[list[Case]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    cases = [dict(zip(columns, row, strict=True)) for row in rows]
    runs = []
    for _, run in groupby(cases, key=lambda case: (case.get("x87_bits"), case["run"])):
        runs.append([{k: rounded(float(v)) for k, v in case.items() if k != "run"} for case in run])
    return runs


def _sine_tables() -> tuple[list[float], list[float]]:
    sines, cosines, angle = [], [], 0.0
    for _ in range(TABLE_SIZE):
        sines.append(rounded(math.sin(angle)))
        cosines.append(rounded(math.cos(angle)))
        angle = rounded(angle + TABLE_STEP)
    return sines, cosines


SINES, COSINES = _sine_tables()


def _library_sines(speed: float, i: int, phase: float, step: Rounding) -> tuple[float, float]:
    w = rounded(speed * 20.0)
    yaw, pitch = (rounded(step(rounded(f) * w) * phase) for f in FREQUENCIES[i])
    return rounded(math.sin(yaw)), rounded(math.cos(pitch))


def _table_sines(speed: float, i: int, phase: float, _step: Rounding) -> tuple[float, float]:
    w = rounded(speed * 20.0)
    yaw, pitch = (
        int(rounded(rounded(rounded(w * rounded(f)) * phase) * TABLE_SCALE)) % TABLE_SIZE for f in FREQUENCIES[i]
    )
    return SINES[yaw], COSINES[pitch]


def _check_run(cases: list[Case], sines: Callable[..., tuple[float, float]], step: Rounding, tilt: float) -> None:
    phases = [0.0] * len(FREQUENCIES)
    previous = cases[0]["speed"]
    rock_time = rustle_time = 0.0
    for case in cases:
        speed, seconds = case["speed"], case["seconds"]
        most = rounded(speed * tilt)
        sway = 0.0
        for i in range(len(FREQUENCIES)):
            phases[i] = rounded(phases[i] + seconds)
            if speed != 0:
                phases[i] = rounded(step(phases[i] * previous) / speed)
            assert case[f"phase{i}"] == phases[i]
            yaw, pitch = sines(speed, i, phases[i], step)
            if i == SWAYING_MATRIX:
                sway = rounded(abs(yaw) + abs(pitch))
            assert (case[f"yaw{i}"], case[f"pitch{i}"]) == (rounded(yaw * most), rounded(pitch * most))

        def swayed(influence: float, sway: float = sway) -> float:
            return rounded(step(step(influence * sway) * 0.5) + step(1.0 - influence))

        assert case["rock_amount_now"] == rounded(swayed(case["rock_amount"]) * speed)
        assert case["rustle_amount_now"] == rounded(swayed(case["rustle_amount"]) * speed)
        rock = rounded(step(case["rock_time_scale"] * seconds) * swayed(case["rock_speed"]))
        rustle = rounded(step(case["rustle_time_scale"] * seconds) * swayed(case["rustle_speed"]))
        rock_time, rustle_time = rounded(rock_time + rock), rounded(rustle_time + rustle)
        assert (case["rock_time"], case["rustle_time"]) == (rock_time, rustle_time)
        previous = speed


@pytest.mark.parametrize("cases", _runs("spt-wind-driver"))
def test_oblivion_wind(cases: list[Case]):
    step: Rounding = rounded if cases[0]["x87_bits"] == 24 else float
    _check_run(cases, _library_sines, step, rounded(0.61))


@pytest.mark.parametrize("cases", _runs("spt-fo3-wind-driver"))
def test_fallout3_wind(cases: list[Case]):
    _check_run(cases, _table_sines, rounded, rounded(0.61))
