# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Grow the shipped trees with the x87 at 24 bits, as a game's main thread has it, and measure what moves.

    uv run --project re spt-thread-precision-oracles <directory with .spt files>

The other oracles grow trees at 53 bits, as the games' loading threads do. notes/spt-in-play.md
(Threads) says which thread has which.
"""

from __future__ import annotations

import argparse
import math
import struct
from collections.abc import Iterable
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from libspt_re import fo3_oracles, spt_oracles
from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases

X87_CONTROL = {24: 0x007F, 53: 0x027F}
PROCESSES = 2
Points = list[tuple[float, float, float]]
Rows = list[list[object]]


def _points(data: bytes) -> Points:
    return list(struct.iter_unpack("<3f", data))


def _grown(game: str, data: bytes, control: int) -> tuple[bytes, bytes]:
    """The branch positions and the leaf centres of the most detailed level."""
    emu: Emu
    if game == "fallout3":
        fallout3 = fo3_oracles.Fallout3(fo3_oracles.locate())
        emu, zeroed = fallout3.emu, fallout3.zeroed
        emu.fpu_control = control
        tree = fallout3.grow(data)
        get_geometry = fo3_oracles.GET_GEOMETRY
    else:
        readers = spt_oracles.GameReaders(GameExe.locate())
        emu, zeroed = readers.emu, readers.zeroed
        emu.fpu_control = control
        tree = spt_oracles.grow(readers, data)
        get_geometry = spt_oracles.GET_GEOMETRY
    out = zeroed(spt_oracles.GEOMETRY_OUT_SIZE)
    emu.call(get_geometry, out, spt_oracles.GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = words[4] & 0xFFFF
    out = zeroed(spt_oracles.GEOMETRY_OUT_SIZE)
    emu.call(get_geometry, out, spt_oracles.GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
    leaves = table[3] if table[0] & 0xFF else 0
    return spt_oracles._vectors(emu, words[9], vertices), spt_oracles._vectors(emu, table[6], leaves)


def farthest_move(before: Points, after: Points) -> float:
    return max((math.dist(a, b) for a, b in zip(before, after, strict=True)), default=0.0)


def _largest_extent(points: Iterable[tuple[float, float, float]]) -> float:
    return max((max(axis) - min(axis) for axis in zip(*points, strict=True)), default=0.0)


def _measure(job: tuple[str, str, Path]) -> list[object]:
    game, name, path = job
    data = path.read_bytes()
    (positions, centres), (positions_53, centres_53) = (_grown(game, data, X87_CONTROL[bits]) for bits in (24, 53))
    counts = [len(positions) // 12, len(centres) // 12]
    same_counts = counts == [len(positions_53) // 12, len(centres_53) // 12]
    moved = (
        [farthest_move(_points(a), _points(b)) for a, b in ((positions_53, positions), (centres_53, centres))]
        if same_counts
        else ["", ""]
    )
    extent = _largest_extent(_points(positions_53) + _points(centres_53))
    digests = [spt_oracles._digest(positions), spt_oracles._digest(centres)]
    return [name, *counts, *digests, int(same_counts), *(f"{x:.3g}" if x != "" else "" for x in (*moved, extent))]


COLUMNS = [
    *("file", "vertices", "leaves", "positions_sha256", "centres_sha256"),
    *("same_counts_at_53_bits", "farthest_vertex_moved", "farthest_leaf_moved", "largest_extent"),
]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("directory", type=Path)
    files = sorted((p.parent.parent.name, p.name, p) for p in parser.parse_args().directory.rglob("*.spt"))
    with ProcessPoolExecutor(PROCESSES) as pool:
        for table, game, sha256 in (
            ("spt-main-thread-growth", "oblivion", GameExe.locate().sha256),
            ("spt-fo3-main-thread-growth", "fallout3", fo3_oracles.locate().sha256),
        ):
            rows: Rows = list(pool.map(_measure, [(game, f"{folder}/{name}", path) for folder, name, path in files]))
            generator = f"re/libspt_re/thread_precision.py ({table})"
            written = write_cases(table, generator=generator, exe_sha256=sha256, columns=COLUMNS, rows=rows)
            print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
