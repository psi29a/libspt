# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Light branches, leaves and fronds with both games' own shaders, and run the games' choice of shader package.

    uv run --project re spt-tree-shader-oracles

Every distinct build of a shader among the packages of a kind has to give the
same picture, or this stops. notes/tree-lighting.md says what each address and
shader is.
"""

from __future__ import annotations

import math
import random
from collections.abc import Callable, Iterator, Mapping, Sequence
from dataclasses import dataclass, field

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_ESI

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases
from libspt_re.pixel_shaders import Texture, named_registers, run_textured_shader
from libspt_re.shaders import Vector, read_package

SAME = 1e-9  # two builds of a shader may round differently in our doubles
CLAMPED_PACKAGES = range(2, 10)
HIGH_RANGE_PACKAGES = range(10, 20)
CASES_PER_PASS = 14
SHARE_WITH_HIGHLIGHT = 0.5
TREE_GLOSSINESS = 4.0

Builds = dict[str, list[bytes]]  # by shader name, the distinct bytecodes
Rows = list[list[Value]]


@dataclass(frozen=True)
class Pass:
    """One way to draw a branch: what it adds up, and the shaders of each game that do it."""

    kind: str
    points: int
    shadow: bool
    vertex: int
    pixel: int

    @property
    def has_sun(self) -> bool:
        return self.kind not in ("points", "point specular")


def _passes(numbers: str) -> list[Pass]:
    passes = []
    for line in numbers.strip().splitlines():
        kind, points, shadow, vertex, pixel = (part.strip() for part in line.split(","))
        passes.append(Pass(kind, int(points), shadow == "shadow", int(vertex), int(pixel)))
    return passes


OBLIVION_PASSES = _passes(
    """
    light only, 1, , 2000, 2027
    light only, 1, shadow, 2001, 2029
    light only, 2, , 2002, 2031
    light only, 2, shadow, 2003, 2033
    lit, 0, , 2004, 2000
    lit, 0, shadow, 2005, 2003
    lit, 1, , 2006, 2009
    lit, 1, shadow, 2007, 2012
    lit and specular, 0, , 2008, 2015
    lit and specular, 0, shadow, 2009, 2018
    lit and specular, 1, , 2010, 2021
    points, 2, , 2012, 2035
    points, 3, , 2013, 2036
    sun specular, 0, , 2014, 2037
    sun specular, 0, shadow, 2015, 2039
    point specular, 1, , 2016, 2041
    """
)
FALLOUT3_PASSES = _passes(
    """
    light only, 1, , 2000, 2037
    light only, 1, shadow, 2001, 2039
    light only, 2, , 2002, 2041
    light only, 2, shadow, 2003, 2043
    lit, 0, , 2004, 2000
    lit, 0, shadow, 2005, 2005
    lit, 1, , 2006, 2011
    lit, 1, shadow, 2007, 2014
    lit and specular, 0, , 2008, 2017
    lit and specular, 0, shadow, 2009, 2020
    lit and specular, 1, , 2010, 2023
    lit and specular, 1, shadow, 2011, 2026
    points, 2, , 2012, 2045
    points, 3, , 2013, 2046
    sun specular, 0, , 2014, 2047
    sun specular, 0, shadow, 2015, 2049
    point specular, 1, , 2016, 2051
    point specular, 2, , 2017, 2053
    point specular, 3, , 2018, 2055
    """
)


@dataclass(frozen=True)
class GameShaders:
    name: str
    prefix: str  # of the oracle tables
    exe: GameExe
    passes: list[Pass]
    has_transparency_multisampling: bool

    def builds(self, packages: range) -> Builds:
        builds: Builds = {}
        for number in packages:
            path = self.exe.path.parent / "Data" / "Shaders" / f"shaderpackage{number:03}.sdp"
            if not path.exists():
                continue
            for name, bytecode in read_package(path):
                known = builds.setdefault(name, [])
                if bytecode not in known:
                    known.append(bytecode)
        return builds


@dataclass
class Bindings:
    """What the game would have set: values by the names the shaders' own tables use."""

    constants: dict[str, Sequence[Sequence[float]]] = field(default_factory=dict)
    textures: dict[str, Texture] = field(default_factory=dict)

    def run(self, bytecode: bytes, inputs: Mapping[str, Sequence[float]]) -> dict[str, Vector]:
        constants: dict[int, Sequence[float]] = {}
        textures: dict[int, Texture] = {}
        for name, (first, count) in named_registers(bytecode).items():
            if name in self.textures:
                textures[first] = self.textures[name]
                continue
            values = self.constants[name]
            if len(values) < count:
                raise ValueError(f"{name} takes {count} registers, there are values for {len(values)}")
            constants.update({first + index: value for index, value in enumerate(values[:count])})
        return run_textured_shader(bytecode, constants, inputs, textures)


def _same(results: Sequence[Mapping[str, Vector]], registers: Sequence[str]) -> Mapping[str, Vector]:
    first = results[0]
    for other in results[1:]:
        if ("discarded" in first) != ("discarded" in other):
            raise ValueError("builds of a shader disagree about dropping a pixel")
        for register in registers:
            if any(abs(a - b) > SAME for a, b in zip(first[register], other[register], strict=True)):
                raise ValueError(f"builds of a shader disagree: {first[register]} and {other[register]}")
    return first


def _to_pixel_inputs(vertex: Mapping[str, Vector]) -> dict[str, Vector]:
    """What the rasteriser hands on for a triangle whose corners are all alike."""
    inputs = {f"t{index}": vertex[f"oT{index}"] for index in range(8) if f"oT{index}" in vertex}
    for index in range(2):
        if f"oD{index}" in vertex:
            inputs[f"v{index}"] = [min(max(value, 0.0), 1.0) for value in vertex[f"oD{index}"]]
    return inputs


def _attenuation(coordinates: Vector) -> list[float]:
    """The attenuation texture without its 128 steps (attenuation_map has those)."""
    return [min((2 * coordinates[0] - 1) ** 2 + (2 * coordinates[1] - 1) ** 2, 1.0)] * 4


def _constant_texture(texel: Sequence[float]) -> Texture:
    return lambda _coordinates: texel


def _rounded(values: Sequence[float]) -> list[float]:
    return [round(value, 3) for value in values]


def _random_direction(generator: random.Random) -> list[float]:
    while True:
        vector = [generator.uniform(-1, 1) for _ in range(3)]
        if 0.1 < math.hypot(*vector) < 1:
            return [x / math.hypot(*vector) for x in vector]


def _cross(a: Sequence[float], b: Sequence[float]) -> list[float]:
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def _projection_with_eye_at(eye: Sequence[float]) -> list[list[float]]:
    """Its first three rows give a vector as long as the distance to the eye, which is what fog uses."""
    return [[float(row == column) for column in range(3)] + [-eye[row]] for row in range(3)] + [[0.0, 0.0, 0.0, 1.0]]


STILL = [[0.0] * 4] * 48
XYZ, RGB = "xyz", "rgb"


def _columns(names: Sequence[str]) -> list[str]:
    """ "sun:xyz" is three columns, "gloss" one."""
    columns = []
    for name in names:
        stem, _, parts = name.partition(":")
        columns += [f"{stem}_{part}" for part in parts] if parts else [stem]
    return columns


class Case(dict[str, float]):
    def vector(self, name: str, parts: str = XYZ) -> list[float]:
        return [self[f"{name}_{part}"] for part in parts]


COMMON_LIGHT = ["ambient:rgb", "sun:rgb", "to_sun:xyz", "eye:xyz", "fog_start", "fog_end", "fog_power", "fog:rgb"]
BRANCH_INPUTS = _columns(
    [
        *("position:xyz", "tangent:xyz", "binormal:xyz", "normal:xyz", "shade"),
        *COMMON_LIGHT,
        *("fade", "alpha_reference", "sun_specular", "gloss"),
        *(f"point{index}{part}" for index in (1, 2, 3) for part in (":xyz", "_radius", ":rgb")),
        *("texture:rgba", "normal_map:rgba", "shadow_map:rgb", "shadow_mask"),
    ]
)
BRANCH_COLUMNS = [
    *("pass", "points", "shadow"),
    *BRANCH_INPUTS,
    "dropped",
    *_columns(["clamped:rgba", "high_range:rgba"]),
]


def _common_light(generator: random.Random, position: Sequence[float]) -> list[float]:
    uniform = generator.uniform
    fog_start = uniform(-500, 1500)
    return [
        *(uniform(0, 0.5) for _ in RGB),
        *(uniform(0, 1.6) for _ in RGB),
        *_random_direction(generator),
        *(axis + uniform(-900, 900) for axis in position),
        *(fog_start, fog_start + uniform(500, 4000), uniform(0.3, 1.5)),
        *(uniform(0, 1) for _ in RGB),
    ]


def _point(generator: random.Random, position: Sequence[float]) -> list[float]:
    uniform = generator.uniform
    direction, distance = _random_direction(generator), uniform(20, 400)
    return [
        *(axis + distance * part for axis, part in zip(position, direction, strict=True)),
        uniform(200, 700),
        *(uniform(0, 1.6) for _ in RGB),
    ]


def branch_case(generator: random.Random) -> Case:
    uniform = generator.uniform
    position = [uniform(-100, 100) for _ in XYZ]
    normal, other = _random_direction(generator), _random_direction(generator)
    tangent = _cross(normal, other)
    tangent = [x / math.hypot(*tangent) for x in tangent]
    frame = [*tangent, *_cross(normal, tangent), *normal]
    values = [
        *(*position, *frame, uniform(0, 1)),
        *_common_light(generator, position),
        *(
            generator.choice((1.0, 1.0, uniform(0, 1))),
            uniform(0, 0.6),
            uniform(0, 1),
            generator.choice((TREE_GLOSSINESS, uniform(5, 80))),
        ),
        *(value for _ in range(3) for value in _point(generator, position)),
        *(uniform(0, 1) for _ in "rgba"),
        *(uniform(0.3, 0.7), uniform(0.3, 0.7), uniform(0.7, 1), uniform(0, 1)),
        *(uniform(0, 1) for _ in range(4)),
    ]
    case = Case(zip(BRANCH_INPUTS, _rounded(values), strict=True))
    case.update(zip(BRANCH_INPUTS[len(position) :], (round(value, 8) for value in frame), strict=False))
    if generator.random() < SHARE_WITH_HIGHLIGHT:
        _show_highlight(generator, case)
    return case


def _show_highlight(generator: random.Random, case: Case) -> None:
    """Put the eye about where the sun, or the first point light, is mirrored, and brighten both."""
    position, normal = case.vector("position"), case.vector("normal")
    light = case.vector("to_sun")
    if generator.random() < 0.5:
        light = [a - b for a, b in zip(case.vector("point1"), position, strict=True)]
        light = [part / math.hypot(*light) for part in light]
    along = 2 * math.fsum(a * b for a, b in zip(light, normal, strict=True))
    for axis, part, across, at in zip(XYZ, normal, light, position, strict=True):
        case[f"eye_{axis}"] = round(at + 500 * (along * part - across) + generator.uniform(-60, 60), 3)
    case.update(normal_map_r=0.51, normal_map_g=0.48, normal_map_b=0.98, normal_map_a=0.95)
    for channel in RGB:
        case[f"sun_{channel}"] = round(case[f"sun_{channel}"] + 1.0, 3)
        case[f"point1_{channel}"] = round(case[f"point1_{channel}"] + 1.0, 3)


def _light_constants(case: Case) -> dict[str, Sequence[Sequence[float]]]:
    return {
        "ModelViewProj": _projection_with_eye_at(case.vector("eye")),
        "WindMatrices": STILL,
        "EyePosition": [[*case.vector("eye"), 1.0]],
        "FogParam": [[case["fog_end"], case["fog_end"] - case["fog_start"], case["fog_power"], 0.0]],
        "FogColor": [[*case.vector("fog", RGB), 1.0]],
    }


def branch_bindings(case: Case, drawn: Pass) -> Bindings:
    sun = [*case.vector("to_sun"), case["sun_specular"]]
    points = [[*case.vector(f"point{index}"), case[f"point{index}_radius"]] for index in (1, 2, 3)]
    point_colours = [[*case.vector(f"point{index}", RGB), 1.0] for index in (1, 2, 3)]
    if drawn.has_sun:
        points = [sun, *points]
        point_colours = [[*case.vector("sun", RGB), 1.0], *point_colours]
    unshadowed_everywhere = [[0.0, 0.0, 0.0, 1.0]] * 4
    return Bindings(
        {
            **_light_constants(case),
            "LightDirection": [sun],
            "LightPosition": points,
            "LightData": points,
            "PSLightColor": point_colours,
            "AmbientColor": [[*case.vector("ambient", RGB), case["fade"]]],
            "EmittanceColor": [[0.0] * 4],
            "Toggles": [[1.0, 1.0, case["gloss"], case["alpha_reference"]]],
            "ShadowProj": unshadowed_everywhere,
            "ShadowProjData": unshadowed_everywhere,
            "ShadowProjTransform": unshadowed_everywhere,
        },
        {
            "BaseMap": _constant_texture(case.vector("texture", "rgba")),
            "NormalMap": _constant_texture(case.vector("normal_map", "rgba")),
            "AttenuationMap": _attenuation,
            "ShadowMap": _constant_texture([*case.vector("shadow_map", RGB), 1.0]),
            "ShadowMaskMap": _constant_texture([case["shadow_mask"]] * 4),
        },
    )


def draw_branch(builds: Builds, drawn: Pass, case: Case) -> Mapping[str, Vector]:
    bindings = branch_bindings(case, drawn)
    vertex = {
        "v0": [*case.vector("position"), 1.0],
        "v1": [*case.vector("tangent"), 0.0],
        "v2": [*case.vector("binormal"), 0.0],
        "v3": [*case.vector("normal"), 0.0],
        "v4": [0.5, 0.5, 0.0, 1.0],
        "v5": [0.0, 0.0, case["shade"], 0.0],
    }
    results = [
        bindings.run(pixel_shader, _to_pixel_inputs(bindings.run(vertex_shader, vertex)))
        for vertex_shader in builds[f"STB{drawn.vertex}.vso"]
        for pixel_shader in builds[f"SLS{drawn.pixel}.pso"]
    ]
    return _same(results, ["oC0"])


def branch_rows(game: GameShaders) -> Rows:
    generator = random.Random(21)
    clamped, high_range = game.builds(CLAMPED_PACKAGES), game.builds(HIGH_RANGE_PACKAGES)
    rows: Rows = []
    for drawn in game.passes:
        for _ in range(CASES_PER_PASS):
            case = branch_case(generator)
            results = [draw_branch(builds, drawn, case) for builds in (clamped, high_range)]
            dropped = {"discarded" in result for result in results}
            if len(dropped) != 1:
                raise ValueError("the packages disagree about dropping a pixel")
            rows.append(
                [
                    *(drawn.kind, drawn.points, drawn.shadow, *case.values(), dropped.pop()),
                    *results[0]["oC0"],
                    *results[1]["oC0"],
                ]
            )
    return rows


LEAF_INPUTS = _columns(
    [
        *(
            "centre:xyz",
            "normal:xyz",
            "corner:xyzw",
            "size_factor",
            "normal_adjustment",
            "shade",
            "right:xyz",
            "up:xyz",
        ),
        *COMMON_LIGHT,
        *("sun_dimmer", "point:xyz", "point_radius", "point:rgb", "texture:rgba"),
    ]
)
LEAF_COLUMNS = [
    *("points", "fogged"),
    *LEAF_INPUTS,
    *_columns(["old_light:rgb", "light:rgb"]),
    "fog_amount",
    *_columns(["old:rgba", "new:rgba"]),
]
MULTISAMPLED_COLUMNS = ["multisampled_alpha"]
CORNERS_IN_SHADER = 48


def leaf_case(generator: random.Random) -> Case:
    uniform = generator.uniform
    centre = [uniform(-100, 100) for _ in XYZ]
    right = _random_direction(generator)
    up = _cross(right, _random_direction(generator))
    values = [
        *(*centre, *_random_direction(generator)),
        *(0.0, uniform(-40, 40), uniform(-40, 40), 0.0),
        *(uniform(0.8, 2), uniform(0, 1), uniform(0, 0.99), *right, *(x / math.hypot(*up) for x in up)),
        *_common_light(generator, centre),
        *(uniform(0.8, 1.5), *_point(generator, centre), *(uniform(0, 1) for _ in "rgba")),
    ]
    return Case(zip(LEAF_INPUTS, _rounded(values), strict=True))


def _vertex_light_constants(case: Case) -> dict[str, Sequence[Sequence[float]]]:
    return {
        **_light_constants(case),
        "AmbientColor": [[*case.vector("ambient", RGB), 1.0]],
        "DiffColor": [[*case.vector("sun", RGB), 0.0]],
        "DiffColorPt": [[*case.vector("point", RGB), 0.0]],
        "LightVector": [[*case.vector("to_sun"), 0.0]],
        "LightPos": [[*case.vector("point"), case["point_radius"]]],
        "LightRadius": [[case["point_radius"], 0.0, 0.0, 0.0]],
        "SunDimmer": [[case["sun_dimmer"], 0.0, 0.0, 0.0]],
    }


def leaf_rows(game: GameShaders) -> Rows:
    generator = random.Random(22)
    old, new = game.builds(CLAMPED_PACKAGES), game.builds(HIGH_RANGE_PACKAGES)
    rows: Rows = []
    for number in range(4):
        fogged, has_point = number % 2, number // 2
        for index in range(2 * CASES_PER_PASS):
            case = leaf_case(generator)
            card_corner = index % CORNERS_IN_SHADER
            corners = [[0.0] * 4] * CORNERS_IN_SHADER
            corners[card_corner] = case.vector("corner", "xyzw")
            bindings = Bindings(
                {
                    **_vertex_light_constants(case),
                    "LeafBase": corners,
                    "LeafLighting": [[0.0, case["normal_adjustment"], 0.0, 0.0]],
                    "BillboardRight": [[*case.vector("right"), 0.0]],
                    "BillboardUp": [[*case.vector("up"), 0.0]],
                    "RockParams": [[0.0] * 4],
                    "RustleParams": [[0.0] * 4],
                },
                {"DiffuseMap": _constant_texture(case.vector("texture", "rgba"))},
            )
            vertex = {
                "v0": [*case.vector("centre"), 1.0],
                "v1": [*case.vector("normal"), 0.0],
                "v2": [0.5, 0.5, 0.0, 1.0],
                "v3": [0.0, 0.0, card_corner + case["shade"], case["size_factor"]],
            }
            lights, pixels = [], []
            multisampled: list[float] = []
            for builds in (old, new):
                results = [bindings.run(shader, vertex) for shader in builds[f"STLEAF{number:03}.vso"]]
                light = _same(results, ["oT1", "oT2"] if fogged else ["oT1"])
                lights.append(light)
                inputs = _to_pixel_inputs(light)
                shaders = builds[f"STLEAF{2000 + fogged}.pso"]
                pixels.append(_same([bindings.run(shader, inputs) for shader in shaders], ["oC0"])["oC0"])
                if game.has_transparency_multisampling:
                    shaders = builds[f"STLEAF{2000 + fogged}TMS.pso"]
                    other = _same([bindings.run(shader, inputs) for shader in shaders], ["oC0"])["oC0"]
                    if other[:3] != pixels[-1][:3]:
                        raise ValueError("multisampling changes a leaf's colour")
                    multisampled = other[3:]
            fog_amount = lights[1]["oT2"][3] if fogged else 0.0
            rows.append(
                [
                    *(has_point, fogged, *case.values(), *lights[0]["oT1"][:3], *lights[1]["oT1"][:3], fog_amount),
                    *(*pixels[0], *pixels[1], *multisampled),
                ]
            )
    return rows


FROND_INPUTS = _columns(
    [
        *("position:xyz", "normal:xyz", "vertex:rgb"),
        *COMMON_LIGHT,
        *("sun_dimmer", "point:xyz", "point_radius", "point:rgb"),
        *("colour0:rgb", "colour1:rgb", "blend:rgb", "blend_amount", "texture:rgba"),
    ]
)
FROND_COLUMNS = [
    *("points", "fogged"),
    *FROND_INPUTS,
    *_columns(["old_light:rgb", "light:rgb"]),
    "fog_amount",
    *_columns(["old_pixel:rgba", "pixel:rgba"]),
]


def frond_case(generator: random.Random) -> Case:
    uniform = generator.uniform
    position = [uniform(-100, 100) for _ in XYZ]
    values = [
        *(*position, *_random_direction(generator), *(uniform(0, 1) for _ in RGB)),
        *_common_light(generator, position),
        *(uniform(0.8, 1.5), *_point(generator, position)),
        *(uniform(0, 1) for _ in range(14)),
    ]
    return Case(zip(FROND_INPUTS, _rounded(values), strict=True))


def frond_rows(game: GameShaders) -> Rows:
    """The vertex shader's light, and what the pixel shaders make of registers we choose: the two don't connect."""
    generator = random.Random(23)
    kinds = [game.builds(CLAMPED_PACKAGES), game.builds(HIGH_RANGE_PACKAGES)]
    rows: Rows = []
    for number in range(4):
        fogged, has_point = number % 2, number // 2
        for _ in range(CASES_PER_PASS):
            case = frond_case(generator)
            bindings = Bindings(
                {
                    **_vertex_light_constants(case),
                    "SunlightDimmer": [[case["sun_dimmer"], 0.0, 0.0, 0.0]],
                },
                {"DiffuseMap": _constant_texture(case.vector("texture", "rgba"))},
            )
            vertex = {
                "v0": [*case.vector("position"), 1.0],
                "v1": [*case.vector("normal"), 0.0],
                "v2": [0.5, 0.5, 0.0, 1.0],
                "v3": [*case.vector("vertex", RGB), 1.0],
                "v4": [0.0] * 4,
            }
            chosen = {
                "v0": [*case.vector("colour0", RGB), 1.0],
                "v1": [*case.vector("colour1", RGB), 1.0],
                "t1": [*case.vector("blend", RGB), case["blend_amount"]],
                "t0": [0.5, 0.5, 0.0, 1.0],
            }
            lights, pixels = [], []
            for builds in kinds:
                results = [bindings.run(shader, vertex) for shader in builds[f"STFROND{number:03}.vso"]]
                if any(register.startswith("oD") for result in results for register in result):
                    raise ValueError("a frond vertex shader writes a colour register after all")
                lights.append(_same(results, ["oT1", "oT2"] if fogged else ["oT1"]))
                shaders = builds[f"STFROND{2000 + fogged}.pso"]
                pixels.append(_same([bindings.run(shader, chosen) for shader in shaders], ["oC0"])["oC0"])
            fog_amount = lights[1]["oT2"][3] if fogged else 0.0
            rows.append(
                [
                    *(has_point, fogged, *case.values(), *lights[0]["oT1"][:3], *lights[1]["oT1"][:3], fog_amount),
                    *(*pixels[0], *pixels[1]),
                ]
            )
    return rows


TEXELS_ACROSS = 128
TEXEL_SIZE = 3
SHOWN_TEXELS = (0, 1, 2, 5, 12, 20, 31, 32, 45, 62, 63, 64, 65, 80, 96, 110, 126, 127)
FIRST_TIER, SECOND_TIER = 1, 2


@dataclass(frozen=True)
class AttenuationMapCode:
    """The loop inside the renderer's start-up that fills the texture."""

    start: int
    end: int
    run_up: Callable[[Emu, int, int], None]  # (emulator, texels, card tier)
    frame_words: int


def _run_up_oblivion(emu: Emu, texels: int, tier: int) -> None:
    texture, levels = emu.alloc(0x80), emu.alloc(16)
    emu.write(texture, bytes(0x80))
    emu.write(levels, bytes(16))
    emu.w32(texture + 0x50, texels)
    emu.w32(texture + 0x5C, levels)
    emu.uc.reg_write(UC_X86_REG_EBX, texture)
    emu.replace_function(0x00404F00, lambda _emu: (tier, 0))


def _run_up_fallout3(emu: Emu, texels: int, tier: int) -> None:
    frame = emu.alloc(0x400)
    emu.uc.reg_write(UC_X86_REG_EBP, frame + 0x300)
    emu.uc.reg_write(UC_X86_REG_ESI, texels)
    emu.w32(0x0131A3A4, tier)


OBLIVION_MAP = AttenuationMapCode(0x007B9E58, 0x007B9FDF, _run_up_oblivion, 0x100)
FALLOUT3_MAP = AttenuationMapCode(0x00B67F42, 0x00B68066, _run_up_fallout3, 0)


def attenuation_map(exe: GameExe, code: AttenuationMapCode, tier: int) -> bytes:
    emu = Emu.from_exe(exe)
    size = TEXELS_ACROSS * TEXELS_ACROSS * TEXEL_SIZE
    texels = emu.alloc(size)
    code.run_up(emu, texels, tier)
    emu.replace_function(code.end, lambda _emu: (0, 0))
    emu.call(code.start, *([0] * code.frame_words))
    return emu.read(texels, size)


def attenuation_rows(exe: GameExe, code: AttenuationMapCode) -> Rows:
    first, later = (attenuation_map(exe, code, tier) for tier in (FIRST_TIER, SECOND_TIER))
    for texels in (first, later):
        if texels[0::TEXEL_SIZE] != texels[1::TEXEL_SIZE] or texels[0::TEXEL_SIZE] != texels[2::TEXEL_SIZE]:
            raise ValueError("the map isn't grey")
    return [
        [x, y, later[TEXEL_SIZE * (y * TEXELS_ACROSS + x)], first[TEXEL_SIZE * (y * TEXELS_ACROSS + x)]]
        for y in SHOWN_TEXELS
        for x in SHOWN_TEXELS
    ]


@dataclass(frozen=True)
class PackageChoice:
    rate_card: int  # cdecl (pixel version, vertex version, force 1.x, driver known, driver name, slots)
    choose: int
    high_dynamic_range: int
    filters_half_floats: int
    long_shaders: int


OBLIVION_CHOICE = PackageChoice(0x007B45F0, 0x007DAB80, 0x00B43070, 0x00B43071, 0x00B42EA5)
FALLOUT3_CHOICE = PackageChoice(0x00B68660, 0x00BA3A70, 0x0131A3D0, 0x0131A3D1, 0x0131A14B)
PACKAGE_COLUMNS = [
    *("driver", "pixel_shader_version", "vertex_shader_version", "instruction_slots"),
    *("force_1x", "high_dynamic_range", "filters_half_floats", "package"),
]


def _cards() -> Iterator[tuple[str, int, int, int]]:
    for driver in ("nv4_disp.dll", "nvd3dum.dll", "ati2dvag.dll", "aticfx32.dll", "ATIUMDAG.DLL", "igdumd32.dll"):
        for slots in (96, 97, 255, 256, 512):
            yield driver, 2, 2, slots
        yield driver, 3, 3, 512
    for versions in ((1, 1), (1, 2), (2, 1), (0, 2), (2, 0), (2, 3), (3, 2)):
        yield "nv4_disp.dll", *versions, 512


def package_rows(exe: GameExe, choice: PackageChoice) -> Rows:
    rows: Rows = []
    for driver, pixel, vertex, slots in _cards():
        for force, high_range, filters in ((0, 0, 0), (0, 1, 0), (0, 1, 1), (1, 1, 1)):
            emu = Emu.from_exe(exe)
            name = emu.alloc(32)
            emu.write(name, driver.encode("ascii") + b"\0")
            for address, value in (
                (choice.high_dynamic_range, high_range),
                (choice.filters_half_floats, filters),
                (choice.long_shaders, 0),
            ):
                emu.write(address, bytes([value]))
            emu.call(choice.rate_card, pixel << 8, vertex << 8, force, 1, name, slots)
            package = emu.call(choice.choose) & 0xFF
            rows.append([driver, pixel, vertex, slots, force, high_range, filters, package])
    return rows


def _write(name: str, exe: GameExe, source: str, columns: Sequence[str], rows: Rows) -> None:
    generator = f"re/libspt_re/tree_shaders.py ({source})"
    written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
    print(f"{written}: {len(rows)} cases")


def main() -> None:
    games = (
        (GameShaders("Oblivion", "spt", GameExe.locate(), OBLIVION_PASSES, False), OBLIVION_MAP, OBLIVION_CHOICE),
        (GameShaders("Fallout 3", "spt-fo3", locate_fallout3(), FALLOUT3_PASSES, True), FALLOUT3_MAP, FALLOUT3_CHOICE),
    )
    for game, map_code, choice in games:
        prefix, exe = game.prefix, game.exe
        shaders = "the shaders of every shader package from 2 on"
        multisampled = MULTISAMPLED_COLUMNS if game.has_transparency_multisampling else []
        _write(f"{prefix}-branch-pixels", exe, shaders, BRANCH_COLUMNS, branch_rows(game))
        _write(f"{prefix}-leaf-pixels", exe, shaders, [*LEAF_COLUMNS, *multisampled], leaf_rows(game))
        _write(f"{prefix}-frond-pixels", exe, shaders, FROND_COLUMNS, frond_rows(game))
        map_columns = ["x", "y", "value", "value_on_first_tier"]
        _write(f"{prefix}-attenuation-map", exe, "attenuation_map", map_columns, attenuation_rows(exe, map_code))
        _write(f"{prefix}-shader-package", exe, "package_rows", PACKAGE_COLUMNS, package_rows(exe, choice))


if __name__ == "__main__":
    main()
