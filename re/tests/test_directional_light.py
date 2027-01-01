# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The light's direction in docs/spec/tree-lighting.md is the one both games' code gave."""

import math

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.spt_models import rounded

DAY = 24.0


SKY_CLOSE = 1e-3
COLOUR_CLOSE = 1e-5


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _travel(case: dict[str, str]) -> list[float]:
    return [float(case[f"travel_{axis}"]) for axis in "xyz"]


def _room_light(around: int, up: int) -> list[float]:
    a, u = (rounded(rounded(angle % 2**32) * math.radians(1)) for angle in (around, up))
    return [math.cos(a) * math.cos(u), -math.sin(a) * math.cos(u), math.sin(u)]


@pytest.mark.parametrize("name", ["spt-room-light", "spt-fo3-room-light"])
def test_room(name: str) -> None:
    for case in _cases(name):
        around, up = int(case["angle_around"]), int(case["angle_up"])
        if min(around, up) >= 0:
            assert _travel(case) == pytest.approx(_room_light(around, up), abs=1e-6)


@pytest.mark.parametrize("name", ["spt-room-light", "spt-fo3-room-light"])
def test_every_small_negative_angle_is_the_same(name: str) -> None:
    ups = [_travel(case)[2] for case in _cases(name) if int(case["angle_up"]) < 0]
    assert len(ups) >= 3
    assert ups == [ups[0]] * len(ups)


def test_template() -> None:
    for case in _cases("spt-fo3-room-light-template"):
        source = "template" if case["taken_from_template"] == "1" else "angle"
        expected = _room_light(int(case[f"{source}_around"]), int(case[f"{source}_up"]))
        assert _travel(case) == pytest.approx(expected, abs=1e-6)


def _sunlight(case: dict[str, str], rise: float, fall: float) -> list[float]:
    x, y, z, fading, hour = (float(case[n]) for n in ("extreme_x", "extreme_y", "extreme_z", "fading_time", "hour"))
    start, end = rise - fading / 2, fall + fading / 2
    if start < hour < end:
        return [x * (1 - 2 * (hour - start) / (end - start)), y, z]
    since_dusk = hour - end if hour >= end else hour + DAY - end
    return [x * (2 * since_dusk / (DAY - (end - start)) - 1), y, z]


def test_oblivion_sunlight() -> None:
    for case in _cases("spt-sunlight"):
        expected = _sunlight(case, int(case["sunrise_begin"]) / 6, int(case["sunset_end"]) / 6)
        assert _travel(case) == pytest.approx(expected, abs=1e-3)


def test_fallout3_sunlight() -> None:
    for case in _cases("spt-fo3-sunlight"):
        rise, fall = ((int(case[f"{t}_begin"]) + int(case[f"{t}_end"])) / 12 for t in ("sunrise", "sunset"))
        x, y, z = _sunlight(case, rise, fall)
        length = math.hypot(x, y, z)
        assert _travel(case) == pytest.approx([-x / length, y / length, z / length], abs=1e-5)


FARTHEST_FOG = 163840.0
FOG_START_SHARE = 0.17000001668930054


def _room_fog(start: float, end: float) -> list[float]:
    end = end if 0 < end <= FARTHEST_FOG else FARTHEST_FOG
    return [start if 0 < start <= end else rounded(FOG_START_SHARE * end), end]


@pytest.mark.parametrize("name", ["spt-room-fog", "spt-fo3-room-fog"])
def test_room_fog(name: str) -> None:
    for case in _cases(name):
        expected = _room_fog(float(case["record_start"]), float(case["record_end"]))
        assert [rounded(float(case["start"])), rounded(float(case["end"]))] == expected


NEAR_DISTANCE = 10.0


def test_fog_without_distant_land_is_scaled_to_the_view_distance() -> None:
    for case in _cases("spt-fog-without-distant-land"):
        nearest, farthest, share, start, end = (
            float(case[name]) for name in ("view_min", "view_max", "view_share", "weather_start", "weather_end")
        )
        if not int(case["distant_land"]):
            view_distance = nearest + share * (farthest - nearest)
            scale = (view_distance - NEAR_DISTANCE) / (end - NEAR_DISTANCE)
            start, end = NEAR_DISTANCE + scale * (start - NEAR_DISTANCE), view_distance
        assert [float(case["start"]), float(case["end"])] == pytest.approx([start, end], rel=1e-5, abs=0.01)


@pytest.mark.parametrize("name", ["spt-sun-in-sky", "spt-fo3-sun-in-sky"])
def test_sun_in_sky(name: str) -> None:
    for case, light in zip(_cases(name), _cases(name.replace("sun-in-sky", "sunlight")), strict=True):
        assert case["hour"] == light["hour"]
        travel_x, travel_y, _ = _travel(light)
        east, north = -travel_x / travel_y * float(case["extreme_y"]), float(case["extreme_y"])
        expected = [east, north, abs(float(case["extreme_x"])) - abs(east)]
        assert [float(case[f"sky_{axis}"]) for axis in "xyz"] == pytest.approx(expected, abs=SKY_CLOSE)


def _colour_shares(extension: float, times: list[float], hour: float) -> dict[str, float]:
    dawn, morning, evening, dusk = times[0] - extension, times[1], times[2], times[3] + extension
    shares = dict.fromkeys(("sunrise", "day", "sunset", "night"), 0.0)
    for start, end, twilight, before, after in (
        (dawn, morning, "sunrise", "night", "day"),
        (evening, dusk, "sunset", "day", "night"),
    ):
        if start < hour < end:
            half = (end - start) / 2
            shares[twilight] = 1 - abs(hour - start - half) / half
            shares[after if hour >= start + half else before] = 1 - shares[twilight]
            return shares
    shares["day" if morning <= hour <= evening else "night"] = 1.0
    return shares


@pytest.mark.parametrize("name", ["spt-sunlight-mix", "spt-fo3-sunlight-mix"])
def test_sunlight_while_a_weather_arrives(name: str) -> None:
    for case in _cases(name):
        shares = _colour_shares(0.5, [6, 10, 16, 20], float(case["hour"]))
        for i, part in enumerate(("red", "green", "blue")):
            new, old = (
                sum(share * int(case[f"{which}_{time}"].split()[i]) / 255 for time, share in shares.items())
                for which in ("new", "old")
            )
            arrived = float(case["arrived"])
            assert float(case[part]) == pytest.approx(arrived * new + (1 - arrived) * old, abs=COLOUR_CLOSE)


@pytest.mark.parametrize("name", ["spt-sunlight-colour", "spt-fo3-sunlight-colour"])
def test_sunlight_colour(name: str) -> None:
    for case in _cases(name):
        times = [int(case[time]) / 6 for time in ("sunrise_begin", "sunrise_end", "sunset_begin", "sunset_end")]
        expected = _colour_shares(float(case["extension"]), times, float(case["hour"]))
        assert {part: float(case[part]) for part in expected} == pytest.approx(expected, abs=COLOUR_CLOSE)
