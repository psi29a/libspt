# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run Oblivion's code that decides how, where and when billboards are drawn: states, passes and stand-ins.

    uv run --project re python -m libspt_re.billboard_states

notes/distant-billboards.md says what each address is.
"""

from __future__ import annotations

import itertools
import struct
from dataclasses import dataclass

from unicorn.x86_const import UC_X86_REG_ESP

from libspt_re.billboard_range import (
    CELL_KEY,
    CELL_MADE,
    CELL_NODE,
    CELL_POSITION,
    CELL_SIZE,
    DISTANT_COUNT,
    DISTANT_TREE_RANGE,
    FADE_LENGTH,
    FADE_START,
    FOG_START,
    GRID_CELLS,
    GRID_WIDTH,
    LOADED_GRIDS,
    REMOVE_CELL_BILLBOARDS,
    REQUEST_ARGUMENTS,
    REQUEST_DISTANT_CELL,
    UPDATE_GRID,
    DistantGrid,
)
from libspt_re.billboards import ALPHA_FLAGS, BLENDING, COMPARISON_NAME, COMPARISON_SHIFT, TESTING
from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders

SHADER_MODEL = 0x00B42F48

MAKE_ALPHA_STATES, ALPHA_STATES_MADE = 0x007B3457, 0x007B350F  # a straight run in the middle of a function
FIRST_ALPHA, SECOND_ALPHA = 0x20, 0x54  # on the stack at its end
STACK_ROOM = 0x200
MAKE_GROUP = 0x00802E00  # thiscall on the group (template, cell, flag)
TEMPLATE_SIZE, TEMPLATE_FIRST_ALPHA, TEMPLATE_SECOND_ALPHA = 0x40, 0x1C, 0x20
GROUP_CALLEES = {0x007B20B0: 0, 0x00802AE0: 0, 0x00864430: 1, 0x008645D0: 1}
ATTACH_PROPERTY = 0x00405680
SOURCE_SHIFT, DESTINATION_SHIFT, FACTOR = 1, 5, 0xF
SOURCE_ALPHA, ONE_MINUS_SOURCE_ALPHA = 6, 7

DRAW_DISTANT, DRAW_BIASED_OBJECTS = 0x007F9410, 0x007F8DB0  # thiscall (list, pass)
LOD_BIAS, LOCAL_BIAS = 0x00B430A4, 0x00B430A8
RENDERER, RENDERER_DEVICE, RENDERER_STATES = 0x00B3F928, 0x280, 0x8AC
SHADER_METHODS = 0x00A946B4
SHADER_METHOD_ARGUMENTS = (1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 7, 7, 7, 8, 8, 4, 8, 7, 0, 0, 0, 1, 0, 0, 0)
DRAW_CALLEES = {
    **{0x007ECB20: 0, 0x007F60F0: 4, 0x007F6A30: 1, 0x007F6BF0: 4, 0x008115C0: 1, 0x007A9C30: 0, 0x007F5C40: 1},
    **{0x007F5E80: 1, 0x007D1800: 0, 0x007F68C0: 5, 0x007C8520: 1, 0x007F6AE0: 5, 0x00765480: 2},
}
FILL_MEMORY = 0x00981630
GET_PROPERTY_STATE, GET_TEXTURE = 0x00405760, 0x007016D0
SET_SAMPLER_STATE, SET_SAMPLER_STATE_ARGUMENTS, MIPMAP_BIAS = 0x114, 4, 8
METHOD_TABLE = 0x400

MAKE_LIT_PROPERTY = 0x007D94B0
LIT_PROPERTY_SIZE, PROPERTY_FLAGS = 0xE4, 0x1C
CHOOSE_PASSES = 0x0085AE20  # thiscall on the shader property (geometry, what is lit, count, flag)
STAND_IN_FLAGS = 0x402000
BRANCH_METHODS = 0x00A92A94
EVERYTHING_LIT = 15
ADD_PASS, NEXT_LIGHT, FIRST_LIGHT, LIGHT_COUNT = 0x007E2370, 0x007ED4B0, 0x007ED2A0, 0x007ED600
SCENE, SCENE_SUN = 0x007B4280, 0x118
CHOOSE_CALLEES = {0x007B7650: 0, 0x007AA380: 0, 0x00707530: 1, 0x008AA390: 1, 0x00405A80: 0, 0x007ED1A0: 0}
ADD_TO_LIST = 0x006AA320
OTHER_STATE = 0x00405AD0

START_LOADING_TREE = 0x004354A0  # thiscall on the loading task
REMOVE_STAND_IN = 0x0043FBA0  # (reference)
LOADING_SCREEN_UP, RELEASE, SET_REFERENCE_3D = 0x0057BAC0, 0x007016A0, 0x004D7D10
TASK_REFERENCE, TASK_MAKE_STAND_IN, TASK_FINISH, TASK_LOAD_TREE = 0x20, 0x30, 0x28, 0x2C
REFERENCE_FLAGS, REFERENCE_GET_3D, NODE_PARENT, NODE_DETACH_CHILD = 0x08, 0x154, 0x1C, 0x88
VISIBLE_WHEN_DISTANT, HAS_STAND_IN = 0x8000, 0x80000

ENTER_WORLDSPACE = 0x004835D0  # (-, worldspace)
WORLDSPACE_PARENT = 0x7C
CITY_COUNT, CITY_TREE_RANGE = 0x00B06AA0, 0x00B06AA8
NO_FOG = (1.0e6, 4.0e6)


@dataclass
class Machine:
    readers: GameReaders

    @classmethod
    def from_exe(cls, exe: GameExe) -> Machine:
        machine = cls(GameReaders(exe))
        for name in ("InterlockedDecrement", "InterlockedIncrement"):
            machine.emu.hook_import(f"KERNEL32.dll!{name}", lambda _e: (1, 1))
        for name in ("EnterCriticalSection", "LeaveCriticalSection"):
            machine.emu.hook_import(f"KERNEL32.dll!{name}", lambda _e: (0, 1))
        machine.emu.hook_import("KERNEL32.dll!GetCurrentThreadId", lambda _e: (1, 0))
        return machine

    @property
    def emu(self) -> Emu:
        return self.readers.emu

    def zeroed(self, size: int) -> int:
        return self.readers.zeroed(size)

    def answer(self, functions: dict[int, int], value: int = 0) -> None:
        for address, arguments in functions.items():
            self.emu.replace_function(address, lambda _e, pops=arguments: (value, pops))

    def method(self, value: int, arguments: int) -> int:
        address = self.zeroed(16)
        self.emu.write(address, b"\xb8" + struct.pack("<I", value) + b"\xc2" + struct.pack("<H", 4 * arguments))
        return address

    def instance(self, size: int, methods: dict[int, int]) -> int:
        made, table = self.zeroed(size), self.zeroed(METHOD_TABLE)
        nothing = self.method(0, 0)
        for slot in range(0, METHOD_TABLE, 4):
            self.emu.w32(table + slot, methods.get(slot, nothing))
        self.emu.w32(made, table)
        return made


def blending(exe: GameExe) -> list[list[object]]:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    emu.stop_at(ALPHA_STATES_MADE, "made")
    try:
        emu.call(MAKE_ALPHA_STATES, *([0] * STACK_ROOM))
    except StoppedAtError:
        stack = emu.uc.reg_read(UC_X86_REG_ESP)
    alphas = [emu.r32(stack + offset) for offset in (FIRST_ALPHA, SECOND_ALPHA)]
    machine.answer(GROUP_CALLEES)
    emu.stop_at(ATTACH_PROPERTY, "chosen")
    label = machine.zeroed(8)
    emu.write(label, b"x\0")
    rows: list[list[object]] = []
    for shader_model in range(1, 6):
        template = machine.zeroed(TEMPLATE_SIZE)
        for offset, alpha in zip((TEMPLATE_FIRST_ALPHA, TEMPLATE_SECOND_ALPHA), alphas, strict=True):
            emu.w32(template + offset, alpha)
        emu.w32(SHADER_MODEL, shader_model)
        try:
            emu.call(MAKE_GROUP, template, 0, 0, ecx=machine.zeroed(0x40))
        except StoppedAtError:
            alpha = emu.stack_arg(0)
        flags = emu.r32(alpha + ALPHA_FLAGS)
        name = emu.read(emu.call(COMPARISON_NAME, label, flags >> COMPARISON_SHIFT & 7), 32).split(b"\0")[0]
        factors = (flags >> SOURCE_SHIFT & FACTOR, flags >> DESTINATION_SHIFT & FACTOR)
        if factors != (SOURCE_ALPHA, ONE_MINUS_SOURCE_ALPHA):
            raise ValueError(f"unexpected blend factors {factors}")
        comparison = name.decode("ascii").split("_")[-1].lower()
        tested = int(bool(flags & TESTING))
        rows.append([shader_model, flags & BLENDING, tested, comparison, flags >> 16 & 0xFF])
    return rows


BLENDING_COLUMNS = ["shader_model", "blending", "alpha_test", "comparison", "reference"]

BIASES = ((-0.75, -0.25), (1.5, 2.5), (0.0, -3.0))
DRAWN = (
    ("distant billboards", DRAW_DISTANT, 0x195),
    ("stand-in billboard", DRAW_BIASED_OBJECTS, 0x17B),
    ("plain objects", DRAW_BIASED_OBJECTS, 0x76),
)


def mipmap_biases(exe: GameExe) -> list[list[object]]:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    shader_methods = {emu.r32(SHADER_METHODS + 4 * i): pops for i, pops in enumerate(SHADER_METHOD_ARGUMENTS)}
    machine.answer({**shader_methods, **DRAW_CALLEES, FILL_MEMORY: 0})
    state, texturing, stages = zeroed(0x40), zeroed(0x100), zeroed(0x40)
    emu.w32(state + 0x18, texturing)
    emu.w32(texturing + 0x9C, stages)
    emu.write(stages + 0x0E, b"\1\0")
    emu.w32(stages + 4, zeroed(0x40))

    def give_state(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), state)
        return e.stack_arg(0), 1

    emu.replace_function(GET_PROPERTY_STATE, give_state)
    emu.replace_function(GET_TEXTURE, give_state)

    calls: list[tuple[int, int, float]] = []
    set_sampler_state = machine.method(0, SET_SAMPLER_STATE_ARGUMENTS)

    def record(e: Emu) -> tuple[int, int]:
        value = struct.unpack("<f", struct.pack("<I", e.stack_arg(3)))[0]
        calls.append((e.stack_arg(1), e.stack_arg(2), value))
        return 0, SET_SAMPLER_STATE_ARGUMENTS

    emu.replace_function(set_sampler_state, record)
    renderer = zeroed(0x1000)
    emu.w32(RENDERER, renderer)
    emu.w32(renderer + RENDERER_DEVICE, machine.instance(0x40, {SET_SAMPLER_STATE: set_sampler_state}))
    emu.w32(renderer + RENDERER_STATES, machine.instance(0x40, {0xFC: machine.method(0, 1)}))
    geometry = machine.instance(0x200, {0x88: machine.method(0, 1)})
    emu.w32(geometry + 0xB4, machine.instance(0x100, {0x58: machine.method(0, 1)}))
    shader = zeroed(0x100)
    emu.w32(shader, SHADER_METHODS)
    emu.w32(geometry + 0xBC, shader)

    rows: list[list[object]] = []
    for (what, draw, number), (lod, local) in itertools.product(DRAWN, BIASES):
        emu.wf32(LOD_BIAS, lod)
        emu.wf32(LOCAL_BIAS, local)
        entry, node, drawn = zeroed(0x20), zeroed(0x10), zeroed(0x20)
        emu.w32(entry, geometry)
        emu.w32(node + 8, entry)
        emu.write(drawn + 4, struct.pack("<2I", node, node))
        emu.w32(drawn + 0x10, 1)
        calls.clear()
        emu.call(draw, drawn, number, ecx=zeroed(0x100))
        biases = [(sampler, value) for sampler, kind, value in calls if kind == MIPMAP_BIAS]
        (sampler, during), (reset_sampler, after) = biases
        if sampler != reset_sampler:
            raise ValueError(f"the bias of sampler {sampler} is reset on {reset_sampler}")
        rows.append([what, lod, local, sampler, during, after])
    return rows


BIAS_COLUMNS = ["what", "lod_tree_bias", "local_tree_bias", "sampler", "bias_while_drawn", "bias_after"]


class ChosenPasses:
    """The passes Oblivion chooses for an object, by the number of lamps that reach it."""

    def __init__(self, exe: GameExe) -> None:
        machine = Machine.from_exe(exe)
        emu, self.zeroed = machine.emu, machine.zeroed
        self.emu = emu
        machine.answer({**CHOOSE_CALLEES, ADD_TO_LIST: 1})
        self.lamps = self.lamps_to_come = 0
        self.added: list[int] = []
        light = self.zeroed(0x200)

        def add_pass(e: Emu) -> tuple[int, int]:
            self.added.append(e.stack_arg(2) & 0xFFFF)
            return e.stack_arg(0), 0

        def first_light(_e: Emu) -> tuple[int, int]:
            self.lamps_to_come = self.lamps - 1
            return light * bool(self.lamps), 0

        def next_light(_e: Emu) -> tuple[int, int]:
            self.lamps_to_come -= 1
            return light * (self.lamps_to_come >= 0), 0

        def no_state(e: Emu) -> tuple[int, int]:
            e.w32(e.stack_arg(0), 0)
            return e.stack_arg(0), 1

        emu.replace_function(ADD_PASS, add_pass)
        emu.replace_function(LIGHT_COUNT, lambda _e: (self.lamps, 0))
        emu.replace_function(FIRST_LIGHT, first_light)
        emu.replace_function(NEXT_LIGHT, next_light)
        for function in (GET_PROPERTY_STATE, OTHER_STATE):
            emu.replace_function(function, no_state)
        scene = self.zeroed(0x200)
        emu.w32(scene + SCENE_SUN, self.zeroed(0x200))
        emu.replace_function(SCENE, lambda _e: (scene, 0))
        emu.w32(SHADER_MODEL, 5)

    def of(self, what: str, lamps: int) -> list[int]:
        emu, zeroed = self.emu, self.zeroed
        self.lamps, self.added = lamps, []
        lit = zeroed(LIT_PROPERTY_SIZE)
        emu.call(MAKE_LIT_PROPERTY, ecx=lit)
        if what == "tree branch":
            emu.w32(lit, BRANCH_METHODS)
        if what == "stand-in billboard":
            emu.w32(lit + PROPERTY_FLAGS, emu.r32(lit + PROPERTY_FLAGS) | STAND_IN_FLAGS)
        for offset in (0x20, 0x9C):
            emu.wf32(lit + offset, 1.0)
        geometry = zeroed(0x200)
        emu.w32(geometry + 0xB4, zeroed(0x100))
        emu.call(CHOOSE_PASSES, geometry, EVERYTHING_LIT, zeroed(0x40), 1, ecx=lit)
        return self.added


def passes(exe: GameExe) -> list[list[object]]:
    chosen = ChosenPasses(exe)
    rows: list[list[object]] = []
    for what, extra_lights in itertools.product(("plain object", "stand-in billboard", "tree branch"), range(4)):
        added = chosen.of(what, extra_lights)
        biased = sum(number in {0x76, 0x17B} for number in added)
        rows.append([what, extra_lights, len(added), biased])
    return rows


PASS_COLUMNS = ["what", "extra_lights", "passes", "passes_with_mipmap_bias"]


def stand_ins(exe: GameExe) -> list[list[object]]:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    done: list[str] = []
    loading_screen = [0]
    emu.replace_function(LOADING_SCREEN_UP, lambda _e: (loading_screen[0], 0))
    emu.replace_function(RELEASE, lambda _e: (0, 0))
    emu.replace_function(SET_REFERENCE_3D, lambda _e: (done.append("clear 3D") or 0, 1))

    def step(name: str, arguments: int) -> int:
        method = machine.method(0, arguments)
        emu.replace_function(method, lambda _e: (done.append(name) or 0, arguments))
        return method

    methods = {
        TASK_MAKE_STAND_IN: step("make stand-in", 0),
        TASK_LOAD_TREE: step("load tree", 0),
        TASK_FINISH: step("finish", 1),
    }
    detach = step("detach", 2)
    parent = machine.instance(0x40, {NODE_DETACH_CHILD: detach})
    node = zeroed(0x40)
    emu.w32(node + NODE_PARENT, parent)
    rows: list[list[object]] = []
    for distant, shown, stand_in, screen in itertools.product((0, 1), repeat=4):
        if stand_in and not shown:
            continue
        reference = machine.instance(0x80, {REFERENCE_GET_3D: machine.method(node * shown, 0)})
        flags = VISIBLE_WHEN_DISTANT * distant | HAS_STAND_IN * stand_in
        emu.w32(reference + REFERENCE_FLAGS, flags)
        loading_screen[0] = screen
        done.clear()
        task = machine.instance(0x60, methods)
        emu.w32(task + TASK_REFERENCE, reference)
        emu.call(START_LOADING_TREE, 0, ecx=task)
        started = list(done)
        done.clear()
        emu.call(REMOVE_STAND_IN, reference, ecx=zeroed(0x40))
        made = int("make stand-in" in started)
        if made and started.index("make stand-in") > started.index("load tree"):
            raise ValueError("the stand-in is made after the tree's load is asked for")
        removed = int("detach" in done)
        left = int(bool(emu.r32(reference + REFERENCE_FLAGS) & HAS_STAND_IN))
        rows.append([distant, shown, stand_in, screen, made, int("load tree" in started), removed, left])
    return rows


STAND_IN_COLUMNS = [
    *("visible_when_distant", "has_model", "model_is_stand_in", "loading_screen"),
    *("stand_in_made", "tree_load_asked", "stand_in_removed", "model_is_stand_in_after"),
]

GRIDS_TO_LOAD = 5
CITY_SETTINGS = (  # uGridDistantCount, uGridDistantTreeRange, and their City versions
    *((8, 3, 4, 2), (8, 3, 4, 4), (8, 3, 1, 4), (8, 3, 0, 4), (8, 4, 6, 0), (8, 0, 6, 3), (4, 15, 8, 6)),
)


def cities(exe: GameExe) -> list[list[object]]:
    distant = DistantGrid.from_exe(exe)
    emu, zeroed = distant.emu, distant.readers.zeroed
    shown: list[int] = []

    def request(e: Emu) -> tuple[int, int]:
        cell = struct.unpack("<2h", struct.pack("<2H", *(e.stack_arg(i) & 0xFFFF for i in (1, 2))))
        shown.append(max(map(abs, cell)))
        return 0, REQUEST_ARGUMENTS

    for function in (CELL_KEY, REMOVE_CELL_BILLBOARDS):
        emu.replace_function(function, lambda _e: (0, 0))
    emu.replace_function(REQUEST_DISTANT_CELL, request)
    emu.w32(LOADED_GRIDS, GRIDS_TO_LOAD)
    rows: list[list[object]] = []
    for settings, has_parent in itertools.product(CITY_SETTINGS, (0, 1)):
        for address, value in zip(
            (DISTANT_COUNT, DISTANT_TREE_RANGE, CITY_COUNT, CITY_TREE_RANGE), settings, strict=True
        ):
            emu.w32(address, value)
        worldspace = zeroed(0x100)
        emu.w32(worldspace + WORLDSPACE_PARENT, zeroed(0x100) * has_parent)
        emu.call(ENTER_WORLDSPACE, 0, worldspace)
        grid = distant.make()
        width, cells = emu.r32(grid + GRID_WIDTH), emu.r32(grid + GRID_CELLS)
        for i in range(width * width):
            cell = cells + CELL_SIZE * i
            emu.write(cell + CELL_MADE, b"\1\0")
            emu.w32(cell + CELL_NODE, zeroed(0x20))
            emu.write(cell + CELL_POSITION, struct.pack("<2i", i // width - width // 2, i % width - width // 2))
        emu.write(distant.fog + FOG_START, struct.pack("<2f", *NO_FOG))
        shown.clear()
        emu.call(UPDATE_GRID, distant.fog, ecx=grid)
        nearest, farthest = (min(shown), max(shown)) if shown else ("", "")
        fade = emu.rf32(FADE_START) + emu.rf32(FADE_LENGTH)
        rows.append([*settings, has_parent, len(shown), nearest, farthest, fade])
    return rows


CITY_COLUMNS = [
    *("distant_count", "tree_range", "distant_count_city", "tree_range_city", "worldspace_has_parent"),
    *("cells_shown", "nearest_cell", "farthest_cell", "fade_end"),
]


def main() -> None:
    exe = GameExe.locate()
    for name, columns, make in (
        ("spt-billboard-blending", BLENDING_COLUMNS, blending),
        ("spt-billboard-mipmap-bias", BIAS_COLUMNS, mipmap_biases),
        ("spt-billboard-passes", PASS_COLUMNS, passes),
        ("spt-billboard-stand-in", STAND_IN_COLUMNS, stand_ins),
        ("spt-billboard-city", CITY_COLUMNS, cities),
    ):
        rows = make(exe)
        generator = f"re/libspt_re/billboard_states.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
