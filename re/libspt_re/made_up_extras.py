# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""More of what both games do with the made-up file: LOD fades at the edges, the self-shadow rectangle, seeds.

uv run --project re spt-made-up-extra-oracles
"""

from __future__ import annotations

import itertools
import struct
from concurrent.futures import ProcessPoolExecutor

from libspt_re import fo3_oracles, spt_oracles
from libspt_re.emu import EmuError, ImportCalledError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.made_up import Edit, edited, made_up_file, number, valued
from libspt_re.malformed import JUNK, PROCESSES, Tree, edits_text
from libspt_re.oracle import write_cases

GAMES = {"oblivion": "spt", "fallout3": "spt-fo3"}
CODE = {"oblivion": spt_oracles, "fallout3": fo3_oracles}
LOD_LEVELS = (*(step / 16 for step in range(17)), 1 / 3, 2 / 3, 0.499, 0.501, -0.25, 1.25)
FADE_WIDTHS = (0.0, 0.08, -0.1, 1.0)  # 9003
FADE_EXPONENTS = (1.5, 0.0, -1.0)  # 9004
FADE_OFFSETS = (0.0, 0.5, 1.0, 2.0, -0.5)  # 16014
FADE_LODS = (2, 3)  # 9011
FADE_COLUMNS = ["9003", "9004", "16014", "9011", "billboard", "lod_level", "branch_lod", "branch_alpha"]
FADE_COLUMNS += ["frond_lod", "frond_alpha", "first_leaf_lod", "first_leaf_alpha", "second_leaf_lod"]
FADE_COLUMNS += ["second_leaf_alpha"]

FLIP = {"oblivion": 0x00B4297D, "fallout3": 0x01324E60}  # byte: the texture flip setting
RECTANGLE = (0.75, 0.875, 0.25, 0.8125, 0.3125, 0.125, 0.6875, 0.0625)  # no corner agrees with another
SHADOW_COLUMNS = ["case", "edits", "flip", "loading", "growth", "vertices", "coordinates_sha256", "first_coordinates"]
SEED_COLUMNS = ["file_seed", "growth_seed", "before", "growth", "positions_sha256"]


def _bits(value: float) -> str:
    return struct.pack(">f", value).hex()


def _choices(emu, code, tree: int) -> list[object]:
    out = emu.alloc(code.GEOMETRY_OUT_SIZE)
    emu.write(out, bytes(code.GEOMETRY_OUT_SIZE))
    parts = code.GEOMETRY_BRANCHES | code.GEOMETRY_FRONDS | code.GEOMETRY_LEAVES
    emu.call(code.GET_GEOMETRY, out, parts, -1, -1, -1, ecx=tree)
    row: list[object] = []
    for lod_at, alpha_at in ((0x00, 0x38), (0x3C, 0x74)):
        row += [struct.unpack("<i", emu.read(out + lod_at, 4))[0], f"{emu.r32(out + alpha_at):08x}"]
    for at in (0x78, 0xB4):
        drawn, alpha, lod = struct.unpack("<B3xII", emu.read(out + at, 12))
        row += [struct.unpack("<h", struct.pack("<H", lod & 0xFFFF))[0], f"{alpha:08x}"] if drawn else ["", ""]
    return row


def _fades(job: tuple[str, tuple[float, float, float, int]]) -> list[list[object]]:
    game, (width, exponent, offset, lods) = job
    made, code = made_up_file(), CODE[game]
    data = edited(
        made.data,
        (
            made.replaced("9000/9003", valued(9003, width)),
            made.replaced("9000/9004", valued(9004, exponent)),
            made.replaced("16014", valued(16014, offset)),
            made.replaced("9005/9011", valued(9011, lods)),
        ),
    )
    tree = Tree(game, JUNK[0])
    if (tree.load(data), tree.grow()) != ("ok", "ok"):
        raise ValueError(f"{job}: the made-up file doesn't grow")
    rows = []
    for billboard, level in itertools.product((0, 1), LOD_LEVELS):
        tree.emu.write(code.BILLBOARD_IS_A_LOD, bytes([billboard]))
        tree.emu.write(tree.emu.r32(tree.tree) + code.LOD_LEVEL, struct.pack("<f", level))
        given = [_bits(width), _bits(exponent), _bits(offset), lods, billboard, _bits(level)]
        try:
            rows.append([*given, *_choices(tree.emu, code, tree.tree)])
        except ImportCalledError:
            raise
        except EmuError:
            rows.append([*given, "crash", *[""] * 7])
    return rows


def _global_map(values: bytes) -> bytes:
    return number(20000) + values + number(20001)


def _shadow_cases() -> dict[str, tuple[Edit, ...]]:
    made = made_up_file()
    rectangle = made.after("10000", _global_map(valued(20005, RECTANGLE)))
    return {
        "10000 without 20000": (),
        "20005": (rectangle,),
        "20005 twice": (made.after("10000", _global_map(valued(20005, RECTANGLE[::-1]) + valued(20005, RECTANGLE))),),
        "20005, both flags off": (
            made.after("10000", _global_map(valued(20003, 0) + valued(20004, 0) + valued(20005, RECTANGLE))),
        ),
        "20005, both flags on": (
            made.after("10000", _global_map(valued(20003, 1) + valued(20004, 1) + valued(20005, RECTANGLE))),
        ),
        "20000 without 20005": (made.after("10000", _global_map(valued(20003, 1))),),
        "no 10000": (made.without("10000"),),
    }


def _shadows(job: tuple[str, str, int]) -> list[object]:
    game, name, flip = job
    edits = _shadow_cases()[name]
    tree = Tree(game, JUNK[1])
    emu, code = tree.emu, tree.code
    emu.write(FLIP[game], bytes([flip]))
    loading = tree.load(edited(made_up_file().data, edits))
    growth = tree.grow() if loading == "ok" else ""
    found: list[object] = ["", "", ""]
    if growth == "ok":
        words = struct.unpack("<16I", emu.read(tree._geometry(code.GEOMETRY_BRANCHES, branch=0), 64))
        vertices = words[4] & 0xFFFF
        coordinates = emu.read(words[11], 8 * vertices)
        first = " ".join(_bits(value) for value in struct.unpack("<8f", coordinates[:32]))
        found = [vertices, spt_oracles._digest(coordinates), first]
    return [name, edits_text(edits), flip, loading, growth, *found]


BEFORE = {"nothing": None, "a tree grown with 99": 99, "a tree grown with 12345": 12345}
SEEDS = list(itertools.product((1, 0, 4711), (1, 0, 77), BEFORE))


def _seeded(game: str, file_seed: int, growth_seed: int, before: str, clock: int) -> tuple[str, str]:
    made = made_up_file()
    tree = Tree(game, clock)
    if BEFORE[before] is not None:
        first = tree.another()
        first.load(made.data)
        first.grow(BEFORE[before])
    if game == "oblivion" and BEFORE[before] is None:
        tree.emu.write(spt_oracles.SEEDED_FROM_CLOCK, b"\0")
    tree.load(edited(made.data, (made.replaced("1002/2005", valued(2005, file_seed)),)))
    growth = tree.grow(growth_seed)
    return growth, str(tree.branches()[1]) if growth == "ok" else ""


def _seed(job: tuple[str, tuple[int, int, str]]) -> list[object]:
    game, seeds = job
    first, second = (_seeded(game, *seeds, clock) for clock in JUNK)
    return [*seeds, *(a if a == b else "by the clock" for a, b in zip(first, second, strict=True))]


def _write(
    game: str, name: str, columns: list[str], rows: list[list[object]], *, script: str = "made_up_extras.py"
) -> None:
    table = f"{GAMES[game]}-{name}"
    exe = GameExe.locate() if game == "oblivion" else locate_fallout3()
    generator = f"re/libspt_re/{script} ({table})"
    written = write_cases(table, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
    print(f"{written}: {len(rows)} cases")


def main() -> None:
    fades = list(itertools.product(FADE_WIDTHS, FADE_EXPONENTS, FADE_OFFSETS, FADE_LODS))
    with ProcessPoolExecutor(PROCESSES) as pool:
        for game in GAMES:
            chosen = pool.map(_fades, [(game, fade) for fade in fades], chunksize=4)
            _write(game, "lod-fades", FADE_COLUMNS, list(itertools.chain.from_iterable(chosen)))
            shadows = pool.map(_shadows, [(game, name, flip) for name in _shadow_cases() for flip in (0, 1)])
            _write(game, "self-shadow-rectangle", SHADOW_COLUMNS, list(shadows))
            _write(game, "kept-seeds", SEED_COLUMNS, list(pool.map(_seed, [(game, seeds) for seeds in SEEDS])))


if __name__ == "__main__":
    main()
