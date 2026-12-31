# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run Oblivion's code for shadows around trees, and its hand-over from a billboard to a grown tree.

    uv run --project re spt-tree-shadow-oracles

notes/tree-shadows.md says what each address is.
"""

from __future__ import annotations

import itertools
import math
import random
import struct

from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_ESI

from libspt_re import billboard_states, tree_parts, tree_shaders
from libspt_re.billboard_states import Machine
from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases
from libspt_re.pixel_shaders import named_registers
from libspt_re.tree_shaders import Bindings, GameShaders, Rows
from libspt_re.wind_driver import X87_CONTROL

OBJECT_SIZE = 0x400

STAMP, STAMP_ARGUMENTS = 0x004CE610, 5  # thiscall on the land (x, y, z, radius, unused)
DYNAMIC_CAST = 0x009832E6
RECORD_SIXTH_VALUE, RECORD_WIDTH, RECORD_HEIGHT = 0x6C, 0x78, 0x7C
GET_SIXTH_VALUE, SIXTH_VALUE_SLOT = 0x004B9F30, 0x15C
REFERENCE_SCALE_SLOT, REFERENCE_POSITION_SLOT = 0xEC, 0x174
UNINITIALISED = -842150451  # the byte 0xCD four times
STAMPED_TREES = (  # width, height, sixth value, scale
    *((500.0, 600.0, 300, scale) for scale in (0.5, 1.0, 1.33, 2.0)),
    *((200.0, 600.0, 300, 1.0), (500.0, 200.0, 300, 1.0), (200.0, 200.0, 300, 1.0), (-500.0, 600.0, 300, 1.0)),
    *((200.00002, 200.00002, 300, 1.0), (200.00002, 200.00002, 300, 0.1)),
    *((500.0, 600.0, value, 1.0) for value in (0, 1, 112, 250, 1024, 1025, UNINITIALISED)),
    *((500.0, 600.0, 112, 1.5), (500.0, 600.0, 700, 1.4999), (500.0, 600.0, 1000, 1.03), (500.0, 600.0, 800, 1.28)),
)


def _returns_float(machine: Machine, value: float) -> int:
    held, method = machine.zeroed(4), machine.zeroed(16)
    machine.emu.wf32(held, value)
    machine.emu.write(method, b"\xd9\x05" + struct.pack("<I", held) + b"\xc3")  # fld dword [held]; ret
    return method


def radii(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    stamped: list[int] = []
    record = machine.instance(OBJECT_SIZE, {SIXTH_VALUE_SLOT: GET_SIXTH_VALUE})
    emu.write(record + tree_parts.BASE_KIND, bytes([tree_parts.TREE_KIND]))
    callees = {**tree_parts.ARRIVAL_CALLEES, tree_parts.ATTACH_TO_CELL: 1, tree_parts.ALREADY_ASKED_FOR: 1}
    machine.answer({address: arguments for address, arguments in callees.items() if address != DYNAMIC_CAST})
    emu.replace_function(DYNAMIC_CAST, lambda _e: (record, 0))
    emu.replace_function(STAMP, lambda e: (stamped.append(e.stack_arg(3)) or 0, STAMP_ARGUMENTS))
    rows: Rows = []
    for (x87_bits, control), (width, height, value, scale) in itertools.product(X87_CONTROL.items(), STAMPED_TREES):
        emu.fpu_control = control
        emu.w32(record + RECORD_SIXTH_VALUE, value)
        emu.wf32(record + RECORD_WIDTH, width)
        emu.wf32(record + RECORD_HEIGHT, height)
        shown = machine.instance(OBJECT_SIZE, {})
        methods = {
            tree_parts.REFERENCE_BASE_SLOT: machine.method(record, 0),
            tree_parts.REFERENCE_MODEL_SLOT: machine.method(shown, 0),
            REFERENCE_SCALE_SLOT: _returns_float(machine, scale),
            REFERENCE_POSITION_SLOT: machine.method(machine.zeroed(12), 0),
        }
        reference, cell = machine.instance(OBJECT_SIZE, methods), machine.instance(OBJECT_SIZE, {})
        stamped.clear()
        emu.call(tree_parts.ATTACH_REFERENCE, reference, cell, shown, 0, ecx=machine.zeroed(0x100))
        *sizes, single_scale = struct.unpack("<3f", struct.pack("<3f", width, height, scale))
        rows.append([x87_bits, *sizes, value, single_scale, len(stamped), stamped[0] if stamped else ""])
    return rows


RADIUS_COLUMNS = ["x87_bits", "width", "height", "sixth_value", "scale", "stamps", "radius"]

LOAD_PATTERN, FIND_MASK, MAKE_MASK = 0x0055FDF0, 0x0041F9F0, 0x004CE460
FIND_LAND, PLACE_ON_LAND, FIND_CELL, C_RANDOM = 0x004CE3C0, 0x004C3030, 0x00447740, 0x009859DD
RANDOM_NOT_SEEDED = 0x00B069C3
EXTRA_DATA, CELL_COORDINATES, PIXELS, TEXTURE_WIDTH_SLOT = 0x28, 0x3C, 0x04, 0x50
CELL_SIZE, MASK_TEXELS = 4096.0, 64
STAMPS = {  # x, y, radius of each tree; the C library's random number; the cells that aren't loaded
    "middle of the cell": ([(2048.0, 2048.0, 300)], 0, ()),
    "between texels": ([(2080.0, 2100.5, 300)], 0, ()),
    "random 16384": ([(2048.0, 2048.0, 300)], 16384, ()),
    "random 32767": ([(2048.0, 2048.0, 300)], 32767, ()),
    "radius 0": ([(1000.0, 3000.0, 0)], 0, ()),
    "radius 1025": ([(1000.0, 3000.0, 1025)], 0, ()),
    "radius below 0": ([(1000.0, 3000.0, UNINITIALISED)], 0, ()),
    "radius 63": ([(1000.0, 3000.0, 63)], 0, ()),
    "radius 64": ([(1000.0, 3000.0, 64)], 0, ()),
    "radius 64 on a texel": ([(1024.0, 3008.0, 64)], 0, ()),
    "radius 700": ([(1234.5, 987.25, 700)], 9000, ()),
    "south-west corner": ([(10.0, 20.0, 200)], 0, ()),
    "south-east corner": ([(4090.0, 20.0, 200)], 0, ()),
    "north-east corner": ([(4090.0, 4080.0, 200)], 0, ()),
    "north-west corner": ([(10.0, 4080.0, 200)], 0, ()),
    "west cell not loaded": ([(10.0, 2000.0, 200)], 0, ((-1, 0),)),
    "two trees": ([(2048.0, 2048.0, 200), (2200.0, 2048.0, 200)], 0, ()),
    "one tree twice": ([(2048.0, 2048.0, 200), (2048.0, 2048.0, 200)], 0, ()),
}
STAMPED_CELL = (-7, 12)


def stamps(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    masks: dict[int, int] = {}
    cells: dict[tuple[int, int], int] = {}
    drawn = [0]
    texture = machine.instance(OBJECT_SIZE, {TEXTURE_WIDTH_SLOT: machine.method(MASK_TEXELS, 0)})

    def signed(word: int) -> int:
        return struct.unpack("<i", struct.pack("<I", word))[0]

    def give_mask(e: Emu, cell: int, texture_out: int, pixels_out: int) -> None:
        e.w32(texture_out, texture if cell in masks else 0)
        e.w32(pixels_out, masks.get(cell, 0))

    def find_mask(e: Emu) -> tuple[int, int]:
        give_mask(e, e.uc.reg_read(UC_X86_REG_ECX) - EXTRA_DATA, e.stack_arg(0), e.stack_arg(1))
        return 0, 2

    def make_mask(e: Emu) -> tuple[int, int]:
        cell = e.stack_arg(0)
        masks[cell] = machine.zeroed(8)
        e.w32(masks[cell] + PIXELS, machine.zeroed(MASK_TEXELS * MASK_TEXELS))
        give_mask(e, cell, e.stack_arg(1), e.stack_arg(2))
        return 1, 0

    def place_on_land(e: Emu) -> tuple[int, int]:
        coordinates = e.r32(e.uc.reg_read(UC_X86_REG_ECX) + CELL_COORDINATES)
        for axis in (0, 4):
            along = e.rf32(e.stack_arg(1) + axis) - CELL_SIZE * signed(e.r32(coordinates + axis))
            e.wf32(e.stack_arg(0) + axis, along)
        return 1, 3

    emu.replace_function(LOAD_PATTERN, lambda _e: (0, 0))
    emu.replace_function(FIND_MASK, find_mask)
    emu.replace_function(MAKE_MASK, make_mask)
    emu.replace_function(FIND_LAND, lambda e: (e.uc.reg_read(UC_X86_REG_ECX), 0))
    emu.replace_function(PLACE_ON_LAND, place_on_land)
    emu.replace_function(FIND_CELL, lambda e: (cells.get((signed(e.stack_arg(0)), signed(e.stack_arg(1))), 0), 4))
    emu.replace_function(C_RANDOM, lambda _e: (drawn[0], 0))
    emu.write(RANDOM_NOT_SEEDED, b"\0")
    rows: Rows = []
    for name, (trees, number, missing) in STAMPS.items():
        masks.clear()
        cells.clear()
        drawn[0] = number
        for offset in itertools.product((-1, 0, 1), repeat=2):
            if offset not in missing:
                position = [a + b for a, b in zip(STAMPED_CELL, offset, strict=True)]
                cell, coordinates = machine.zeroed(OBJECT_SIZE), machine.zeroed(8)
                emu.write(coordinates, struct.pack("<2i", *position))
                emu.w32(cell + CELL_COORDINATES, coordinates)
                cells[position[0], position[1]] = cell
        for x, y, radius in trees:
            world = [a + CELL_SIZE * b for a, b in zip((x, y), STAMPED_CELL, strict=True)]
            emu.call(STAMP, *world, 0.0, radius, 0, ecx=cells[STAMPED_CELL])
        placed = [" ".join(map(str, values)) for values in zip(*trees, strict=True)]
        for position, cell in cells.items():
            if cell in masks:
                texels = emu.read(emu.r32(masks[cell] + PIXELS), MASK_TEXELS * MASK_TEXELS)
                offset = [a - b for a, b in zip(position, STAMPED_CELL, strict=True)]
                rows += [
                    [name, *placed, number, *offset, index % MASK_TEXELS, index // MASK_TEXELS, value]
                    for index, value in enumerate(texels)
                    if value
                ]
    return rows


STAMP_COLUMNS = [
    *("case", "tree_x", "tree_y", "radius", "random_number"),
    *("cell_x", "cell_y", "column", "row", "value"),
]

INDOORS, WORLDSPACE = 0x01, 0x50
CELL_FLAGS, RENDERER = 0x24, 0x00B350D8
MAKE_TEXTURE, KEEP_MASK, LOCK_RENDERER, CLEAR_MEMORY = 0x0072A9B0, 0x00424440, 0x00977C50, 0x00981630
CELLS = {  # whether indoors, whether the cell has a worldspace
    "outdoors, no worldspace": (0, False),
    "outdoors, worldspace with every field 0": (0, True),
    "indoors": (INDOORS, False),
}


def cells_marked(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    kept: list[int] = []
    pixels = machine.zeroed(MASK_TEXELS * MASK_TEXELS)
    locked = machine.zeroed(8)
    emu.write(locked, struct.pack("<2I", MASK_TEXELS, pixels))
    device_texture = machine.instance(OBJECT_SIZE, {0x4C: machine.method(0, 5)})
    renderer_texture = machine.instance(OBJECT_SIZE, {0x14: machine.method(device_texture, 0)})
    texture = machine.instance(OBJECT_SIZE, {TEXTURE_WIDTH_SLOT: machine.method(MASK_TEXELS, 0)})
    emu.w32(texture + 0x24, renderer_texture)

    def keep_mask(e: Emu) -> tuple[int, int]:
        kept.append(e.stack_arg(1))
        e.w32(e.stack_arg(2), locked)
        return 0, 3

    def place_in_middle(e: Emu) -> tuple[int, int]:
        e.write(e.stack_arg(0), struct.pack("<2f", CELL_SIZE / 2, CELL_SIZE / 2))
        return 1, 3

    machine.answer({LOAD_PATTERN: 0, FIND_MASK: 2, LOCK_RENDERER: 0, CLEAR_MEMORY: 0})
    emu.replace_function(MAKE_TEXTURE, lambda _e: (texture, 0))
    emu.replace_function(KEEP_MASK, keep_mask)
    emu.replace_function(PLACE_ON_LAND, place_in_middle)
    emu.replace_function(FIND_LAND, lambda e: (e.uc.reg_read(UC_X86_REG_ECX), 0))
    emu.replace_function(C_RANDOM, lambda _e: (0, 0))
    emu.write(RANDOM_NOT_SEEDED, b"\0")
    emu.w32(RENDERER, machine.zeroed(OBJECT_SIZE))
    rows: Rows = []
    for name, (flags, has_worldspace) in CELLS.items():
        cell = machine.zeroed(OBJECT_SIZE)
        emu.write(cell + CELL_FLAGS, bytes([flags]))
        emu.w32(cell + CELL_COORDINATES, machine.zeroed(8))
        emu.w32(cell + WORLDSPACE, machine.zeroed(OBJECT_SIZE) if has_worldspace else 0)
        emu.write(pixels, bytes(MASK_TEXELS * MASK_TEXELS))
        kept.clear()
        emu.call(STAMP, 0.0, 0.0, 0.0, 300, 0, ecx=cell)
        marked = sum(value > 0 for value in emu.read(pixels, MASK_TEXELS * MASK_TEXELS))
        rows.append([name, len(kept), int(marked > 0)])
    return rows


CELL_COLUMNS = ["cell", "masks_made", "marked"]

DRAW_MASK = 0x004826F0  # thiscall on the loaded square
MASK_ON, RENDERER_FOR_TARGETS = 0x00B06CBC, 0x00B350D8
SQUARE_WIDTH, SQUARE_CENTRE = 0x0C, 0x14
MASK_AREA, MASK_AREA_SIZE = 0x00B44EE8, 0x00B44EF4
TARGET_SIZE, MASK_TARGET = 0x007C0D10, 0x0E
SQUARES = ((5, -7, 12), (3, 0, 0), (7, 1, -1), (4, 2, 3), (11, -40, 25))


def areas(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    emu.write(MASK_ON, b"\1")
    emu.w32(RENDERER_FOR_TARGETS, 0)
    rows: Rows = []
    outputs = [machine.zeroed(4) for _ in range(5)]
    emu.call(TARGET_SIZE, 0, MASK_TARGET, *outputs)
    texels = [emu.r32(output) for output in outputs[:2]]
    for width, *centre in SQUARES:
        square = machine.zeroed(OBJECT_SIZE)
        emu.w32(square + SQUARE_WIDTH, width)
        emu.write(square + SQUARE_CENTRE, struct.pack("<2f", *(CELL_SIZE * cell for cell in centre)))
        emu.call(DRAW_MASK, ecx=square)
        area = struct.unpack("<2f", emu.read(MASK_AREA, 8))
        rows.append([width, *centre, *area, emu.rf32(MASK_AREA_SIZE), *texels])
    return rows


AREA_COLUMNS = [
    *("grids_to_load", "centre_cell_x", "centre_cell_y"),
    *("west_edge", "south_edge", "size", "texels_across", "texels_up"),
]

MOVE_PATTERN = 0x0053FF90  # thiscall on the sky
TIMER, GAME_TIMER = 0x00B42D78, 0x00405290
CALENDAR, CALENDAR_HOUR, HOUR_VALUE = 0x00B332E0, 0x0C, 0x24
SKY_WEATHER, SKY_MODE = 0x10, 0xDC
PATTERN_OFFSET = 0x00B44EF8
HOURS = (0.0, 0.001, 1 / 60, 0.02, 0.05, 1 / 15, 0.1, 1.0, 6.5, 12.0, 13.37, 23.99)


def motion(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    hour, sky = machine.zeroed(OBJECT_SIZE), machine.zeroed(OBJECT_SIZE)
    emu.w32(CALENDAR + CALENDAR_HOUR, hour)
    emu.w32(TIMER, GAME_TIMER)
    emu.w32(sky + SKY_WEATHER, machine.zeroed(OBJECT_SIZE))
    emu.w32(sky + SKY_MODE, 3)
    rows: Rows = []
    for time in HOURS:
        emu.wf32(hour + HOUR_VALUE, time)
        emu.call(MOVE_PATTERN, ecx=sky)
        rows.append([emu.rf32(hour + HOUR_VALUE), *struct.unpack("<2f", emu.read(PATTERN_OFFSET, 8))])
    return rows


MOTION_COLUMNS = ["game_hour", "offset_x", "offset_y"]

SET_SHADOW_PROJECTION = 0x007C8680  # (transform)
SHADOW_PROJECTION = 0x00B45560
TRANSFORM_MOVE, TRANSFORM_SCALE, TRANSFORM_SIZE = 0x24, 0x30, 0x34
ALL_PACKAGES = range(2, 20)
XY, XYZ = "xy", "xyz"
COORDINATE_INPUTS = [
    *("position_x", "position_y", "position_z", "blown_x", "blown_y", "blown_z"),
    *(f"rotation_{row}{column}" for row in range(3) for column in range(3)),
    *("tree_x", "tree_y", "tree_z", "scale", "west_edge", "south_edge", "area_size"),
    *("offset_x", "offset_y", "pattern_size"),
]
COORDINATE_COLUMNS = [
    *("pass", "points"),
    *COORDINATE_INPUTS,
    *("pattern_u", "pattern_v", "mask_u", "mask_v"),
]
COORDINATE_CASES = 6


def coordinates(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    generator = random.Random(23)
    uniform = generator.uniform
    game = GameShaders("Oblivion", "spt", exe, tree_shaders.OBLIVION_PASSES, False)
    builds = game.builds(ALL_PACKAGES)
    transform = machine.zeroed(TRANSFORM_SIZE)
    rows: Rows = []
    for drawn, index in itertools.product((drawn for drawn in game.passes if drawn.shadow), range(COORDINATE_CASES)):
        position = [round(uniform(-300, 300), 2) for _ in XYZ]
        blown = [round(uniform(-30, 30), 2) for _ in XYZ]
        first = tree_shaders._random_direction(generator)
        second = tree_shaders._cross(first, tree_shaders._random_direction(generator))
        second = [part / math.hypot(*second) for part in second]
        rotation = [*first, *second, *tree_shaders._cross(first, second)] if index else [1, 0, 0, 0, 1, 0, 0, 0, 1]
        tree = [round(uniform(-20000, 20000), 1) for _ in XYZ]
        scale = round(uniform(0.5, 2), 2) if index else 1.0
        area = [-30720.0, -10240.0, 20480.0]
        pattern = [round(uniform(-15, 15), 2), round(uniform(-15, 15), 2), 512.0]
        emu.write(transform, struct.pack("<9f", *rotation))
        emu.write(transform + TRANSFORM_MOVE, struct.pack("<3f", *tree))
        emu.wf32(transform + TRANSFORM_SCALE, scale)
        emu.call(SET_SHADOW_PROJECTION, transform)
        projection = [struct.unpack("<4f", emu.read(SHADOW_PROJECTION + 16 * row, 16)) for row in range(4)]
        blown_away = [[float(i == j) for j in range(3)] + [blown[i]] for i in range(3)] + [[0.0, 0.0, 0.0, 1.0]]
        ones = [[1.0] * 4] * 4
        bindings = Bindings(
            {
                "ShadowProj": projection,
                "ShadowProjData": [[*area[:2], 0.0, area[2]]],
                "ShadowProjTransform": [[*pattern[:2], 0.0, pattern[2]]],
                "WindMatrices": blown_away * 4,
                "ModelViewProj": [[float(i == j) for j in range(4)] for i in range(4)],
                **{name: ones for name in ("LightDirection", "LightPosition", "FogColor", "FogParam", "EyePosition")},
            }
        )
        vertex = {
            **{"v0": [*position, 1.0], "v1": [1.0, 0.0, 0.0, 0.0], "v2": [0.0, 1.0, 0.0, 0.0]},
            **{"v3": [0.0, 0.0, 1.0, 0.0], "v4": [0.0] * 4, "v5": [1.0, 0.0, 1.0, 0.0]},
        }
        results = [bindings.run(shader, vertex) for shader in builds[f"STB{drawn.vertex}.vso"]]
        register = "oT7" if "oT7" in results[0] else "oT6"
        read = tree_shaders._same(results, [register])[register]
        inputs = [*position, *blown, *rotation, *tree, scale, *area, *pattern]
        rows.append([drawn.kind, drawn.points, *map(float, inputs), *read])
    return rows


SET_UP_BRANCH_PASSES = 0x00884D50
FIRST_PASS, PASS_COUNT, FIRST_VERTEX_SHADER = 0x00B477B8, 18, 2000
SET_UP_CALLEES = {
    **{0x0075FAE0: 1, 0x00760010: 2, 0x007604D0: 0, 0x0076C890: 1, 0x0076C910: 1, 0x00772560: 0, 0x00772CD0: 3},
    **{0x00772DF0: 0, 0x007AEC60: 1, 0x007AECB0: 1, 0x00883130: 0},
}
MAKE_SAMPLER, SET_UP_SAMPLER = 0x00772630, 0x00801110
ADDRESSING = {1: "wrap", 3: "clamp"}


def samplers(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    made: list[list[int]] = []

    def make_sampler(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), machine.zeroed(OBJECT_SIZE))
        return e.stack_arg(0), 0

    def set_up_sampler(e: Emu) -> tuple[int, int]:
        if e.stack_arg(1) == 0:
            made.append([])
        made[-1].append(e.stack_arg(2))
        return 0, 0

    machine.answer(SET_UP_CALLEES, machine.zeroed(OBJECT_SIZE))
    emu.replace_function(MAKE_SAMPLER, make_sampler)
    emu.replace_function(SET_UP_SAMPLER, set_up_sampler)
    for index in range(PASS_COUNT):
        emu.w32(FIRST_PASS + 4 * index, machine.zeroed(OBJECT_SIZE))
    emu.call(SET_UP_BRANCH_PASSES, ecx=machine.zeroed(OBJECT_SIZE))
    builds = GameShaders("Oblivion", "spt", exe, tree_shaders.OBLIVION_PASSES, False).builds(ALL_PACKAGES)
    rows: Rows = []
    for drawn in tree_shaders.OBLIVION_PASSES:
        if drawn.shadow:
            addressing = made[drawn.vertex - FIRST_VERTEX_SHADER]
            registers = {name: named_registers(builds[f"SLS{drawn.pixel}.pso"][0])[name][0] for name in SHADOW_TEXTURES}
            rows += [
                [drawn.kind, drawn.points, texture, ADDRESSING[addressing[registers[name]]]]
                for name, texture in SHADOW_TEXTURES.items()
            ]
    return rows


SHADOW_TEXTURES = {"ShadowMap": "pattern", "ShadowMaskMap": "mask"}
SAMPLER_COLUMNS = ["pass", "points", "texture", "addressing"]

DRAW_SHADOWS, SHADOWS_ON_GRASS = 0x00B06CB4, 0x00B06F14
PATTERN, RENDERER_FLAGS, MASK_DRAWN = 0x00B43108, 0x00B42F40, 0x20
PATTERN_SIZE = 0x00B44F04
CHOOSE_WITHOUT_POINT_LIGHTS, ITS_ARGUMENTS, ITS_SHADOW_ARGUMENT = 0x00856D60, 15, 9
CHOICES = (  # pattern loaded, mask drawn, card tier, pattern size
    *((1, 1, 2, 512.0), (0, 1, 2, 512.0), (1, 0, 2, 512.0), (1, 1, 1, 512.0), (1, 1, 5, 512.0)),
    *((1, 1, 2, 0.0), (1, 1, 2, 0.99), (1, 1, 2, 1.0), (1, 1, 2, -0.5), (1, 1, 2, -300.0)),
)


def choices(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    machine.answer({**billboard_states.CHOOSE_CALLEES, billboard_states.ADD_TO_LIST: 1})
    machine.answer({billboard_states.LIGHT_COUNT: 0, billboard_states.FIRST_LIGHT: 0})
    seen: list[int] = []

    def no_state(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), 0)
        return e.stack_arg(0), 1

    for function in (billboard_states.GET_PROPERTY_STATE, billboard_states.OTHER_STATE):
        emu.replace_function(function, no_state)
    emu.replace_function(
        CHOOSE_WITHOUT_POINT_LIGHTS,
        lambda e: (seen.append(e.stack_arg(ITS_SHADOW_ARGUMENT) & 0xFF) or 0, ITS_ARGUMENTS),
    )
    scene = zeroed(OBJECT_SIZE)
    emu.w32(scene + billboard_states.SCENE_SUN, zeroed(OBJECT_SIZE))
    emu.replace_function(billboard_states.SCENE, lambda _e: (scene, 0))
    rows: Rows = []
    for what, (loaded, drawn, card_tier, size) in itertools.product(("ordinary object", "tree branch"), CHOICES):
        emu.w32(PATTERN, zeroed(OBJECT_SIZE) * loaded)
        emu.w32(RENDERER_FLAGS, MASK_DRAWN * drawn)
        emu.w32(billboard_states.SHADER_MODEL, card_tier)
        emu.wf32(PATTERN_SIZE, size)
        lit = zeroed(OBJECT_SIZE)
        emu.call(billboard_states.MAKE_LIT_PROPERTY, ecx=lit)
        if what == "tree branch":
            emu.w32(lit, billboard_states.BRANCH_METHODS)
        for offset in (0x20, 0x9C):
            emu.wf32(lit + offset, 1.0)
        geometry = zeroed(OBJECT_SIZE)
        emu.w32(geometry + 0xB4, zeroed(OBJECT_SIZE))
        seen.clear()
        for draw_shadows, on_grass in itertools.product((0, 1), repeat=2):
            emu.w32(DRAW_SHADOWS, draw_shadows)
            emu.w32(SHADOWS_ON_GRASS, on_grass)
            emu.call(
                billboard_states.CHOOSE_PASSES, geometry, billboard_states.EVERYTHING_LIT, zeroed(0x40), 1, ecx=lit
            )
        (shadowed,) = set(seen)
        rows.append([what, loaded, drawn, card_tier, size, shadowed])
    return rows


CHOICE_COLUMNS = ["what", "pattern_loaded", "mask_drawn", "card_tier", "pattern_size", "shadowed"]

RECEIVED_INPUTS = [
    *("position_x", "position_y", "position_z", "light_x", "light_y", "light_z", "radius"),
    *("light_r", "light_g", "light_b", "strength", "u", "v", "depth", "map_depth", "moved_map_depth"),
    *("eye_x", "eye_y", "eye_z", "fog_start", "fog_end"),
]
RECEIVED_COLUMNS = [*RECEIVED_INPUTS, "first_u", "first_v", "second_u", "second_v", "red", "green", "blue"]
RECEIVED_CASES = 120


def received(exe: GameExe) -> Rows:
    generator = random.Random(24)
    uniform = generator.uniform
    builds = GameShaders("Oblivion", "spt", exe, tree_shaders.OBLIVION_PASSES, False).builds(ALL_PACKAGES)
    vertex_shader, *others = builds["STB2017.vso"]
    pixel_shaders = builds["SLS2076.pso"]
    if others:
        raise ValueError("the packages disagree about the vertex shader")
    rows: Rows = []
    for _ in range(RECEIVED_CASES):
        position = [uniform(-200, 200) for _ in XYZ]
        light = [part + uniform(-300, 300) for part in position]
        radius = uniform(400, 1500)
        depth = uniform(0.1, 0.9)
        looked_up = [depth + uniform(-0.3, 0.3), depth + uniform(-0.3, 0.3)]
        values = [
            *(*position, *light, radius, *(uniform(0, 1.2) for _ in "rgb"), uniform(0, 1)),
            *(uniform(-0.1, 1.1), uniform(-0.1, 1.1), depth, *looked_up),
            *(part + uniform(-900, 900) for part in position),
        ]
        fog_start = uniform(-500, 1500)
        values = [round(value, 4) for value in (*values, fog_start, fog_start + uniform(500, 4000))]
        case = dict(zip(RECEIVED_INPUTS, values, strict=True))
        across, up = 2 * case["u"] - 1, 1 - 2 * case["v"]
        samples: list[list[float]] = []

        def shadow_map(at: list[float], samples: list[list[float]] = samples, values: list[float] = values) -> list:
            samples.append(list(at[:2]))
            return [values[RECEIVED_INPUTS.index("map_depth") + len(samples) - 1]] * 4

        bindings = Bindings(
            {
                "ModelViewProj": tree_shaders._projection_with_eye_at(values[16:19]),
                "ObjToCubeSpace": [
                    [0.0, 0.0, 0.0, 2 * across],
                    [0.0, 0.0, 0.0, 2 * up],
                    [0.0, 0.0, 0.0, case["depth"] * case["radius"]],
                    [0.0, 0.0, 0.0, 2.0],
                ],
                "LightPosition": [[*values[3:6], case["radius"]]],
                "FogParam": [[case["fog_end"], case["fog_end"] - case["fog_start"], 1.0, 0.0]],
                "WindMatrices": tree_shaders.STILL,
                "PSLightColor": [[*values[7:10], case["strength"]]],
            },
            {"ShadowMap": shadow_map},
        )
        still = {"v0": [*values[:3], 1.0], "v1": [0.0] * 4, "v2": [0.0] * 4}
        inputs = tree_shaders._to_pixel_inputs(bindings.run(vertex_shader, still))
        results = []
        for shader in pixel_shaders:
            samples.clear()
            results.append(bindings.run(shader, inputs)["oC0"][:3])
        if any(abs(a - b) > tree_shaders.SAME for other in results for a, b in zip(results[0], other, strict=True)):
            raise ValueError("the packages disagree about the pixel shader")
        rows.append([*values, *samples[0], *samples[1], *results[0]])
    return rows


APPLY_MODE_TO_FLAG, FLAG_SET = 0x007DA753, 0x007DA77D  # a straight run in the middle of a function
TEXTURING_STACK_SLOT = 5
MAKE_TEXTURING, TEXTURING_FLAGS, APPLY_MODE_SHIFT = 0x007043B0, 0x18, 1
APPLY_MODES = ("replace", "decal", "modulate", "highlight", "highlight 2")
ENVIRONMENT_MAPPED = 0x80


def environment_flags(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    emu.replace_function(FLAG_SET, lambda _e: (0, 0))
    made = zeroed(OBJECT_SIZE)
    emu.call(MAKE_TEXTURING, ecx=made)
    texturings = {"a tree's own texturing": emu.read(made + TEXTURING_FLAGS, 2)}
    for mode, name in enumerate(APPLY_MODES):
        texturings[name] = struct.pack("<H", mode << APPLY_MODE_SHIFT)
    rows: Rows = []
    for name, flags in texturings.items():
        mode = struct.unpack("<H", flags)[0] >> APPLY_MODE_SHIFT & 7
        texturing, lit = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE)
        emu.write(texturing + TEXTURING_FLAGS, flags)
        emu.uc.reg_write(UC_X86_REG_ESI, lit)
        emu.call(APPLY_MODE_TO_FLAG, *([0] * TEXTURING_STACK_SLOT), texturing)
        after = emu.r32(lit + billboard_states.PROPERTY_FLAGS)
        rows.append([name, APPLY_MODES[mode], int(bool(after & ENVIRONMENT_MAPPED))])
    return rows


ENVIRONMENT_COLUMNS = ["texturing", "apply_mode", "environment_mapped"]

ATTACH_SQUARE = 0x00444340  # thiscall on the game world
DISTANT_IN_USE, UPDATE_DISTANT, LOAD_CELL, ATTACH_CELL = 0x004E9F40, 0x00483D60, 0x004441A0, 0x004D5BD0
WORLD_DISTANT, WORLD_CENTRE, WORLD_WORLDSPACE = 0x04, 0x20, 0x74
CELL_STATE, CELL_LOADED, CELL_REFERENCES = 0x26, 5, 0x48
SQUARE_CALLEES = {
    **{0x0057BAC0: 0, 0x004C97F0: 0, 0x0043FED0: 1, 0x0045A500: 0, 0x00707610: 0, 0x00707980: 0, 0x00707370: 2},
    **{0x004CB8C0: 2, 0x004CFAF0: 0, 0x0043FEA0: 1, 0x00496EA0: 1, 0x00496F50: 1, 0x00440C80: 2, 0x004F9EC0: 0},
    **{0x004FBF90: 0, 0x004D4D00: 0},
}
CELL_NODE = 0x004D58B0
GAME_STATE, REFRESH_MASK = 0x00B33B00, 0x00B06A28
HAND_OVER_CENTRE = (-7, 12)


def hand_over(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    machine.answer(SQUARE_CALLEES)
    done: list[tuple[str, int | str, int | str]] = []
    cells: dict[tuple[int, int], int] = {}
    trees: dict[int, tuple[int, int]] = {}
    node = zeroed(OBJECT_SIZE)

    def signed(word: int) -> int:
        return struct.unpack("<i", struct.pack("<I", word))[0]

    def record(event: str, at: tuple[int, int] | tuple[str, str] = ("", "")) -> int:
        done.append((event, *at))
        return 0

    def find_cell(e: Emu) -> tuple[int, int]:
        return cells[signed(e.stack_arg(0)), signed(e.stack_arg(1))], 4

    emu.replace_function(CELL_NODE, lambda _e: (node, 0))
    emu.replace_function(DISTANT_IN_USE, lambda _e: (1, 0))
    emu.replace_function(UPDATE_DISTANT, lambda _e: (record("billboards updated"), 1))
    emu.replace_function(
        LOAD_CELL, lambda e: (record("cell loaded", (signed(e.stack_arg(2)), signed(e.stack_arg(3)))), 4)
    )
    emu.replace_function(FIND_CELL, find_cell)
    emu.replace_function(tree_parts.ASK_FOR_REFERENCE, lambda e: (record("tree queued", trees[e.stack_arg(0)]), 2))
    emu.w32(GAME_STATE, zeroed(OBJECT_SIZE))
    game_world = zeroed(OBJECT_SIZE)
    emu.w32(billboard_states.LOADED_GRIDS, 3)
    emu.w32(game_world + WORLD_DISTANT, zeroed(OBJECT_SIZE))
    emu.write(game_world + WORLD_CENTRE, struct.pack("<2i", *HAND_OVER_CENTRE))
    emu.w32(game_world + WORLD_WORLDSPACE, zeroed(OBJECT_SIZE))
    for offset in itertools.product((-1, 0, 1), repeat=2):
        position = (HAND_OVER_CENTRE[0] + offset[0], HAND_OVER_CENTRE[1] + offset[1])
        cell, tree = zeroed(OBJECT_SIZE), machine.instance(OBJECT_SIZE, {})
        emu.write(cell + CELL_STATE, bytes([CELL_LOADED]))
        emu.w32(cell + CELL_REFERENCES, tree)
        cells[position] = cell
        trees[tree] = position
    emu.write(REFRESH_MASK, b"\0")
    emu.call(ATTACH_SQUARE, ecx=game_world)
    if emu.read(REFRESH_MASK, 1) == b"\1":
        record("canopy mask to be drawn again")
    return [[step, *what] for step, what in enumerate(done, 1)]


HAND_OVER_COLUMNS = ["step", "what", "cell_x", "cell_y"]

LOAD_SAVED_FLAGS = 0x0046B600  # thiscall on the form (what is saved, unused)
READ_SAVED = 0x004534D0
FLAGS_SAVED = 1
FLAG_NAMES = {
    0x20: "deleted",
    0x800: "disabled",
    billboard_states.VISIBLE_WHEN_DISTANT: "visible when distant",
    billboard_states.HAS_STAND_IN: "model is stand-in",
}


def saved_flags(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    reference = machine.instance(OBJECT_SIZE, {})
    saved = [0]

    def read_saved(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), saved[0])
        return 0, 2

    emu.replace_function(READ_SAVED, read_saved)
    emu.replace_function(DYNAMIC_CAST, lambda _e: (reference, 0))
    rows: Rows = []
    for (flag, name), before, in_save in itertools.product(FLAG_NAMES.items(), (0, 1), (0, 1)):
        emu.w32(reference + billboard_states.REFERENCE_FLAGS, flag * before)
        saved[0] = flag * in_save
        emu.call(LOAD_SAVED_FLAGS, FLAGS_SAVED, 0, ecx=reference)
        after = emu.r32(reference + billboard_states.REFERENCE_FLAGS)
        rows.append([name, before, in_save, int(bool(after & flag))])
    return rows


SAVED_COLUMNS = ["flag", "before", "in_savegame", "after"]


GRASS_PASSES = ((range(2028, 2032), 2004), (range(2032, 2036), 2005))  # without and with a point light
WHOLE_SPACE = [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0], [0.0, 0.0, 0.0, 1.0]]
UNFOGGED = [0.0, 0.0, 0.0, 0.0]
GRASS_CASES = 10
AREA_IN_PLAY, PATTERN_IN_PLAY = 20480.0, 512.0


def grass(exe: GameExe) -> Rows:
    game = GameShaders("Oblivion", "spt", exe, tree_shaders.OBLIVION_PASSES, False)
    return [
        [packages.start, *row]
        for packages in (tree_shaders.CLAMPED_PACKAGES, tree_shaders.HIGH_RANGE_PACKAGES)
        for row in _grass_in(game.builds(packages))
    ]


def _grass_in(builds: tree_shaders.Builds) -> Rows:
    generator = random.Random(47)
    rows: Rows = []
    for _ in range(GRASS_CASES):
        place = [round(generator.uniform(-10000, 10000), 1) for _ in range(3)]
        corner = [4096.0 * generator.randrange(-4, 1) for _ in range(2)]
        sway = [round(generator.uniform(-15, 15), 3) for _ in range(2)]
        gust = [round(generator.uniform(-40, 40), 3), round(generator.uniform(-40, 40), 3), 1.0, generator.random()]
        blade_height = round(generator.uniform(10, 80), 2)
        strength, mask, *fade = (round(generator.random(), 3) for _ in range(4))
        pattern, sun, ambient, texture, point = ([round(generator.random(), 3) for _ in XYZ] for _ in range(5))
        constants = {
            **{name: [[0.0] * 4] for name in ("DiffuseDir", "ScaleMask", "LightPosition")},
            **{name: [[1.0] * 4] for name in ("AlphaParam", "AmbientColor", "DiffuseColor", "AddlParams")},
            **{name: [[1.0] * 4] for name in ("FogColor", "FogParam")},
            "ModelViewProj": WHOLE_SPACE,
            "WindData": [gust],
            "InstanceData": [[*place, 0.0], [0.0] * 4],
            "ShadowProjData": [[*corner, strength, AREA_IN_PLAY]],
            "ShadowProjTransform": [[*sway, 0.0, PATTERN_IN_PLAY]],
        }
        swaying, upright, top = [1.0] * 4, [0.0, 0.0, 1.0, 0.0], [0.0, 0.0, blade_height, 1.0]
        without_normal = {"v0": top, "v1": swaying, "v2": UNFOGGED, "v3": UNFOGGED}
        with_normal = {"v0": top, "v1": upright, "v2": swaying, "v3": UNFOGGED, "v4": UNFOGGED}
        textures = {
            "DiffuseMap": lambda _at, texture=texture: [*texture, 1.0],
            "ShadowMap": lambda _at, pattern=pattern: [*pattern, 1.0],
            "ShadowMaskMap": lambda _at, mask=mask: [mask] * 4,
            "AttMap": lambda at, fade=fade: [fade[int(at[0])]] * 4,
        }
        pixel_bindings = Bindings({"AlphaTestRef": [[0.0] * 4], "PointLightColor": [[*point, 1.0]]}, textures)
        for vertex_numbers, pixel_number in GRASS_PASSES:
            for number in vertex_numbers:
                results = []
                for vertex_shader in builds[f"GRASS{number}.vso"]:
                    blade = with_normal if number % 2 else without_normal
                    vertex = Bindings(constants).run(vertex_shader, blade)
                    interpolated = {
                        **{"t0": UNFOGGED, "t1": [0.0, 0.0, 1.0, 1.0], "v0": UNFOGGED},
                        **{"t2": vertex["oT2"], "t3": vertex["oT3"], "t4": [*ambient, 1.0], "t5": [*sun, 1.0]},
                    }
                    for pixel_shader in builds[f"GRASS{pixel_number}.pso"]:
                        pixel = pixel_bindings.run(pixel_shader, interpolated)
                        places = [*vertex["oPos0"][:2], *vertex["oT2"][:2], *vertex["oT3"][:2]]
                        results.append([*places, *pixel["oC0"][:3]])
                if any(result != results[0] for result in results):
                    raise ValueError(f"the packages' grass shaders disagree: {results}")
                rows.append(
                    [
                        *(number, *corner, AREA_IN_PLAY, *sway, PATTERN_IN_PLAY, strength, mask),
                        *(*pattern, *sun, *ambient, *texture, *point, *fade, *results[0]),
                    ]
                )
    return rows


GRASS_COLUMNS = [
    *("first_package", "vertex_shader", "west_edge", "south_edge", "area_size", "offset_x", "offset_y", "pattern_size"),
    *("strength", "mask"),
    *(f"{of}_{channel}" for of in ("pattern", "sun", "ambient", "texture", "point") for channel in "rgb"),
    *("attenuation_1", "attenuation_2", "blown_x", "blown_y", "pattern_u", "pattern_v", "mask_u", "mask_v"),
    *("red", "green", "blue"),
]


def main() -> None:
    exe = GameExe.locate()
    for name, columns, make in (
        ("spt-canopy-radius", RADIUS_COLUMNS, radii),
        ("spt-canopy-stamps", STAMP_COLUMNS, stamps),
        ("spt-canopy-cells", CELL_COLUMNS, cells_marked),
        ("spt-canopy-area", AREA_COLUMNS, areas),
        ("spt-canopy-motion", MOTION_COLUMNS, motion),
        ("spt-canopy-coordinates", COORDINATE_COLUMNS, coordinates),
        ("spt-canopy-grass", GRASS_COLUMNS, grass),
        ("spt-canopy-samplers", SAMPLER_COLUMNS, samplers),
        ("spt-canopy-chosen", CHOICE_COLUMNS, choices),
        ("spt-received-shadow-pixels", RECEIVED_COLUMNS, received),
        ("spt-environment-map-flag", ENVIRONMENT_COLUMNS, environment_flags),
        ("spt-billboard-hand-over", HAND_OVER_COLUMNS, hand_over),
        ("spt-saved-reference-flags", SAVED_COLUMNS, saved_flags),
    ):
        rows = make(exe)
        generator = f"re/libspt_re/tree_shadows.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
