# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Let Oblivion read made-up `.cmp` files and choose which distant trees and other objects it loads, and when.

    uv run --project re spt-distant-cells-oracles

notes/distant-billboards.md ("The .cmp files") says what each address is.
"""

from __future__ import annotations

import itertools
import struct
from collections.abc import Callable, Sequence
from dataclasses import dataclass

from unicorn.x86_const import UC_X86_REG_ECX

from libspt_re.billboard_range import (
    CELL_KEY,
    CELL_POSITION,
    CELL_SIZE,
    DISTANT_COUNT,
    DISTANT_OBJECTS_ON,
    DISTANT_TREE_RANGE,
    DISTANT_TREES_ON,
    GRID_CELLS,
    GRID_WIDTH,
    LOADED_GRIDS,
    REMOVE_CELL_BILLBOARDS,
    UPDATE_GRID,
    DistantGrid,
)
from libspt_re.emu import Emu, EmuError
from libspt_re.exe import GameExe
from libspt_re.oracle import Value, write_cases

MAKE_WORLDSPACE, READ_CMP = 0x4F2A10, 0x4F28B0
ASSIGN_POINTER = 0x75FA90
FORMAT_STRING, OPEN_FILE = 0x402E30, 0x431690
ALREADY_LOADED, MAKE_REQUEST, DROP_REQUEST = 0x4BDE80, 0x4BCE00, 0x4BD230
MAKE_NODE = 0x70B780
READ_LOD, RECORD_BY_ID, CAST, ADD_TO_MAP = 0x4D16D0, 0x46B250, 0x9832E6, 0x452570
MAKE_PLACES, RESERVE_PLACES = 0x4CC7C0, 0x4CA040
WORLDSPACE_SIZE, PARENT, WORLDSPACE_FLAGS = 0xE0, 0x7C, 0xDC
REQUEST_KIND = 0x24
RECORD_TYPE = 4

GRIDS_TO_LOAD, COUNT, TREE_RANGE = 5, 6, 3
NEAREST, TREES_END, GRID_END = 3, 5, 8
TREES_ONLY, OTHERS_ONLY, BOTH = 1, 2, 4
KINDS = {TREES_ONLY: "trees", OTHERS_ONLY: "others", BOTH: "trees and others"}
TREE, STATIC, PLANT = 0x1E, 0x1C, 0x1F

Cell = tuple[int, int]
CMP_FLAGS = (None, *range(8))


@dataclass(frozen=True)
class Cmp:
    flags: int
    cells: Sequence[Cell] = ()

    def packed(self) -> bytes:
        return b"".join(struct.pack("<2h", y, x) for x, y in self.cells) + struct.pack("<I", self.flags)


class GameFile:
    """A file object as the game's own readers expect it."""

    def __init__(self, emu: Emu, zeroed: Callable[[int], int]) -> None:
        self.emu, self.data, self.at = emu, b"", 0
        self.object, table = zeroed(0x40), zeroed(0x80)
        for slot, handler in {
            0x00: lambda _e: (0, 1),
            0x0C: self._skip,
            0x18: lambda _e: (0, 2),
            0x1C: lambda _e: (len(self.data), 0),
            0x38: lambda e: (self._read(e.stack_arg(0), e.stack_arg(1)), 2),
        }.items():
            emu.w32(table + slot, self._function(zeroed, handler))
        emu.w32(self.object, table)
        emu.w32(self.object + 4, self._function(zeroed, lambda e: (self._read(e.stack_arg(1), e.stack_arg(2)), 0)))
        emu.write(self.object + 0x24, b"\1")

    def _function(self, zeroed: Callable[[int], int], handler: Callable[[Emu], tuple[int, int]]) -> int:
        address = zeroed(16)
        self.emu.replace_function(address, handler)
        return address

    def holding(self, data: bytes) -> int:
        self.data, self.at = data, 0
        return self.object

    def _read(self, to: int, size: int) -> int:
        part = self.data[self.at : self.at + size]
        self.emu.write(to, part)
        self.at += len(part)
        return len(part)

    def _skip(self, emu: Emu) -> tuple[int, int]:
        self.at += emu.stack_arg(0)
        return 0, 2


class DistantCells:
    def __init__(self, exe: GameExe) -> None:
        self.distant = DistantGrid.from_exe(exe, every_worldspace_has_everything=False)
        self.emu, self.zeroed = self.distant.emu, self.distant.readers.zeroed
        self.file, self.opened = GameFile(self.emu, self.zeroed), 0
        self.asked: dict[Cell, str] = {}
        for function, handler in {
            ASSIGN_POINTER: self._assign,
            FORMAT_STRING: lambda _e: (0, 0),
            OPEN_FILE: lambda _e: (self.opened, 0),
            ALREADY_LOADED: lambda _e: (0, 2),
            MAKE_REQUEST: lambda e: (e.uc.reg_read(UC_X86_REG_ECX), 0),
            DROP_REQUEST: self._keep_request,
            MAKE_NODE: lambda e: (e.uc.reg_read(UC_X86_REG_ECX), 1),
            CELL_KEY: lambda _e: (0, 0),
            REMOVE_CELL_BILLBOARDS: lambda _e: (0, 0),
        }.items():
            self.emu.replace_function(function, handler)
        self.emu.hook_import("KERNEL32.dll!GetCurrentThreadId", lambda _e: (1, 0))
        self.emu.w32(LOADED_GRIDS, GRIDS_TO_LOAD)
        self.emu.w32(DISTANT_COUNT, COUNT)

    def _assign(self, emu: Emu) -> tuple[int, int]:
        pointer = emu.uc.reg_read(UC_X86_REG_ECX)
        emu.w32(pointer, emu.stack_arg(0))
        return pointer, 1

    def _keep_request(self, emu: Emu) -> tuple[int, int]:
        request = emu.uc.reg_read(UC_X86_REG_ECX)
        cell = struct.unpack("<2i", emu.read(request, 8))
        self.asked[cell] = KINDS[emu.r32(request + REQUEST_KIND)]
        return 0, 0

    def worldspace(self, cmp: Cmp | None) -> int:
        world = self.zeroed(WORLDSPACE_SIZE)
        self.emu.call(MAKE_WORLDSPACE, ecx=world)
        self.opened = self.file.holding(cmp.packed()) if cmp else 0
        self.emu.call(READ_CMP, ecx=world)
        return world

    def grid(self) -> int:
        grid = self.distant.make()
        width, cells = self.emu.r32(grid + GRID_WIDTH), self.emu.r32(grid + GRID_CELLS)
        for i in range(width * width):
            position = struct.pack("<2i", i // width - width // 2, i % width - width // 2)
            self.emu.write(cells + CELL_SIZE * i + CELL_POSITION, position)
        return grid

    def asks(self, grid: int, world: int, tree_range: int) -> dict[Cell, str]:
        self.emu.w32(DISTANT_TREE_RANGE, tree_range)
        self.asked = {}
        self.emu.call(UPDATE_GRID, world, ecx=grid)
        return self.asked


def _listed(cell: Cell) -> bool:
    x, y = cell
    return 2 * x > y


ALL_CELLS = list(itertools.product(range(-GRID_END, GRID_END + 1), repeat=2))
LISTED = [cell for cell in ALL_CELLS if _listed(cell)]


def _by_ring(asked: dict[Cell, str]) -> dict[tuple[int, int], str]:
    """What was asked for, by distance and by whether the cell is in the list."""
    answers: dict[tuple[int, int], set[str]] = {}
    for cell in ALL_CELLS:
        ring = max(map(abs, cell)), int(_listed(cell))
        answers.setdefault(ring, set()).add(asked.get(cell, "nothing"))
    if any(len(answer) != 1 for answer in answers.values()):
        raise ValueError("cells at one distance differ")
    return {ring: answer.pop() for ring, answer in answers.items()}


def worldspaces(cells: DistantCells) -> list[list[Value]]:
    """A worldspace entered far from the cells, then the trees' range reaching them."""
    emu, rows = cells.emu, []
    for flags, (trees, others) in itertools.product(CMP_FLAGS, itertools.product((1, 0), repeat=2)):
        emu.write(DISTANT_TREES_ON, bytes([trees]))
        emu.write(DISTANT_OBJECTS_ON, bytes([others]))
        world = cells.worldspace(None if flags is None else Cmp(flags, LISTED))
        grid = cells.grid()
        first = _by_ring(cells.asks(grid, world, TREE_RANGE))
        later = _by_ring(cells.asks(grid, world, COUNT))
        for distance, listed in sorted(first):
            if distance in (0, GRIDS_TO_LOAD // 2, NEAREST, TREES_END, TREES_END + 1, GRID_END):
                ring = distance, listed
                name = "no file" if flags is None else flags
                rows.append([name, trees, others, distance, listed, first[ring], later[ring]])
    return rows


WORLDSPACE_COLUMNS = [
    *("cmp_flags", "show_trees", "show_others", "cells_from_centre", "cell_listed"),
    *("asked_first", "asked_when_trees_reach_it"),
]


def parents(cells: DistantCells) -> list[list[Value]]:
    """Which of the two worldspaces' files counts when one has a parent."""
    emu, rows = cells.emu, []
    emu.write(DISTANT_TREES_ON, b"\1")
    emu.write(DISTANT_OBJECTS_ON, b"\1")
    files = [None, *(Cmp(flags, listed) for flags in (1, 6, 7) for listed in ((), ALL_CELLS))]

    def name(cmp: Cmp | None) -> list[Value]:
        return ["no file", ""] if cmp is None else [cmp.flags, int(bool(cmp.cells))]

    for own, parents_file in itertools.product(files, files):
        world, parent = cells.worldspace(own), cells.worldspace(parents_file)
        emu.w32(world + PARENT, parent)
        asked = _by_ring(cells.asks(cells.grid(), world, TREE_RANGE))
        near, far = asked[TREES_END, 1], asked[GRID_END, 1]
        rows.append([*name(own), *name(parents_file), near, far])
    return rows


PARENT_COLUMNS = [
    *("cmp_flags", "cells_listed", "parent_cmp_flags", "parent_cells_listed"),
    *("asked_near", "asked_far"),
]

WHOLE_FILE = Cmp(5, ((3, -2), (-4, 6))).packed()
ENOUGH_INSTRUCTIONS = 1_000_000


def file_sizes(cells: DistantCells) -> list[list[Value]]:
    """The reader given the first bytes of one file."""
    emu, rows = cells.emu, []
    emu.write(DISTANT_TREES_ON, b"\0")
    emu.write(DISTANT_OBJECTS_ON, b"\1")
    for size in range(len(WHOLE_FILE) + 4):
        world = cells.zeroed(WORLDSPACE_SIZE)
        emu.call(MAKE_WORLDSPACE, ecx=world)
        data = WHOLE_FILE.ljust(size, b"\xee")[:size]
        cells.opened = cells.file.holding(data)
        try:
            emu.call(READ_CMP, ecx=world, instruction_limit=ENOUGH_INSTRUCTIONS)
        except EmuError:
            rows.append([size, data.hex(" "), 0, "", ""])
            continue
        flags = emu.r32(world + WORLDSPACE_FLAGS)
        emu.w32(world + WORLDSPACE_FLAGS, OTHERS_ONLY)
        listed = sorted(cells.asks(cells.grid(), world, TREE_RANGE))
        rows.append([size, data.hex(" "), 1, flags, " ".join(f"{x},{y}" for x, y in listed)])
    return rows


SIZE_COLUMNS = ["size", "bytes", "ends", "flags", "listed_cells"]

ENTRIES = ((TREE, 2), (STATIC, 1), (TREE, 0), (PLANT, 3), (TREE, 1))


def entries(cells: DistantCells) -> list[list[Value]]:
    """Which entries of one `.lod` file each kind of request takes."""
    emu, zeroed = cells.emu, cells.zeroed
    records = []
    for record_type, _count in ENTRIES:
        record = zeroed(0x40)
        emu.write(record + RECORD_TYPE, bytes([record_type]))
        records.append(record)
    data = struct.pack("<I", len(ENTRIES))
    for i, (_type, count) in enumerate(ENTRIES):
        data += struct.pack("<2I", i + 1, count) + bytes(28 * count)
    taken: list[int] = []
    places = zeroed(0x40)
    for offset in (0x04, 0x14, 0x24):
        emu.w32(places + offset, zeroed(0x100))

    def take(e: Emu) -> tuple[int, int]:
        taken.append(e.stack_arg(0))
        return 0, 2

    for function, handler in {
        RECORD_BY_ID: lambda e: (records[e.stack_arg(0) - 1], 0),
        CAST: lambda e: (e.stack_arg(0), 0),
        MAKE_PLACES: lambda _e: (places, 0),
        RESERVE_PLACES: lambda _e: (0, 1),
        ADD_TO_MAP: take,
    }.items():
        emu.replace_function(function, handler)
    rows: list[list[Value]] = []
    for kind, kind_name in KINDS.items():
        taken.clear()
        emu.call(READ_LOD, cells.file.holding(data), zeroed(0x40), kind)
        if cells.file.at != len(data):
            raise EmuError("the .lod file wasn't read to its end")
        for record, (record_type, count) in zip(records, ENTRIES, strict=True):
            rows.append([kind_name, "tree" if record_type == TREE else "other", count, int(record in taken)])
    return rows


ENTRY_COLUMNS = ["asked", "record", "places", "taken"]


def main() -> None:
    exe = GameExe.locate()
    cells = DistantCells(exe)
    for name, columns, make in (
        ("spt-distant-cells", WORLDSPACE_COLUMNS, worldspaces),
        ("spt-distant-cells-parent", PARENT_COLUMNS, parents),
        ("spt-distant-cells-file-sizes", SIZE_COLUMNS, file_sizes),
        ("spt-distant-cells-entries", ENTRY_COLUMNS, entries),
    ):
        rows = make(cells)
        generator = f"re/libspt_re/distant_cells.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
