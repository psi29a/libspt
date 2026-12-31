# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""When Oblivion draws the shadows on and under trees, and with which states.

    uv run --project re spt-shadow-condition-oracles

Addresses are in notes/tree-shadows.md.
"""

import itertools
import struct

from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDI, UC_X86_REG_ESP

from libspt_re import billboard_states, tree_parts, tree_shadows
from libspt_re.billboard_states import Machine
from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_tree_shadows import D3D_NAMES
from libspt_re.oracle import write_cases
from libspt_re.tree_shaders import Rows
from libspt_re.tree_shadows import OBJECT_SIZE

LOAD_FILE, MAKE_PIXELS, MAKE_TEXTURE_OF = 0x00442890, 0x0070E560, 0x00701FC0
TREE_MANAGER, FILES_READY = 0x00B39E04, 0x00B333A0
SMART_POINTER_SET, TELL_TEXTURE = 0x0075FA90, 0x0055E340
PIXEL_DATA, PIXEL_OFFSETS = 0x50, 0x5C


def missing_pattern(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    made: dict[str, int] = {}

    def make_pixels(e: Emu) -> tuple[int, int]:
        width, height = e.stack_arg(0), e.stack_arg(1)
        picture, offsets = zeroed(OBJECT_SIZE), zeroed(4)
        made.update(width=width, height=height, pixels=zeroed(3 * width * height), texture=zeroed(OBJECT_SIZE))
        emu.w32(picture + PIXEL_DATA, made["pixels"])
        emu.w32(picture + PIXEL_OFFSETS, offsets)
        return picture, 5

    def nothing_loaded(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), 0)
        return e.stack_arg(0), 4

    emu.replace_function(LOAD_FILE, nothing_loaded)
    emu.replace_function(MAKE_PIXELS, make_pixels)
    emu.replace_function(MAKE_TEXTURE_OF, lambda _e: (made["texture"], 0))
    machine.answer({SMART_POINTER_SET: 1, TELL_TEXTURE: 0})
    emu.w32(TREE_MANAGER, zeroed(OBJECT_SIZE))
    emu.w32(FILES_READY, zeroed(OBJECT_SIZE))
    emu.call(tree_shadows.LOAD_PATTERN)
    if emu.r32(tree_shadows.PATTERN) != made["texture"]:
        raise ValueError("the stand-in texture isn't the pattern")
    texels = emu.read(made["pixels"], 3 * made["width"] * made["height"])
    return [[made["width"], made["height"], min(texels), max(texels)]]


MISSING_COLUMNS = ["width", "height", "darkest", "brightest"]

NEXT_RANDOM, TIME, SEED_C_RANDOM = 0x0047E0B0, 0x00985994, 0x009859D0


def seeding(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    seeds: list[int] = []
    clock = [0]
    emu.replace_function(TIME, lambda _e: (clock[0], 0))
    emu.replace_function(SEED_C_RANDOM, lambda e: (seeds.append(e.stack_arg(0)) or 0, 0))
    emu.replace_function(tree_shadows.C_RANDOM, lambda _e: (0, 0))
    rows: Rows = []
    for number, clock[0] in enumerate((1_143_000_000, 1_143_000_007, 1_143_000_010), 1):
        seeds.clear()
        emu.call(NEXT_RANDOM, 1.0)
        rows.append([number, clock[0], seeds[0] if seeds else ""])
    return rows


SEEDING_COLUMNS = ["random_number", "seconds_on_the_clock", "seeded_with"]

STRENGTH_SETTING, STRENGTH = 0x00B12638, 0x00B2D860
LIMIT_STRENGTH, STRENGTH_LIMITED = 0x0055FC72, (0x0055FC98, 0x0055FCA4)  # the tail of a function


def _run_part(emu: Emu, start: int, **registers: int) -> None:
    """Run code in the middle of a function, up to the address given to `stop_at`."""
    try:
        emu.call(start, *([0] * 64), **registers)
    except StoppedAtError:
        return
    raise ValueError(f"0x{start:08x} returned before the end of the part")


def grass_strength(exe: GameExe) -> Rows:
    emu = Machine.from_exe(exe).emu
    for end in STRENGTH_LIMITED:
        emu.stop_at(end, "limited")
    rows: Rows = []
    for setting in (-2.0, -0.01, 0.0, 0.25, 0.5, 0.99, 1.0, 1.01, 7.5):
        emu.wf32(STRENGTH_SETTING, setting)
        _run_part(emu, LIMIT_STRENGTH)
        rows.append([emu.rf32(STRENGTH_SETTING), emu.rf32(STRENGTH)])
    return rows


STRENGTH_COLUMNS = ["setting", "strength"]

GRASS_TEST, GRASS_TESTED, GRASS_RESULT = 0x007E9192, 0x007E91F0, 0x18  # a part of the grass set-up; on the stack
CANOPY_SETTING = 0x00B06CBC


def grass_choices(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    emu.stop_at(GRASS_TESTED, "tested")
    rows: Rows = []
    for loaded, drawn, card_tier, size in tree_shadows.CHOICES:
        answers = set()
        for draw_shadows, on_grass in itertools.product((0, 1), repeat=2):
            emu.w32(tree_shadows.PATTERN, machine.zeroed(4) * loaded)
            emu.w32(tree_shadows.RENDERER_FLAGS, tree_shadows.MASK_DRAWN * drawn)
            emu.w32(billboard_states.SHADER_MODEL, card_tier)
            emu.wf32(tree_shadows.PATTERN_SIZE, size)
            emu.w32(tree_shadows.DRAW_SHADOWS, draw_shadows)
            emu.w32(tree_shadows.SHADOWS_ON_GRASS, on_grass)
            _run_part(emu, GRASS_TEST)
            answers.add(emu.read(emu.uc.reg_read(UC_X86_REG_ESP) + GRASS_RESULT, 1)[0])
        (shadowed,) = answers
        rows.append([loaded, drawn, card_tier, size, shadowed])
    return rows


GRASS_CHOICE_COLUMNS = ["pattern_loaded", "mask_drawn", "card_tier", "pattern_size", "shadowed"]

SQUARE_CELLS, MASK_TEXTURE, GET_CELL_MASK = 0x10, 0x00B4310C, 0x004CAFF0
MAKE_NODE, MAKE_CAMERA, MAKE_QUAD, MAKE_QUAD_DATA = 0x0070B780, 0x0070D590, 0x00719A20, 0x00719CB0
UPDATE_OBJECT, SET_FRUSTUM = 0x00707370, 0x0070C190
OBJECT_ROTATION, OBJECT_PLACE, PLACE_IN_WORLD = 0x30, 0x54, 0x88
ATTACH_CHILD_SLOT, GET_BACKGROUND_SLOT, SET_BACKGROUND_SLOT = 0x84, 0x68, 0x60
ONE_MASK, NO_MASK = 1, 0
DRAW_CALLEES = {
    **{0x0070DE60: 1, 0x004057B0: 1, 0x00405870: 1, 0x00405680: 1, 0x00441850: 0, 0x00708E40: 1, 0x00707980: 0},
    **{0x00707610: 0, 0x0070DF30: 1, 0x007D6FE0: 0, 0x007D7280: 0, 0x0070C0B0: 0, 0x007D72D0: 0, 0x0070DFA0: 0},
}
DRAW_MAKERS = {
    **{0x007043B0: 0, 0x00719760: 0, 0x007095A0: 0, 0x006FFD30: 0, 0x00482590: 0},
    **{0x007C23C0: 2, 0x007B7650: 0, 0x00405A30: 0},
}
ENGINE_SIZE = 0x3000
SQUARES_OF_MASKS = {
    "no cell": (),
    "the south-west cell": ((0, 0),),
    "the south-east cell": ((2, 0),),
    "the north-west cell": ((0, 2),),
    "three cells": ((0, 1), (1, 1), (2, 2)),
}


class MaskScene:
    """The scene in which the game draws the cells' masks, as far as its places and pictures go."""

    def __init__(self, machine: Machine) -> None:
        self.machine = machine
        emu = machine.emu
        self.quads: list[int] = []
        self.cameras: list[int] = []
        self.frustums: list[tuple[float, ...]] = []
        self.backgrounds: list[tuple[float, ...]] = []
        self.marked: set[int] = set()
        self.children: dict[int, list[int]] = {}
        machine.answer(DRAW_CALLEES)
        machine.answer(DRAW_MAKERS, machine.zeroed(ENGINE_SIZE))
        self.note_child, note_background = machine.zeroed(16), machine.zeroed(16)
        for address, handler in {
            self.note_child: self._attach_child,
            note_background: self._set_background,
            SMART_POINTER_SET: self._keep_pointer,
            GET_CELL_MASK: self._cell_mask,
            MAKE_QUAD_DATA: self._make_quad_data,
            UPDATE_OBJECT: self._update,
            SET_FRUSTUM: self._set_frustum,
            MAKE_NODE: lambda _e: (self._scene_object([]), 1),
            MAKE_QUAD: lambda _e: (self._scene_object(self.quads), 1),
            MAKE_CAMERA: lambda _e: (self._scene_object(self.cameras), 0),
        }.items():
            emu.replace_function(address, handler)
        methods = {GET_BACKGROUND_SLOT: machine.method(0, 1), SET_BACKGROUND_SLOT: note_background}
        emu.w32(tree_shadows.RENDERER, machine.instance(OBJECT_SIZE, methods))

    def forget(self) -> None:
        for kept in (self.quads, self.cameras, self.frustums, self.backgrounds):
            kept.clear()

    def _scene_object(self, kept: list[int]) -> int:
        kept.append(self.machine.instance(OBJECT_SIZE, {ATTACH_CHILD_SLOT: self.note_child}))
        return kept[-1]

    def _attach_child(self, e: Emu) -> tuple[int, int]:
        self.children.setdefault(e.uc.reg_read(UC_X86_REG_ECX), []).append(e.stack_arg(0))
        return 0, 2

    @staticmethod
    def _keep_pointer(e: Emu) -> tuple[int, int]:
        e.w32(e.uc.reg_read(UC_X86_REG_ECX), e.stack_arg(0))
        return 0, 1

    def _cell_mask(self, e: Emu) -> tuple[int, int]:
        has_mask = e.uc.reg_read(UC_X86_REG_ECX) in self.marked
        e.w32(e.stack_arg(0), self.machine.zeroed(OBJECT_SIZE) * has_mask)
        e.w32(e.stack_arg(1), self.machine.zeroed(8) * has_mask)
        return ONE_MASK if has_mask else NO_MASK, 2

    def _make_quad_data(self, e: Emu) -> tuple[int, int]:
        corners = struct.unpack("<12f", e.read(e.stack_arg(1), 48))
        texture_places = struct.unpack("<8f", e.read(e.stack_arg(4), 32))
        if [corners[3 * i + j] for i in range(4) for j in range(2)] != list(texture_places):
            raise ValueError("the squares don't show their texture with row 0 in the south")
        return self.machine.zeroed(OBJECT_SIZE), 11

    def _update(self, e: Emu) -> tuple[int, int]:
        thing = e.uc.reg_read(UC_X86_REG_ECX)
        if not any(thing in attached for attached in self.children.values()):
            self._place(thing, (0.0, 0.0, 0.0))
        return 0, 2

    def _place(self, thing: int, parent_at: tuple[float, ...]) -> None:
        emu = self.machine.emu
        own = struct.unpack("<3f", emu.read(thing + OBJECT_PLACE, 12))
        at = tuple(a + b for a, b in zip(own, parent_at, strict=True))
        emu.write(thing + PLACE_IN_WORLD, struct.pack("<3f", *at))
        for child in self.children.get(thing, ()):
            self._place(child, at)

    def _set_frustum(self, e: Emu) -> tuple[int, int]:
        self.frustums.append(struct.unpack("<4f", e.read(e.stack_arg(0), 16)))
        return 0, 1

    def _set_background(self, e: Emu) -> tuple[int, int]:
        self.backgrounds.append(struct.unpack("<4f", e.read(e.stack_arg(0), 16)))
        return 0, 1

    def quads_in_texture(self) -> list[list[float]]:
        """Each quad's u at its west and east side, and v at its south and north side."""
        emu, (camera,), (frustum,) = self.machine.emu, self.cameras, self.frustums
        turned = struct.unpack("<9f", emu.read(camera + OBJECT_ROTATION, 36))
        up, right = turned[1::3], turned[2::3]
        middle = struct.unpack("<3f", emu.read(camera + PLACE_IN_WORLD, 12))
        left, right_edge, top, bottom = frustum
        found = []
        for quad in self.quads:
            place = struct.unpack("<3f", emu.read(quad + OBJECT_PLACE, 12))
            corner = [a - b for a, b in zip(place, middle, strict=True)]
            spans = []
            for axis, start, end in ((right, left, right_edge), (up, top, bottom)):
                from_corner = sum(a * b for a, b in zip(axis, corner, strict=True))
                to_corner = from_corner + sum(axis[:2])
                spans += [(from_corner - start) / (end - start), (to_corner - start) / (end - start)]
            found.append(spans)
        return found


def drawn_masks(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    scene, width = MaskScene(machine), 3
    emu.w32(CANOPY_SETTING, 1)
    rows: Rows = []
    for name, places in SQUARES_OF_MASKS.items():
        scene.forget()
        square, cells = zeroed(OBJECT_SIZE), zeroed(8 * width * width)
        emu.w32(square + tree_shadows.SQUARE_WIDTH, width)
        emu.w32(square + SQUARE_CELLS, cells)
        for east, north in itertools.product(range(width), repeat=2):
            cell = zeroed(OBJECT_SIZE)
            emu.w32(cells + 8 * (width * east + north), cell)
            if (east, north) in places:
                scene.marked.add(cell)
        emu.w32(tree_shadows.RENDERER_FLAGS, 0)
        emu.write(tree_shadows.REFRESH_MASK, b"\1")
        emu.call(tree_shadows.DRAW_MASK, ecx=square)
        shadow_on = int(bool(emu.r32(tree_shadows.RENDERER_FLAGS) & tree_shadows.MASK_DRAWN))
        still_asked_for = emu.read(tree_shadows.REFRESH_MASK, 1)[0]
        if not scene.cameras:
            rows.append([name, shadow_on, still_asked_for, 0, *[""] * 7])
            continue
        background = scene.backgrounds[0][:3]
        rows += [
            [name, shadow_on, still_asked_for, len(scene.quads), *spans, *background]
            for spans in scene.quads_in_texture()
        ]
    return rows


DRAWN_COLUMNS = [
    *("masks_in", "shadow_on", "still_to_be_drawn", "squares_drawn"),
    *("u_west", "u_east", "v_south", "v_north", "background_red", "background_green", "background_blue"),
]

BEFORE_PICTURE, MASK_SEEN_TO = 0x0040D637, 0x0040D655  # a part of what the game does before each picture
GAME_SQUARE, GAME_INDOORS = 0x08, 0x34


def redraws(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    drawn: list[int] = []
    emu.replace_function(tree_shadows.DRAW_MASK, lambda _e: (drawn.append(1) or 0, 0))
    emu.stop_at(MASK_SEEN_TO, "seen to")
    game = zeroed(OBJECT_SIZE)
    emu.w32(FILES_READY, game)
    emu.w32(game + GAME_SQUARE, zeroed(OBJECT_SIZE))
    rows: Rows = []
    for indoors, asked_for in itertools.product((0, 1), repeat=2):
        emu.w32(game + GAME_INDOORS, indoors * zeroed(16))
        emu.write(tree_shadows.REFRESH_MASK, bytes([asked_for]))
        drawn.clear()
        emu.uc.reg_write(UC_X86_REG_EBX, 0)
        _run_part(emu, BEFORE_PICTURE)
        rows.append([indoors, asked_for, len(drawn)])
    return rows


REDRAW_COLUMNS = ["indoors", "asked_for", "drawn"]

FILL_FILTERS, FILTERS_FILLED = 0x007622F1, 0x0076233F  # a part of the renderer's set-up
FILL_STATES, STATES_FILLED = 0x007802D0, 0x0078076C
SET_STAGE_STATE, HAND_OVER_SAMPLER = 0x00772FF0, 0x00773330
DEVICE_STATES, SET_SAMPLER_STATE_SLOT = 0x00B42834, 0xD0
SAMPLER_STATES_KEPT = 0x0C
SAMPLER_STATES = {1: "address_u", 2: "address_v", 5: "magnified", 6: "minified", 7: "mipmaps"}  # Direct3D 9
FILTERS = {0: "none", 1: "nearest", 2: "linear", 3: "anisotropic"}


def filtering(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    seen: dict[int, int] = {}

    def set_state(e: Emu) -> tuple[int, int]:
        seen[e.stack_arg(1)] = e.stack_arg(2)
        return 0, 4

    note_state = zeroed(16)
    emu.replace_function(note_state, set_state)
    emu.w32(DEVICE_STATES, machine.instance(OBJECT_SIZE, {SET_SAMPLER_STATE_SLOT: note_state}))
    emu.stop_at(FILTERS_FILLED, "filled")
    emu.stop_at(STATES_FILLED, "filled")
    _run_part(emu, FILL_FILTERS)
    _run_part(emu, FILL_STATES, ecx=zeroed(ENGINE_SIZE))
    rows: Rows = []
    for addressing, name in tree_shadows.ADDRESSING.items():
        for asked_for in (0, 2):
            sampler, states_kept = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE)
            emu.w32(sampler + SAMPLER_STATES_KEPT, states_kept)
            emu.call(tree_shadows.SET_UP_SAMPLER, sampler, 0, addressing, asked_for)
            seen.clear()
            emu.call(HAND_OVER_SAMPLER, 0, ecx=states_kept)
            states = {SAMPLER_STATES[number]: value for number, value in seen.items()}
            if states["address_u"] != addressing or states["address_v"] != addressing:
                raise ValueError(f"unexpected addressing {states}")
            rows.append([name, asked_for, *(FILTERS[states[part]] for part in ("magnified", "minified", "mipmaps"))])
    return rows


FILTERING_COLUMNS = ["addressing", "filter_asked_for", "magnified", "minified", "mipmaps"]

RECORD_KINDS = {
    **{0x12: "ACTI", 0x13: "APPA", 0x14: "ARMO", 0x15: "BOOK", 0x16: "CLOT", 0x17: "CONT", 0x18: "DOOR", 0x19: "INGR"},
    **{0x1A: "LIGH", 0x1B: "MISC", 0x1C: "STAT", 0x1D: "GRAS", 0x1E: "TREE", 0x1F: "FLOR", 0x20: "FURN", 0x21: "WEAP"},
    **{0x22: "AMMO", 0x23: "NPC_", 0x24: "CREA", 0x27: "KEYM"},
}
SHADOW_SETTINGS, SETTINGS_TAKEN = 0x00406B18, 0x00406B48  # a part of what the game does once, at its start
ARCHITECTURE_SETTING, ACTOR_SETTING = 0x00B06CF4, 0x00B06CEC
ARCHITECTURE_BIT = 2
DRAW_CASTERS = 0x007D2070  # thiscall on a shadow light
KIND_OF_CASTER, HOW_TO_TELL_A_KIND = 0x004E0CF0, 0x00B42EB4
OBJECT_SHOWN, REFERENCE_RECORD_SLOT, RECORD_KIND = 0x004DC270, 0x170, 4
GET_PROPERTY, CASTER_ALLOWED = 0x00707530, 0x00733840
ACCUMULATOR = 0x00B3F928
LIGHT_CULLED, LIGHT_OBJECTS, GEOMETRY_SHADER = 0x100, 0xE8, 0xBC


def casters(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    emu.stop_at(SETTINGS_TAKEN, "taken")
    emu.stop_at(CASTER_ALLOWED, "allowed")
    record = zeroed(OBJECT_SIZE)
    reference = machine.instance(OBJECT_SIZE, {REFERENCE_RECORD_SLOT: machine.method(record, 0)})
    emu.replace_function(OBJECT_SHOWN, lambda _e: (reference, 0))
    emu.w32(HOW_TO_TELL_A_KIND, KIND_OF_CASTER)
    geometry, light, listed = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE), zeroed(12)
    emu.w32(geometry + GEOMETRY_SHADER, machine.instance(OBJECT_SIZE, {}))
    emu.w32(light + LIGHT_CULLED, zeroed(OBJECT_SIZE))
    emu.w32(light + LIGHT_OBJECTS, listed)
    emu.w32(listed + 8, geometry)
    emu.w32(ACCUMULATOR, zeroed(OBJECT_SIZE))
    properties = [0]
    emu.replace_function(GET_PROPERTY, lambda _e: (properties[0], 1))
    rows: Rows = []
    for kind, name in RECORD_KINDS.items():
        emu.write(record + RECORD_KIND, bytes([kind]))
        cast = []
        for architecture, actors in itertools.product((0, 1), repeat=2):
            emu.w32(ARCHITECTURE_SETTING, architecture)
            emu.w32(ACTOR_SETTING, actors)
            emu.uc.reg_write(UC_X86_REG_EDI, ARCHITECTURE_BIT)
            _run_part(emu, SHADOW_SETTINGS)
            properties[0] = zeroed(OBJECT_SIZE)
            try:
                emu.call(DRAW_CASTERS, ecx=light)
                cast.append(0)
            except StoppedAtError:
                cast.append(1)
        rows.append([name, *cast])
    return rows


CASTER_COLUMNS = ["record", "neither_setting", "actors_only", "architecture_only", "both"]

CHOOSE_LEAF_PASSES = 0x007F1F00  # thiscall on the leaves' shader property (geometry, frame, count)
LEAF_METHODS = 0x00A929CC
LIST_OF_LIGHTS, SHADOW_LIGHTS_ON = 0x70, 0x10
LIGHT_KIND, IS_SHADOW_LIGHT = 0x118, 0xF4
ADD_PASS_NUMBER = 4
RECEIVED_SHADOW_PASS = 0x17A
LIGHT_HIDDEN_STATE = 0x00405AD0


def received_choices(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    simple = {
        0x007B7650: 0,
        0x007AA380: 0,
        0x00707530: 1,
        0x008AA390: 1,
        0x007E24C0: 0,
        billboard_states.ADD_TO_LIST: 1,
    }
    machine.answer(simple)
    added: list[int] = []

    def add_pass(e: Emu) -> tuple[int, int]:
        added.append(e.stack_arg(0))
        return e.stack_arg(0), 0

    def no_state(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), 0)
        return e.stack_arg(0), 1

    shown = zeroed(OBJECT_SIZE)

    def light_object(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), shown)
        return e.stack_arg(0), 1

    emu.replace_function(billboard_states.ADD_PASS, add_pass)
    emu.replace_function(billboard_states.GET_PROPERTY_STATE, no_state)
    emu.replace_function(LIGHT_HIDDEN_STATE, light_object)
    scene = zeroed(OBJECT_SIZE)
    emu.w32(scene + billboard_states.SCENE_SUN, zeroed(OBJECT_SIZE))
    emu.replace_function(billboard_states.SCENE, lambda _e: (scene, 0))

    def light_list(kinds: str) -> int:
        following = 0
        for kind in reversed(kinds):
            node, light = zeroed(12), zeroed(OBJECT_SIZE)
            emu.write(light + IS_SHADOW_LIGHT, bytes([kind == "s"]))
            emu.w32(node, following)
            emu.w32(node + 8, light)
            following = node
        return following

    rows: Rows = []
    parts = (("branches", billboard_states.BRANCH_METHODS), ("leaves", LEAF_METHODS))
    lamps = ("", "l", "s", "ss", "ls", "sl", "lsls")
    for (part, methods), kinds, tier, shadows_on in itertools.product(parts, lamps, (2, 3, 5), (0, 1)):
        emu.w32(billboard_states.SHADER_MODEL, tier)
        emu.w32(tree_shadows.RENDERER_FLAGS, SHADOW_LIGHTS_ON * shadows_on)
        lit = zeroed(OBJECT_SIZE)
        emu.call(billboard_states.MAKE_LIT_PROPERTY, ecx=lit)
        emu.w32(lit, methods)
        emu.w32(lit + LIST_OF_LIGHTS, light_list(kinds))
        for offset in (0x20, 0x9C):
            emu.wf32(lit + offset, 1.0)
        geometry = zeroed(OBJECT_SIZE)
        emu.w32(geometry + 0xB4, zeroed(OBJECT_SIZE))
        added.clear()
        chooser = billboard_states.CHOOSE_PASSES if part == "branches" else CHOOSE_LEAF_PASSES
        emu.call(chooser, geometry, billboard_states.EVERYTHING_LIT, zeroed(0x40), 1, ecx=lit)
        numbers = [emu.r32(drawn + ADD_PASS_NUMBER) & 0xFFFF for drawn in added]
        received = numbers.count(RECEIVED_SHADOW_PASS)
        if numbers[len(numbers) - received :] != [RECEIVED_SHADOW_PASS] * received:
            raise ValueError("the shadow passes aren't the last ones")
        rows.append([part, kinds.count("l"), kinds.count("s"), tier, shadows_on, len(numbers) - received, received])
    return rows


RECEIVED_CHOICE_COLUMNS = [
    *("part", "lamps", "shadow_lights", "card_tier", "shadows_on", "other_passes", "shadow_passes"),
]

SET_RENDER_STATE = 0x00772CD0
RECEIVED_VERTEX_SHADER = 2017
RENDER_STATES = {  # Direct3D 9
    **{0x1B: "blending", 0x13: "source_factor", 0x14: "destination_factor", 0x0F: "alpha_test"},
    **{0x07: "depth_test", 0x17: "depth_comparison", 0x0E: "depth_written", 0x34: "stencil_test"},
}


def received_states(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu = machine.emu
    made: list[dict[int, int]] = []

    def make_sampler(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), machine.zeroed(OBJECT_SIZE))
        return e.stack_arg(0), 0

    def set_up_sampler(e: Emu) -> tuple[int, int]:
        if e.stack_arg(1) == 0:
            made.append({})
        return 0, 0

    def set_state(e: Emu) -> tuple[int, int]:
        made[-1][e.stack_arg(0)] = e.stack_arg(1)
        return 0, 3

    callees = {a: pops for a, pops in tree_shadows.SET_UP_CALLEES.items() if a != SET_RENDER_STATE}
    machine.answer(callees, machine.zeroed(OBJECT_SIZE))
    emu.replace_function(SET_RENDER_STATE, set_state)
    emu.replace_function(tree_shadows.MAKE_SAMPLER, make_sampler)
    emu.replace_function(tree_shadows.SET_UP_SAMPLER, set_up_sampler)
    for index in range(tree_shadows.PASS_COUNT):
        emu.w32(tree_shadows.FIRST_PASS + 4 * index, machine.zeroed(OBJECT_SIZE))
    emu.call(tree_shadows.SET_UP_BRANCH_PASSES, ecx=machine.zeroed(OBJECT_SIZE))
    states = made[RECEIVED_VERTEX_SHADER - tree_shadows.FIRST_VERTEX_SHADER]
    if set(states) != set(RENDER_STATES) or len(made) != tree_shadows.PASS_COUNT:
        raise ValueError(f"unexpected states {states} in {len(made)} passes")
    return [
        [name, D3D_NAMES.get(name, {}).get(states[number], states[number])] for number, name in RENDER_STATES.items()
    ]


STATE_COLUMNS = ["state", "value"]


LAMPS_OF_LISTS = (  # each lamp's kind, in the list's order
    *(("plain",), ("plain", "plain"), ("hidden", "plain"), ("shadow", "plain"), ("shadow", "hidden", "plain", "plain")),
    *(("plain", "hidden"), ("plain", "shadow"), ("removed", "plain"), ("hidden",), ("shadow",), ("hidden", "hidden")),
)
REMOVED_LIGHT = 0xFF
HIDDEN, OBJECT_FLAGS = 1, 0x18
LIGHT_OBJECT = 0x100


def first_lamps(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    flags: dict[str, int] = {"hidden": zeroed(OBJECT_SIZE), "": zeroed(OBJECT_SIZE)}
    emu.w32(flags["hidden"] + OBJECT_FLAGS, HIDDEN)
    kinds: dict[int, str] = {}

    def light_object(e: Emu) -> tuple[int, int]:
        kind = kinds[e.uc.reg_read(UC_X86_REG_ECX)]
        e.w32(e.stack_arg(0), flags["hidden" if kind == "hidden" else ""])
        return e.stack_arg(0), 1

    emu.replace_function(LIGHT_HIDDEN_STATE, light_object)
    rows: Rows = []
    for lamps in LAMPS_OF_LISTS:
        kinds.clear()
        following, order = 0, []
        for kind in reversed(lamps):
            node, light = zeroed(12), zeroed(OBJECT_SIZE)
            emu.write(light + IS_SHADOW_LIGHT, bytes([kind == "shadow"]))
            emu.write(light + LIGHT_KIND, struct.pack("<H", REMOVED_LIGHT if kind == "removed" else 0))
            emu.w32(node, following)
            emu.w32(node + 8, light)
            kinds[light] = kinds[light + LIGHT_OBJECT] = kind
            following = node
            order.insert(0, light)
        lit = zeroed(OBJECT_SIZE)
        emu.w32(lit + LIST_OF_LIGHTS, following)
        counted = emu.call(billboard_states.LIGHT_COUNT, ecx=lit)
        taken = emu.call(billboard_states.FIRST_LIGHT, ecx=lit)
        rows.append([" ".join(lamps), counted & 0xFFFF, order.index(taken) + 1 if taken else 0])
    return rows


FIRST_LAMP_COLUMNS = ["lamps_in_the_list", "counted", "taken"]


PUT_IN_PLACE = 0x0043AE10  # thiscall on the task that loads a reference (what is shown)
MAIN_THREAD_OWNER, MAIN_THREAD = 0x00B33398, 0x10
TASK_REFERENCE = 0x20
QUEUE_TASK, TASK_QUEUES = 0x0043A5F0, 0x00B33A1C
TREE_CALLEES = {0x004D7AF0: 1, 0x004D7D10: 1, 0x004D7010: 1, 0x00436500: 1, 0x004BCB70: 1}
LARGE_ENOUGH, RADIUS = 500.0, 300
GET_CELL, THIS_THREAD = 0x006ECC80, 1
MASK_TEXELS = tree_shadows.MASK_TEXELS


def placings(exe: GameExe) -> Rows:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    queued: list[int] = []
    record = machine.instance(OBJECT_SIZE, {tree_shadows.SIXTH_VALUE_SLOT: tree_shadows.GET_SIXTH_VALUE})
    emu.write(record + tree_parts.BASE_KIND, bytes([tree_parts.TREE_KIND]))
    emu.w32(record + tree_shadows.RECORD_SIXTH_VALUE, RADIUS)
    emu.wf32(record + tree_shadows.RECORD_WIDTH, LARGE_ENOUGH)
    emu.wf32(record + tree_shadows.RECORD_HEIGHT, LARGE_ENOUGH)
    callees = {**tree_parts.ARRIVAL_CALLEES, tree_parts.ATTACH_TO_CELL: 1, tree_parts.ALREADY_ASKED_FOR: 1}
    others = {**TREE_CALLEES, tree_shadows.DYNAMIC_CAST: 0}
    machine.answer({address: pops for address, pops in callees.items() if address not in others})
    machine.answer(TREE_CALLEES, zeroed(OBJECT_SIZE))
    machine.answer({tree_shadows.LOAD_PATTERN: 0})
    here = [0]
    emu.replace_function(GET_CELL, lambda _e: (here[0], 0))
    emu.replace_function(tree_shadows.DYNAMIC_CAST, lambda _e: (record, 0))
    emu.replace_function(QUEUE_TASK, lambda _e: (queued.append(1) or 0, 1))
    texture = machine.instance(OBJECT_SIZE, {tree_shadows.TEXTURE_WIDTH_SLOT: machine.method(MASK_TEXELS, 0)})
    mask, texels = zeroed(8), zeroed(MASK_TEXELS * MASK_TEXELS)
    emu.w32(mask + tree_shadows.PIXELS, texels)

    def find_mask(e: Emu) -> tuple[int, int]:
        e.w32(e.stack_arg(0), texture)
        e.w32(e.stack_arg(1), mask)
        return 0, 2

    def place_in_middle(e: Emu) -> tuple[int, int]:
        e.write(e.stack_arg(0), struct.pack("<2f", *[tree_shadows.CELL_SIZE / 2] * 2))
        return 1, 3

    emu.replace_function(tree_shadows.FIND_MASK, find_mask)
    emu.replace_function(tree_shadows.PLACE_ON_LAND, place_in_middle)
    emu.replace_function(tree_shadows.FIND_LAND, lambda e: (e.uc.reg_read(UC_X86_REG_ECX), 0))
    emu.replace_function(tree_shadows.C_RANDOM, lambda _e: (0, 0))
    emu.write(tree_shadows.RANDOM_NOT_SEEDED, b"\0")
    owner = zeroed(OBJECT_SIZE)
    emu.w32(MAIN_THREAD_OWNER, owner)
    emu.w32(TASK_QUEUES, zeroed(OBJECT_SIZE))
    rows: Rows = []
    for main_thread in (1, 0):
        shown, cell = machine.instance(OBJECT_SIZE, {}), machine.instance(OBJECT_SIZE, {})
        emu.w32(cell + tree_shadows.CELL_COORDINATES, zeroed(8))
        methods = {
            tree_parts.REFERENCE_BASE_SLOT: machine.method(record, 0),
            tree_parts.REFERENCE_MODEL_SLOT: machine.method(shown, 0),
            tree_shadows.REFERENCE_SCALE_SLOT: tree_shadows._returns_float(machine, 1.0),
            tree_shadows.REFERENCE_POSITION_SLOT: machine.method(zeroed(12), 0),
        }
        reference, task = machine.instance(OBJECT_SIZE, methods), zeroed(OBJECT_SIZE)
        emu.w32(task + TASK_REFERENCE, reference)
        here[0] = cell
        emu.w32(owner + MAIN_THREAD, THIS_THREAD if main_thread else THIS_THREAD + 1)
        emu.write(texels, bytes(MASK_TEXELS * MASK_TEXELS))
        emu.write(tree_shadows.REFRESH_MASK, b"\0")
        queued.clear()
        emu.call(PUT_IN_PLACE, shown, ecx=task)
        marked = sum(value > 0 for value in emu.read(texels, MASK_TEXELS * MASK_TEXELS))
        rows.append([main_thread, len(queued), marked, emu.read(tree_shadows.REFRESH_MASK, 1)[0]])
    return rows


PLACING_COLUMNS = ["main_thread", "queued_for_later", "texels_marked", "mask_asked_for_again"]


START_SETTINGS = 0x00406B00  # a part of what the game does once, at its start


def start_settings(exe: GameExe) -> Rows:
    emu = Machine.from_exe(exe).emu
    emu.stop_at(SETTINGS_TAKEN, "taken")
    rows: Rows = []
    for setting, tier in itertools.product((0, 1), (1, 2, 5)):
        emu.w32(CANOPY_SETTING, setting)
        emu.w32(billboard_states.SHADER_MODEL, tier)
        emu.uc.reg_write(UC_X86_REG_EDI, ARCHITECTURE_BIT)
        _run_part(emu, START_SETTINGS, ecx=0)
        rows.append([setting, tier, int(bool(emu.r32(tree_shadows.RENDERER_FLAGS) & tree_shadows.MASK_DRAWN))])
    return rows


START_COLUMNS = ["setting", "card_tier", "shadow_on"]


def main() -> None:
    exe = GameExe.locate()
    for name, columns, make in (
        ("spt-canopy-missing-pattern", MISSING_COLUMNS, missing_pattern),
        ("spt-canopy-seeding", SEEDING_COLUMNS, seeding),
        ("spt-canopy-grass-strength", STRENGTH_COLUMNS, grass_strength),
        ("spt-canopy-grass-chosen", GRASS_CHOICE_COLUMNS, grass_choices),
        ("spt-canopy-drawn-mask", DRAWN_COLUMNS, drawn_masks),
        ("spt-canopy-redraw", REDRAW_COLUMNS, redraws),
        ("spt-canopy-placing", PLACING_COLUMNS, placings),
        ("spt-canopy-filtering", FILTERING_COLUMNS, filtering),
        ("spt-canopy-setting", START_COLUMNS, start_settings),
        ("spt-shadow-casters", CASTER_COLUMNS, casters),
        ("spt-received-shadow-chosen", RECEIVED_CHOICE_COLUMNS, received_choices),
        ("spt-received-shadow-states", STATE_COLUMNS, received_states),
        ("spt-first-lamp", FIRST_LAMP_COLUMNS, first_lamps),
    ):
        rows = make(exe)
        generator = f"re/libspt_re/shadow_conditions.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
