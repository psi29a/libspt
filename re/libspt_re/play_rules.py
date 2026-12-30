# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run the games' small per-tree rules on chosen inputs: LOD level, seed choice, distant billboard or not.

    uv run --project re spt-play-rule-oracles

notes/spt-in-play.md says what each address is.
"""

from __future__ import annotations

import contextlib
import itertools
import struct
from dataclasses import dataclass

from unicorn.x86_const import UC_X86_REG_ESP

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.shaders import read_package, run_shader
from libspt_re.spt_oracles import GameReaders, _bits_of

X87_CONTROL = {24: 0x007F, 53: 0x027F}


@dataclass(frozen=True)
class LodLevelCode:
    compute: int  # thiscall on the inner tree
    camera: int
    position: int
    level: int
    far: int
    near: int


OBLIVION_LOD_LEVEL = LodLevelCode(0x007A2440, 0x00B429AC, 4, 0x14, 0x40, 0x44)
FALLOUT3_LOD_LEVEL = LodLevelCode(0x00C6EED0, 0x01324EE8, 4, 0x14, 0x3C, 0x40)
INNER_TREE_SIZE = 0x100

TREE_POSITION = (1000.5, -2000.25, 300.125)
OFFSETS = (
    *((x, 0.0, 0.0) for x in (0.0, 1.0, 1023.0, 1024.0, 1024.5, 1030.0, 1100.0, 1500.0, 2000.0, 4000.0)),
    *((0.0, y, 0.0) for y in (-6000.0, -8191.0, -8192.0, -8193.0, -20000.0)),
    *((0.0, 0.0, z) for z in (512.0, 3000.0, 7000.0)),
    *((600.0, 700.0, 800.0), (-3000.0, 2500.0, 1200.0), (123.456, -4567.89, 98.765)),
)
NEAR_AND_FAR = ((1024.0, 8192.0), (0.0, 5000.0), (2000.0, 2000.0), (3000.0, 1000.0), (-500.0, 500.0), (1024.0, 1024.0))


def lod_levels(emu: Emu, code: LodLevelCode, tree: int) -> list[list[object]]:
    rows: list[list[object]] = []
    emu.write(tree + code.position, struct.pack("<3f", *TREE_POSITION))
    for (near, far), offset in itertools.product(NEAR_AND_FAR, OFFSETS):
        camera = struct.unpack("<3f", struct.pack("<3f", *(a + b for a, b in zip(TREE_POSITION, offset, strict=True))))
        emu.write(code.camera, struct.pack("<3f", *camera))
        emu.wf32(tree + code.near, near)
        emu.wf32(tree + code.far, far)
        emu.call(code.compute, ecx=tree)
        rows.append([*TREE_POSITION, *camera, near, far, _bits_of(emu.r32(tree + code.level))])
    return rows


LOD_LEVEL_COLUMNS = [f"{of}_{axis}" for of in ("tree", "camera") for axis in "xyz"] + ["near", "far", "level_bits"]


@dataclass(frozen=True)
class SeedCode:
    choose: int  # thiscall on the tree record (byte)
    record_table: int  # the record's virtual functions
    random: int  # the game's random number
    seeds: int
    count: int


OBLIVION_SEED = SeedCode(0x004BA060, 0x00A44FB4, 0x0047DF80, 0x4C, 0x52)
FALLOUT3_SEED = SeedCode(0x0076F030, 0x00F76FF0, 0x009DA450, 0x60, 0x66)
SEEDS = (11, 22, 33, 44, 55)
NO_BYTE = 0xFF
GAME_RANDOM_NUMBERS = (0, 7, 32767)


def seed_choices(emu: Emu, code: SeedCode, record: int, seeds: int) -> list[list[object]]:
    rows: list[list[object]] = []
    drawn = 0
    emu.replace_function(code.random, lambda _emu: (drawn, 0))
    emu.w32(record, code.record_table)
    emu.w32(record + code.seeds, seeds)
    emu.write(seeds, struct.pack(f"<{len(SEEDS)}I", *SEEDS))
    for count in range(len(SEEDS) + 1):
        emu.write(record + code.count, struct.pack("<H", count))
        for byte in (*range(12), 127, 128, 254):
            drawn = GAME_RANDOM_NUMBERS[1]
            chosen = emu.call(code.choose, byte, ecx=record)
            rows.append([" ".join(map(str, SEEDS[:count])), byte, "", chosen])
        for drawn in GAME_RANDOM_NUMBERS:
            chosen = emu.call(code.choose, NO_BYTE, ecx=record)
            rows.append([" ".join(map(str, SEEDS[:count])), NO_BYTE, drawn, chosen])
    return rows


SEED_COLUMNS = ["record_seeds", "reference_byte", "random_number", "seed"]

MAKE_BILLBOARD = 0x004BA780  # thiscall on the tree record (z up)
BILLBOARD_TEXTURE_PATH = 0x004B9C40  # first thing it asks for once it wants a billboard
MAKE_BILLBOARD_MESH = 0x004BA3C0  # thiscall on the tree record (where to put the mesh, z up)
MESH_DATA = 0x0071FB40
MESH_DATA_ARGUMENTS = 9
RECORD_SIZE, RECORD_WIDTH, RECORD_HEIGHT = 0x100, 0x78, 0x7C
WIDTHS = (-1.0, 0.0, 1e-3, 199.0, 200.0, 200.00002, 201.0, 700.0)
HEIGHTS = (-350.0, -1.0, 0.0, 1e-3, 349.0, 350.0, 350.00003, 351.0, 1400.0)
BILLBOARD_CORNERS = 4


def billboards(readers: GameReaders) -> list[list[object]]:
    emu = readers.emu
    corners: list[float] = []

    def take_mesh(emulator: Emu) -> tuple[int, int]:
        corners[:] = struct.unpack("<12f", emulator.read(emulator.stack_arg(1), 12 * BILLBOARD_CORNERS))
        return readers.zeroed(RECORD_SIZE), MESH_DATA_ARGUMENTS

    emu.stop_at(BILLBOARD_TEXTURE_PATH, "billboard wanted")
    emu.replace_function(MESH_DATA, take_mesh)
    record, mesh = readers.zeroed(RECORD_SIZE), readers.zeroed(4)
    rows: list[list[object]] = []
    for width, height in itertools.product(WIDTHS, HEIGHTS):
        emu.wf32(record + RECORD_WIDTH, width)
        emu.wf32(record + RECORD_HEIGHT, height)
        try:
            emu.call(MAKE_BILLBOARD, 1, ecx=record)
            wanted = 0
        except StoppedAtError:
            wanted = 1
        emu.call(MAKE_BILLBOARD_MESH, mesh, 1, ecx=record)
        sizes = [emu.rf32(record + RECORD_WIDTH), emu.rf32(record + RECORD_HEIGHT)]
        rows.append([*sizes, wanted, *(corners if wanted else [""] * len(corners))])
    return rows


BILLBOARD_COLUMNS = ["width", "height", "billboard"]
BILLBOARD_COLUMNS += [f"corner{i}_{axis}" for i in range(BILLBOARD_CORNERS) for axis in "xyz"]


MAKE_LAST_LOD_BILLBOARD = 0x00562E20  # thiscall on the grown tree (its record)
MATRIX_STACK = (0x007879A0, 0x0078B690, 0x0078D140, 0x0078C110)
GROWN_TREE_FILE = 0x0C


def last_lod_billboards(readers: GameReaders) -> list[list[object]]:
    emu = readers.emu
    for address in MATRIX_STACK:
        emu.replace_function(address, lambda _e: (0, 0))
    emu.stop_at(MESH_DATA, "square made")
    tree, record = readers.zeroed(RECORD_SIZE), readers.zeroed(RECORD_SIZE)
    emu.w32(tree + GROWN_TREE_FILE, readers.zeroed(RECORD_SIZE))
    rows: list[list[object]] = []
    for width, height in itertools.product(WIDTHS, HEIGHTS):
        emu.wf32(record + RECORD_WIDTH, width)
        emu.wf32(record + RECORD_HEIGHT, height)
        with contextlib.suppress(StoppedAtError):
            emu.call(MAKE_LAST_LOD_BILLBOARD, record, ecx=tree)
        corners = struct.unpack("<12f", emu.read(emu.stack_arg(1), 12 * BILLBOARD_CORNERS))
        rows.append([emu.rf32(record + RECORD_WIDTH), emu.rf32(record + RECORD_HEIGHT), *corners])
    return rows


LAST_LOD_BILLBOARD_COLUMNS = [column for column in BILLBOARD_COLUMNS if column != "billboard"]


FO3_MAKE_TYPE_MESH = 0x005C42A0  # (tree type)
FO3_SET_INSTANCE = 0x00B80220  # thiscall (index, x, y, z, rotation, scale)
FO3_INSTANCES = 0x64
FO3_RENDERER_ALLOCATORS = (0x00C81250, 0x00C81110)
FO3_MESH_DATA = 0x00C9E000
FO3_SHADER_PACKAGE, DISTANT_TREE_SHADER = "shaderpackage013.sdp", "DISTTREE.vso"
INSTANCE_DATA = 9  # first shader constant of the instances, two each
CORNERS = 8
DISTANT_TREES = (  # width, height, then x, y, z, rotation, scale
    (300.0, 700.0, 0.0, 0.0, 0.0, 0.0, 1.0),
    (300.0, 700.0, 1000.0, -2000.0, 500.0, 0.0, 1.5),
    (512.5, 433.25, -4096.5, 8000.25, 7123.75, 1.0, 0.75),
    (512.5, 433.25, -4096.5, 8000.25, 7123.75, -2.5, 1.0),
    (1000.0, 1200.0, 12.0, 34.0, 56.0, 1.5707964, 1.0),
    (1000.0, 1200.0, 12.0, 34.0, 56.0, 3.1415927, 2.0),
    (1000.0, 1200.0, 12.0, 34.0, 56.0, 7.5, 0.0),
)


def distant_tree_corners(exe: GameExe) -> list[list[object]]:
    package = dict(read_package(exe.path.parent / "Data" / "Shaders" / FO3_SHADER_PACKAGE))
    shader = package[DISTANT_TREE_SHADER]
    fallout3 = Fallout3(exe)
    emu = fallout3.emu
    for allocator in FO3_RENDERER_ALLOCATORS:
        emu.replace_function(allocator, lambda e: (fallout3.zeroed(e.stack_arg(0)), 0))
    emu.stop_at(FO3_MESH_DATA, "mesh made")
    unprojected = {row: [float(row == column) for column in range(4)] for row in range(4)}
    rows: list[list[object]] = []
    for width, height, *placement in DISTANT_TREES:
        tree_type = fallout3.zeroed(0x20)
        emu.write(tree_type, struct.pack("<I2f4f", 0, width, height, 0.25, 0.5, 0.75, 1.0))
        try:
            emu.call(FO3_MAKE_TYPE_MESH, tree_type)
        except StoppedAtError:
            stack = emu.uc.reg_read(UC_X86_REG_ESP)
        positions, texcoords = emu.r32(stack + 8), emu.r32(stack + 20)
        shader_object, instances = fallout3.zeroed(FO3_INSTANCES + 4), fallout3.zeroed(32)
        emu.w32(shader_object + FO3_INSTANCES, instances)
        emu.call(FO3_SET_INSTANCE, 0, *placement, ecx=shader_object)
        instance = struct.unpack("<8f", emu.read(instances, 32))
        constants = {**unprojected, INSTANCE_DATA: instance[:4], INSTANCE_DATA + 1: instance[4:]}
        for corner in range(CORNERS):
            position = struct.unpack("<3f", emu.read(positions + 12 * corner, 12))
            u, v = struct.unpack("<2f", emu.read(texcoords + 8 * corner, 8))
            vertex = {"v0": [*position, 1.0], "v1": [u, v, 0.0, 0.0], "v2": [0.0] * 4}
            placed = run_shader(shader, constants, vertex)
            rows.append([width, height, *placement, corner, *position, u, v, *placed["oPos0"][:3]])
    return rows


DISTANT_TREE_COLUMNS = [
    *("width", "height", "x", "y", "z", "rotation", "scale", "corner"),
    *("corner_x", "corner_y", "corner_z", "u", "v", "placed_x", "placed_y", "placed_z"),
]


LAND_SQUARE_SHOW_TREES = 0x005C99D0  # thiscall on a square of the distant land (viewer's position)
TREE_BLOCK_LOAD, TREE_BLOCK_LOAD_ARGUMENTS = 0x005C2B20, 4
TREE_BLOCK_UNLOAD = 0x005C30C0
TREE_LOAD_DISTANCE = 0x010FD8DC
TREE_TYPES_READ = 0x012213E8
LAND_SQUARE_SIZE, SQUARE_LEVEL, SQUARE_TREE_BLOCK, SQUARE_QUARTERS, SQUARE_CENTRE = 0x60, 0x04, 0x18, 0x20, 0x34
CELL = 4096.0
TREE_BLOCK_LEVEL = 8
SQUARE_CORNER = (-16, 8)  # in cells
LOAD_DISTANCES = (0.0, 25000.0, 40000.0)
VIEWERS_FROM_CORNER = (
    *((x, 100.0) for x in (-40000.0, -39999.0, -25000.0, -24999.0, -1.0, 0.0, 16384.0, 32768.0, 32769.0)),
    *((x, 100.0) for x in (57767.0, 57768.0, 72767.0, 72768.0)),
    *((100.0, y) for y in (-25000.0, -24999.0, 57767.0, 57768.0)),
    *((-15000.0, -20000.0), (-14999.0, -20000.0), (-24000.0, -32000.0), (47767.0, 52768.0), (47768.0, 52768.0)),
)
SQUARES = ((4, "4"), (8, "8"), (16, "8"), (16, "16"))  # the square's level, and whose trees are looked at


def distant_tree_loading(exe: GameExe) -> list[list[object]]:
    fallout3 = Fallout3(exe)
    emu = fallout3.emu
    block = fallout3.zeroed(0x60)
    emu.replace_function(TREE_BLOCK_LOAD, lambda _e: (block, TREE_BLOCK_LOAD_ARGUMENTS))
    emu.replace_function(TREE_BLOCK_UNLOAD, lambda _e: (0, 0))
    emu.write(TREE_TYPES_READ, b"\1")
    viewer = fallout3.zeroed(12)

    def square(level: int) -> int:
        made = fallout3.zeroed(LAND_SQUARE_SIZE)
        emu.w32(made + SQUARE_LEVEL, level)
        centre = [(corner + level / 2) * CELL for corner in SQUARE_CORNER]
        emu.write(made + SQUARE_CENTRE, struct.pack("<2f", *centre))
        return made

    rows: list[list[object]] = []
    for (level, trees_of), distance, offset in itertools.product(SQUARES, LOAD_DISTANCES, VIEWERS_FROM_CORNER):
        position = [corner * CELL + along for corner, along in zip(SQUARE_CORNER, offset, strict=True)]
        emu.wf32(TREE_LOAD_DISTANCE, distance)
        emu.write(viewer, struct.pack("<3f", *position, 5000.0))
        for loaded in (0, 1):
            top = square(level)
            quarter = square(TREE_BLOCK_LEVEL)
            if level > TREE_BLOCK_LEVEL:
                emu.w32(top + SQUARE_QUARTERS, quarter)
            looked_at = top if int(trees_of) == level else quarter
            emu.w32(looked_at + SQUARE_TREE_BLOCK, block * loaded)
            emu.call(LAND_SQUARE_SHOW_TREES, viewer, ecx=top)
            after = int(emu.r32(looked_at + SQUARE_TREE_BLOCK) != 0)
            rows.append([level, trees_of, *SQUARE_CORNER, distance, *position, loaded, after])
    return rows


TREE_LOADING_COLUMNS = [
    *("square_level", "trees_of_level", "corner_cell_x", "corner_cell_y", "load_distance"),
    *("viewer_x", "viewer_y", "loaded_before", "loaded_after"),
]


def _write(name: str, exe: GameExe, columns: list[str], rows: list[list[object]]) -> None:
    generator = f"re/libspt_re/play_rules.py ({name})"
    written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
    print(f"{written}: {len(rows)} cases")


def main() -> None:
    oblivion = GameExe.locate()
    readers = GameReaders(oblivion)
    levels: list[list[object]] = []
    for bits, control in X87_CONTROL.items():
        readers.emu.fpu_control = control
        inner = readers.zeroed(INNER_TREE_SIZE)
        levels += [[bits, *row] for row in lod_levels(readers.emu, OBLIVION_LOD_LEVEL, inner)]
    _write("spt-lod-level", oblivion, ["x87_bits", *LOD_LEVEL_COLUMNS], levels)
    record, seeds = readers.zeroed(RECORD_SIZE), readers.zeroed(4 * len(SEEDS))
    _write("spt-seed-choice", oblivion, SEED_COLUMNS, seed_choices(readers.emu, OBLIVION_SEED, record, seeds))
    _write("spt-billboard-size", oblivion, BILLBOARD_COLUMNS, billboards(readers))
    own = last_lod_billboards(GameReaders(oblivion))
    _write("spt-last-lod-billboard", oblivion, LAST_LOD_BILLBOARD_COLUMNS, own)

    exe = locate_fallout3()
    fallout3 = Fallout3(exe)
    inner = fallout3.zeroed(INNER_TREE_SIZE)
    _write("spt-fo3-lod-level", exe, LOD_LEVEL_COLUMNS, lod_levels(fallout3.emu, FALLOUT3_LOD_LEVEL, inner))
    _write("spt-fo3-distant-tree-corners", exe, DISTANT_TREE_COLUMNS, distant_tree_corners(exe))
    _write("spt-fo3-distant-tree-loading", exe, TREE_LOADING_COLUMNS, distant_tree_loading(exe))
    record, seeds = fallout3.zeroed(RECORD_SIZE), fallout3.zeroed(4 * len(SEEDS))
    _write("spt-fo3-seed-choice", exe, SEED_COLUMNS, seed_choices(fallout3.emu, FALLOUT3_SEED, record, seeds))


if __name__ == "__main__":
    main()
