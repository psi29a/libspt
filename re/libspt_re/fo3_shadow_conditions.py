# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""When Fallout 3 draws the shadows on and under trees, and how it reads their textures.

    uv run --project re spt-fo3-shadow-condition-oracles

Addresses are in notes/fo3-tree-shadows.md.
"""

import itertools

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EDI, UC_X86_REG_XMM1

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.fo3_tree_shadows import (
    BRANCH_PROPERTY_SIZE,
    CANOPY_PASS_ON,
    CANOPY_TEXTURE,
    CONDITIONS,
    LOAD_CANOPY,
    MASK_MAP_READY,
    NEW_BRANCH_PROPERTY,
    NEXT_RANDOM,
    NO_CANOPY_FLAG,
    PROPERTY_FLAGS,
    SHADOW_FLAGS,
    MaskMap,
    ShadowPasses,
    _run_to,
)
from libspt_re.oracle import write_cases
from libspt_re.shadow_conditions import FILTERS
from libspt_re.tree_parts import Game
from libspt_re.tree_shaders import Rows

OBJECT_SIZE = 0x400

GAME = 0x0123C678
CANOPY_OF_MANAGER, LOAD_FILE, MAKE_PIXELS, MAKE_TEXTURE_OF = 0x006CADA0, 0x006DD9A0, 0x00C9F490, 0x00C93870
MAKE_NAME, PIXEL_DATA, PIXEL_OFFSETS = 0x00C83CE0, 0x50, 0x5C


def missing_canopy(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    made: dict[str, int] = {}

    def make_pixels(e: Emu) -> tuple[int, int]:
        width, height = e.stack_arg(0), e.stack_arg(1)
        picture = zeroed(OBJECT_SIZE)
        made.update(width=width, height=height, pixels=zeroed(3 * width * height), texture=zeroed(OBJECT_SIZE))
        e.w32(picture + PIXEL_DATA, made["pixels"])
        e.w32(picture + PIXEL_OFFSETS, zeroed(4))
        return picture, 5

    manager, name = zeroed(OBJECT_SIZE), zeroed(64) + 32
    emu.replace_function(CANOPY_OF_MANAGER, lambda _e: (manager, 0))
    emu.replace_function(LOAD_FILE, lambda _e: (0, 4))
    emu.replace_function(MAKE_PIXELS, make_pixels)
    emu.replace_function(MAKE_NAME, lambda _e: (name, 0))
    emu.replace_function(MAKE_TEXTURE_OF, lambda _e: (made["texture"], 0))
    emu.w32(GAME, zeroed(OBJECT_SIZE))
    emu.call(LOAD_CANOPY)
    if emu.r32(CANOPY_TEXTURE) != made["texture"]:
        raise ValueError("the stand-in texture isn't the canopy texture")
    texels = emu.read(made["pixels"], 3 * made["width"] * made["height"])
    return [[made["width"], made["height"], min(texels), max(texels)]]


MISSING_COLUMNS = ["width", "height", "darkest", "brightest"]

SEED, STATE_SIZE, NEXT_INDEX, NOT_SEEDED = 0x009DA410, 0xA00, 0x9C8, 0x271


def seeding(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu = game.emu
    clock = [0]
    emu.hook_import("KERNEL32.dll!GetTickCount", lambda _e: (clock[0], 0))
    rows: Rows = []
    for clock[0] in (1, 86_400_000, 86_400_016):
        generators = [game.zeroed(STATE_SIZE) for _ in range(2)]
        for generator in generators:
            emu.w32(generator + NEXT_INDEX, NOT_SEEDED)
        numbers = [emu.call(NEXT_RANDOM, 0xFFFFFFFF, ecx=generators[0]) for _ in range(3)]
        emu.call(SEED, clock[0], ecx=generators[1])
        seeded = [emu.call(NEXT_RANDOM, 0xFFFFFFFF, ecx=generators[1]) for _ in range(3)]
        rows.append([clock[0], *numbers, int(numbers == seeded)])
    return rows


SEEDING_COLUMNS = ["milliseconds_since_start", "first", "second", "third", "same_as_seeded_with_it"]

BEFORE_PICTURE, MASK_SEEN_TO, DRAW_MASK_MAP = 0x009B258D, 0x009B25C7, 0x00608780
GET_WORLDSPACE, CANOPY_PATH = 0x006DECE0, 0xD8
GAME_SQUARE, GAME_INDOORS, ASKED_FOR = 0x08, 0x34, 0x010FF878


def redraws(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    drawn: list[int] = []
    emu.replace_function(DRAW_MASK_MAP, lambda _e: (drawn.append(1) or 0, 0))
    emu.stop_at(MASK_SEEN_TO, "seen to")
    running, worldspace, path = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE), zeroed(16)
    emu.w32(GAME, running)
    emu.w32(running + GAME_SQUARE, zeroed(OBJECT_SIZE))
    emu.replace_function(GET_WORLDSPACE, lambda _e: (worldspace, 0))
    emu.write(path, b"x")
    rows: Rows = []
    for indoors, has_path, asked_for in itertools.product((0, 1), repeat=3):
        emu.w32(running + GAME_INDOORS, indoors * running)
        emu.w32(worldspace + CANOPY_PATH, has_path * path)
        emu.write(ASKED_FOR, bytes([asked_for]))
        drawn.clear()
        _run_to(emu, BEFORE_PICTURE, "the picture")
        rows.append([indoors, has_path, asked_for, len(drawn)])
    return rows


REDRAW_COLUMNS = ["indoors", "worldspace_has_path", "asked_for", "drawn"]

MOVE_SQUARE, SQUARE_CELLS_WIDE = 0x006DECF0, 0x010FF880  # thiscall on the game world
LOAD_CELL, FIND_CELL, ATTACH_CELL, CELL_NODE = 0x006E0180, 0x00707C50, 0x0073F490, 0x007477D0
CELL_STATE, CELL_LOADED, WORLDSPACE = 0x26, 5, 0x88
DISTANT_LAND, TASKS, LOADING_SCREEN = 0x01225930, 0x0123C948, 0x01225E14
TASKS_FLAGS = 0x244
CELL_LISTS = (0x0110520C, 0x01105218)
MOVE_CALLEES = {
    **{0x008FA8D0: 0, 0x00A00360: 0, 0x006DCF80: 1, 0x006DCF00: 1, 0x00579C40: 0, 0x00A00370: 1, 0x004B7B20: 1},
    **{0x005EAEF0: 3, 0x009BD780: 1, 0x00C888B0: 0, 0x00C887A0: 1},
}


def moves(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    done: list[str] = []
    for address, pops in MOVE_CALLEES.items():
        emu.replace_function(address, lambda _e, made=(0, pops): made)
    cell, node = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE)
    emu.write(cell + CELL_STATE, bytes([CELL_LOADED]))
    emu.replace_function(LOAD_CELL, lambda _e: (done.append("load") or 0, 4))
    emu.replace_function(ATTACH_CELL, lambda _e: (done.append("attach") or 0, 1))
    emu.replace_function(FIND_CELL, lambda _e: (cell, 4))
    emu.replace_function(CELL_NODE, lambda _e: (node, 0))
    emu.w32(DISTANT_LAND, 0)
    for address in (TASKS, LOADING_SCREEN):
        emu.w32(address, zeroed(OBJECT_SIZE))
    for address in CELL_LISTS:
        emu.w32(address, 0)
    world = zeroed(OBJECT_SIZE)
    emu.w32(world + WORLDSPACE, zeroed(OBJECT_SIZE))
    emu.w32(TASKS_FLAGS + emu.r32(TASKS), 2)
    rows: Rows = []
    for width in (3, 5):
        emu.w32(SQUARE_CELLS_WIDE, width)
        emu.write(ASKED_FOR, b"\0")
        done.clear()
        emu.call(MOVE_SQUARE, ecx=world)
        rows.append([width, done.count("load"), done.count("attach"), emu.read(ASKED_FOR, 1)[0]])
    return rows


MOVE_COLUMNS = ["cells_wide", "cells_loaded", "cells_attached", "mask_asked_for"]

MASK_LEFT = 0x00609577


def settings(exe: GameExe) -> Rows:
    mask_map = MaskMap(exe)
    emu = mask_map.game.emu
    emu.stop_at(MASK_LEFT, "left")
    rows: Rows = []
    for setting, was_used in itertools.product((0, 1), repeat=2):
        emu.write(CANOPY_PASS_ON, bytes([setting]))
        emu.w32(SHADOW_FLAGS, MASK_MAP_READY * was_used)
        mask_map.draw(3, (0.0, 0.0), (4,))
        rows.append([setting, was_used, len(mask_map.quads), int(bool(emu.r32(SHADOW_FLAGS) & MASK_MAP_READY))])
    return rows


SETTING_COLUMNS = ["setting", "used_before", "quads", "used_after"]

FILL_FILTERS, FILTERS_FILLED = 0x00D4B898, 0x00D4BA13  # a part of the renderer's set-up
MAGNIFIES_ANISOTROPIC, MINIFIES_ANISOTROPIC = 1 << 26, 1 << 10  # Direct3D 9's TextureFilterCaps
DEVICE_FILTERS = 0x2CC
SET_UP_SAMPLER, KEEP_STAGE_STATE, KEEP_SAMPLER_STATE = 0x00BFC9A0, 0x00D67B40, 0x00D67A20
BRANCH_FILTERS = (2, 1)  # the last two arguments of the sampler set-up
FILTER_STATES = {5: "magnified", 6: "minified", 7: "mipmaps"}
SET_UP_QUAD_SHADER, NEW_PASS, NEW_STAGE, ADD_STAGE = 0x00BEADD0, 0x00D631C0, 0x00D5C450, 0x00D637A0
NEW_RENDER_STATES, ADD_RENDER_STATE = 0x00D65840, 0x00D65C10


def _table_of_filters(emu: Emu, device: int, magnifies: int, minifies: int) -> None:
    able = MAGNIFIES_ANISOTROPIC * magnifies | MINIFIES_ANISOTROPIC * minifies
    emu.w32(device + DEVICE_FILTERS, able)
    emu.uc.reg_write(UC_X86_REG_EDI, device)
    _run_to(emu, FILL_FILTERS, "the table", ecx=able)


def filtering(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    kept: dict[int, int] = {}
    emu.stop_at(FILTERS_FILLED, "the table")
    emu.replace_function(KEEP_STAGE_STATE, lambda _e: (0, 3))
    emu.replace_function(KEEP_SAMPLER_STATE, lambda e: (kept.update({e.stack_arg(0): e.stack_arg(1)}) or 0, 4))
    rows: Rows = []
    for magnifies, minifies in itertools.product((0, 1), repeat=2):
        _table_of_filters(emu, zeroed(OBJECT_SIZE), magnifies, minifies)
        kept.clear()
        emu.call(SET_UP_SAMPLER, zeroed(OBJECT_SIZE), 0, 1, *BRANCH_FILTERS)
        rows.append([magnifies, minifies, *(FILTERS[kept[state]] for state in FILTER_STATES)])
    return rows


FILTERING_COLUMNS = ["card_magnifies_anisotropic", "card_minifies_anisotropic", *FILTER_STATES.values()]


def mask_drawing_filters(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    kept: dict[int, int] = {}
    samplers: list[tuple[str, ...]] = []

    def new_object(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), zeroed(OBJECT_SIZE))
        return 0, 0

    def add_stage(_e: Emu) -> tuple[int, int]:
        samplers.append(tuple(FILTERS[kept[state]] for state in FILTER_STATES))
        kept.clear()
        return 0, 2

    emu.stop_at(FILTERS_FILLED, "the table")
    emu.replace_function(NEW_PASS, new_object)
    emu.replace_function(NEW_STAGE, new_object)
    emu.replace_function(ADD_STAGE, add_stage)
    emu.replace_function(NEW_RENDER_STATES, lambda _e: (zeroed(OBJECT_SIZE), 0))
    emu.replace_function(ADD_RENDER_STATE, lambda _e: (0, 3))
    emu.replace_function(KEEP_STAGE_STATE, lambda _e: (0, 3))
    emu.replace_function(KEEP_SAMPLER_STATE, lambda e: (kept.update({e.stack_arg(0): e.stack_arg(1)}) or 0, 4))
    rows: Rows = []
    for magnifies, minifies in itertools.product((0, 1), repeat=2):
        _table_of_filters(emu, zeroed(OBJECT_SIZE), magnifies, minifies)
        samplers.clear()
        emu.call(SET_UP_QUAD_SHADER, ecx=zeroed(OBJECT_SIZE))
        if len(set(samplers)) != 1:
            raise RuntimeError(f"the samplers differ: {samplers}")
        rows.append([magnifies, minifies, len(samplers), *samplers[0]])
    return rows


MASK_FILTER_COLUMNS = [*FILTERING_COLUMNS[:2], "samplers", *FILTER_STATES.values()]

STRENGTH_SETTING, STRENGTH = 0x01105150, 0x011FF770
LIMIT_STRENGTH, STRENGTH_LIMITED = 0x006CB5FC, (0x006CB619, 0x006CB634)  # the tail of a function


def grass_strength(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, frame = game.emu, game.zeroed(OBJECT_SIZE) + OBJECT_SIZE // 2
    for end in STRENGTH_LIMITED:
        emu.stop_at(end, "the limit")
    rows: Rows = []
    for setting in (-2.0, -0.01, 0.0, 0.25, 0.5, 0.99, 1.0, 1.01, 7.5):
        emu.uc.reg_write(UC_X86_REG_XMM1, 0)
        emu.uc.reg_write(UC_X86_REG_EBP, frame)
        emu.wf32(STRENGTH_SETTING, setting)
        _run_to(emu, LIMIT_STRENGTH, "the limit")
        rows.append([emu.rf32(STRENGTH_SETTING), emu.rf32(STRENGTH)])
    return rows


STRENGTH_COLUMNS = ["setting", "strength"]

PLAYER_BEING_BUILT = 0x0131B470


def new_properties(exe: GameExe) -> Rows:
    rows: Rows = []
    for being_built in (0, 1):
        game = Game.fallout3(exe)
        game.emu.write(PLAYER_BEING_BUILT, bytes([being_built]))
        made = game.zeroed(BRANCH_PROPERTY_SIZE)
        game.emu.call(NEW_BRANCH_PROPERTY, 0, ecx=made)
        rows.append([being_built, int(bool(game.emu.r32(made + PROPERTY_FLAGS) & NO_CANOPY_FLAG))])
    return rows


NEW_PROPERTY_COLUMNS = ["players_body_being_built", "non_projective_shadows"]

MAKE_BRANCH_SHADER, MAKE_SHADER, MAKE_ARRAY, SHADER_KIND = 0x00BE5B50, 0x00B85A60, 0x00D79965, 0x68
DRAW_NEAR_LIGHT, USE_SHADER, USE_SKIN_SHADER = 0x00BC6380, 0x00B8BC40, 0x00BDD110  # thiscall on the light
CASTERS_ON, NOTE_CASTER, IS_LEFT_OUT = 0x011FF610, 0x0131A134, 0x00CB8930
ACCUMULATOR = 0x013256A8
LIGHT_ITSELF, LIGHT_OBJECTS, OBJECT_SHADER = 0xF8, 0xE0, 0xC0


def placed_light_casters(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    emu.replace_function(MAKE_SHADER, lambda _e: (0, 4))
    emu.replace_function(MAKE_ARRAY, lambda _e: (0, 5))
    branch_shader = zeroed(OBJECT_SIZE)
    emu.call(MAKE_BRANCH_SHADER, 0, ecx=branch_shader)
    branch_kind = emu.r32(branch_shader + SHADER_KIND)
    emu.replace_function(IS_LEFT_OUT, lambda _e: (0, 0))
    emu.stop_at(USE_SHADER, "drawn")
    emu.stop_at(USE_SKIN_SHADER, "drawn")
    emu.w32(CASTERS_ON, 1)
    emu.w32(NOTE_CASTER, 0)
    emu.w32(ACCUMULATOR, zeroed(OBJECT_SIZE))
    rows: Rows = []
    for kind in range(0x20):
        light, listed, thing, shader = (zeroed(OBJECT_SIZE) for _ in range(4))
        emu.w32(light + LIGHT_ITSELF, zeroed(OBJECT_SIZE))
        emu.w32(light + LIGHT_OBJECTS, listed)
        emu.w32(listed + 8, thing)
        emu.w32(thing + OBJECT_SHADER, shader)
        emu.w32(shader + SHADER_KIND, kind)
        try:
            emu.call(DRAW_NEAR_LIGHT, 0, ecx=light)
            drawn = 0
        except StoppedAtError:
            drawn = 1
        rows.append([kind, int(kind == branch_kind), drawn])
    return rows


PLACED_LIGHT_COLUMNS = ["shader_kind", "is_branches", "drawn_into_shadow_map"]


DRAWING_MODE = 0x34


def actor_shadow_modes(exe: GameExe) -> Rows:
    passes = ShadowPasses(exe)
    rows: Rows = []
    for mode in range(5):
        passes.emu.w32(passes.accumulator + DRAWING_MODE, mode)
        chosen, _ = passes.choose(CONDITIONS, is_leaf=False)
        rows.append([mode, chosen.count(0)])
    return rows


MODE_COLUMNS = ["drawing_mode", "actor_shadow_passes"]


def main() -> None:
    exe = locate_fallout3()
    for name, columns, make in (
        ("canopy-missing-texture", MISSING_COLUMNS, missing_canopy),
        ("canopy-seeding", SEEDING_COLUMNS, seeding),
        ("canopy-redraw", REDRAW_COLUMNS, redraws),
        ("canopy-moves", MOVE_COLUMNS, moves),
        ("canopy-setting", SETTING_COLUMNS, settings),
        ("canopy-filtering", FILTERING_COLUMNS, filtering),
        ("canopy-mask-filtering", MASK_FILTER_COLUMNS, mask_drawing_filters),
        ("canopy-grass-strength", STRENGTH_COLUMNS, grass_strength),
        ("canopy-new-properties", NEW_PROPERTY_COLUMNS, new_properties),
        ("actor-shadow-modes", MODE_COLUMNS, actor_shadow_modes),
        ("placed-light-casters", PLACED_LIGHT_COLUMNS, placed_light_casters),
    ):
        rows = make(exe)
        generator = f"re/libspt_re/fo3_shadow_conditions.py ({make.__name__})"
        written = write_cases(f"spt-fo3-{name}", generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
