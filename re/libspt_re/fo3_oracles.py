# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Oracle cases from Fallout 3's own SpeedTree code, which computes in single precision (SSE).

LOD counts come from the file (9007, 9011, 13009): the tree's inner objects aren't laid out as
Oblivion's.

The executable is read from the person's own installation (LEGAL.md); Fallout 3 has no copy
protection to work around. Addresses were matched to Oblivion's (re/notes/spt-reader.md).
"""

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
from collections.abc import Callable
from pathlib import Path

from libspt_re.emu import TEB, Emu
from libspt_re.exe import ExeNotFoundError, GameExe
from libspt_re.oracle import write_cases
from libspt_re.spt_models import Tree, read_spt
from libspt_re.spt_oracles import (
    BILLBOARD,
    BILLBOARD_SIZE,
    BRANCH_MESH,
    BRANCH_WIND_ON,
    BRANCH_WIND_SETTINGS,
    CARD_CORNERS,
    CARD_TEXCOORDS,
    CHOSEN_LIGHTS,
    CHOSEN_MATRIX_COUNT,
    CHOSEN_MATRIX_START,
    CHOSEN_WIND_MATRICES,
    EDGE_STEPS,
    FROND_VARIANTS,
    GEOMETRY_BILLBOARD,
    LEAF_CHOICE_FILES,
    LEAF_CHOICE_LEVELS,
    LEAF_MESH,
    LEAF_WIND_ON,
    LEAF_WIND_SETTINGS,
    MODULUS,
    RANDOM_COUNT,
    RANDOM_SEEDS,
    SEED_CASES,
    WIND_MATRIX_COUNT,
    WIND_MATRIX_START,
    WIND_METHOD,
    WIND_STRENGTH_CALLS,
    billboard_alpha,
    patch_fronds,
)

ENV_VAR = "LIBSPT_FO3_EXE"
DEFAULT_PATH = Path.home() / ".local/share/Steam/steamapps/common/Fallout 3/Fallout3.exe"

ALLOCATE = 0x009D9E20  # thiscall on the game's heap (size)
FREE = 0x009D9F40  # thiscall on the game's heap (pointer)
NEW = 0x0057AA10  # C++ operator new (size)
DELETE = 0x0057AA30
REGISTER_AT_EXIT = 0x00D79708
INIT_CURVE_CACHE = 0x00576A80  # static initializer of the global curve cache
INIT_AFTER_TABLE = 0x00576BD0  # static initializer whose object writes the float after the generator's table
SEED_RANDOM = 0x00C7E9B0  # seed the generator; -1 seeds it from the clock
NEXT_RANDOM = 0x00C80B50  # thiscall: next number from the shuffle table
RANDOM_OBJECT = 0x01200A90
RANDOM_STATE = 0x01324F58  # the generator's x, a double, right before its 128-entry table
AFTER_TABLE = 0x01325160  # the float the draw reads as entry 128
INIT_THREAD_DATA = 0x00D93798  # C runtime: fill in a thread's data (data, locale)
THREAD_LOCALE = 0x01329690
GET_THREAD_DATA = 0x00D9396A
GET_THREAD_DATA_FOR_ERRORS = 0x00D93AC1  # where the math functions set errno
THREAD_DATA_SIZE = 0x364
POINTER_KEY = 0x01202954  # what the C runtime hides its handlers with
MATH_ERROR_HANDLER = 0x0132967C  # start-up code stores a hidden null here: no handler
TLS_TEMPLATE = (0x01087178, 0x01087424)  # implicit thread-local storage: the template's bytes
TLS_INDEX = 0x01328F70
TEB_TLS_ARRAY = 0x2C

TREE_CONSTRUCTOR = 0x00C60DE0
TREE_OBJECT_SIZE = 0xA0
LOAD_TREE = 0x00C64CA0  # thiscall (buffer, size)
COMPUTE = 0x00C61F50  # thiscall (transform or 0, seed rule, composite flag)
GET_GEOMETRY = 0x00C63A10  # thiscall (out, parts, branch LOD, frond LOD, leaf LOD)
GEOMETRY_BRANCHES, GEOMETRY_FRONDS, GEOMETRY_LEAVES = 1, 2, 4
GEOMETRY_OUT_SIZE = 0x200
FROND_GEOMETRY = 0x3C  # the frond part of GetGeometry's output
TREE_BOUNDS = 0x40  # pointer in the tree object: min x, y, z, max x, y, z, then a radius
APPLY_GENERAL_WIND = 0x00C70200  # thiscall on the wind settings (the 1011 values: inner tree +0xe4)
INNER_GENERAL_WIND = 0xE4
SET_WIND_STRENGTH = 0x00C66FD0  # thiscall on the tree
WIND_TIME = 0x01324EA0
BILLBOARD_IS_A_LOD = 0x01324E61  # byte: the engine draws a billboard as the last LOD
LOD_LEVEL = 0x14  # float in the object the tree points to first: 1 near, 0 far
WIND_MATRICES = 0x01324EA8  # pointer to the engine's wind matrices, 4 x 4 floats each
LIGHTS = 0x01200858  # the engine's 8 lights, 16 floats each
LIGHT_ON = 0x01324EE0  # a byte per light
SELF_SHADOW = 0x2C  # in GetGeometry's output: the branch self-shadow coordinates
FIXED_CLOCK = 132_000_000_000_000_000


def locate() -> GameExe:
    path = Path(os.environ.get(ENV_VAR, DEFAULT_PATH))
    if not path.is_file():
        raise ExeNotFoundError(f"no Fallout 3 executable: set {ENV_VAR} to your own copy")
    return GameExe.load(path)


class Fallout3:
    """Fallout 3's tree code, with its heap replaced by the emulator's and one thread set up."""

    def __init__(self, exe: GameExe) -> None:
        self.emu = emu = Emu.from_exe(exe)
        emu.replace_function(ALLOCATE, lambda e: (self._zeroed(e, e.stack_arg(0)), 1))
        emu.replace_function(FREE, lambda _e: (0, 1))
        emu.replace_function(NEW, lambda e: (self._zeroed(e, e.stack_arg(0)), 0))
        emu.replace_function(DELETE, lambda _e: (0, 0))
        emu.replace_function(REGISTER_AT_EXIT, lambda _e: (0, 0))
        for name in ("EnterCriticalSection", "LeaveCriticalSection", "SetEvent", "ResetEvent"):
            emu.hook_import(f"KERNEL32.dll!{name}", lambda _e: (1, 1))
        emu.hook_import("KERNEL32.dll!GetModuleHandleA", lambda _e: (0, 1))

        def fixed_clock(e: Emu) -> tuple[int, int]:
            e.write(e.stack_arg(0), struct.pack("<Q", FIXED_CLOCK))
            return 0, 1

        emu.hook_import("KERNEL32.dll!GetSystemTimeAsFileTime", fixed_clock)
        start, end = TLS_TEMPLATE
        block = self.zeroed(end - start)
        emu.write(block, emu.read(start, end - start))
        array = self.zeroed(16)
        emu.w32(array, block)
        emu.w32(TLS_INDEX, 0)
        emu.w32(TEB + TEB_TLS_ARRAY, array)
        emu.w32(MATH_ERROR_HANDLER, emu.r32(POINTER_KEY))
        emu.call(INIT_CURVE_CACHE)
        emu.call(INIT_AFTER_TABLE)
        thread_data = self.zeroed(THREAD_DATA_SIZE)
        emu.call(INIT_THREAD_DATA, thread_data, THREAD_LOCALE)
        emu.replace_function(GET_THREAD_DATA, lambda _e: (thread_data, 0))
        emu.replace_function(GET_THREAD_DATA_FOR_ERRORS, lambda _e: (thread_data, 0))

    @staticmethod
    def _zeroed(emu: Emu, size: int) -> int:
        address = emu.alloc(max(size, 1))
        emu.write(address, bytes(max(size, 1)))
        return address

    def zeroed(self, size: int) -> int:
        return self._zeroed(self.emu, size)

    def grow(self, data: bytes, *, wind: bool = False, cpu_wind: bool = False, seed: int = 1) -> int:
        """Load and grow the tree, by default with the file's own seed; return the tree object.

        `wind`: with the branch and leaf wind arrays switched on, for the engine's chosen matrices.
        `cpu_wind`: with the leaf wind applied on the CPU, with the oracle's wind matrices.
        The tree object and its meshes are laid out as Oblivion's.
        """
        emu = self.emu
        tree = self.zeroed(TREE_OBJECT_SIZE)
        emu.call(TREE_CONSTRUCTOR, ecx=tree)
        buffer = emu.alloc(len(data))
        emu.write(buffer, data)
        if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
            raise ValueError("the game's reader refused the file")
        if cpu_wind:
            matrices = emu.alloc(64 * len(CHOSEN_WIND_MATRICES))
            for i, matrix in enumerate(CHOSEN_WIND_MATRICES):
                emu.write(matrices + 64 * i, struct.pack("<16f", *matrix))
            emu.w32(WIND_MATRICES, matrices)
            mesh = emu.r32(tree + LEAF_MESH)
            emu.write(mesh + LEAF_WIND_ON, b"\x01")
            emu.w32(emu.r32(mesh + LEAF_WIND_SETTINGS) + WIND_METHOD, 1)
            emu.write(emu.r32(mesh + LEAF_WIND_SETTINGS) + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
            emu.write(emu.r32(mesh + LEAF_WIND_SETTINGS) + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
        if wind:
            for mesh, on, settings in (
                (emu.r32(tree + BRANCH_MESH), BRANCH_WIND_ON, BRANCH_WIND_SETTINGS),
                (emu.r32(tree + LEAF_MESH), LEAF_WIND_ON, LEAF_WIND_SETTINGS),
            ):
                emu.write(mesh + on, b"\x01")
                emu.write(emu.r32(mesh + settings) + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
                emu.write(emu.r32(mesh + settings) + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
        if not emu.call(COMPUTE, 0, seed & 0xFFFFFFFF, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
            raise ValueError("the game's growth failed")
        return tree


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16]


def _strip_indices(emu: Emu, words: tuple[int, ...]) -> bytes:
    strips = words[1] & 0xFFFF
    lengths = struct.unpack(f"<{strips}H", emu.read(words[2], 2 * strips)) if strips else ()
    return b"".join(emu.read(emu.r32(words[3] + 4 * i), 2 * length) for i, length in enumerate(lengths))


def _array(emu: Emu, address: int, count: int, size: int) -> bytes:
    return emu.read(address, size * count) if address and count else b""


def _behind(emu: Emu, pointers: int, count: int, floats: int) -> bytes:
    return b"".join(emu.read(emu.r32(pointers + 4 * i), 4 * floats) for i in range(count))


def growth(fallout3: Fallout3, name: str, tree: int) -> list[object]:
    """Branch vertex arrays and leaf centres of the highest detail, and the tree's bounds."""
    emu = fallout3.emu
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = words[4] & 0xFFFF
    arrays = [_array(emu, words[i], vertices, 12) for i in (9, 6, 7, 8)] + [_array(emu, words[10], vertices, 8)]
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
    leaves = table[3] if table[0] & 0xFF else 0
    bounds = struct.unpack("<7I", emu.read(emu.r32(tree + TREE_BOUNDS), 28))
    return [
        name,
        vertices,
        leaves,
        *(_digest(data) for data in arrays),
        _digest(_array(emu, table[6], leaves, 12)),
        *(f"{value:08x}" for value in bounds),
    ]


def seeds(exe: GameExe, name: str, data: bytes) -> list[list[object]]:
    """Growth with seeds other than the file's own, each in a fresh process: branch positions and leaf centres."""
    rows: list[list[object]] = []
    for seed in SEED_CASES:
        fallout3 = Fallout3(exe)
        row = growth(fallout3, name, fallout3.grow(data, seed=seed))
        rows.append([name, seed, row[1], row[2], row[3], row[8]])
    return rows


def random_numbers(exe: GameExe) -> list[list[object]]:
    """The generator's first numbers for a few seeds, and draws past the table, as in spt-random."""
    emu = Fallout3(exe).emu
    rows: list[list[object]] = []

    def draw() -> float:
        emu.call(NEXT_RANDOM, ecx=RANDOM_OBJECT)
        return struct.unpack("<f", struct.pack("<f", emu.st0()))[0]

    for seed in RANDOM_SEEDS:
        emu.call(SEED_RANDOM, seed)
        rows += [
            [seed, index, struct.pack(">f", value).hex(), repr(value)]
            for index, value in enumerate(draw() for _ in range(RANDOM_COUNT))
        ]
    for step_result in EDGE_STEPS:
        emu.call(SEED_RANDOM, 12345)
        state = step_result * pow(16807, -1, MODULUS) % MODULUS
        emu.write(RANDOM_STATE, struct.pack("<d", float(state)))
        label = f"12345, then x={state}, after table {struct.unpack('<f', emu.read(AFTER_TABLE, 4))[0]!r}"
        rows += [
            [label, index, struct.pack(">f", value).hex(), repr(value)]
            for index, value in enumerate(draw() for _ in range(8))
        ]
    return rows


def branch_lods(fallout3: Fallout3, name: str, tree: int, count: int) -> list[list[object]]:
    emu = fallout3.emu
    rows: list[list[object]] = []
    for lod in range(count):
        out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, lod, -1, -1, ecx=tree)
        indices = _strip_indices(emu, struct.unpack("<16I", emu.read(out, 64)))
        strips = struct.unpack("<H", emu.read(out + 4, 2))[0]
        rows.append([name, lod, strips, len(indices) // 2, _digest(indices)])
    return rows


def leaf_lods(fallout3: Fallout3, name: str, tree: int, count: int) -> list[list[object]]:
    """Each leaf LOD's count and a digest of each per-leaf array, as in spt-leaf-lods."""
    emu = fallout3.emu
    rows: list[list[object]] = []
    for lod in range(count):
        out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        n = table[3] if table[0] & 0xFF else 0
        rows.append(
            [
                name,
                lod,
                n,
                _digest(_array(emu, table[4], n, 1)),
                _digest(_array(emu, table[5], n, 1)),
                _digest(_array(emu, table[6], n, 12)),
                _digest(_behind(emu, table[7], n, CARD_TEXCOORDS)),
                _digest(_behind(emu, table[8], n, CARD_CORNERS)),
                _digest(_array(emu, table[9], n, 4)),
                *(_digest(_array(emu, table[i], n, 12)) for i in (10, 11, 12)),
            ]
        )
    return rows


def self_shadow(fallout3: Fallout3, name: str, tree: int) -> list[object]:
    emu = fallout3.emu
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    vertices = struct.unpack("<H", emu.read(out + 0x10, 2))[0]
    return [name, vertices, _digest(_array(emu, emu.r32(out + SELF_SHADOW), vertices, 8))]


def wind(exe: GameExe, name: str, data: bytes, leaf_lod_count: int) -> list[list[object]]:
    """Wind weights and matrix indices: the branch vertices as LOD -1, then each leaf LOD."""
    fallout3 = Fallout3(exe)
    emu = fallout3.emu
    tree = fallout3.grow(data, wind=True)
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    n = words[4] & 0xFFFF
    rows: list[list[object]] = [
        [name, -1, n, _digest(_array(emu, words[12], n, 4)), _digest(_array(emu, words[13], n, 1))]
    ]
    for lod in range(leaf_lod_count):
        out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        n = table[3] if table[0] & 0xFF else 0
        rows.append([name, lod, n, _digest(_array(emu, table[13], n, 4)), _digest(_array(emu, table[14], n, 1))])
    return rows


def wind_strength(exe: GameExe, name: str, data: bytes) -> list[list[object]]:
    """The wind settings after the 1011 values are applied, then after each SetWindStrength call."""
    fallout3 = Fallout3(exe)
    emu = fallout3.emu
    tree = fallout3.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    settings = emu.r32(tree + 0x10)
    emu.call(APPLY_GENERAL_WIND, emu.r32(tree) + INNER_GENERAL_WIND, ecx=settings)

    def values() -> list[str]:
        return [emu.read(settings + offset, 4)[::-1].hex() for offset in (0, 4, 0x18, 0x1C, 0x20, 0x24)]

    rows: list[list[object]] = [[name, "", "", "", "", "", *values()]]
    for index, (time, strength, previous_strength, previous_phase) in enumerate(WIND_STRENGTH_CALLS):
        emu.write(WIND_TIME, struct.pack("<f", time))
        emu.call(SET_WIND_STRENGTH, strength, previous_strength, previous_phase, ecx=tree)
        rows.append([name, index, time, strength, previous_strength, previous_phase, *values()])
    return rows


def leaf_cpu_wind(exe: GameExe, name: str, data: bytes, count: int) -> list[list[object]]:
    """Leaf centres of each leaf LOD with the oracle's wind matrices applied on the CPU."""
    fallout3 = Fallout3(exe)
    emu = fallout3.emu
    tree = fallout3.grow(data, cpu_wind=True)
    rows: list[list[object]] = []
    for lod in range(count):
        out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        n = table[3] if table[0] & 0xFF else 0
        rows.append([name, lod, n, _digest(_array(emu, table[6], n, 12))])
    return rows


def leaf_lighting(exe: GameExe, name: str, data: bytes, count: int) -> list[list[object]]:
    """With two lights on: each leaf LOD's colours, which static leaf lighting (8004 not 0) changes."""
    fallout3 = Fallout3(exe)
    emu = fallout3.emu
    for index, values in CHOSEN_LIGHTS.items():
        emu.write(LIGHT_ON + index, b"\x01")
        emu.write(LIGHTS + 0x40 * index, struct.pack("<16f", *values))
    tree = fallout3.grow(data)
    rows: list[list[object]] = []
    for lod in range(count):
        out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        n = table[3] if table[0] & 0xFF else 0
        rows.append([name, lod, n, _digest(_array(emu, table[9], n, 4))])
    return rows


def lod_choice(exe: GameExe, name: str, data: bytes) -> list[list[object]]:
    """The LODs and alphas chosen at LOD levels from 0 to 1, as in spt-lod-choice."""
    rows: list[list[object]] = []
    if name not in LEAF_CHOICE_FILES:
        return rows
    for billboard in (0, 1):
        fallout3 = Fallout3(exe)
        emu = fallout3.emu
        tree = fallout3.grow(data)
        emu.write(BILLBOARD_IS_A_LOD, bytes([billboard]))
        for step in range(LEAF_CHOICE_LEVELS + 1):
            level = struct.pack("<f", step / LEAF_CHOICE_LEVELS)
            emu.write(emu.r32(tree) + LOD_LEVEL, level)
            out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
            emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES | GEOMETRY_FRONDS | GEOMETRY_LEAVES, -1, -1, -1, ecx=tree)
            branch_lod, branch_alpha = struct.unpack("<iI", emu.read(out, 4) + emu.read(out + 0x38, 4))
            frond_lod, frond_alpha = struct.unpack("<iI", emu.read(out + 0x3C, 4) + emu.read(out + 0x74, 4))
            row: list[object] = [name, billboard, level[::-1].hex()]
            row += [branch_lod, f"{branch_alpha:08x}", frond_lod, f"{frond_alpha:08x}"]
            for offset in (0x78, 0xB4):
                valid, alpha, lod = struct.unpack("<B3xII", emu.read(out + offset, 12))
                row += [lod & 0xFFFF, f"{alpha:08x}"] if valid else ["", ""]
            rows.append(row)
    return rows


def billboard_choice(exe: GameExe, name: str, data: bytes) -> list[list[object]]:
    """The alpha of the billboard as the last LOD, as in spt-billboard-choice."""
    if name not in LEAF_CHOICE_FILES:
        return []
    fallout3 = Fallout3(exe)
    emu, tree = fallout3.emu, fallout3.grow(data)
    emu.write(BILLBOARD_IS_A_LOD, b"\x01")
    rows: list[list[object]] = []
    for step in range(LEAF_CHOICE_LEVELS + 1):
        level = struct.pack("<f", step / LEAF_CHOICE_LEVELS)
        emu.write(emu.r32(tree) + LOD_LEVEL, level)
        out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BILLBOARD, -1, -1, -1, ecx=tree)
        rows.append([name, level[::-1].hex(), billboard_alpha(emu.read(out + BILLBOARD, BILLBOARD_SIZE))])
    return rows


def fronds(exe: GameExe, name: str, data: bytes) -> list[list[object]]:
    """Frond geometry of every frond LOD, for the frond variants of this file (FROND_VARIANTS)."""
    rows: list[list[object]] = []
    for file, values in FROND_VARIANTS:
        if file != name:
            continue
        fallout3 = Fallout3(exe)
        emu = fallout3.emu
        patched = patch_fronds(data, values)
        tree = fallout3.grow(patched)
        variant = ",".join(f"{tag}={value}" for tag, value in values.items())
        for lod in range(read_spt(patched).fronds.get(13009, 1)):
            out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
            emu.call(GET_GEOMETRY, out, GEOMETRY_FRONDS, -1, lod, -1, ecx=tree)
            words = struct.unpack("<16I", emu.read(out + FROND_GEOMETRY, 64))
            vertices = words[4] & 0xFFFF
            indices = _strip_indices(emu, words)
            arrays = [_array(emu, words[i], vertices, 12) for i in (9, 6, 7, 8)]
            arrays.append(_array(emu, words[10], vertices, 8))
            rows.append(
                [name, variant, lod, vertices, len(indices) // 2, _digest(indices), *(_digest(a) for a in arrays)]
            )
    return rows


ARRAYS = ["positions_sha256", "normals_sha256", "binormals_sha256", "tangents_sha256", "texcoords_sha256"]
BOUNDS = ["min_x", "min_y", "min_z", "max_x", "max_y", "max_z", "radius"]
TABLES = {
    "spt-fo3-growth": ["file", "vertices", "leaves", *ARRAYS, "centres_sha256", *BOUNDS],
    "spt-fo3-branch-lods": ["file", "lod", "strips", "indices", "indices_sha256"],
    "spt-fo3-leaf-lods": [
        "file",
        "lod",
        "leaves",
        "entries_sha256",
        "cards_sha256",
        "centres_sha256",
        "texcoords_sha256",
        "corners_sha256",
        "colours_sha256",
        "normals_sha256",
        "binormals_sha256",
        "tangents_sha256",
    ],
    "spt-fo3-self-shadow": ["file", "vertices", "coordinates_sha256"],
    "spt-fo3-wind": ["file", "lod", "count", "weights_sha256", "matrices_sha256"],
    "spt-fo3-wind-strength": [
        "file",
        "call",
        "time",
        "strength",
        "previous_strength",
        "previous_phase",
        "phase",
        "strength_after",
        "x",
        "y",
        "rate_y",
        "rate_x",
    ],
    "spt-fo3-lod-choice": [
        "file",
        "billboard",
        "lod_level",
        "branch_lod",
        "branch_alpha",
        "frond_lod",
        "frond_alpha",
        "first_leaf_lod",
        "first_leaf_alpha",
        "second_leaf_lod",
        "second_leaf_alpha",
    ],
    "spt-fo3-billboard-choice": ["file", "lod_level", "billboard_alpha"],
    "spt-fo3-leaf-lighting": ["file", "lod", "leaves", "colours_sha256"],
    "spt-fo3-leaf-cpu-wind": ["file", "lod", "leaves", "centres_sha256"],
    "spt-fo3-fronds": ["file", "variant", "lod", "vertices", "indices", "indices_sha256", *ARRAYS],
    "spt-fo3-seeds": ["file", "seed", "vertices", "leaves", "positions_sha256", "centres_sha256"],
    "spt-fo3-random": ["seed", "index", "bits", "value"],
}


def _per_file_tables(tree: Tree) -> dict[str, Callable[[GameExe, str, bytes], list[list[object]]]]:
    """The tables each grown in their own emulators, for the files they apply to."""
    leaf_lod_count = tree.lod.get(9011, 1)
    tables: dict[str, Callable[[GameExe, str, bytes], list[list[object]]]] = {
        "spt-fo3-wind": lambda exe, name, data: wind(exe, name, data, leaf_lod_count),
        "spt-fo3-wind-strength": wind_strength,
        "spt-fo3-leaf-cpu-wind": lambda exe, name, data: leaf_cpu_wind(exe, name, data, leaf_lod_count),
        "spt-fo3-lod-choice": lod_choice,
        "spt-fo3-billboard-choice": billboard_choice,
        "spt-fo3-fronds": fronds,
        "spt-fo3-seeds": seeds,
    }
    if tree.lighting.get(8004):
        tables["spt-fo3-leaf-lighting"] = lambda exe, name, data: leaf_lighting(exe, name, data, leaf_lod_count)
    return tables


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("directories", nargs="+", type=Path)
    parser.add_argument("--only", choices=list(TABLES), action="append", help="write only these tables")
    arguments = parser.parse_args()
    only = set(arguments.only or TABLES)
    growing = only & {"spt-fo3-growth", "spt-fo3-branch-lods", "spt-fo3-leaf-lods", "spt-fo3-self-shadow"}
    try:
        exe = locate()
    except ExeNotFoundError as error:
        sys.exit(str(error))
    files = sorted(
        (path for directory in arguments.directories for path in directory.rglob("*") if path.suffix.lower() == ".spt"),
        key=lambda path: (path.parent.parent.name, path.name),
    )
    rows: dict[str, list[list[object]]] = {table: [] for table in TABLES}
    for path in files:
        name, data = f"{path.parent.parent.name}/{path.name}", path.read_bytes()
        tree_data = read_spt(data)
        lod = tree_data.lod
        if growing:
            # A fresh emulator per file: the game's heap is the emulator's, and never freed.
            fallout3 = Fallout3(exe)
            tree = fallout3.grow(data)
            rows["spt-fo3-growth"].append(growth(fallout3, name, tree))
            rows["spt-fo3-branch-lods"] += branch_lods(fallout3, name, tree, lod.get(9007, 1))
            rows["spt-fo3-leaf-lods"] += leaf_lods(fallout3, name, tree, lod.get(9011, 1))
            if any(tree_data.shadow.get(18002, (0.0, 0.0, 0.0))):
                rows["spt-fo3-self-shadow"].append(self_shadow(fallout3, name, tree))
        for table, run in _per_file_tables(tree_data).items():
            if table in only:
                rows[table] += run(exe, name, data)
    if "spt-fo3-random" in only:
        rows["spt-fo3-random"] = random_numbers(exe)
    for table, columns in TABLES.items():
        if table not in only:
            continue
        written = write_cases(
            table,
            generator=f"re/libspt_re/fo3_oracles.py ({table})",
            exe_sha256=exe.sha256,
            columns=columns,
            rows=rows[table],
        )
        print(f"{written}: {len(rows[table])} cases")
