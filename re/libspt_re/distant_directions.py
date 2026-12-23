# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Light Fallout 3's distant trees from chosen sun directions, and turn Oblivion's billboards to steep views.

    uv run --project re spt-distant-direction-oracles

notes/distant-billboards.md says what each address is.
"""

from __future__ import annotations

import math
import random
import struct
from collections.abc import Sequence
from pathlib import Path

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3, locate
from libspt_re.oracle import write_cases
from libspt_re.shaders import read_package, run_shader

SET_UP_LIGHT = 0x00B7EE10  # thiscall on the shader
FIND_FOG, GET_SCENE = 0x00B68390, 0x00B68BA0
SCENE_LIGHTS, LIGHTS_SUN, SUN_LIGHT = 0x194, 0xE0, 0xF8
LIGHT_SIZE, LIGHT_AMBIENT, LIGHT_DIFFUSE, LIGHT_TRAVEL = 0x120, 0xC8, 0xD4, 0xF0
SHADER_AMBIENT, SHADER_TOWARDS, SHADER_DIFFUSE = 0xAC, 0xBC, 0xCC
UNTOUCHED = 1234.5  # fills the rest of the light, so another value that mattered would show

TREE_SHADER, BILLBOARD_SHADER = "DISTTREE.vso", "DISTLOD2003.vso"
PACKAGE = "shaderpackage013.sdp"
NO_FOG = {4: [2.0, 1.0, 1.0, 0.0], 5: [0.0] * 4}
IDENTITY = {row: [float(row == column) for column in range(4)] for row in range(4)}

SUNS = (  # the direction the light travels in, as the game has it, of any length
    *((0.0, 0.0, -1.0), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
    *((0.6, 0.0, -0.8), (-0.6, 0.0, -0.8), (0.6, 0.0, 0.8), (3.0, 4.0, -12.0)),
)
COLOURS = (  # ambient, diffuse
    ((0.2, 0.25, 0.3), (0.5, 0.45, 0.4)),
    ((0.0, 0.0, 0.0), (1.0, 0.5, 0.25)),
    ((0.6, 0.7, 0.8), (0.9, 0.8, 0.7)),
)
LIGHT_COLUMNS = [
    *("travel_x", "travel_y", "travel_z"),
    *("ambient_r", "ambient_g", "ambient_b", "diffuse_r", "diffuse_g", "diffuse_b"),
    *("towards_x", "towards_y", "towards_z"),
    *("light_r", "light_g", "light_b"),
]

HEADINGS = ((0.0, 1.0), (0.6, -0.8), (-0.8, 0.6))
HORIZONTAL_LENGTHS = (1.0, 0.5, 1e-3, 1e-6, 1e-12)
ACROSS, UP = 100.0, 300.0
VIEW_COLUMNS = ["view_x", "view_y", "across", "up", "placed_x", "placed_y", "placed_z"]


def _vector(emu: Emu, address: int) -> list[float]:
    return list(struct.unpack("<3f", emu.read(address, 12)))


def lights(exe: GameExe) -> list[list[float]]:
    fallout3 = Fallout3(exe)
    emu, zeroed = fallout3.emu, fallout3.zeroed
    light, sun, all_lights, scene, shader = (zeroed(size) for size in (LIGHT_SIZE, 0x100, 0x100, 0x200, 0x200))
    emu.write(light, struct.pack("<f", UNTOUCHED) * (LIGHT_SIZE // 4))
    emu.w32(scene + SCENE_LIGHTS, all_lights)
    emu.w32(all_lights + LIGHTS_SUN, sun)
    emu.w32(sun + SUN_LIGHT, light)
    emu.replace_function(FIND_FOG, lambda _e: (0, 0))
    emu.replace_function(GET_SCENE, lambda _e: (scene, 0))
    bytecode = dict(read_package(exe.path.parent / "Data" / "Shaders" / PACKAGE))[TREE_SHADER]

    generator = random.Random(24)
    travels = [*SUNS, *([generator.uniform(-1, 1) for _ in range(3)] for _ in range(24))]
    rows = []
    for number, travel in enumerate(travels):
        for ambient, diffuse in COLOURS if number < len(SUNS) else COLOURS[:1]:
            for offset, value in ((LIGHT_TRAVEL, travel), (LIGHT_AMBIENT, ambient), (LIGHT_DIFFUSE, diffuse)):
                emu.write(light + offset, struct.pack("<3f", *value))
            emu.call(SET_UP_LIGHT, ecx=shader)
            towards = _vector(emu, shader + SHADER_TOWARDS)
            constants: dict[int, Sequence[float]] = {
                **IDENTITY,
                **NO_FOG,
                6: [*towards, 1.0],
                7: [*_vector(emu, shader + SHADER_DIFFUSE), 1.0],
                8: [*_vector(emu, shader + SHADER_AMBIENT), 1.0],
                9: [0.0, 0.0, 0.0, 1.0],
                10: [1.0, 0.0, 0.0, 0.0],
            }
            vertex = {"v0": [1.0, 0.0, 0.0, 1.0], "v1": [0.0] * 4, "v2": [0.0] * 4}
            lit = run_shader(bytecode, constants, vertex)["oD0"][:3]
            rows.append([*travel, *ambient, *diffuse, *towards, *lit])
    return rows


def views(shader_directory: Path) -> list[list[float]]:
    bytecode = dict(read_package(shader_directory / PACKAGE))[BILLBOARD_SHADER]
    rows = []
    for heading in HEADINGS:
        for length in HORIZONTAL_LENGTHS:
            view = [axis * length for axis in heading]
            constants = {
                **IDENTITY,
                **{number: [0.0] * 4 for number in (4, 5, 10, 13)},
                9: [1.0, 0.0, 0.0, 0.0],
                11: [2.0, 1.0, 0.0, 0.0],
                12: [2.0, 1.0, 0.0, 0.0],
                14: [*view, math.sqrt(max(0.0, 1 - length * length)), 0.0],
                20: [0.0, 0.0, 0.0, 100.0],
            }
            vertex = {"v0": [ACROSS, 0.0, UP, 1.0], "v1": [1.0] * 4, "v2": [0.0] * 4, "v3": [0.0] * 4}
            rows.append([*view, ACROSS, UP, *run_shader(bytecode, constants, vertex)["oPos0"][:3]])
    return rows


def main() -> None:
    fallout3, oblivion = locate(), GameExe.locate()
    for name, exe, columns, rows in (
        ("spt-fo3-distant-tree-light", fallout3, LIGHT_COLUMNS, lights(fallout3)),
        ("spt-billboard-view", oblivion, VIEW_COLUMNS, views(oblivion.path.parent / "Data" / "Shaders")),
    ):
        generator = f"re/libspt_re/distant_directions.py ({name}, with shader package 13)"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
