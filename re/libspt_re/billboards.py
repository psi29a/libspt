# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Light Oblivion's distant billboards, and set up both games' alpha tests, with the games' own code.

    uv run --project re spt-billboard-oracles

The light's constants come from the game's set-up function, run in the emulator;
the colours from the game's vertex and pixel shaders. The
alpha tests come from the code that sets them up. Addresses are in the Steam
builds of Oblivion.exe and Fallout3.exe (notes/targets.md);
notes/distant-billboards.md says what each function is.
"""

from __future__ import annotations

import random
import struct
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.shaders import read_package, run_shader
from libspt_re.spt_oracles import GameReaders

SET_UP_LIGHT = 0x008112A0
LIGHT_SET_UP_CALLEES = {  # what it calls that has nothing to do with the light, and their stack arguments
    0x00765480: 2,
    0x009A1AB0: 3,
    0x00779710: 8,
}
GET_SCENE = 0x007B4280
GET_SCENE_LIGHT = 0x00405AD0
BILLBOARD_PROPERTY_VTABLE = 0x00A8D1D4
ALPHA_THRESHOLD = 0x00B2E148
LIGHT_SIZE = 0x120
LIGHT_AMBIENT, LIGHT_DIFFUSE, LIGHT_DIRECTION = 0xE0, 0xEC, 0x108
SHADER_AMBIENT, SHADER_DIRECTION, SHADER_DIFFUSE = 0xB0, 0xC0, 0xD0
# Packages 2 to 9 are for older graphics cards, 10 to 19 for newer ones; each half has the same billboard shaders.
OLDER_PACKAGE, NEWER_PACKAGE = "shaderpackage002.sdp", "shaderpackage013.sdp"
VERTEX_SHADER, PIXEL_SHADER = "DISTLOD2003.vso", "DISTLOD2001.pso"

COLUMNS = [
    *("x", "y", "z", "scale"),
    *("light_travel_x", "light_travel_y", "light_travel_z"),
    *("ambient_r", "ambient_g", "ambient_b", "diffuse_r", "diffuse_g", "diffuse_b"),
    *("view_x", "view_y", "across", "up"),
    *("camera_x", "camera_y", "camera_z", "fade_start", "fade_length"),
    *("fog_distance", "fog_start", "fog_end", "fog_r", "fog_g", "fog_b"),
    *("texel_r", "texel_g", "texel_b", "texel_a"),
    *("placed_x", "placed_y", "placed_z"),
    *("light_r", "light_g", "light_b", "fog_amount", "fade"),
    *("colour_r", "colour_g", "colour_b", "alpha", "alpha_older_cards"),
]


def _single(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def _singles(*values: float) -> list[float]:
    return [_single(value) for value in values]


@dataclass
class ShaderLight:
    ambient: list[float]
    direction: list[float]
    diffuse: list[float]


class LightSetUp:
    def __init__(self, exe: GameExe) -> None:
        self.emu = Emu.from_exe(exe)
        emu = self.emu
        for address, arguments in LIGHT_SET_UP_CALLEES.items():
            emu.replace_function(address, lambda _emu, pops=arguments: (0, pops))
        self.light = self._filled(LIGHT_SIZE, 1234.5)
        light_pointer = self._filled(4, 0.0)
        emu.w32(light_pointer, self.light)
        scene = self._filled(0x11C, 0.0)

        def scene_light(emulator: Emu) -> tuple[int, int]:
            emulator.w32(emulator.stack_arg(0), 0)
            return light_pointer, 1

        emu.replace_function(GET_SCENE, lambda _emu: (scene, 0))
        emu.replace_function(GET_SCENE_LIGHT, scene_light)
        billboard = self._filled(0x100, 0.0)
        emu.w32(billboard, BILLBOARD_PROPERTY_VTABLE)
        self.properties = self._filled(0x20, 0.0)
        emu.w32(self.properties + 0x18, billboard)
        self.transform = self._filled(0x34, 1.0)
        self.shader = self._filled(0x200, 0.0)

    def _filled(self, size: int, value: float) -> int:
        address = self.emu.alloc(size)
        self.emu.write(address, struct.pack("<f", value) * (size // 4))
        return address

    def _write_vector(self, address: int, vector: Sequence[float]) -> None:
        self.emu.write(address, struct.pack("<3f", *vector))

    def _read_vector(self, address: int) -> list[float]:
        return list(struct.unpack("<4f", self.emu.read(address, 16)))

    def run(self, travel: Sequence[float], ambient: Sequence[float], diffuse: Sequence[float]) -> ShaderLight:
        """Every other value of the light object stays at 1234.5, so one that mattered would show."""
        self._write_vector(self.light + LIGHT_DIRECTION, travel)
        self._write_vector(self.light + LIGHT_AMBIENT, ambient)
        self._write_vector(self.light + LIGHT_DIFFUSE, diffuse)
        self.emu.call(SET_UP_LIGHT, 0, 0, 0, 0, self.properties, 0, self.transform, 0, ecx=self.shader)
        return ShaderLight(
            self._read_vector(self.shader + SHADER_AMBIENT),
            self._read_vector(self.shader + SHADER_DIRECTION),
            self._read_vector(self.shader + SHADER_DIFFUSE),
        )


def _inputs() -> list[list[float]]:
    """Every input column, one row per case."""
    generator = random.Random(14)
    uniform = generator.uniform
    fractions = [(0.5, 0.5, 0.97, 0.97), (0.0, 0.0, 0.97, 0.97), (0.0, 0.0, 0.0, 0.0), (0.5, 0.5, 0.0, 0.97)]
    rows = []
    for case in range(200):
        packed = fractions[case % 4] if case < 120 else [uniform(0, 1) for _ in range(4)]
        corner = [generator.randrange(-200_000, 200_000), generator.randrange(-200_000, 200_000)]
        position = [corner[0] + packed[0], corner[1] + packed[1], generator.randrange(-3000, 30_000) + packed[2]]
        camera = [axis + uniform(-75_000, 75_000) for axis in position]
        fade = [100352.0, 12288.0] if case % 2 else [uniform(20_000, 60_000), uniform(5_000, 30_000)]
        fog_start = uniform(0, 20_000)
        texel_alpha = [1.0, 0.46, 0.44, uniform(0, 1)][case // 4 % 4]
        rows.append(
            _singles(
                *position,
                generator.randrange(30, 400) + packed[3],
                *(uniform(-1, 1), uniform(-1, 1), uniform(-1, 1) if case % 5 else -1.0),
                *(uniform(0, 0.6) for _ in range(3)),
                *(uniform(0, 1) for _ in range(3)),
                *(uniform(-1, 1), uniform(-1, 1)),
                *(uniform(-700, 700), uniform(0, 1400)),
                *camera,
                *fade,
                *(uniform(0, 90_000), fog_start, fog_start + uniform(1000, 80_000)),
                *(uniform(0, 1) for _ in range(3)),
                *(uniform(0, 1) for _ in range(3)),
                texel_alpha,
            )
        )
    return rows


def billboard_light(exe: GameExe, shader_directory: Path) -> list[list[float]]:
    set_up = LightSetUp(exe)
    older = dict(read_package(shader_directory / OLDER_PACKAGE))
    newer = dict(read_package(shader_directory / NEWER_PACKAGE))
    if older[VERTEX_SHADER] != newer[VERTEX_SHADER]:
        raise ValueError("the vertex shaders differ between the packages")
    threshold = set_up.emu.rf32(ALPHA_THRESHOLD)
    rows = []
    for case in _inputs():
        value = dict(zip(COLUMNS, case, strict=False))
        travel, ambient, diffuse, camera, fog, texel = (
            [value[f"{name}_{part}"] for part in parts]
            for name, parts in (
                ("light_travel", "xyz"),
                ("ambient", "rgb"),
                ("diffuse", "rgb"),
                ("camera", "xyz"),
                ("fog", "rgb"),
                ("texel", "rgba"),
            )
        )
        light = set_up.run(travel, ambient, diffuse)
        constants = {
            0: [0.0, 0.0, 0.0, value["fog_distance"]],  # a projection that puts the vertex at this distance
            4: light.direction,
            5: light.diffuse,
            9: [*camera, 0.0],
            10: [*fog, 0.0],
            11: [value["fog_end"], _single(value["fog_end"] - value["fog_start"]), 0.0, 0.0],
            12: [value["fade_start"], value["fade_length"], 0.0, 0.0],
            13: light.ambient,
            14: [value["view_x"], value["view_y"], 0.0, 0.0],
            20: case[:4],
        }
        vertex = {
            "v0": [value["across"], 0.0, value["up"], 1.0],
            "v1": [1.0, 1.0, 1.0, 1.0],
            "v2": [0.0] * 4,
            "v3": [0.0] * 4,
        }
        lit = run_shader(newer[VERTEX_SHADER], constants, vertex)
        unprojected = {row: [float(row == column) for column in range(4)] for row in range(4)}
        placed = run_shader(newer[VERTEX_SHADER], {**constants, **unprojected}, vertex)["oPos0"]
        pixel = {"t0": lit["oT0"], "t4": lit["oT4"], "t5": lit["oT5"], "v0": lit["oD0"]}
        new, old = (
            run_shader(package[PIXEL_SHADER], {3: [threshold, 0.0, 0.0, 0.0]}, pixel, texel)["oC0"]
            for package in (newer, older)
        )
        rows.append([*case, *placed[:3], *lit["oT4"][:3], lit["oD0"][3], lit["oT5"][3], *new, old[3]])
    return rows


SET_UP_TREE_MANAGER = 0x0055E850
MANAGER_ALPHA_TEST = 0x14
COMPARISON_NAME = 0x00718400
FO3_ALLOCATE = 0x00C81250
FO3_SET_UP_DISTANT_TREES = 0x005C3EC0
FO3_SET_UP_CALLEES = {  # the type list's path, the open file (none), a text comparison and the atlas
    0x0057C020: 0,
    0x00C50420: 0,
    0x00D82110: 0,
    0x006DD9A0: 4,
}
FO3_DISTANT_TREE_ALPHA_TEST = 0x012213FC
FO3_APPLY_ALPHA_TEST = 0x00BFB770
FO3_RENDERER = 0x0131A480
FO3_RENDERER_STATES = 0x8B8
FO3_SET_STATE_SLOT = 0x68
FO3_UNUSED_HERE = (0x00B7F250, 0x00B7EE10)  # functions that stand in for virtual ones we answer ourselves
FO3_WORLDSPACE_NAME_SLOT = 0x130
ALPHA_FLAGS, BLENDING, TESTING, COMPARISON_SHIFT = 0x18, 1, 0x200, 10
RENDER_STATE_COMPARISON, RENDER_STATE_REFERENCE = 25, 24
DIRECT3D_GREATER = 5

ALPHA_COLUMNS = ["used_for", "blending", "alpha_test", "comparison", "reference"]


def _zeroed(emu: Emu, size: int) -> int:
    address = emu.alloc(max(size, 1))
    emu.write(address, bytes(size))
    return address


def _allocate(emu: Emu) -> tuple[int, int]:
    return _zeroed(emu, emu.stack_arg(0)), 0


def _alpha_row(used_for: str, flags: int, comparison: str, reference: int) -> list[object]:
    return [used_for, flags & BLENDING, int(bool(flags & TESTING)), comparison, reference]


def tree_alpha_test(exe: GameExe) -> list[list[object]]:
    emu = GameReaders(exe).emu
    for name, arguments in (("InterlockedDecrement", 1), ("TlsAlloc", 0)):
        emu.hook_import(f"KERNEL32.dll!{name}", lambda _emu, pops=arguments: (1, pops))
    manager = _zeroed(emu, 0x100)
    emu.call(SET_UP_TREE_MANAGER, ecx=manager)
    flags = emu.r32(emu.r32(manager + MANAGER_ALPHA_TEST) + ALPHA_FLAGS)
    label = emu.alloc(8)
    emu.write(label, b"x\0")
    text = emu.read(emu.call(COMPARISON_NAME, label, flags >> COMPARISON_SHIFT & 7), 32).split(b"\0")[0]
    return [_alpha_row("stand-in billboard", flags, text.decode("ascii").split("_")[-1].lower(), flags >> 16 & 0xFF)]


def fallout3_distant_tree_alpha_test(exe: GameExe) -> list[list[object]]:
    emu = Emu.from_exe(exe)
    emu.replace_function(FO3_ALLOCATE, _allocate)
    for address, pops in FO3_SET_UP_CALLEES.items():
        emu.replace_function(address, lambda _emu, pops=pops: (0, pops))
    name = _zeroed(emu, 16)
    worldspace, methods = _zeroed(emu, 64), _zeroed(emu, 0x200)
    get_name, set_state = FO3_UNUSED_HERE
    emu.w32(worldspace, methods)
    emu.w32(methods + FO3_WORLDSPACE_NAME_SLOT, get_name)
    emu.replace_function(get_name, lambda _emu: (name, 0))
    emu.call(FO3_SET_UP_DISTANT_TREES, worldspace)
    alpha = emu.r32(FO3_DISTANT_TREE_ALPHA_TEST)

    states: dict[int, int] = {}

    def record_state(emulator: Emu) -> tuple[int, int]:
        states[emulator.stack_arg(0)] = emulator.stack_arg(1)
        return 0, 4

    renderer, device, device_methods = _zeroed(emu, 0x900), _zeroed(emu, 16), _zeroed(emu, 0x100)
    emu.w32(FO3_RENDERER, renderer)
    emu.w32(renderer + FO3_RENDERER_STATES, device)
    emu.w32(device, device_methods)
    emu.w32(device_methods + FO3_SET_STATE_SLOT, set_state)
    emu.replace_function(set_state, record_state)
    properties = _zeroed(emu, 16)
    emu.w32(properties, alpha)
    emu.call(FO3_APPLY_ALPHA_TEST, properties)
    if states[RENDER_STATE_COMPARISON] != DIRECT3D_GREATER:
        raise ValueError(f"unexpected comparison {states[RENDER_STATE_COMPARISON]}")
    return [_alpha_row("distant trees", emu.r32(alpha + ALPHA_FLAGS), "greater", states[RENDER_STATE_REFERENCE])]


LOD_ALPHA_COLUMNS = ["lod_alpha", "drawn", "blending", "alpha_test", "comparison", "reference"]
LOD_ALPHAS = (84, 85, 128, 200, 254, 255, 84)
UNTOUCHED = 0x1000  # room for the objects the functions read


@dataclass(frozen=True)
class LodAlphaCode:
    make_alpha_test: int
    set_alpha: int
    get_property: int  # answered with the property just made
    shape: int  # offset of the drawn shape in the tree's node
    shape_flags: int  # offset of the shape's flags; bit 0 hides it


OBLIVION_LOD_ALPHA = LodAlphaCode(0x00561030, 0x00563E30, 0x00707530, 0xE8, 0x18)
FALLOUT3_LOD_ALPHA = LodAlphaCode(0x006CC180, 0x006D0450, 0x00C87690, 0xF0, 0x30)
GREATER = 4  # in the engine's own numbering, the same in both games


def lod_alpha_test(emu: Emu, code: LodAlphaCode) -> list[list[object]]:
    """What a grown tree's part looks like after the game gives it each of LOD_ALPHAS, in order."""
    alpha = emu.call(code.make_alpha_test)
    emu.replace_function(code.get_property, lambda _emu: (alpha, 1))
    node, shape = _zeroed(emu, UNTOUCHED), _zeroed(emu, UNTOUCHED)
    emu.w32(node + code.shape, shape)
    rows: list[list[object]] = []
    for value in LOD_ALPHAS:
        emu.call(code.set_alpha, value, ecx=node)
        flags = emu.r32(alpha + ALPHA_FLAGS)
        if flags >> COMPARISON_SHIFT & 7 != GREATER:
            raise ValueError(f"unexpected comparison in 0x{flags:x}")
        drawn = 1 - (emu.r32(shape + code.shape_flags) & 1)
        rows.append([value, drawn, *_alpha_row("", flags, "greater", flags >> 16 & 0xFF)[1:]])
    return rows


def _write_lod_alpha_test(name: str, exe: GameExe, emu: Emu, code: LodAlphaCode) -> None:
    rows = lod_alpha_test(emu, code)
    written = write_cases(
        name,
        generator=f"re/libspt_re/billboards.py ({name})",
        exe_sha256=exe.sha256,
        columns=LOD_ALPHA_COLUMNS,
        rows=rows,
    )
    print(f"{written}: {len(rows)} cases")


def _write_alpha_test(name: str, exe: GameExe, rows: list[list[object]]) -> None:
    written = write_cases(
        name,
        generator=f"re/libspt_re/billboards.py ({name})",
        exe_sha256=exe.sha256,
        columns=ALPHA_COLUMNS,
        rows=rows,
    )
    print(f"{written}: {len(rows)} cases")


def main() -> None:
    fallout3 = locate_fallout3()
    _write_alpha_test("spt-fo3-billboard-alpha-test", fallout3, fallout3_distant_tree_alpha_test(fallout3))
    fallout3_emu = Emu.from_exe(fallout3)
    fallout3_emu.replace_function(FO3_ALLOCATE, _allocate)
    _write_lod_alpha_test("spt-fo3-lod-alpha-test", fallout3, fallout3_emu, FALLOUT3_LOD_ALPHA)
    exe = GameExe.locate()
    _write_alpha_test("spt-billboard-alpha-test", exe, tree_alpha_test(exe))
    _write_lod_alpha_test("spt-lod-alpha-test", exe, GameReaders(exe).emu, OBLIVION_LOD_ALPHA)
    rows = billboard_light(exe, exe.path.parent / "Data" / "Shaders")
    written = write_cases(
        "spt-billboard-light",
        generator="re/libspt_re/billboards.py (the light's set-up and the shaders of shader packages 2 and 13)",
        exe_sha256=exe.sha256,
        columns=COLUMNS,
        rows=rows,
    )
    print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
