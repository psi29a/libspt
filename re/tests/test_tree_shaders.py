# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The formulas in docs/spec/tree-lighting.md agree with the games' shaders and code."""

import math
import struct
from collections.abc import Sequence

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.pixel_shaders import run_textured_shader

GAMES = ["spt", "spt-fo3"]
CLOSE = 2e-6
LEAF_CLOSE = 1e-4  # the shaders' polynomial for the rock and rustle angles isn't exactly 1 at 0
SHALLOW, SHALLOW_OFFSET = 0.2, 0.5

Vector = list[float]


class Case(dict[str, str]):
    def __getattr__(self, name: str) -> float:
        return float(self[name])

    def v(self, name: str, parts: str = "xyz") -> Vector:
        return [float(self[f"{name}_{part}"]) for part in parts]

    def rgb(self, name: str) -> Vector:
        return self.v(name, "rgb")


def _cases(name: str) -> list[Case]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [Case(zip(columns, row, strict=True)) for row in rows]


def _clamp(value: float) -> float:
    return min(max(value, 0.0), 1.0)


def _dot(a: Sequence[float], b: Sequence[float]) -> float:
    return math.fsum(x * y for x, y in zip(a, b, strict=True))


def _unit(vector: Sequence[float]) -> Vector:
    return [x / math.hypot(*vector) for x in vector]


def _minus(a: Sequence[float], b: Sequence[float]) -> Vector:
    return [x - y for x, y in zip(a, b, strict=True)]


def _fog_amount(case: Case, position: Sequence[float], has_power: bool) -> float:
    near = _clamp((case.fog_end - math.dist(position, case.v("eye"))) / (case.fog_end - case.fog_start))
    return (1 - near) ** (case.fog_power if has_power else 1.0)


def _fogged(colour: Sequence[float], fog: Sequence[float], amount: float) -> Vector:
    return [value + amount * (foggy - value) for value, foggy in zip(colour, fog, strict=True)]


def _expected_branch(case: Case, clamps: bool, is_fallout3: bool) -> Vector:
    position, frame = case.v("position"), [case.v("tangent"), case.v("binormal"), case.v("normal")]
    bump = _unit([2 * (value - 0.5) for value in case.rgb("normal_map")])
    to_eye = _unit(_minus(case.v("eye"), position))

    def in_tangent_space(vector: Sequence[float]) -> Vector:
        return _unit([_dot(axis, vector) for axis in frame])

    kind, count = case["pass"], int(case.points)
    lights = []
    if kind in ("light only", "lit", "lit and specular", "sun specular"):
        shadow = [1 + case.shadow_mask * (value - 1) if case.shadow else 1.0 for value in case.rgb("shadow_map")]
        lights.append((case.v("to_sun"), case.rgb("sun"), 1.0, shadow, case.sun_specular))
    for index in range(1, count + 1):
        offset = _minus(case.v(f"point{index}"), position)
        attenuation = max(1 - _dot(offset, offset) / float(case[f"point{index}_radius"]) ** 2, 0.0)
        lights.append((_unit(offset), case.rgb(f"point{index}"), attenuation, [1.0] * 3, 1.0))

    diffuse, specular, specular_sum = [0.0] * 3, [0.0] * 3, 0.0
    for toward, colour, attenuation, shadow, strength in lights:
        facing = _dot(bump, in_tangent_space(toward))
        half = in_tangent_space(_unit([a + b for a, b in zip(toward, to_eye, strict=True)]))
        shine = case.normal_map_a * _clamp(_dot(bump, half)) ** case.gloss
        if facing <= SHALLOW:
            shine *= max(facing + SHALLOW_OFFSET, 0.0)
        in_base_pass = kind == "lit and specular"
        shine *= strength if in_base_pass and is_fallout3 else 1.0
        for channel in range(3):
            lit = colour[channel] * _clamp(facing)
            diffuse[channel] += (min(lit, 1.0) if clamps else lit) * attenuation * shadow[channel]
            shining = shine * colour[channel] * attenuation
            shaded = shadow[channel]
            specular[channel] += _clamp(shining) * shaded if in_base_pass else _clamp(shining * shaded)
            specular_sum += shining * shaded

    if kind == "light only":
        return [*(a + b for a, b in zip(diffuse, case.rgb("ambient"), strict=True)), case.texture_a]
    if kind == "points":
        return [*(min(value, 1.0) if clamps else value for value in diffuse), 1.0]
    if kind == "sun specular":
        return [*specular, specular_sum]
    light = [max(a + b, 0.0) for a, b in zip(diffuse, case.rgb("ambient"), strict=True)]
    if clamps:
        light = [min(value, 1.0) for value in light]
    colour = [a * b * case.shade for a, b in zip(light, case.rgb("texture"), strict=True)]
    if kind == "lit and specular":
        colour = [a + b for a, b in zip(colour, specular, strict=True)]
    amount = _fog_amount(case, position, is_fallout3)
    return [*_fogged(colour, case.rgb("fog"), amount), case.texture_a * case.fade]


@pytest.mark.parametrize("game", GAMES)
def test_branches(game: str):
    for number, case in enumerate(_cases(f"{game}-branch-pixels")):
        if case["pass"] == "point specular":
            continue
        is_fallout3 = game == "spt-fo3"
        for packages in ("clamped", "high_range"):
            expected = _expected_branch(case, packages == "clamped", is_fallout3)
            where = (number, case["pass"], case["points"], case["shadow"], packages)
            assert case.v(packages, "rgba") == pytest.approx(expected, abs=CLOSE), where
        is_base = case["pass"].startswith("lit")
        drops = is_fallout3 and is_base and case.fade < 1 and case.texture_a < case.alpha_reference
        assert case.dropped == drops


@pytest.mark.parametrize("game", GAMES)
def test_point_specular(game: str):
    for case in _cases(f"{game}-branch-pixels"):
        if case["pass"] != "point specular":
            continue
        position, frame = case.v("position"), [case.v("tangent"), case.v("binormal"), case.v("normal")]
        bump = _unit([2 * (value - 0.5) for value in case.rgb("normal_map")])
        to_eye = _unit(_minus(case.v("eye"), position))
        colour, strength = [0.0] * 3, 0.0
        for index in range(1, int(case.points) + 1):
            offset = _minus(case.v(f"point{index}"), position)
            toward = _unit(offset)
            half = _unit([a + b for a, b in zip(toward, to_eye, strict=True)])
            facing = _dot(bump, _unit([_dot(axis, toward) for axis in frame]))
            shine = case.normal_map_a * _clamp(_dot(bump, _unit([_dot(axis, half) for axis in frame]))) ** case.gloss
            if facing <= SHALLOW:
                shine *= max(facing + SHALLOW_OFFSET, 0.0)
            shine *= max(1 - _dot(offset, offset) / float(case[f"point{index}_radius"]) ** 2, 0.0)
            colour = [sum_ + shine * part for sum_, part in zip(colour, case.rgb(f"point{index}"), strict=True)]
            strength += shine
        alpha = sum(colour) if case.points == 1 else _clamp(strength)
        expected = [*map(_clamp, colour), alpha]
        for packages in ("clamped", "high_range"):
            assert case.v(packages, "rgba") == pytest.approx(expected, abs=CLOSE)


def test_branch_cases_cover_every_rule():
    cases = _cases("spt-fo3-branch-pixels") + _cases("spt-branch-pixels")
    assert any(case.dropped for case in cases)
    for kind in ("lit", "points", "light only"):
        assert any(case["pass"] == kind and case.high_range_r > case.clamped_r + 0.05 for case in cases)
    assert any(case["pass"].endswith("specular") and case.clamped_r == 1 for case in cases)


@pytest.mark.parametrize("game", GAMES)
def test_leaves(game: str):
    for case in _cases(f"{game}-leaf-pixels"):
        corner = case.v("corner", "xyzw")
        position = [
            centre + case.size_factor * (corner[1] * right + corner[2] * up)
            for centre, right, up in zip(case.v("centre"), case.v("right"), case.v("up"), strict=True)
        ]
        outward = [case.normal_adjustment * part for part in _unit(corner)[:3]]
        normal = _unit([a + b for a, b in zip(outward, case.v("normal"), strict=True)])
        offset = _minus(case.v("point"), position)
        attenuation = case.points * (1 - _clamp(math.hypot(*offset) / case.point_radius) ** 2)
        from_point = [_clamp(_dot(normal, _unit(offset))) * attenuation * part for part in case.rgb("point")]
        fog_amount = _fog_amount(case, position, game == "spt-fo3") if case.fogged else 0.0
        assert case.fog_amount == pytest.approx(fog_amount, abs=LEAF_CLOSE)
        for light_name, pixel_name, dimmer in (("old_light", "old", 1.0), ("light", "new", case.sun_dimmer)):
            sun = _clamp(_dot(normal, case.v("to_sun"))) * dimmer
            light = [
                (sun * a + b) * case.shade + c
                for a, b, c in zip(case.rgb("sun"), case.rgb("ambient"), from_point, strict=True)
            ]
            assert case.rgb(light_name) == pytest.approx(light, abs=LEAF_CLOSE)
            colour = [a * b for a, b in zip(light, case.rgb("texture"), strict=True)]
            expected = [*_fogged(colour, case.rgb("fog"), fog_amount), case.texture_a]
            assert case.v(pixel_name, "rgba") == pytest.approx(expected, abs=LEAF_CLOSE)
        if game == "spt-fo3":
            assert case.multisampled_alpha == pytest.approx(2 * case.texture_a)


@pytest.mark.parametrize("game", GAMES)
def test_fronds(game: str):
    for case in _cases(f"{game}-frond-pixels"):
        position, normal = case.v("position"), case.v("normal")
        offset = _minus(case.v("point"), position)
        toward = _unit(offset) if case.points else case.v("to_sun")
        facing = _clamp(_dot(normal, toward))
        attenuation = case.points * (1 - _clamp(math.hypot(*offset) / case.point_radius) ** 2)
        if case.fogged:
            amount = _fog_amount(case, position, game == "spt-fo3")
            assert case.fog_amount == pytest.approx(amount, abs=CLOSE)
        for name, dimmer in (("old_light", 1.0), ("light", case.sun_dimmer)):
            light = [
                (facing * dimmer * sun + ambient) * vertex + facing * attenuation * point
                for sun, ambient, vertex, point in zip(
                    case.rgb("sun"), case.rgb("ambient"), case.rgb("vertex"), case.rgb("point"), strict=True
                )
            ]
            assert case.rgb(name) == pytest.approx(light, abs=CLOSE)
        newer = [a + b * case.sun_dimmer for a, b in zip(case.rgb("colour0"), case.rgb("colour1"), strict=True)]
        for name, colour in (("old_pixel", case.rgb("colour0")), ("pixel", newer)):
            textured = [a * b for a, b in zip(colour, case.rgb("texture"), strict=True)]
            expected = _fogged(textured, case.rgb("blend"), case.blend_amount if case.fogged else 0.0)
            assert case.v(name, "rgba") == pytest.approx([*expected, case.texture_a], abs=CLOSE)


@pytest.mark.parametrize("game", GAMES)
def test_attenuation_map(game: str):
    for case in _cases(f"{game}-attenuation-map"):
        across, up = (abs(texel - 63.5) / 63.5 for texel in (case.x, case.y))
        value = min(across * across + up * up, 1.0)
        assert case.value == pytest.approx(math.floor(255 * value), abs=0)
        assert case.value_on_first_tier == pytest.approx(math.floor(255 * (1 - value)), abs=1)


def _expected_package(case: Case, is_fallout3: bool) -> int:
    versions = (case.pixel_shader_version, case.vertex_shader_version)
    if min(versions) == 0:
        return 0
    if min(versions) < 2 or case.force_1x:
        return 1
    slots, driver = case.instruction_slots, case["driver"].lower()
    many = slots > 96
    high_range = 0 if not case.high_dynamic_range else 2 if case.filters_half_floats else 1
    long_shaders = min(versions) >= 3 if is_fallout3 else slots > 255
    if driver.startswith("nv"):
        return (4 if long_shaders else 3, 12 if long_shaders else 10)[high_range > 0] + (high_range == 2) if many else 5
    if driver.startswith("ati"):
        return (7 if long_shaders else 6, 16 if long_shaders else 14)[high_range > 0] + (high_range == 2) if many else 8
    return 2


@pytest.mark.parametrize("game", GAMES)
def test_shader_package(game: str):
    for case in _cases(f"{game}-shader-package"):
        assert case.package == _expected_package(case, game == "spt-fo3"), dict(case)


SAMPLER_1, TEXTURE_COORDINATES, OUTPUT = 0xA0E40801, 0xB0E40000, 0x800F0800


def test_each_sampler_has_its_own_texture():
    register_0 = 0x800F0000
    sample = [0xFFFF0200, 0x03000042, register_0, TEXTURE_COORDINATES, SAMPLER_1]
    move = [0x02000001, OUTPUT, 0x80E40000, 0x0000FFFF]
    bytecode = struct.pack("<9I", *sample, *move)
    inputs = {"t0": [0.25, 0.5, 0.0, 1.0]}
    textures = {0: lambda _at: [9.0] * 4, 1: lambda at: at}
    assert run_textured_shader(bytecode, {}, inputs, textures)["oC0"] == inputs["t0"]


@pytest.mark.parametrize(("value", "is_dropped"), [(0.0, False), (-0.5, True)])
def test_dropped_pixels(value: float, is_dropped: bool):
    bytecode = struct.pack("<4I", 0xFFFF0200, 0x01000041, TEXTURE_COORDINATES | 0xF0000, 0x0000FFFF)
    result = run_textured_shader(bytecode, {}, {"t0": [1.0, value, 1.0, 1.0]}, {})
    assert ("discarded" in result) == is_dropped
