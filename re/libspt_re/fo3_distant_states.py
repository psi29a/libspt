# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run Fallout 3's distant trees through their states: hidden and shown, on and off, which atlas and which pass.

    uv run --project re python -m libspt_re.fo3_distant_states

notes/distant-billboards.md says what each address is.
"""

from __future__ import annotations

import itertools
import struct
from dataclasses import dataclass, field

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3, locate
from libspt_re.oracle import write_cases

COMPARED_FORM_ID = 0x00711F70  # thiscall on a reference
REFERENCE_FORM_ID, REFERENCE_FILES, REFERENCE_POSITION_SLOT = 0x0C, 0x10, 0x1F4
FILE_MASTER_COUNTS = (0x3EC, 0x3F0)

HIDE, UNHIDE = 0x005C7A90, 0x005C7CE0  # thiscall on the worldspace's trees (reference[, keep waiting])
UPDATE = 0x005C7D50  # thiscall on the worldspace's trees (viewer's position, what to update)
UPDATE_TREES = 1 << 3
UPDATE_CALLEES = {0x006DE8D0: 2, 0x00B68A80: 1, 0x005C9370: 2, 0x006DF330: 0}
SHOW_TREES = 0x005C99D0  # thiscall on a square of the distant land (viewer's position)
DISTANT_LAND_ON, LAND_MANAGER_ON, DISTANT_OBJECTS_ON = 0x010FD82C, 0x010FD834, 0x010FD840
USE_DISTANT_TREES, TREE_BLOCKS = 0x010FD84C, 0x012213E4
WORLD_SQUARE, WORLD_WAITING, WORLD_WAITING_COUNT = 0x04, 0x2C, 0x34

MAKE_BLOCK = 0x005C2B20  # thiscall on the block (square, level, corner x, corner y)
MAKE_BLOCK_CALLEES = {0x00B238B0: 1, 0x00B23A00: 1, 0x00B23A50: 1}
LOAD_TASK_METHODS, QUEUE_SLOT = 0x00F4B814, 0x20
ADD_TREE, APPLY_WAITING = 0x005C3730, 0x005C5340  # thiscall on the block (type, record), ()
DRAW_TREES, SET_INSTANCE = 0x005C5740, 0x00B80220
GEOMETRY_PROPERTY = 0x00C87690
WORLDSPACE_NAME_SLOT = 0x130
TREE_TYPES, TREE_TYPE_COUNT = 0x010FD810, 0x010FD814
GROUPS, GROUP_COUNT, GROUP_GEOMETRY = 0x08, 0x0C, 0x04
BLOCK_WAITING_COUNT = 0x3C
SQUARE_SIZE, SQUARE_LEVEL, SQUARE_TREE_BLOCK, SQUARE_CENTRE = 0x60, 0x04, 0x18, 0x34
UNUSED_HERE = (0x00B7F250, 0x00B7EE10, 0x00BFB770)  # functions that stand in for virtual ones we answer ourselves

SET_UP_TREES = 0x005C3EC0  # (worldspace)
OPEN_FILE = 0x00C50420
GET_TEXTURE, GET_TEXTURE_ARGUMENTS = 0x006DD9A0, 4
RENDERER_ALLOCATE = 0x00C81250

CHOOSE_PASS = 0x00B80120  # thiscall on the shader property (geometry, …, drawing mode, …)
CHOOSE_PASS_ARGUMENTS, MODE_ARGUMENT = 6, 3
CHOOSE_PASS_CALLEES = (0x00B853F0, 0x00B85380, 0x00B850D0)
ADD_PASS, ADD_PASS_ARGUMENTS = 0x00B84F70, 8
MODES = 18
PASSES = {0x236: "colour", 0x237: "silhouette"}

FORM_ID = 0x000A1234
HIDDEN_TREE, OTHER_TREE = FORM_ID, FORM_ID + 1
SCALES = {HIDDEN_TREE: 1.25, OTHER_TREE: 0.75}
LEVEL = 8


@dataclass
class TreeWorld:
    """One worldspace with one square of level 8, whose tree block is made and filled on request."""

    fallout3: Fallout3
    world: int = 0
    square: int = 0
    block: int = 0
    drawn: dict[int, float] = field(default_factory=dict)
    shown_calls: int = 0

    @property
    def emu(self) -> Emu:
        return self.fallout3.emu

    @classmethod
    def from_exe(cls, exe: GameExe) -> TreeWorld:
        made = cls(Fallout3(exe))
        emu, zeroed = made.emu, made.fallout3.zeroed
        for address, pops in {**UPDATE_CALLEES, **MAKE_BLOCK_CALLEES}.items():
            emu.replace_function(address, lambda _e, pops=pops: (0, pops))
        position, name, nothing = UNUSED_HERE
        emu.replace_function(nothing, lambda _e: (0, 0))
        emu.w32(LOAD_TASK_METHODS + QUEUE_SLOT, nothing)
        text, place = zeroed(16), zeroed(12)
        emu.replace_function(name, lambda _e: (text, 0))
        emu.replace_function(position, lambda _e: (place, 0))
        for switch in (DISTANT_LAND_ON, LAND_MANAGER_ON):
            emu.write(switch, b"\1")
        emu.write(DISTANT_OBJECTS_ON, b"\0")
        emu.w32(TREE_TYPES, zeroed(0x20))
        emu.w32(TREE_TYPE_COUNT, 1)

        def show_trees(_e: Emu) -> tuple[int, int]:
            made.shown_calls += 1
            return 0, 1

        emu.replace_function(SHOW_TREES, show_trees)

        shader_property = zeroed(0x80)
        emu.replace_function(GEOMETRY_PROPERTY, lambda _e: (shader_property, 1))

        def set_instance(e: Emu) -> tuple[int, int]:
            made.drawn[e.stack_arg(0)] = struct.unpack("<f", struct.pack("<I", e.stack_arg(5)))[0]
            return 0, 6

        emu.replace_function(SET_INSTANCE, set_instance)
        return made

    def start(self) -> None:
        zeroed = self.fallout3.zeroed
        self.world, self.square, self.block = zeroed(0x100), zeroed(SQUARE_SIZE), 0
        self.emu.w32(self.world + WORLD_SQUARE, self.square)
        self.emu.w32(self.world + WORLD_WAITING, WAITING_METHODS)
        self.emu.w32(self.square + SQUARE_LEVEL, LEVEL)
        self.emu.w32(TREE_BLOCKS, 0)
        self.emu.write(self.square + SQUARE_CENTRE, bytes(8))
        methods, worldspace = zeroed(0x200), zeroed(0x10)
        self.emu.w32(methods + WORLDSPACE_NAME_SLOT, UNUSED_HERE[1])
        self.emu.w32(worldspace, methods)
        holder = zeroed(0x10)
        self.emu.w32(holder, worldspace)
        self.emu.w32(self.square, holder)
        self.reference = self.make_reference(FORM_ID, (0, 0))

    def make_reference(self, form_id: int, masters: tuple[int, int]) -> int:
        zeroed = self.fallout3.zeroed
        reference, methods, file = zeroed(0x80), zeroed(0x300), zeroed(0x400)
        self.emu.w32(reference, methods)
        self.emu.w32(methods + REFERENCE_POSITION_SLOT, UNUSED_HERE[0])
        self.emu.w32(reference + REFERENCE_FORM_ID, form_id)
        self.emu.w32(reference + REFERENCE_FILES, file)
        for offset, count in zip(FILE_MASTER_COUNTS, masters, strict=True):
            self.emu.w32(file + offset, count)
        return reference

    def hide(self) -> None:
        self.emu.call(HIDE, self.reference, 1, ecx=self.world)

    def unhide(self) -> None:
        self.emu.call(UNHIDE, self.reference, ecx=self.world)

    def make_block(self) -> None:
        self.block = self.fallout3.zeroed(0x4C)
        self.emu.call(MAKE_BLOCK, self.square, LEVEL, 0, 0, ecx=self.block)
        self.emu.w32(self.square + SQUARE_TREE_BLOCK, self.block)

    def read_block(self) -> None:
        for form_id, scale in SCALES.items():
            record = self.fallout3.zeroed(0x20)
            self.emu.write(record, struct.pack("<5f3I", 1.0, 2.0, 3.0, 0.5, scale, form_id, 0, 0))
            self.emu.call(ADD_TREE, 0, record, ecx=self.block)
        self.emu.call(APPLY_WAITING, ecx=self.block)

    def update(self) -> None:
        viewer = self.fallout3.zeroed(12)
        self.emu.call(UPDATE, viewer, UPDATE_TREES, ecx=self.world)

    def state(self) -> list[object]:
        emu = self.emu
        waiting_world = emu.r32(self.world + WORLD_WAITING_COUNT)
        if not self.block:
            return [waiting_world, "", "", ""]
        waiting_block = emu.r32(self.block + BLOCK_WAITING_COUNT)
        if not emu.r32(self.block + GROUP_COUNT):
            return [waiting_world, waiting_block, "", ""]
        group = emu.r32(emu.r32(self.block + GROUPS))
        emu.w32(group + GROUP_GEOMETRY, self.square)
        emu.write(group + 0x1C, b"\0")
        self.drawn.clear()
        emu.call(DRAW_TREES, ecx=self.block)
        return [waiting_world, waiting_block, self.drawn[0], self.drawn[1]]


WAITING_METHODS = 0x00F4B724
ORDERS = (
    "make read hide unhide",
    "make read hide hide unhide",
    "make hide read unhide",
    "make hide unhide read update",
    "hide update make update read update",
    "hide make read update unhide",
    "hide unhide make read update",
    "hide make update read unhide",
)
STEPS = {
    "make": TreeWorld.make_block,
    "read": TreeWorld.read_block,
    "hide": TreeWorld.hide,
    "unhide": TreeWorld.unhide,
    "update": TreeWorld.update,
}


def hiding(world: TreeWorld) -> list[list[object]]:
    world.emu.write(USE_DISTANT_TREES, b"\1")
    rows: list[list[object]] = []
    for case, order in enumerate(ORDERS):
        world.start()
        for step, name in enumerate(order.split()):
            STEPS[name](world)
            rows.append([case, step, name, *world.state()])
    return rows


HIDING_COLUMNS = ["case", "step", "event", "waiting_for_block", "waiting_for_file", "drawn_scale", "other_drawn_scale"]


def switches(world: TreeWorld) -> list[list[object]]:
    rows: list[list[object]] = []
    names = (DISTANT_LAND_ON, LAND_MANAGER_ON, USE_DISTANT_TREES)
    for values in itertools.product((0, 1), repeat=len(names)):
        world.start()
        for address, value in zip(names, values, strict=True):
            world.emu.write(address, bytes([value]))
        world.shown_calls = 0
        world.update()
        rows.append([*values, world.shown_calls])
    for address in names:
        world.emu.write(address, b"\1")
    return rows


SWITCH_COLUMNS = ["distant_land", "land_manager", "use_distant_trees", "looks_for_trees"]

FORM_IDS = (0x0000_1234, 0x000A_1234, 0x010A_1234, 0x050A_1234, 0xFF0A_1234)


def form_ids(world: TreeWorld) -> list[list[object]]:
    rows: list[list[object]] = []
    for form_id, masters in itertools.product(FORM_IDS, ((0, 0), (1, 0), (0, 1), (2, 2))):
        reference = world.make_reference(form_id, masters)
        compared = world.emu.call(COMPARED_FORM_ID, ecx=reference)
        rows.append([f"{form_id:08x}", int(any(masters)), f"{compared:08x}"])
    return [list(row) for row in dict.fromkeys(map(tuple, rows))]


FORM_ID_COLUMNS = ["reference_form_id", "file_has_masters", "looked_up_form_id"]

WORLDSPACES = ("Wasteland", "DCworld09", "DLC4", "DLC4Swamp", "DLC04", "DLC01", "dlc4swamp", "DLC", "aDLC4", "")


def atlases(exe: GameExe) -> list[list[object]]:
    rows: list[list[object]] = []
    for worldspace in WORLDSPACES:
        fallout3 = Fallout3(exe)
        emu, asked = fallout3.emu, []
        emu.replace_function(RENDERER_ALLOCATE, lambda e, f=fallout3: (f.zeroed(e.stack_arg(0)), 0))
        name, methods, world = fallout3.zeroed(0x20), fallout3.zeroed(0x200), fallout3.zeroed(0x10)
        emu.write(name, worldspace.encode("ascii") + b"\0")
        emu.replace_function(UNUSED_HERE[0], lambda _e, name=name: (name, 0))
        emu.w32(world, methods)
        emu.w32(methods + WORLDSPACE_NAME_SLOT, UNUSED_HERE[0])

        def texture(e: Emu, asked: list[str] = asked) -> tuple[int, int]:
            asked.append(e.read(e.stack_arg(0), 0x104).split(b"\0")[0].decode("ascii"))
            return 0, GET_TEXTURE_ARGUMENTS

        emu.replace_function(OPEN_FILE, lambda _e: (0, 0))
        emu.replace_function(GET_TEXTURE, texture)
        emu.call(SET_UP_TREES, world)
        rows.append([worldspace, asked[0].removeprefix("\\Data\\")])
    return rows


ATLAS_COLUMNS = ["worldspace", "atlas"]


def passes(exe: GameExe) -> list[list[object]]:
    fallout3 = Fallout3(exe)
    emu, added = fallout3.emu, []
    for address in CHOOSE_PASS_CALLEES:
        emu.replace_function(address, lambda _e: (0, 1))

    def add_pass(e: Emu) -> tuple[int, int]:
        added.append(PASSES[e.stack_arg(1)])
        return 0, ADD_PASS_ARGUMENTS

    emu.replace_function(ADD_PASS, add_pass)
    rows: list[list[object]] = []
    for mode in range(MODES):
        shader_property, lists = fallout3.zeroed(0x80), fallout3.zeroed(0x20)
        entry, entries = fallout3.zeroed(0x10), fallout3.zeroed(0x10)
        emu.w32(entries, entry)
        emu.w32(lists + 4, entries)
        for offset in (0x3C, 0x54):
            emu.w32(shader_property + offset, lists)
        emu.w32(shader_property + 0x38, 0xFFFFFFFF)
        added.clear()
        arguments = [0] * CHOOSE_PASS_ARGUMENTS
        arguments[0], arguments[MODE_ARGUMENT] = fallout3.zeroed(0x100), mode
        emu.call(CHOOSE_PASS, *arguments, ecx=shader_property)
        rows.append([mode, added[0] if added else "none"])
    return rows


PASS_COLUMNS = ["drawing_mode", "pass"]


def main() -> None:
    exe = locate()
    world = TreeWorld.from_exe(exe)
    for name, columns, rows in (
        ("spt-fo3-distant-tree-hiding", HIDING_COLUMNS, hiding(world)),
        ("spt-fo3-distant-tree-switches", SWITCH_COLUMNS, switches(world)),
        ("spt-fo3-distant-tree-form-ids", FORM_ID_COLUMNS, form_ids(world)),
        ("spt-fo3-distant-tree-atlas", ATLAS_COLUMNS, atlases(exe)),
        ("spt-fo3-distant-tree-passes", PASS_COLUMNS, passes(exe)),
    ):
        generator = f"re/libspt_re/fo3_distant_states.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
