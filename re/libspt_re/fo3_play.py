# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Oracles from Fallout 3's code for what Oblivion's already answered: growth in play, traces, missing blocks.

    uv run --project re spt-fo3-play-oracles <folder with <game>/trees/*.spt> [--only <table>]

The tables have the columns of their Oblivion namesakes unless the specification says otherwise.
"""

from __future__ import annotations

import argparse
import struct
from collections.abc import Callable
from concurrent.futures import ProcessPoolExecutor
from itertools import chain
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_ESP

from libspt_re.emu import HEAP, Emu
from libspt_re.fo3_oracles import (
    COMPUTE,
    GEOMETRY_BRANCHES,
    GEOMETRY_LEAVES,
    GEOMETRY_OUT_SIZE,
    GET_GEOMETRY,
    LOAD_TREE,
    TREE_CONSTRUCTOR,
    TREE_OBJECT_SIZE,
    Fallout3,
    _array,
    _digest,
    locate,
)
from libspt_re.oracle import write_cases
from libspt_re.spt_models import read_spt, rounded
from libspt_re.spt_oracles import (
    IN_PLAY_DIMMING,
    LEVEL_CURVES,
    MISSING_BLOCK_FILES,
    ORACLES,
    RECORD_DIMMING_CASES,
    TRACE_LIMIT,
    TRACED_FILES,
    TREE_SIZE_CONVERSION,
    _bits,
    _bits_of,
    with_flag_22000,
    without_block,
)

PROCESSES = 6
WIND_MATRICES = 4
Rows = list[list[object]]

SET_LEAF_GROUPS = 0x00C66AA0  # all thiscall on the tree
GET_TREE_SIZE = 0x00C64930  # (float *size, float *variance)
SET_TREE_SIZE = 0x00C66EA0  # (float size, float variance)
NUM_WIND_MATRICES = 0x01324EA4  # 16 bits; the game sets 4 once at start
SET_LOCAL_MATRICES = 0x00C668C0  # (int first, int count)
SET_LIGHTING_AND_WIND_METHODS = (0x00C66050, 0x00C66540, 0x00C667B0, 0x00C65F40, 0x00C66430, 0x00C66690)
SET_BRANCH_DIMMING, SET_LEAF_DIMMING = 0x00C65F20, 0x00C66670


def _loaded(fallout3: Fallout3, data: bytes) -> int:
    emu = fallout3.emu
    tree = fallout3.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    return tree


def _compute(emu: Emu, tree: int) -> None:
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")


def _branch_words(fallout3: Fallout3, tree: int) -> tuple[int, ...]:
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    fallout3.emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    return struct.unpack("<16I", fallout3.emu.read(out, 64))


def _leaf_table(fallout3: Fallout3, tree: int) -> tuple[int, tuple[int, ...]]:
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    fallout3.emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", fallout3.emu.read(out + 0x78, 0x44))
    return table[3] if table[0] & 0xFF else 0, table


def in_play_arrays(name: str, data: bytes) -> Rows:
    fallout3 = Fallout3(locate())
    emu = fallout3.emu
    tree = _loaded(fallout3, data)
    emu.call(SET_LEAF_GROUPS, 2 if len(read_spt(data).leaf_maps) <= 3 else 1, ecx=tree)
    sizes = fallout3.zeroed(8)
    emu.call(GET_TREE_SIZE, sizes, sizes + 4, ecx=tree)
    size, variance = (rounded(TREE_SIZE_CONVERSION * value) for value in struct.unpack("<2f", emu.read(sizes, 8)))
    emu.call(SET_TREE_SIZE, size, variance, ecx=tree)
    emu.write(NUM_WIND_MATRICES, struct.pack("<H", WIND_MATRICES))
    emu.call(SET_LOCAL_MATRICES, 0, WIND_MATRICES, ecx=tree)
    for setter in SET_LIGHTING_AND_WIND_METHODS:
        emu.call(setter, 0, ecx=tree)
    for setter, dimming in zip((SET_BRANCH_DIMMING, SET_LEAF_DIMMING), IN_PLAY_DIMMING, strict=True):
        emu.call(setter, dimming, ecx=tree)
    _compute(emu, tree)
    words = _branch_words(fallout3, tree)
    vertices = words[4] & 0xFFFF
    count, table = _leaf_table(fallout3, tree)
    arrays = [
        _array(emu, words[9], vertices, 12),
        _array(emu, words[5], vertices, 4),
        _array(emu, table[6], count, 12),
        _array(emu, table[5], count, 1),
        _array(emu, table[9], count, 4),
        _array(emu, table[10], count, 12),
    ]
    return [[name, vertices, count, *map(_digest, arrays)]]


def record_dimming(name: str, data: bytes) -> Rows:
    rows: Rows = []
    for branch_dimming, leaf_dimming in RECORD_DIMMING_CASES:
        fallout3 = Fallout3(locate())
        emu = fallout3.emu
        tree = _loaded(fallout3, data)
        emu.call(SET_BRANCH_DIMMING, branch_dimming, ecx=tree)
        emu.call(SET_LEAF_DIMMING, leaf_dimming, ecx=tree)
        _compute(emu, tree)
        words = _branch_words(fallout3, tree)
        vertices = words[4] & 0xFFFF
        count, table = _leaf_table(fallout3, tree)
        colours = [_digest(_array(emu, words[5], vertices, 4)), _digest(_array(emu, table[9], count, 4))]
        rows.append([name, branch_dimming, leaf_dimming, vertices, count, *colours])
    return rows


READ_CURVE, SPREAD_CURVE, UNIFORM_RANDOM = 0x00C6C1F0, 0x00C6C7F0, 0x00C7E990
CURVE_CODE = (0x00C6C1F0, 0x00C6C900)


def _level_curves(emu: Emu, curves: set[int], levels: int) -> dict[int, tuple[int, int]]:
    """Which curve of which level each object is: the game keeps the levels in order in an array on its heap.
    Growth reads every curve of a branch level, but only 6004 of the last, the leaves'."""
    size = emu.alloc(4) - HEAP
    words = struct.unpack(f"<{size // 4}I", emu.read(HEAP, size // 4 * 4))
    leaf_curve = next(offset for offset, tag in LEVEL_CURVES.items() if tag == 6004)

    def curve(level: int, offset: int) -> int:
        index = (level - HEAP + offset) // 4
        return words[index] if 0 <= index < len(words) else 0

    def is_branch_level(level: int) -> bool:
        return all(curve(level, offset) in curves for offset in LEVEL_CURVES)

    for i in range(len(words) - levels + 1):
        found = words[i : i + levels]
        if curve(found[-1], leaf_curve) in curves and all(map(is_branch_level, found[:-1])):
            return {
                curve(level, offset): (index, tag)
                for index, level in enumerate(found)
                for offset, tag in LEVEL_CURVES.items()
            }
    raise ValueError("no array of the levels on the heap")


def growth_trace(name: str, data: bytes) -> Rows:
    if name not in TRACED_FILES:
        return []
    fallout3 = Fallout3(locate())
    emu = fallout3.emu
    events: list[tuple[str, int, int, int | None]] = []

    def on_curve(kind: str) -> Callable[..., None]:
        return lambda *_: events.append((kind, emu.uc.reg_read(UC_X86_REG_ECX), emu.stack_arg(0), None))

    def on_uniform(*_: object) -> None:
        if not CURVE_CODE[0] <= emu.r32(emu.uc.reg_read(UC_X86_REG_ESP)) < CURVE_CODE[1]:
            events.append(("uniform", 0, emu.stack_arg(0), emu.stack_arg(1)))

    for address, hook in (
        (READ_CURVE, on_curve("reading")),
        (SPREAD_CURVE, on_curve("spread")),
        (UNIFORM_RANDOM, on_uniform),
    ):
        emu.uc.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    _compute(emu, _loaded(fallout3, data))
    curves = _level_curves(emu, {event[1] for event in events if event[1]}, len(read_spt(data).levels))
    rows: Rows = []
    for index, (kind, curve, x, high) in enumerate(events[:TRACE_LIMIT]):
        level, tag = curves.get(curve, ("", "other")) if kind != "uniform" else ("", "")
        rows.append([name, index, kind, level, tag, _bits_of(x), "" if high is None else _bits_of(high)])
    return rows


BRANCH_GENERATOR, BRANCH_GENERATOR_RETURN = 0x00C7ADD0, 0x00C7CDBB
SECTIONS, SECTION_COUNT = 0x14, 0x18
CROSS_SECTION_SIZE, CROSS_SECTION_WORDS = 0x48, 18


def cross_sections(name: str, data: bytes) -> Rows:
    if name not in TRACED_FILES:
        return []
    fallout3 = Fallout3(locate())
    emu = fallout3.emu
    rows: Rows = []
    unfinished: dict[int, tuple[int, list[object]]] = {}

    def on_entry(*_: object) -> None:
        argument = emu.stack_arg
        inputs = [argument(2), argument(0), *(_bits_of(argument(i)) for i in (4, 1, 5, 10, 12))]
        inputs += [_bits(emu, argument(3), 3), _bits(emu, argument(6), 9), _bits(emu, argument(7), 3)]
        rows.append([name, len(rows), *inputs])
        unfinished[emu.uc.reg_read(UC_X86_REG_ESP)] = (emu.uc.reg_read(UC_X86_REG_ECX), rows[-1])

    def on_return(*_: object) -> None:
        branch, row = unfinished.pop(emu.uc.reg_read(UC_X86_REG_ESP))
        array, count = emu.r32(branch + SECTIONS), emu.r32(branch + SECTION_COUNT)
        row.append(";".join(_bits(emu, array + CROSS_SECTION_SIZE * i, CROSS_SECTION_WORDS) for i in range(count)))

    emu.uc.hook_add(UC_HOOK_CODE, on_entry, begin=BRANCH_GENERATOR, end=BRANCH_GENERATOR)
    emu.uc.hook_add(UC_HOOK_CODE, on_return, begin=BRANCH_GENERATOR_RETURN, end=BRANCH_GENERATOR_RETURN)
    _compute(emu, _loaded(fallout3, data))
    return rows


CRT_SRAND = 0x00D8695B
TREE_FADE_OFFSET = 0x28


def missing_blocks(name: str, data: bytes) -> Rows:
    if name not in MISSING_BLOCK_FILES:
        return []
    rows: Rows = []
    for removed in (None, 16013, 11000, 16014, 22000):
        for previous_flag in ("", 1):
            fallout3 = Fallout3(locate())
            emu = fallout3.emu
            if previous_flag:
                fallout3.grow(with_flag_22000(data, previous_flag))
            flare_seeds: list[int] = []
            emu.uc.hook_add(
                UC_HOOK_CODE,
                lambda *_, seeds=flare_seeds, emu=emu: seeds.append(emu.stack_arg(0)),
                begin=CRT_SRAND,
                end=CRT_SRAND,
            )
            tree = fallout3.grow(data if removed is None else without_block(data, removed), wind=True)
            words = _branch_words(fallout3, tree)
            vertices = words[4] & 0xFFFF
            positions, weights = _array(emu, words[9], vertices, 12), _array(emu, words[12], vertices, 4)
            fade_offset = emu.rf32(tree + TREE_FADE_OFFSET)
            numbers = [flare_seeds[0], fade_offset, vertices, _digest(positions), _digest(weights)]
            rows.append([name, removed or "", previous_flag, *numbers])
    return rows


MISSING_BLOCK_COLUMNS = [
    *("file", "removed_block", "previous_flag_22000", "flare_seed", "fade_offset"),
    *("vertices", "positions_sha256", "wind_weights_sha256"),
]
TABLES: dict[str, tuple[list[str], Callable[[str, bytes], Rows]]] = {
    "spt-fo3-in-play-arrays": (ORACLES["spt-in-play-arrays"][0], in_play_arrays),
    "spt-fo3-record-dimming": (ORACLES["spt-record-dimming"][0], record_dimming),
    "spt-fo3-growth-trace": (ORACLES["spt-growth-trace"][0], growth_trace),
    "spt-fo3-cross-sections": (ORACLES["spt-cross-sections"][0], cross_sections),
    "spt-fo3-missing-blocks": (MISSING_BLOCK_COLUMNS, missing_blocks),
}


def _run(job: tuple[str, str, Path]) -> Rows:
    table, name, path = job
    return TABLES[table][1](name, path.read_bytes())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("directory", type=Path)
    parser.add_argument("--only", choices=list(TABLES), action="append", help="write only these tables")
    arguments = parser.parse_args()
    files = sorted((path.parent.parent.name, path.name, path) for path in arguments.directory.rglob("*.spt"))
    with ProcessPoolExecutor(PROCESSES) as pool:
        running = {
            table: pool.map(_run, [(table, f"{game}/{file}", path) for game, file, path in files])
            for table in arguments.only or TABLES
        }
        for table, results in running.items():
            rows = list(chain.from_iterable(results))
            generator = f"re/libspt_re/fo3_play.py ({table})"
            sha256 = locate().sha256
            written = write_cases(table, generator=generator, exe_sha256=sha256, columns=TABLES[table][0], rows=rows)
            print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
