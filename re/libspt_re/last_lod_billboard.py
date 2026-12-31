# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Turn the billboard a grown tree becomes far away towards a camera, with each game's own code.

    uv run --project re spt-last-lod-billboard-oracles

notes/distant-billboards.md says what each address is.
"""

from __future__ import annotations

import itertools
import math
import struct
from collections.abc import Callable, Sequence
from dataclasses import dataclass

from unicorn.x86_const import UC_X86_REG_ESP

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders

Vector = Sequence[float]
Matrix = Sequence[Sequence[float]]

CORNERS = 4
RECORD_SIZE = 0x100
OBJECT_SIZE = 0x100
IDENTITY = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
QUARTER_TURN = -1.5707963705062866


@dataclass(frozen=True)
class BillboardCode:
    make_quad: int  # thiscall on the record
    quad_arguments: Callable[[int], tuple[int, int]]  # where to put the quad, and 0 for one that lies down
    mesh_data: int
    record_height: int
    turn: int  # thiscall on the node (camera)
    parent: int
    local: int  # rotation, position, scale
    world: int
    flags: int


OBLIVION = BillboardCode(0x004BA3C0, lambda out: (out, 0), 0x0071FB40, 0x7C, 0x00721B70, 0x1C, 0x30, 0x64, 0xDC)
FALLOUT3 = BillboardCode(0x0076E740, lambda out: (0, out), 0x00C9E000, 0x90, 0x00CAD1E0, 0x18, 0x34, 0x68, 0xAC)
FALLOUT3_RENDERER_ALLOCATORS = (0x00C81250, 0x00C81110)
POSITION_IN_TRANSFORM = 0x24
FACES_CAMERA_POSITION_ABOUT_ITS_UP_AXIS = 9

TREE_POSITION = (1000.5, -2000.25, 300.125)
CAMERA_OFFSETS = (
    *((0.0, -5000.0, 0.0), (5000.0, 0.0, 0.0), (0.0, 5000.0, 0.0), (-5000.0, 0.0, 0.0)),
    *((3000.0, -4000.0, 1500.0), (-1234.5, 678.25, -900.0), (0.0, 0.0, 4000.0), (0.5, 0.0, 9000.0)),
)
TURNS = ((0.0, 0.0, 0.0), (0.0, 0.0, 45.0), (0.0, 0.0, 200.0), (25.0, 0.0, 0.0), (10.0, -30.0, 75.0))  # in degrees
SIDES_AND_SCALES = ((768.0, 1.0), (1000.0, 1.5))


def _product(a: Matrix, b: Matrix) -> list[list[float]]:
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def _applied(matrix: Matrix, vector: Vector) -> list[float]:
    return [sum(m * v for m, v in zip(row, vector, strict=True)) for row in matrix]


def _rotation(turns: Vector) -> list[list[float]]:
    (sx, cx), (sy, cy), (sz, cz) = ((math.sin(math.radians(a)), math.cos(math.radians(a))) for a in turns)
    about_x = ((1.0, 0.0, 0.0), (0.0, cx, -sx), (0.0, sx, cx))
    about_y = ((cy, 0.0, sy), (0.0, 1.0, 0.0), (-sy, 0.0, cy))
    about_z = ((cz, -sz, 0.0), (sz, cz, 0.0), (0.0, 0.0, 1.0))
    exact = _product(about_z, _product(about_y, about_x))
    return [list(struct.unpack("<3f", struct.pack("<3f", *row))) for row in exact]


def _stood_up() -> list[list[float]]:
    """The turn the games give the billboard's node when they make it: its y axis becomes the tree's z axis."""
    cosine, sine = math.cos(QUARTER_TURN), math.sin(QUARTER_TURN)
    return [[1.0, 0.0, 0.0], [0.0, cosine, sine], [0.0, -sine, cosine]]


def _write_transform(emu: Emu, address: int, rotation: Matrix, position: Vector, scale: float) -> None:
    emu.write(address, struct.pack("<13f", *itertools.chain(*rotation), *position, scale))


def _quad(emu: Emu, code: BillboardCode, zeroed: Callable[[int], int], side: float) -> tuple[list[Vector], ...]:
    record = zeroed(RECORD_SIZE)
    emu.wf32(record + code.record_height, side)
    try:
        emu.call(code.make_quad, *code.quad_arguments(zeroed(4)), ecx=record)
    except StoppedAtError:
        stack = emu.uc.reg_read(UC_X86_REG_ESP)
    else:
        raise ValueError("no quad was made")
    positions, normals, coordinates = (emu.r32(stack + 4 * index) for index in (2, 3, 5))
    corners = [struct.unpack("<3f", emu.read(positions + 12 * i, 12)) for i in range(CORNERS)]
    ups = [struct.unpack("<3f", emu.read(normals + 12 * i, 12)) for i in range(CORNERS)]
    places = [struct.unpack("<2f", emu.read(coordinates + 8 * i, 8)) for i in range(CORNERS)]
    return corners, ups, places


def turned_billboards(emu: Emu, code: BillboardCode, zeroed: Callable[[int], int]) -> list[list[object]]:
    emu.stop_at(code.mesh_data, "quad made")
    quads = {side: _quad(emu, code, zeroed, side) for side, _ in SIDES_AND_SCALES}
    rows: list[list[object]] = []
    for (side, scale), turns, offset in itertools.product(SIDES_AND_SCALES, TURNS, CAMERA_OFFSETS):
        rotation = _rotation(turns)
        tree, node, camera = (zeroed(OBJECT_SIZE) for _ in range(3))
        eye = [a + b for a, b in zip(TREE_POSITION, offset, strict=True)]
        _write_transform(emu, tree + code.world, rotation, TREE_POSITION, scale)
        _write_transform(emu, node + code.local, _stood_up(), (0.0, 0.0, 0.0), 1.0)
        _write_transform(emu, camera + code.world, IDENTITY, eye, 1.0)
        emu.w32(node + code.parent, tree)
        emu.write(node + code.flags, struct.pack("<H", FACES_CAMERA_POSITION_ABOUT_ITS_UP_AXIS))
        emu.call(code.turn, camera, ecx=node)
        world = struct.unpack("<13f", emu.read(node + code.world, 52))
        turned = [world[0:3], world[3:6], world[6:9]]
        corners, normals, places = quads[side]
        row: list[object] = [side, *eye, *TREE_POSITION, *itertools.chain(*rotation), scale]
        for corner, (u, v) in zip(corners, places, strict=True):
            at = [p * world[12] + base for p, base in zip(_applied(turned, corner), world[9:12], strict=True)]
            row += [*at, u, v]
        if any(normal != normals[0] for normal in normals):
            raise ValueError(f"the corners' normals differ: {normals}")
        rows.append([*row, *_applied(turned, normals[0])])
    return rows


COLUMNS = ["side", "camera_x", "camera_y", "camera_z", "tree_x", "tree_y", "tree_z"]
COLUMNS += [f"rotation_{row}{column}" for row in "xyz" for column in "xyz"] + ["scale"]
COLUMNS += [f"corner{i}_{of}" for i in range(CORNERS) for of in "xyzuv"] + ["normal_x", "normal_y", "normal_z"]


def _write(name: str, exe: GameExe, rows: list[list[object]]) -> None:
    generator = f"re/libspt_re/last_lod_billboard.py ({name})"
    print(write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=COLUMNS, rows=rows))


def main() -> None:
    oblivion = GameExe.locate()
    readers = GameReaders(oblivion)
    _write("spt-last-lod-turning", oblivion, turned_billboards(readers.emu, OBLIVION, readers.zeroed))

    exe = locate_fallout3()
    fallout3 = Fallout3(exe)
    for allocator in FALLOUT3_RENDERER_ALLOCATORS:
        fallout3.emu.replace_function(allocator, lambda e: (fallout3.zeroed(e.stack_arg(0)), 0))
    _write("spt-fo3-last-lod-turning", exe, turned_billboards(fallout3.emu, FALLOUT3, fallout3.zeroed))


if __name__ == "__main__":
    main()
