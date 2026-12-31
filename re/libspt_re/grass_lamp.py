# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""A point light on Oblivion's grass: the game's code hands it over, the game's compiled shaders use it.

    uv run --project re spt-grass-lamp-oracles

notes/tree-shadows.md says what each address is.
"""

from __future__ import annotations

import itertools
import random
import struct
from dataclasses import dataclass

from libspt_re import tree_shaders
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders
from libspt_re.tree_shaders import Bindings, GameShaders

Rows = list[list[object]]

CHOOSE_PASSES = 0x007C3240  # thiscall on the grass's lighting property (geometry, frame)
FORGET_PASSES = 0x007E24C0
ADD_PASS = 0x006AA320  # (address of the pass)
PASS_NUMBER = 4
PASS_WITHOUT_LAMP, PASS_WITH_LAMP = 0x0C, 0x0D
SHADER_MODEL_TIER, SETTING = 0x00B42F48, 0x00B43344

HAND_OVER_LAMP = 0x007E61C0  # thiscall on the shader (property, matrix, scale, pass)
TRANSFORM_POINT = 0x009A1B0A
LAMP_COLOUR = 0x164  # on the shader
LAMP_PLACE = 0x00B460A0  # position, radius

PROPERTY_LAMPS = 0x70
LAMP_LIGHT, LAMP_FADE = 0x100, 0xD4
LIGHT_POSITION, LIGHT_DIMMER, LIGHT_COLOUR, LIGHT_RADIUS = 0x88, 0xDC, 0xEC, 0xF8
OBJECT_SIZE = 0x200

VERTEX_SHADERS = range(2032, 2036)
PIXEL_SHADER = 2005
NOTHING = [0.0, 0.0, 0.0, 0.0]
WHOLE_SPACE = [[float(row == column) for column in range(4)] for row in range(4)]
CASES = 15
SAME = 1e-9


@dataclass(frozen=True)
class Lamp:
    position: tuple[float, ...]
    radius: float
    colour: tuple[float, ...]
    dimmer: float
    fade: float


class GrassCode:
    def __init__(self, exe: GameExe) -> None:
        readers = GameReaders(exe)
        self.emu, self.zeroed = readers.emu, readers.zeroed
        self.passes: list[int] = []
        self.emu.hook_import("KERNEL32.dll!InterlockedDecrement", lambda _e: (1, 1))
        self.emu.replace_function(FORGET_PASSES, lambda _e: (0, 0))
        self.emu.replace_function(TRANSFORM_POINT, self._transform_point)
        self.emu.replace_function(ADD_PASS, self._note_pass)
        self.emu.w32(SHADER_MODEL_TIER, 2)

    def _note_pass(self, emu) -> tuple[int, int]:
        chosen = emu.r32(emu.stack_arg(0))
        self.passes.append(struct.unpack("<H", emu.read(chosen + PASS_NUMBER, 2))[0])
        return 0, 1

    @staticmethod
    def _transform_point(emu) -> tuple[int, int]:
        """What Direct3D's D3DXVec3TransformCoord is documented to do."""
        out, point, matrix = (emu.stack_arg(index) for index in range(3))
        row = [*struct.unpack("<3f", emu.read(point, 12)), 1.0]
        columns = zip(*[iter(struct.unpack("<16f", emu.read(matrix, 64)))] * 4, strict=True)
        moved = [sum(a * b for a, b in zip(row, column, strict=True)) for column in zip(*columns, strict=True)]
        emu.write(out, struct.pack("<3f", *(value / moved[3] for value in moved[:3])))
        return out, 3

    def lit_property(self, lamp: Lamp | None) -> int:
        lit = self.zeroed(OBJECT_SIZE)
        if lamp is None:
            return lit
        emu, link, scene_light, light = self.emu, *(self.zeroed(OBJECT_SIZE) for _ in range(3))
        emu.w32(lit + PROPERTY_LAMPS, link)
        emu.w32(link + 8, scene_light)
        emu.w32(scene_light + LAMP_LIGHT, light)
        emu.wf32(scene_light + LAMP_FADE, lamp.fade)
        emu.write(light + LIGHT_POSITION, struct.pack("<3f", *lamp.position))
        emu.wf32(light + LIGHT_DIMMER, lamp.dimmer)
        emu.write(light + LIGHT_COLOUR, struct.pack("<3f", *lamp.colour))
        emu.wf32(light + LIGHT_RADIUS, lamp.radius)
        return lit

    def draws_lamp(self, lit: int, setting: int) -> bool:
        self.passes.clear()
        self.emu.write(SETTING, bytes([setting]))
        self.emu.call(CHOOSE_PASSES, 0, 1, ecx=lit)
        if len(self.passes) != 1 or self.passes[0] not in (PASS_WITHOUT_LAMP, PASS_WITH_LAMP):
            raise ValueError(f"unexpected passes: {self.passes}")
        return self.passes[0] == PASS_WITH_LAMP

    def handed_over(self, lit: int) -> dict[str, list[list[float]]]:
        shader, into_grass_space = self.zeroed(OBJECT_SIZE), self.zeroed(64)
        self.emu.write(into_grass_space, struct.pack("<16f", *itertools.chain(*WHOLE_SPACE)))
        self.emu.call(HAND_OVER_LAMP, lit, into_grass_space, 1.0, PASS_WITH_LAMP, ecx=shader)
        registers = {"PointLightColor": shader + LAMP_COLOUR, "LightPosition": LAMP_PLACE}
        return {name: [list(struct.unpack("<4f", self.emu.read(at, 16)))] for name, at in registers.items()}


def choices(code: GrassCode) -> Rows:
    lamp = Lamp((0.0, 0.0, 100.0), 256.0, (1.0, 1.0, 1.0), 1.0, 1.0)
    return [
        [setting, lamps, int(code.draws_lamp(code.lit_property(lamp if lamps else None), setting))]
        for setting in (0, 1)
        for lamps in (0, 1)
    ]


def _light_on_tip(
    builds: tree_shaders.Builds, number: int, lamp: dict[str, list[list[float]]], foot: list[float], height: float
) -> list[float]:
    """Where the shader puts the blade's tip, and the pixel there: with white blades, without sun and ambient light,
    that is the lamp's light alone."""
    constants = {
        **{name: [NOTHING] for name in ("DiffuseDir", "ScaleMask", "AmbientColor", "DiffuseColor", "WindData")},
        **{name: [[1.0] * 4] for name in ("AlphaParam", "AddlParams", "FogColor", "FogParam")},
        **{name: [[0.0, 0.0, 0.0, 1.0]] for name in ("ShadowProjData", "ShadowProjTransform")},
        "ModelViewProj": WHOLE_SPACE,
        "InstanceData": [[*foot, 0.0], NOTHING],
        "LightPosition": lamp["LightPosition"],
    }
    white = Bindings(
        {"AlphaTestRef": [NOTHING], "PointLightColor": lamp["PointLightColor"]},
        {
            **{name: lambda _at: [1.0] * 4 for name in ("DiffuseMap", "ShadowMap", "ShadowMaskMap")},
            "AttMap": tree_shaders._attenuation,
        },
    )
    tip, upright = [0.0, 0.0, height, 1.0], [0.0, 0.0, 1.0, 0.0]
    blade = {"v0": tip, "v1": NOTHING, "v2": NOTHING, "v3": NOTHING}
    if number % 2:
        blade = {"v0": tip, "v1": upright, "v2": NOTHING, "v3": NOTHING, "v4": NOTHING}
    found = []
    for vertex_shader in builds[f"GRASS{number}.vso"]:
        vertex = Bindings(constants).run(vertex_shader, blade)
        inputs = {f"t{index}": vertex[f"oT{index}"] for index in range(6)} | {"v0": NOTHING}
        for pixel_shader in builds[f"GRASS{PIXEL_SHADER}.pso"]:
            found.append([*vertex["oPos0"][:3], *white.run(pixel_shader, inputs)["oC0"][:3]])
    if any(abs(a - b) > SAME for other in found for a, b in zip(found[0], other, strict=True)):
        raise ValueError(f"the packages' grass shaders disagree: {found}")
    return found[0]


def lights(exe: GameExe, code: GrassCode) -> Rows:
    game = GameShaders("Oblivion", "spt", exe, tree_shaders.OBLIVION_PASSES, False)
    builds = game.builds(tree_shaders.HIGH_RANGE_PACKAGES)
    generator = random.Random(61)
    rows: Rows = []
    for _ in range(CASES):
        foot = [round(generator.uniform(-9000, 9000), 1) for _ in range(3)]
        height = round(generator.uniform(5, 80), 1)
        radius = round(generator.uniform(100, 900), 1)
        away = [round(generator.uniform(-0.7, 0.7) * radius, 1) for _ in range(3)]
        lamp = Lamp(
            tuple(a + b for a, b in zip(foot, away, strict=True)),
            radius,
            tuple(round(generator.random(), 3) for _ in range(3)),
            *(round(generator.uniform(0.2, 2), 2) for _ in range(2)),
        )
        handed = code.handed_over(code.lit_property(lamp))
        given = [*lamp.position, radius, *lamp.colour, lamp.dimmer, lamp.fade]
        for number in VERTEX_SHADERS:
            rows.append([number, *given, *_light_on_tip(builds, number, handed, foot, height)])
    return rows


LIGHT_COLUMNS = [
    "vertex_shader",
    "lamp_x",
    "lamp_y",
    "lamp_z",
    "radius",
    "lamp_r",
    "lamp_g",
    "lamp_b",
    "dimmer",
    "fade",
]
LIGHT_COLUMNS += ["tip_x", "tip_y", "tip_z", "light_r", "light_g", "light_b"]


def main() -> None:
    exe = GameExe.locate()
    code = GrassCode(exe)
    for name, columns, rows in (
        ("spt-grass-lamp-choice", ["bGrassPointLighting", "lamps", "lamp_drawn"], choices(code)),
        ("spt-grass-lamp", LIGHT_COLUMNS, lights(exe, code)),
    ):
        generator = f"re/libspt_re/grass_lamp.py ({name})"
        print(write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows))


if __name__ == "__main__":
    main()
