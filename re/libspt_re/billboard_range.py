# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run Oblivion's distant grid on chosen settings: the billboards' fade distances, and which cells show them.

    uv run --project re spt-billboard-range-oracles

notes/distant-billboards.md says what each address is.
"""

from __future__ import annotations

import itertools
import struct
from dataclasses import dataclass

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders

MAKE_GRID = 0x004838F0  # thiscall on the grid
UPDATE_GRID = 0x00483D60  # thiscall on the grid (worldspace)
SET_UP_GRID_BASE, SET_UP_GRID_ROOT, SET_UP_CELL = 0x00481DE0, 0x00483320, 0x00483680
MOVE_CELLS = 0x00483750
MOVE_GRID = 0x00401000  # stands in for the grid's virtual "move to this cell"
CELL_KEY, REMOVE_CELL_BILLBOARDS = 0x004EF1D0, 0x007B3A40
WORLDSPACE_HAS_DISTANT = 0x004EF2D0
REQUEST_DISTANT_CELL, REQUEST_ARGUMENTS = 0x004BD430, 7
UPDATE_NODE, UPDATE_NODE_EFFECTS, NODE_PROPERTY, FIND_FOG = 0x00707370, 0x00707610, 0x00707530, 0x00560920

LOADED_GRIDS = 0x00B06A2C
DISTANT_COUNT, DISTANT_TREE_RANGE = 0x00B06A90, 0x00B06A98
FADE_DISTANCE = 0x00B06AB0
DISTANT_LAND_ON, DISTANT_OBJECTS_ON, DISTANT_TREES_ON = 0x00B43077, 0x00B09AE8, 0x00B09AF0
GAME_WORLD, GRID_GROUP = 0x00B333A0, 0x00B34424
FADE_START, FADE_LENGTH = 0x00B2C334, 0x00B2C338
FOG_START, FOG_END = 0x2C, 0x30
GRID_MOVE_SLOT, GRID_CENTRE, GRID_WIDTH, GRID_CELLS = 0x10, 0x04, 0x0C, 0x10
CELL_SIZE, CELL_MADE, CELL_TREES, CELL_NODE, CELL_POSITION = 16, 0, 1, 4, 8
TREES_ONLY = 1

FADE_SETTINGS = (  # uGridsToLoad, uGridDistantCount, fFadeDistance
    *((5, 25, 12288.0), (7, 25, 12288.0), (4, 25, 12288.0), (5, 1, 12288.0), (3, 10, 500.5), (5, 25, 0.0)),
    *((5, 25, 200000.0), (11, 50, 40000.0)),
)
FOGS = (None, (0.0, 80000.0), (90000.0, 110000.0), (100000.0, 400000.0), (-20000.0, 20000.0), (500.0, 100.0))
CENTRE = (-7, 12)
CELL_COUNT = 4
LOADED_GRID_SIZES = (3, 5)
TREE_RANGES = (0, 1, 2, 9)


@dataclass(frozen=True)
class DistantGrid:
    emu: Emu
    readers: GameReaders
    fog: int

    @classmethod
    def from_exe(cls, exe: GameExe, *, every_worldspace_has_everything: bool = True) -> DistantGrid:
        readers = GameReaders(exe)
        emu = readers.emu
        for function, arguments in (
            *((SET_UP_GRID_BASE, 0), (SET_UP_GRID_ROOT, 0), (SET_UP_CELL, 2), (MOVE_CELLS, 0)),
            *((UPDATE_NODE, 2), (UPDATE_NODE_EFFECTS, 0), (NODE_PROPERTY, 1)),
        ):
            emu.replace_function(function, lambda _e, pops=arguments: (0, pops))
        if every_worldspace_has_everything:
            emu.replace_function(WORLDSPACE_HAS_DISTANT, lambda _e: (1, 1))
        for switch in (DISTANT_LAND_ON, DISTANT_OBJECTS_ON, DISTANT_TREES_ON):
            emu.write(switch, b"\1")
        world = readers.zeroed(0x100)
        emu.w32(GAME_WORLD, world)
        fog = readers.zeroed(0x40)
        emu.replace_function(MOVE_GRID, lambda _e: (0, 2))
        emu.replace_function(FIND_FOG, lambda _e: (fog, 0))
        return cls(emu, readers, fog)

    def make(self) -> int:
        grid = self.readers.zeroed(0x20)
        self.emu.w32(GRID_GROUP, 0)
        self.emu.call(MAKE_GRID, ecx=grid)
        self.emu.w32(GRID_GROUP, grid)
        table = self.readers.zeroed(0x20)
        self.emu.w32(table + GRID_MOVE_SLOT, MOVE_GRID)
        self.emu.w32(grid, table)
        return grid


def fades(distant: DistantGrid) -> list[list[object]]:
    emu = distant.emu
    rows: list[list[object]] = []
    for (loaded, count, fade), fog in itertools.product(FADE_SETTINGS, FOGS):
        emu.w32(LOADED_GRIDS, loaded)
        emu.w32(DISTANT_COUNT, count)
        emu.wf32(FADE_DISTANCE, fade)
        grid = distant.make()
        if fog is not None:
            emu.write(distant.fog + FOG_START, struct.pack("<2f", *fog))
            emu.w32(grid + GRID_WIDTH, 0)
            emu.call(UPDATE_GRID, distant.fog, ecx=grid)
        start, length = emu.rf32(FADE_START), emu.rf32(FADE_LENGTH)
        rows.append([loaded, count, fade, *(fog or ("", "")), start, length])
    return rows


FADE_COLUMNS = ["grids_to_load", "distant_count", "fade_distance", "fog_start", "fog_end", "start", "length"]


def cells(distant: DistantGrid) -> list[list[object]]:
    emu = distant.emu
    changed: dict[tuple[int, int], int] = {}

    def signed(word: int) -> int:
        return struct.unpack("<h", struct.pack("<H", word & 0xFFFF))[0]

    def cell_key(emulator: Emu) -> tuple[int, int]:
        changed[signed(emulator.stack_arg(0)), signed(emulator.stack_arg(1))] = 0
        return 0, 0

    def request(emulator: Emu) -> tuple[int, int]:
        assert emulator.stack_arg(6) == TREES_ONLY
        changed[signed(emulator.stack_arg(1)), signed(emulator.stack_arg(2))] = 1
        return 0, REQUEST_ARGUMENTS

    emu.replace_function(CELL_KEY, cell_key)
    emu.replace_function(REMOVE_CELL_BILLBOARDS, lambda _e: (0, 0))
    emu.replace_function(REQUEST_DISTANT_CELL, request)
    emu.w32(DISTANT_COUNT, CELL_COUNT)
    rows: list[list[object]] = []
    for loaded, tree_range, shown in itertools.product(LOADED_GRID_SIZES, TREE_RANGES, (0, 1)):
        emu.w32(LOADED_GRIDS, loaded)
        emu.w32(DISTANT_TREE_RANGE, tree_range)
        grid = distant.make()
        emu.write(grid + GRID_CENTRE, struct.pack("<2i", *CENTRE))
        width, array = emu.r32(grid + GRID_WIDTH), emu.r32(grid + GRID_CELLS)
        offsets = [(i - width // 2, j - width // 2) for i in range(width) for j in range(width)]
        for i, offset in enumerate(offsets):
            cell = array + CELL_SIZE * i
            emu.write(cell + CELL_MADE, b"\1")
            emu.write(cell + CELL_TREES, bytes([shown]))
            emu.w32(cell + CELL_NODE, distant.readers.zeroed(0x20))
            position = [centre + along for centre, along in zip(CENTRE, offset, strict=True)]
            emu.write(cell + CELL_POSITION, struct.pack("<2i", *position))
        changed.clear()
        emu.call(UPDATE_GRID, distant.fog, ecx=grid)
        for i, offset in enumerate(offsets):
            position = (CENTRE[0] + offset[0], CENTRE[1] + offset[1])
            after = emu.read(array + CELL_SIZE * i + CELL_TREES, 1)[0]
            assert changed.get(position, shown) == after
            rows.append([loaded, tree_range, *offset, shown, after])
    return rows


CELL_COLUMNS = ["grids_to_load", "tree_range", "cells_from_centre_x", "cells_from_centre_y", "before", "after"]


def main() -> None:
    exe = GameExe.locate()
    distant = DistantGrid.from_exe(exe)
    for name, columns, rows in (
        ("spt-billboard-fade", FADE_COLUMNS, fades(distant)),
        ("spt-billboard-cells", CELL_COLUMNS, cells(distant)),
    ):
        generator = f"re/libspt_re/billboard_range.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
