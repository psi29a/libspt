# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Build tree physics shapes with both games' own code and keep the numbers they hand to the physics engine.

    uv run --project re spt-physics-shape-oracles <folder with <game>/trees/*.spt>

Few shipped files have collision objects, so each case is a shipped tree with a made-up block 12000,
loaded and grown at ten times its size. The physics engine's own classes are never entered.
"""

from __future__ import annotations

import struct
import sys
from collections.abc import Callable
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass
from itertools import chain, product
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ESP

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.spt_models import read_spt
from libspt_re.spt_oracles import (
    COMPUTE,
    LOAD_TREE,
    SEEDED_FROM_CLOCK,
    TREE_CONSTRUCTOR,
    TREE_OBJECT_SIZE,
    TREE_SIZE_CONVERSION,
    GameReaders,
    _bits,
)

PROCESSES = 6
X87_CONTROL = {24: 0x007F, 53: 0x027F}
BASE_FILE = Path("obl/trees/shrubms14boxwood.spt")
COLLISION_BLOCK, COLLISION_BLOCK_END, FIRST_OBJECT = 12000, 12001, 12002
SPHERE, CAPSULE, BOX = range(3)
SIZES = (1, 2, 3)  # how many each type has

CollisionObject = tuple[int, tuple[float, float, float], tuple[float, ...]]

LISTS: dict[str, tuple[CollisionObject, ...]] = {
    "sphere": ((SPHERE, (0.1, -0.2, 1.3), (0.7,)),),
    "sphere of radius 0": ((SPHERE, (3.3, 4.7, 0.0), (0.0,)),),
    "sphere of negative radius": ((SPHERE, (1.0, 2.0, 3.0), (-0.45,)),),
    "capsule": ((CAPSULE, (0.1, -0.2, 0.3), (0.35, 6.1)),),
    "capsule shorter than its two radii": ((CAPSULE, (1.7, 0.9, -0.4), (2.3, 3.1)),),
    "capsule of length 0": ((CAPSULE, (1.7, 0.9, -0.4), (0.3, 0.0)),),
    "box": ((BOX, (0.1, -0.2, 0.3), (0.7, 1.9, 5.3)),),
    "box of negative height": ((BOX, (-7.7, 0.03, 12.1), (0.7, 1.9, -5.3)),),
    "two spheres": ((SPHERE, (0.1, -0.2, 1.3), (0.7,)), (SPHERE, (0.3, 0.6, 4.9), (1.1,))),
    "sphere, capsule, box, sphere": (
        (SPHERE, (0.1, -0.2, 1.3), (0.7,)),
        (CAPSULE, (0.1, -0.2, 0.3), (0.35, 6.1)),
        (BOX, (0.1, -0.2, 0.3), (0.7, 1.9, 5.3)),
        (SPHERE, (-0.9, 0.2, 7.3), (0.13,)),
    ),
    "capsule and box": ((CAPSULE, (0.1, -0.2, 0.3), (0.35, 6.1)), (BOX, (0.1, -0.2, 0.3), (0.7, 1.9, 5.3))),
    "nine spheres": tuple((SPHERE, (0.1 * i, -0.3 * i, 1.7 * i), (0.05 + 0.11 * i,)) for i in range(9)),
}
REFERENCE_SCALES = (1.0, 0.5, 1.37, 2.0)
SWITCHED_OFF = ("sphere", "two spheres")  # also run with bTreeTops off, as the games ship

COLUMNS = ["objects", "types", "positions", "sizes", "tree_tops", "reference_scale", "shape", "shape_numbers"]


def with_collision_objects(data: bytes, objects: tuple[CollisionObject, ...]) -> bytes:
    """The file with a block 12000 before its last block."""
    block = struct.pack("<I", COLLISION_BLOCK)
    for kind, position, sizes in objects:
        block += struct.pack(f"<I{3 + SIZES[kind]}f", FIRST_OBJECT + kind, *position, *sizes)
    block += struct.pack("<I", COLLISION_BLOCK_END)
    _, start, _ = max(read_spt(data).blocks, key=lambda found: found[1])
    return data[:start] + block + data[start:]


@dataclass(frozen=True)
class Builder:
    """Where a game's shape builder has every number of a shape ready, and what of the engine to leave out."""

    build: int  # thiscall on the tree's form, (tree, reference scale)
    tree_tops: int  # the setting's byte
    size_conversion: int  # fTreeSizeConversion's float, which start-up code fills in Oblivion
    form_slot: int  # the form's virtual function that gives the physics material
    shapes: dict[int, tuple[str, Callable[[Emu], str]]]  # address: shape, its numbers
    finished: int  # the end of the common path, reached when no shape's numbers were
    returned_objects: tuple[int, ...]  # allocators the growth oracles don't replace already, cdecl (size)
    grow_array: int  # cdecl (array, element size)
    left_out: tuple[int, ...]


def _spheres(emu: Emu, array: int) -> str:
    data, count = emu.r32(array), emu.r32(array + 4)
    return ";".join(_bits(emu, data + 16 * i, 4) for i in range(count))


def _oblivion_sphere(emu: Emu) -> str:
    esp = emu.uc.reg_read(UC_X86_REG_ESP)  # the radius and one more argument are pushed
    return f"{_bits(emu, esp + 8 + 0x84, 3)},{_bits(emu, esp, 1)}"


def _oblivion_box(emu: Emu) -> str:
    esp = emu.uc.reg_read(UC_X86_REG_ESP)  # one argument pushed: the half sizes
    return f"{_bits(emu, esp + 4 + 0x84, 3)},{_bits(emu, emu.r32(esp), 3)}"


def _oblivion_capsule(emu: Emu) -> str:
    capsule = emu.r32(emu.uc.reg_read(UC_X86_REG_ESP))
    return ",".join((_bits(emu, capsule + 0x10, 3), _bits(emu, capsule + 0x20, 3), _bits(emu, capsule + 4, 1)))


def _fallout3_frame(*parts: tuple[int, int]) -> Callable[[Emu], str]:
    return lambda emu: ",".join(_bits(emu, emu.uc.reg_read(UC_X86_REG_EBP) - below, count) for below, count in parts)


OBLIVION = Builder(
    build=0x00565510,
    tree_tops=0x00B1274C,
    size_conversion=0x00B39E18,
    form_slot=0xA4,
    shapes={
        0x0056588F: ("sphere", _oblivion_sphere),
        0x00565819: ("capsule", _oblivion_capsule),
        0x00565724: ("box", _oblivion_box),
        0x00565A6E: ("spheres", lambda emu: _spheres(emu, emu.r32(emu.uc.reg_read(UC_X86_REG_ESP)) + 4)),
    },
    finished=0x00565ADB,
    returned_objects=(),
    grow_array=0x008A6EE0,
    left_out=(0x004A7A60,),
)
FALLOUT3 = Builder(
    build=0x006CF9F0,
    tree_tops=0x0110517C,
    size_conversion=0x01105078,
    form_slot=0x108,
    shapes={
        0x006CFE93: ("sphere", _fallout3_frame((0x100, 3), (0x2C, 1))),
        0x006CFDBB: ("capsule", _fallout3_frame((0x70, 3), (0x60, 3), (0x7C, 1))),
        0x006CFCAC: ("box", _fallout3_frame((0x100, 3), (0x60, 3))),
        0x006D0046: ("spheres", lambda emu: _spheres(emu, emu.uc.reg_read(UC_X86_REG_EBP) - 0x5C)),
    },
    finished=0x006D0097,
    returned_objects=(0x00C81250,),
    grow_array=0x00A1BC20,
    left_out=(0x00A04C40,),
)


def _oblivion_tree(data: bytes) -> tuple[Emu, Callable[[int], int], int]:
    readers = GameReaders(GameExe.locate())
    emu = readers.emu
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    return emu, readers.zeroed, tree


def _fallout3_tree(data: bytes) -> tuple[Emu, Callable[[int], int], int]:
    fallout3 = Fallout3(locate_fallout3())
    return fallout3.emu, fallout3.zeroed, fallout3.grow(data)


def _grown_at_game_size(data: bytes) -> bytes:
    """The file with its tree size (2006) as the games set it before growth."""
    size = read_spt(data).properties[2006]
    field = struct.pack("<If", 2006, size)
    if data.count(field) != 1:
        raise ValueError("the file doesn't hold its size exactly once")
    return data.replace(field, struct.pack("<If", 2006, TREE_SIZE_CONVERSION * size))


def _shapes(job: tuple[str, str, Path]) -> list[list[object]]:
    game, name, directory = job
    objects = LISTS[name]
    data = with_collision_objects(_grown_at_game_size((directory / BASE_FILE).read_bytes()), objects)
    if game == "oblivion":
        builder, (emu, zeroed, tree) = OBLIVION, _oblivion_tree(data)
    else:
        builder, (emu, zeroed, tree) = FALLOUT3, _fallout3_tree(data)

    def grow_array(emu: Emu) -> tuple[int, int]:
        array, element = emu.stack_arg(0), emu.stack_arg(1)
        used, capacity = emu.r32(array + 4), emu.r32(array + 8) & 0x3FFFFFFF
        larger = max(1, 2 * capacity)
        room = zeroed(element * larger)
        emu.write(room, emu.read(emu.r32(array), element * used) if used else b"")
        emu.w32(array, room)
        emu.w32(array + 8, larger)
        return 0, 0

    for allocator in builder.returned_objects:
        emu.replace_function(allocator, lambda emu: (zeroed(emu.stack_arg(0)), 0))
    emu.replace_function(builder.grow_array, grow_array)
    for function in builder.left_out:
        emu.replace_function(function, lambda _emu: (0, 0))
    for address, (shape, _) in builder.shapes.items():
        emu.stop_at(address, shape)
    emu.stop_at(builder.finished, "none")
    numbers = {shape: read for shape, read in builder.shapes.values()}

    emu.wf32(builder.size_conversion, TREE_SIZE_CONVERSION)
    material = zeroed(16)
    emu.write(material, b"\x33\xc0\xc3")  # return 0
    form, functions = zeroed(16), zeroed(builder.form_slot + 4)
    emu.w32(form, functions)
    emu.w32(functions + builder.form_slot, material)

    types = " ".join(str(kind) for kind, _, _ in objects)
    positions = " ".join(f"{value:.9g}" for _, position, _ in objects for value in position)
    sizes = " ".join(f"{value:.9g}" for _, _, sizes in objects for value in sizes)
    rows: list[list[object]] = []
    precisions = X87_CONTROL if game == "oblivion" else {"": emu.fpu_control}
    settings = (1, 0) if name in SWITCHED_OFF else (1,)
    for (x87_bits, control), tree_tops, scale in product(precisions.items(), settings, REFERENCE_SCALES):
        emu.fpu_control = control
        emu.write(builder.tree_tops, bytes([tree_tops]))
        shape, found = "none", ""
        try:
            emu.call(builder.build, tree, scale, ecx=form)
        except StoppedAtError as stop:
            shape = stop.name
            found = numbers[shape](emu) if shape in numbers else ""
        rows.append([x87_bits, name, types, positions, sizes, tree_tops, scale, shape, found])
    return rows


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    directory = Path(sys.argv[1])
    with ProcessPoolExecutor(PROCESSES) as pool:
        oblivion = pool.map(_shapes, [("oblivion", name, directory) for name in LISTS])
        fallout3 = pool.map(_shapes, [("fallout3", name, directory) for name in LISTS])
        oblivion_rows = sorted(chain.from_iterable(oblivion), key=lambda row: row[0])
        tables = {
            "spt-physics-shapes": (GameExe.locate().sha256, ["x87_bits", *COLUMNS], oblivion_rows),
            "spt-fo3-physics-shapes": (
                locate_fallout3().sha256,
                COLUMNS,
                [row[1:] for row in chain.from_iterable(fallout3)],
            ),
        }
    for table, (sha256, columns, rows) in tables.items():
        generator = f"re/libspt_re/physics_shapes.py ({table}); trees: obl/{BASE_FILE.name} with a block 12000"
        written = write_cases(table, generator=generator, exe_sha256=sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
