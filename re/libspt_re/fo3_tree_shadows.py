# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run Fallout 3's canopy shadow code and the pass that puts an actor's shadow on a branch.

    uv run --project re spt-fo3-tree-shadow-oracles

notes/fo3-tree-shadows.md says what each address is.
"""

from __future__ import annotations

import itertools
import math
import random
import struct
from collections.abc import Iterable, Sequence
from dataclasses import astuple, dataclass, replace

from unicorn.x86_const import (
    UC_X86_REG_EAX,
    UC_X86_REG_EBP,
    UC_X86_REG_EBX,
    UC_X86_REG_ECX,
    UC_X86_REG_EDI,
    UC_X86_REG_ESI,
)

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_highlights import (
    BRANCH_PROPERTY,
    EVERY_KIND_OF_PASS,
    ChosenPasses,
)
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases
from libspt_re.tree_parts import FALLOUT3, FORMATS, HIGHLIGHTS, Game
from libspt_re.tree_shaders import (
    CLAMPED_PACKAGES,
    FALLOUT3_PASSES,
    HIGH_RANGE_PACKAGES,
    STILL,
    Bindings,
    Builds,
    GameShaders,
)

Rows = list[list[Value]]

TREE_ATTACHED, TREE_STAMPED = 0x006DD2B5, 0x006DD342
STAMP_TREE, CELL_MASK, LOAD_CANOPY = 0x0074A170, 0x005D2530, 0x006CAB20
CELL_AT = 0x00707C50
LAND_HEIGHT_HELPERS = {0x00723EB0: 0, 0x00723F10: 0, 0x00723C60: 3}
GENERATOR, NEXT_RANDOM = 0x00583A40, 0x009DA450
TREE_RECORD_VTABLE = 0x00F76FF0
STAMPS_ON = 0x01105058
RENDERER = FALLOUT3.renderer

DRAW_MASK_MAP, QUADS_DRAWN, NOTHING_TO_DRAW = 0x00608780, 0x00608F0A, 0x00608ED5
WORLD_CAMERA, CANOPY_PASS_ON = 0x01223D1C, 0x011048EC
MASK_ORIGIN, MASK_SIZE = 0x0131FC90, 0x0131FC9C
CELL_MASK_STATE = 0x007444D0
RENDER_TARGET_SIZE, CANOPY_TARGET = 0x00B79810, 0x16

SWAY, SWAY_KNOWN, SWAY_TABLES = 0x006C5A51, 0x006C5AF2, 0x00CACC80
GAME_SECONDS, SWAY_X, SWAY_Y = 0x0131A14C, 0x0131FCA0, 0x0131FCA4

TAKE_TRANSFORM, TRANSFORM_TAKEN, SHADOW_MATRIX = 0x00B87636, 0x00B87738, 0x0131E808

INDOORS, CANOPY_TEXTURE, SHADOW_FLAGS = 0x0131A3B6, 0x0131A55C, 0x0131A38C
CARD_TIER, CANOPY_SCALE = 0x0131A3A4, 0x0131FCAC
MASK_MAP_READY, ACTOR_SHADOWS_ON = 0x20, 0x10
SCENE_MODE = 0x120
NO_CANOPY_FLAG = 0x2000
LEAF_PROPERTY_VTABLE, ADD_LEAF_PASSES = 0x01016D84, 0x00BB21A0
BRANCH_SHADOW_PASS = 0x234

BLENDING_FROM, BLENDING_SET, SET_RENDER_STATE = 0x00C3FC53, 0x00C3FCEC, 0x00D65C10
OBJECT_VTABLE, ACTOR_VTABLE = 0x00F762E8, 0x00F88514
CHOOSE_CASTER, CASTER_CHOSEN = 0x006DD342, 0x006DD374
NOTE_ACTOR, MAKE_CASTER = 0x007FEC70, 0x00607510

NEW_BRANCH_PROPERTY, BRANCH_PROPERTY_SIZE = 0x00BB1820, 0x108
PROPERTY_FLAGS = 0x20

CELL, TEXEL = 4096, 64
MASK_TEXELS = CELL // TEXEL


def _bits(value: float) -> int:
    bits: int = struct.unpack("<I", struct.pack("<f", value))[0]
    return bits


EVERY_PACKAGE = (*CLAMPED_PACKAGES, *HIGH_RANGE_PACKAGES)
SMALL_BIAS_PACKAGES = (2, 3, 4, 9, 10, 11, 12, 13)


def _run_to(emu: Emu, start: int, stop_name: str, *arguments: int, ecx: int = 0) -> str:
    try:
        emu.call(start, *arguments, ecx=ecx)
    except StoppedAtError as stopped:
        return stopped.name
    raise ValueError(f"the code went past {stop_name}")


def tree_rows(exe: GameExe) -> Rows:
    """The radius a tree is stamped with when its reference is attached to a cell, or that it isn't stamped."""
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    stamped: list[int] = []
    emu.replace_function(STAMP_TREE, lambda e: (stamped.append(e.stack_arg(3)) or 0, 4))
    emu.stop_at(TREE_STAMPED, "stamped")
    position, record, frame, reference = zeroed(16), zeroed(0x200), zeroed(0x100), game.instance({})
    emu.w32(emu.r32(reference) + 0x1F4, game.method(position, 0))
    emu.w32(record, TREE_RECORD_VTABLE)
    rows: Rows = []
    just_above = 200.00001525878906
    sizes = ((768.0, 768.0), (200.0, 768.0), (768.0, 200.0), (just_above, just_above), (175.0, 175.0))
    radii = (0, 1, 64, 128, 512, 800, 1024, 2000)
    cases = [
        *((*size, 128, 1.0) for size in sizes),
        *((768.0, 768.0, radius, scale) for radius in radii for scale in (1.0, 0.53, 1.28, 2.5)),
    ]
    for width, height, radius, scale in cases:
        emu.wf32(record + 0x8C, width)
        emu.wf32(record + 0x90, height)
        emu.w32(record + 0x80, radius)
        emu.wf32(reference + 0x38, scale)
        stamped.clear()
        for register, value in (
            (UC_X86_REG_EAX, record),
            (UC_X86_REG_EBX, reference),
            (UC_X86_REG_EBP, frame + 0x40),
        ):
            emu.uc.reg_write(register, value)
        _run_to(emu, TREE_ATTACHED, "stamped")
        rows.append([width, height, radius, scale, len(stamped), stamped[0] if stamped else "none"])
    return rows


TREE_COLUMNS = ["billboard_width", "billboard_height", "canopy_radius", "scale", "stamped", "radius"]


class Neighbourhood:
    """A cell with the eight around it, each with its own mask; the one to the north-east isn't loaded."""

    MISSING = (1, 1)

    def __init__(self, exe: GameExe) -> None:
        self.game = game = Game.fallout3(exe)
        self.emu = emu = game.emu
        zeroed = game.zeroed
        self.random = 0
        self.world, self.canopy_name = zeroed(0x200), zeroed(0x40)
        emu.write(self.canopy_name, b"a canopy\0")
        emu.w32(self.world + 0xD8, self.canopy_name)
        emu.w32(RENDERER, zeroed(0x100))
        self.cells: dict[tuple[int, int], int] = {}
        self.pixels: dict[tuple[int, int], int] = {}
        self._masks: dict[int, tuple[int, int]] = {}
        for place in itertools.product((-1, 0, 1), repeat=2):
            if place != self.MISSING:
                self._add_cell(place)
        emu.replace_function(CELL_MASK, self._on_mask)
        emu.replace_function(LOAD_CANOPY, lambda _e: (0, 0))
        emu.replace_function(CELL_AT, self._on_cell_at)
        emu.replace_function(GENERATOR, lambda _e: (0, 0))
        emu.replace_function(NEXT_RANDOM, lambda _e: (self.random, 1))
        for address, arguments in LAND_HEIGHT_HELPERS.items():
            emu.replace_function(address, lambda _e, pops=arguments: (0, pops))

    def _add_cell(self, place: tuple[int, int]) -> None:
        emu, zeroed = self.emu, self.game.zeroed
        cell, where, land, loaded_land = zeroed(0x200), zeroed(8), zeroed(0x100), zeroed(0x200)
        emu.write(where, struct.pack("<2i", *place))
        emu.w32(cell + 0x44, where)
        emu.w32(cell + 0x48, land)
        emu.w32(cell + 0xC0, self.world)
        emu.w32(land + 0x28, loaded_land)
        emu.w32(loaded_land, 1)
        emu.write(loaded_land + 0x98, struct.pack("<2i", *place))
        pixels, lock = zeroed(MASK_TEXELS**2), zeroed(16)
        emu.write(lock, struct.pack("<2I", MASK_TEXELS, pixels))
        texture = self.game.instance({0x98: self.game.method(MASK_TEXELS, 0)})
        self.cells[place], self.pixels[place], self._masks[cell] = cell, pixels, (texture, lock)

    def _on_mask(self, emu: Emu) -> tuple[int, int]:
        extra = emu.uc.reg_read(UC_X86_REG_ECX)
        owner = max(cell for cell in self._masks if cell <= extra)
        for index, value in enumerate(self._masks[owner]):
            emu.w32(emu.stack_arg(index), value)
        return 1, 2

    def _on_cell_at(self, emu: Emu) -> tuple[int, int]:
        x, y = struct.unpack("<2i", struct.pack("<2I", emu.stack_arg(0), emu.stack_arg(1)))
        return self.cells.get((x, y), 0), 4

    def stamp(self, x: float, y: float, radius: int, draw: int) -> None:
        self.random = draw
        self.emu.call(STAMP_TREE, _bits(x), _bits(y), 0, radius, ecx=self.cells[0, 0])

    def clear(self) -> None:
        for pixels in self.pixels.values():
            self.emu.write(pixels, bytes(MASK_TEXELS**2))

    def texels(self) -> list[tuple[int, int, int]]:
        """(x, y, value) of each texel that isn't 0, counted from the south-west corner of the middle cell."""
        found = []
        for (cell_x, cell_y), pixels in self.pixels.items():
            for index, value in enumerate(self.emu.read(pixels, MASK_TEXELS**2)):
                if value:
                    row, column = divmod(index, MASK_TEXELS)
                    found.append((cell_x * MASK_TEXELS + column, cell_y * MASK_TEXELS + row, value))
        return sorted(found, key=lambda texel: (texel[1], texel[0]))


LOWEST, MIDDLE, HIGHEST = 0, 1 << 31, (1 << 32) - 1
STAMPS: tuple[tuple[tuple[float, float, int], ...], ...] = (
    ((2000.0, 1000.0, 64),),
    ((2000.0, 1000.0, 128),),
    ((2016.0, 1008.0, 191),),
    ((1984.0, 960.0, 192),),
    ((2000.0, 1000.0, 0),),
    ((2000.0, 1000.0, 1024),),
    ((2000.0, 1000.0, 1025),),
    ((2000.0, 1000.0, 63),),
    ((10.0, 30.0, 192),),
    ((180.0, 1000.0, 192),),
    ((192.0, 1000.0, 192),),
    ((2000.0, 180.0, 192),),
    ((2000.0, 192.0, 192),),
    ((2000.0, 4090.0, 192),),
    ((4090.0, 2500.0, 192),),
    ((4090.0, 4000.0, 192),),
    ((2000.0, 1000.0, 192), (2150.0, 1100.0, 192)),
)


def mask_rows(exe: GameExe) -> Rows:
    neighbourhood = Neighbourhood(exe)
    rows: Rows = []
    for number, stamps in enumerate(STAMPS):
        for draw in (LOWEST, MIDDLE, HIGHEST) if number < 2 else (MIDDLE,):
            neighbourhood.clear()
            for stamp in stamps:
                neighbourhood.stamp(*stamp, draw)
            second = stamps[1] if len(stamps) > 1 else ("none",) * 3
            texels = neighbourhood.texels() or [("none",) * 3]
            rows += [[*stamps[0], *second, draw, *texel] for texel in texels]
    return rows


MASK_COLUMNS = ["x", "y", "radius", "second_x", "second_y", "second_radius", "random", "texel_x", "texel_y", "value"]


def cell_rows(exe: GameExe) -> Rows:
    """Whether a tree is stamped at all."""
    neighbourhood = Neighbourhood(exe)
    emu, cell = neighbourhood.emu, neighbourhood.cells[0, 0]
    rows: Rows = []
    for indoors, name in itertools.product((0, 1), ("missing", "empty", "given")):
        emu.w32(cell + 0x24, indoors)
        emu.write(neighbourhood.canopy_name, b"" if name == "missing" else b"\0" if name == "empty" else b"a canopy\0")
        emu.w32(neighbourhood.world + 0xD8, 0 if name == "missing" else neighbourhood.canopy_name)
        neighbourhood.clear()
        neighbourhood.stamp(2000.0, 1000.0, 192, MIDDLE)
        rows.append([indoors, name, bool(neighbourhood.texels())])
    return rows


CELL_COLUMNS = ["indoors", "canopy_texture_name", "stamped"]


class MaskMap:
    """The drawing of the loaded cells' masks into one map, up to its list of quads."""

    HAS_MASK, WITHOUT_MASK = 1, 0

    def __init__(self, exe: GameExe) -> None:
        self.game = game = Game.fallout3(exe)
        emu, zeroed = game.emu, game.zeroed
        self.quads: list[tuple[float, float]] = []
        self.masks: dict[int, int] = {}
        texture = game.instance({})
        nodes = game.instance({0xDC: game.method(0, 2)})
        self.corners: list[tuple[float, ...]] = []

        def on_state(e: Emu) -> tuple[int, int]:
            state = self.masks[e.uc.reg_read(UC_X86_REG_ECX)]
            e.w32(e.stack_arg(0), texture if state else 0)
            e.w32(e.stack_arg(1), 0)
            return state, 2

        def on_mesh(e: Emu) -> tuple[int, int]:
            places = struct.unpack("<12f", e.read(e.stack_arg(1), 48))
            coordinates = struct.unpack("<8f", e.read(e.stack_arg(4), 32))
            self.corners = [(*places[3 * i : 3 * i + 2], *coordinates[2 * i : 2 * i + 2]) for i in range(4)]
            return zeroed(0x100), 11

        def on_quad(e: Emu) -> tuple[int, int]:
            self.quads.append((e.rf32(e.stack_arg(0) + 0x58), e.rf32(e.stack_arg(0) + 0x5C)))
            return 0, 0

        for address, handler in (
            (0x00C92DD0, lambda _e: (0, 1)),
            (0x00C8E040, lambda _e: (nodes, 1)),
            (0x00CA7400, on_mesh),
            (0x00B7C500, lambda _e: (game.instance({0xD0: game.method(0, 1), 0x8C: game.method(7, 0)}), 0)),
            (0x00C94680, lambda _e: (game.instance({}), 1)),
            (CELL_MASK_STATE, on_state),
            (0x00B66690, on_quad),
        ):
            emu.replace_function(address, handler)
        emu.w32(WORLD_CAMERA, zeroed(16))
        emu.stop_at(QUADS_DRAWN, "drawn")
        emu.stop_at(NOTHING_TO_DRAW, "nothing")

    def draw(self, cells: int, corner_of_middle: tuple[float, float], with_masks: Sequence[int]) -> str:
        game, emu = self.game, self.game.emu
        grid, pointers = game.zeroed(0x100), game.zeroed(4 * cells * cells)
        emu.w32(grid + 0xC, cells)
        emu.w32(grid + 0x10, pointers)
        emu.write(grid + 0x14, struct.pack("<2f", *corner_of_middle))
        self.masks.clear()
        self.quads.clear()
        for index in range(cells * cells):
            entry, cell = game.zeroed(16), game.zeroed(0x200)
            emu.w32(pointers + 4 * index, entry)
            emu.w32(entry, cell)
            for named_by in (entry, cell):
                self.masks[named_by] = self.HAS_MASK if index in with_masks else self.WITHOUT_MASK
        return _run_to(emu, DRAW_MASK_MAP, "the quads", ecx=grid)


def map_rows(exe: GameExe) -> Rows:
    mask_map = MaskMap(exe)
    emu = mask_map.game.emu
    outs = [mask_map.game.zeroed(16) for _ in range(6)]
    emu.replace_function(0x00B7A620, lambda _e: (0, 0))
    emu.call(RENDER_TARGET_SIZE, mask_map.game.instance({}), CANOPY_TARGET, *outs)
    width, height = emu.r32(outs[0]), emu.r32(outs[1])
    rows: Rows = []
    for cells, corner in ((5, (0.0, 0.0)), (5, (-61440.0, 20480.0)), (3, (4096.0, 8192.0)), (7, (4096.0, 8192.0))):
        for with_masks in ((), (0,), (1, cells, cells * cells - 1)):
            outcome = mask_map.draw(cells, corner, with_masks)
            size = emu.rf32(MASK_SIZE)
            origin = struct.unpack("<2f", emu.read(MASK_ORIGIN, 8))
            place = [" ".join(f"{index // cells},{index % cells}" for index in with_masks) or "none"]
            quads = [" ".join(f"{x:g},{y:g}" for x, y in mask_map.quads) or "none"]
            rows.append([cells, *corner, *place, outcome == "drawn", *origin, size, *quads, width, height])
    expected_corners = {(0.0, 0.0, 0.0, 0.0), (1.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0, 1.0), (0.0, 1.0, 0.0, 1.0)}
    if set(mask_map.corners) != expected_corners:
        raise ValueError(f"a cell's quad is {mask_map.corners}")
    return rows


MAP_COLUMNS = [
    *("cells", "middle_x", "middle_y", "cells_with_trees", "used", "origin_x", "origin_y", "size"),
    *("quads", "texture_width", "texture_height"),
]


def sway_rows(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu = game.emu
    emu.call(SWAY_TABLES)
    emu.stop_at(SWAY_KNOWN, "sway")
    generator = random.Random(41)
    hours = [0.0, 1 / 60, 1 / 30, 1 / 15, 12.0, 23.999, *(generator.uniform(0, 24) for _ in range(60))]
    rows: Rows = []
    for hour in hours:
        seconds = struct.unpack("<f", struct.pack("<f", hour * 3600))[0]
        emu.wf32(GAME_SECONDS, seconds)
        emu.uc.reg_write(UC_X86_REG_EDI, game.zeroed(0x200))
        _run_to(emu, SWAY, "sway")
        rows.append([seconds, emu.rf32(SWAY_X), emu.rf32(SWAY_Y)])
    return rows


SWAY_COLUMNS = ["game_seconds", "sway_x", "sway_y"]


def _fallout3_builds(exe: GameExe, packages: Iterable[int] = EVERY_PACKAGE) -> Builds:
    game = GameShaders("Fallout 3", "spt-fo3", exe, FALLOUT3_PASSES, True)
    builds: Builds = {}
    for number in packages:
        for name, versions in game.builds(range(number, number + 1)).items():
            known = builds.setdefault(name, [])
            known += [version for version in versions if version not in known]
    return builds


def _agreed(results: Sequence[Sequence[float]]) -> list[float]:
    if any(abs(a - b) > 1e-6 * max(1.0, abs(a)) for other in results for a, b in zip(results[0], other, strict=True)):
        raise ValueError(f"the shaders disagree: {results}")
    return list(results[0])


SHADOW_COORDINATES = {
    f"STB{drawn.vertex}.vso": "oT7" if drawn.kind.startswith("lit") else "oT6"
    for drawn in FALLOUT3_PASSES
    if drawn.shadow
}


def _shadow_matrix(
    emu: Emu, transform: int, turn: Sequence[float], place: Sequence[float], scale: float
) -> list[list[float]]:
    emu.write(transform, struct.pack("<13f", *turn, *place, scale))
    _run_to(emu, TAKE_TRANSFORM, "the transform", ecx=transform)
    values = struct.unpack("<16f", emu.read(SHADOW_MATRIX, 64))
    return [list(values[row : row + 4]) for row in range(0, 16, 4)]


def coordinate_rows(exe: GameExe) -> Rows:
    """Where a branch's vertex reads the two canopy textures, from the object's own transform."""
    game = Game.fallout3(exe)
    emu = game.emu
    emu.stop_at(TRANSFORM_TAKEN, "taken")
    transform = game.zeroed(0x40)
    builds, generator = _fallout3_builds(exe), random.Random(42)
    rows: Rows = []
    for number in range(40):
        uniform = generator.uniform
        vertex = [round(uniform(-600, 600), 2) for _ in range(3)]
        quarter = generator.randrange(4)
        cosine, sine = ((1.0, 0.0), (0.0, 1.0), (-1.0, 0.0), (0.0, -1.0))[quarter]
        place = [round(uniform(-60000, 60000), 1) for _ in range(3)]
        scale = 1.0 if number < 20 else round(uniform(0.5, 2), 2)
        corner = [4096.0 * generator.randrange(-15, 15) for _ in range(2)]
        size, canopy_scale = 4096.0 * generator.choice((3, 5, 7)), generator.choice((512.0, 256.0, 1000.0))
        sway = [round(uniform(-15, 15), 3) for _ in range(2)]
        turn = (cosine, -sine, 0.0, sine, cosine, 0.0, 0.0, 0.0, 1.0)
        matrix = _shadow_matrix(emu, transform, turn, place, scale)
        constants = {
            **{name: STILL for name in ("ModelViewProj", "WindMatrices")},
            **{name: [[0.0, 0.0, 1.0, 1.0]] * 4 for name in ("LightDirection", "LightPosition", "LightData")},
            **{name: [[1.0, 1.0, 1.0, 1.0]] * 4 for name in ("EyePosition", "FogParam", "FogColor")},
            "ShadowProj": matrix,
            "ShadowProjData": [[*corner, 0.0, size]],
            "ShadowProjTransform": [[*sway, 0.0, canopy_scale]],
        }
        inputs = {
            "v0": [*vertex, 1.0],
            "v1": [1.0, 0.0, 0.0, 0.0],
            "v2": [0.0, 1.0, 0.0, 0.0],
            "v3": [0.0, 0.0, 1.0, 0.0],
            "v4": [0.0, 0.0, 0.0, 1.0],
            "v5": [0.0, 0.0, 1.0, 0.0],
        }
        read = _agreed(
            [
                Bindings(constants).run(shader, inputs)[register]
                for name, register in SHADOW_COORDINATES.items()
                for shader in builds[name]
            ]
        )
        rows.append([*vertex, cosine, sine, *place, scale, *corner, size, *sway, canopy_scale, *read])
    return rows


COORDINATE_COLUMNS = [
    *("vertex_x", "vertex_y", "vertex_z", "cosine", "sine", "tree_x", "tree_y", "tree_z", "scale"),
    *("origin_x", "origin_y", "size", "sway_x", "sway_y", "canopy_scale"),
    *("canopy_u", "canopy_v", "mask_u", "mask_v"),
]


def grass_rows(exe: GameExe) -> Rows:
    """The canopy shadow on a blade of grass at a place in the world."""
    builds, generator = _fallout3_builds(exe), random.Random(44)
    rows: Rows = []
    for _ in range(40):
        uniform = generator.uniform
        place = [round(uniform(-10000, 10000), 1) for _ in range(3)]
        corner, size = [4096.0 * generator.randrange(-4, 1) for _ in range(2)], 20480.0
        sway, canopy_scale = [round(uniform(-15, 15), 3) for _ in range(2)], 512.0
        strength, mask = round(uniform(0, 1), 3), round(uniform(0, 1), 3)
        canopy, sun, ambient, texture = ([round(uniform(0, 1), 3) for _ in range(3)] for _ in range(4))
        constants = {
            **{name: [[0.0] * 4] * 4 for name in ("ModelViewProj", "DiffuseDir", "ScaleMask", "WindData")},
            **{name: [[1.0] * 4] for name in ("AlphaParam", "AmbientColor", "DiffuseColor", "AddlParams")},
            **{name: [[1.0] * 4] for name in ("FogColor", "FogParam")},
            "InstanceData": [[*place, 0.0], [0.0] * 4],
            "ShadowProjData": [[*corner, strength, size]],
            "ShadowProjTransform": [[*sway, 0.0, canopy_scale]],
        }
        blade = {"v0": [0.0, 0.0, 0.0, 1.0], "v1": [0.0] * 4, "v2": [0.0] * 4, "v3": [0.0] * 4}
        textures = {
            "DiffuseMap": lambda _at, texture=texture: [*texture, 1.0],
            "ShadowMap": lambda _at, canopy=canopy: [*canopy, 1.0],
            "ShadowMaskMap": lambda _at, mask=mask: [mask] * 4,
        }
        results = []
        for vertex_shader, pixel_shader in itertools.product(builds["GRASS2008.vso"], builds["GRASS2002.pso"]):
            vertex = Bindings(constants).run(vertex_shader, blade)
            interpolated = {
                "t0": [0.0] * 4,
                "t2": vertex["oT2"],
                "t3": vertex["oT3"],
                "t4": [*ambient, 1.0],
                "t5": [*sun, 1.0],
                "v0": [0.0, 0.0, 0.0, 0.0],
            }
            pixel = Bindings({"AlphaTestRef": [[0.0] * 4]}, textures).run(pixel_shader, interpolated)
            results.append([*vertex["oT2"][:2], *vertex["oT3"][:2], *pixel["oC0"][:3]])
        rows.append(
            [
                *(*place[:2], *corner, size, *sway, canopy_scale, strength, mask),
                *(*canopy, *sun, *ambient, *texture, *_agreed(results)),
            ]
        )
    return rows


GRASS_COLUMNS = [
    *("x", "y", "origin_x", "origin_y", "size", "sway_x", "sway_y", "canopy_scale", "strength", "mask"),
    *(f"{of}_{channel}" for of in ("canopy", "sun", "ambient", "texture") for channel in "rgb"),
    *("canopy_u", "canopy_v", "mask_u", "mask_v", "red", "green", "blue"),
]


@dataclass(frozen=True)
class Conditions:
    """What the choice of a branch's passes looks at for shadows."""

    indoors: int = 0
    canopy_loaded: int = 1
    mask_map_used: int = 1
    tier: int = 3
    canopy_scale: float = 512.0
    scene_mode: int = 0
    no_canopy_flag: int = 0
    actor_shadows_on: int = 1
    points: int = 0
    actor_lights: int = 1


CONDITIONS = Conditions()
CHOICES: tuple[Conditions, ...] = (
    *(replace(CONDITIONS, points=points, actor_lights=lights) for points in range(4) for lights in range(3)),
    replace(CONDITIONS, indoors=1),
    replace(CONDITIONS, canopy_loaded=0),
    replace(CONDITIONS, mask_map_used=0),
    *(replace(CONDITIONS, tier=tier) for tier in (0, 1, 2, 4)),
    *(replace(CONDITIONS, canopy_scale=scale) for scale in (0.0, 0.99, 1.0, -0.5, -1.0)),
    *(replace(CONDITIONS, scene_mode=mode) for mode in range(1, 5)),
    replace(CONDITIONS, no_canopy_flag=1),
    replace(CONDITIONS, actor_shadows_on=0),
    replace(CONDITIONS, indoors=1, points=2),
)


class ShadowPasses(ChosenPasses):
    """Which of a tree part's passes have to do with shadows."""

    def __init__(self, exe: GameExe) -> None:
        super().__init__(exe)
        emu = self.emu
        self.canopy = emu.alloc(16)
        self.actor_light = self._light(is_point=True)
        emu.write(self.actor_light + 0xEC, b"\x01")

    def _put_lights(self, points: int, actor_lights: int) -> None:
        emu, following = self.emu, 0
        for light in (*[self.lamp] * points, *[self.actor_light] * actor_lights):
            node = emu.alloc(16)
            emu.write(node, struct.pack("<4I", following, 0, light, 0))
            following = node
        emu.w32(self.shader_property + 0x60, following)

    def choose(self, conditions: Conditions, *, is_leaf: bool) -> tuple[list[int], int]:
        """The numbers of the added passes, and the number the last actor's shadow pass got."""
        emu = self.emu
        emu.write(INDOORS, bytes([conditions.indoors]))
        emu.w32(CANOPY_TEXTURE, self.canopy if conditions.canopy_loaded else 0)
        flags = MASK_MAP_READY * conditions.mask_map_used | ACTOR_SHADOWS_ON * conditions.actor_shadows_on
        emu.w32(SHADOW_FLAGS, flags)
        emu.w32(CARD_TIER, conditions.tier)
        emu.wf32(CANOPY_SCALE, conditions.canopy_scale)
        emu.write(self.scene + SCENE_MODE, bytes([conditions.scene_mode]))
        emu.w32(self.shader_property + PROPERTY_FLAGS, NO_CANOPY_FLAG * conditions.no_canopy_flag)
        self._put_lights(conditions.points, conditions.actor_lights)
        emu.w32(self.shader_property + 0x38, 0)
        emu.write(self.added_pass + 4, bytes(4))
        self.added = []
        count = emu.alloc(16)
        if is_leaf:
            emu.call(
                ADD_LEAF_PASSES, self.branch, EVERY_KIND_OF_PASS, count, 0, self.accumulator, ecx=self.shader_property
            )
        else:
            self._add_branch_passes(count)
        return self.added, emu.r32(self.added_pass + 4) & 0xFFFF

    def _add_branch_passes(self, count: int) -> None:
        self.emu.call(
            0x00BFFD90, self.branch, EVERY_KIND_OF_PASS, count, 0, self.accumulator, 1, ecx=self.shader_property
        )


def pass_rows(exe: GameExe) -> Rows:
    rows: Rows = []
    for part in ("branch", "leaf"):
        passes = ShadowPasses(exe)
        for conditions in CHOICES:
            is_leaf = part == "leaf"
            chosen, last = passes.choose(conditions, is_leaf=is_leaf)
            without, _ = passes.choose(replace(conditions, canopy_loaded=0), is_leaf=is_leaf)
            shadows = chosen.count(0)
            if shadows and last != BRANCH_SHADOW_PASS:
                raise ValueError(f"an actor's shadow is drawn on a branch with pass {last}")
            lit = [number for number in chosen if number]
            canopy = lit != [number for number in without if number]
            rows.append([part, *astuple(conditions), len(lit), canopy, shadows])
    return rows


PASS_COLUMNS = ["part", *Conditions.__dataclass_fields__, "lit_passes", "canopy_shadow", "actor_shadow_passes"]


def _blending(exe: GameExe) -> dict[int, int]:
    """The Direct3D render states the game keeps with the pass, by their Direct3D numbers."""
    game = Game.fallout3(exe)
    emu, states = game.emu, {}

    def on_state(e: Emu) -> tuple[int, int]:
        states[e.stack_arg(0)] = e.stack_arg(1)
        return 0, 3

    emu.replace_function(SET_RENDER_STATE, on_state)
    emu.stop_at(BLENDING_SET, "set")
    drawn = game.zeroed(0x100)
    emu.w32(drawn + 0x30, game.zeroed(0x40))
    emu.uc.reg_write(UC_X86_REG_ESI, drawn)
    _run_to(emu, BLENDING_FROM, "the blending")
    return states


STATE_NAMES = {
    27: "blending",
    19: "source_factor",
    20: "destination_factor",
    15: "alpha_test",
    7: "depth_test",
    23: "depth_comparison",
    14: "depth_written",
}
D3D_NAMES = {
    "source_factor": {9: "destination colour"},
    "destination_factor": {1: "zero"},
    "depth_comparison": {4: "less or equal"},
}


def state_rows(exe: GameExe) -> Rows:
    states = _blending(exe)
    if set(states) != set(STATE_NAMES):
        raise ValueError(f"the pass sets the states {states}")
    return [[name, D3D_NAMES.get(name, {}).get(states[number], states[number])] for number, name in STATE_NAMES.items()]


STATE_COLUMNS = ["state", "value"]


def actor_pixel_rows(exe: GameExe) -> Rows:
    """An actor's shadow on a branch: what the picture is multiplied by."""
    large_bias = [number for number in EVERY_PACKAGE if number not in SMALL_BIAS_PACKAGES]
    both_builds = [_fallout3_builds(exe, packages) for packages in (SMALL_BIAS_PACKAGES, large_bias)]
    generator = random.Random(43)
    rows: Rows = []
    for number in range(160):
        uniform = generator.uniform
        position = [round(uniform(-100, 100), 2) for _ in range(3)]
        light = [round(uniform(-100, 100), 2) for _ in range(3)]
        radius = round(uniform(150, 900), 1)
        depth, w = round(uniform(0.1, 0.9), 4), round(uniform(0.5, 3), 3)
        coordinates = [round(uniform(-0.9, 0.9), 3) for _ in range(2)]
        facing = 0.0 if number % 4 else round(uniform(-1, 1), 3)
        alpha = 1.0 if number % 3 else round(uniform(0, 1), 3)
        strength = generator.choice((1.0, 0.0, round(uniform(0, 1), 3)))
        colour = [round(uniform(0, 1), 3) for _ in range(3)]
        stored = [round(depth + generator.choice((-0.05, 0.05, -0.0001, -0.0006, -0.002)), 5) for _ in range(2)]
        straight = [0.5 + 0.5 * coordinates[0], 0.5 - 0.5 * coordinates[1]]
        reads: dict[bool, list[float]] = {}

        def shadow_map(
            at: list[float],
            straight: list[float] = straight,
            reads: dict[bool, list[float]] = reads,
            stored: list[float] = stored,
        ) -> list[float]:
            is_beside = math.dist(at[:2], straight) > 1e-6
            reads[is_beside] = list(at[:2])
            return [stored[is_beside], 0.0, 0.0, 0.0]

        across = (1 - facing * facing) ** 0.5
        projection = [
            [0.0, 0.0, 0.0, coordinates[0] * w],
            [0.0, 0.0, 0.0, coordinates[1] * w],
            [0.0, 0.0, 1e-9, depth],
            [0.0, 0.0, 0.0, w],
        ]
        bindings = Bindings(
            {
                "ModelViewProj": STILL,
                "WindMatrices": STILL,
                "ObjToCubeSpace": projection,
                "LightData": [[*light, radius]],
                "PSLightColor": [[*colour, strength]],
            },
            {"BaseMap": lambda _at, alpha=alpha: [0.0, 0.0, 0.0, alpha], "ShadowMap": shadow_map},
        )
        inputs = {
            "v0": [*position, 1.0],
            "v1": [0.0, 0.0, 0.0, 1.0],
            "v2": [across, 0.0, facing, 0.0],
            "v3": [0.0, 0.0, 0.0, 0.0],
        }
        colours = []
        for builds in both_builds:
            results = []
            for vertex_shader, pixel_shader in itertools.product(builds["STB2019.vso"], builds["SLS2152s3.pso"]):
                reads.clear()
                vertex = bindings.run(vertex_shader, inputs)
                pixel = bindings.run(pixel_shader, {f"t{i}": vertex[f"oT{i}"] for i in (0, 1, 2, 3, 6)})
                results.append(pixel["oC0"][:3])
            colours += _agreed(results)
        rows.append(
            [
                *(*position, *light, radius, *coordinates, depth, w, facing, alpha, strength, *colour, *stored),
                *(*reads[False], *reads[True], *colours),
            ]
        )
    return rows


ACTOR_PIXEL_COLUMNS = [
    *("x", "y", "z", "light_x", "light_y", "light_z", "radius", "projected_x", "projected_y", "depth", "w"),
    *("facing_away", "texture_alpha", "strength", "light_r", "light_g", "light_b", "first_stored", "second_stored"),
    *("first_u", "first_v", "second_u", "second_v"),
    *(f"{channel}_{bias}_bias" for bias in ("small", "large") for channel in ("red", "green", "blue")),
]


def caster_rows(exe: GameExe) -> Rows:
    """Whether a reference gets a projected shadow of its own when it is attached to a cell."""
    rows: Rows = []
    for name, vtable in (("tree or other object", OBJECT_VTABLE), ("actor", ACTOR_VTABLE)):
        game = Game.fallout3(exe)
        emu, reference = game.emu, game.zeroed(0x200)
        emu.w32(reference, vtable)
        emu.replace_function(NOTE_ACTOR, lambda _e: (0, 0))
        emu.replace_function(0x0059A3E0, lambda _e: (0, 0))
        emu.stop_at(MAKE_CASTER, "casts")
        emu.stop_at(CASTER_CHOSEN, "casts nothing")
        emu.uc.reg_write(UC_X86_REG_EBX, reference)
        rows.append([name, _run_to(emu, CHOOSE_CASTER, "the choice") == "casts"])
    return rows


CASTER_COLUMNS = ["reference", "casts_projected_shadow"]


def flag_rows(exe: GameExe) -> Rows:
    """Which of a branch property's flags turn highlights on, and which a new property has."""
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    made = zeroed(BRANCH_PROPERTY_SIZE)
    emu.call(NEW_BRANCH_PROPERTY, 0, ecx=made)
    if emu.r32(made + 0x1C) != BRANCH_PROPERTY:
        raise ValueError("this isn't a branch's property")
    flags_when_new = emu.r32(made + PROPERTY_FLAGS)
    rows: Rows = []
    for name in ("DXT1", "DXT5"):
        data = game.instance({})
        pixel_format = data + 0x14
        emu.call(FALLOUT3.pixel_format, FORMATS[name], pixel_format)
        normal_map = zeroed(0x100)
        emu.w32(normal_map + 0x24, data)
        for bit in range(32):
            shader_property = zeroed(0x200)
            emu.w32(shader_property + FALLOUT3.property_normal_maps, game.pointer_to(normal_map))
            emu.w32(shader_property + PROPERTY_FLAGS, 1 << bit)
            emu.call(FALLOUT3.find_highlights, ecx=shader_property)
            has_highlights = emu.r32(shader_property + PROPERTY_FLAGS) & HIGHLIGHTS
            rows.append([name, bit, has_highlights, flags_when_new >> bit & 1])
    return rows


FLAG_COLUMNS = ["normal_map_format", "flag_bit", "highlights", "set_on_a_new_branch"]


def main() -> None:
    exe = locate_fallout3()
    for name, columns, make in (
        ("canopy-trees", TREE_COLUMNS, tree_rows),
        ("canopy-mask", MASK_COLUMNS, mask_rows),
        ("canopy-cells", CELL_COLUMNS, cell_rows),
        ("canopy-map", MAP_COLUMNS, map_rows),
        ("canopy-sway", SWAY_COLUMNS, sway_rows),
        ("canopy-coordinates", COORDINATE_COLUMNS, coordinate_rows),
        ("canopy-grass", GRASS_COLUMNS, grass_rows),
        ("shadow-passes", PASS_COLUMNS, pass_rows),
        ("actor-shadow-states", STATE_COLUMNS, state_rows),
        ("actor-shadow-pixels", ACTOR_PIXEL_COLUMNS, actor_pixel_rows),
        ("shadow-casters", CASTER_COLUMNS, caster_rows),
        ("highlight-flags", FLAG_COLUMNS, flag_rows),
    ):
        rows = make(exe)
        generator = f"re/libspt_re/fo3_tree_shadows.py ({make.__name__})"
        written = write_cases(f"spt-fo3-{name}", generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
