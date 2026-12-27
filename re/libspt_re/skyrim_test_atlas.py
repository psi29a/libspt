# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Write a made-up atlas that shows, in the running game, how Skyrim draws its distant trees.

    uv run --project re python -m libspt_re.skyrim_test_atlas <Skyrim's Data folder> <new .dds file>

Every card gets sixteen bands of rising alpha from its foot to its top. notes/skyrim-trees.md says what to do with it.
"""

from __future__ import annotations

import argparse
import struct
from collections.abc import Iterable, Sequence
from pathlib import Path

from libspt_re.skyrim_trees import Archive, read_tree_types

BANDS = 16
SIDE = 1024
COLOURS = (  # blue, green, red
    *((40, 40, 230), (30, 140, 250), (40, 230, 240), (60, 200, 60)),
    *((230, 220, 60), (240, 90, 40), (220, 60, 200), (240, 240, 240)),
)
RIGHT_HALF_DIMMING = 3
CAPS_HEIGHT_WIDTH_PITCH_FORMAT = 0x100F
HAS_ALPHA, UNCOMPRESSED = 0x1, 0x40
TEXTURE_CAPS = 0x1000
MESH_ARCHIVES = "Skyrim - Meshes*.bsa"
TAMRIEL_TYPES = "meshes\\terrain\\tamriel\\trees\\tamriel.lst"

Rectangle = tuple[float, float, float, float]


def band_alphas(lowest: int, step: int) -> list[int]:
    return [min(lowest + step * band, 255) for band in range(BANDS)]


def test_atlas(rectangles: Iterable[Rectangle], side: int, alphas: Sequence[int]) -> bytes:
    """A square 32-bit DDS without mipmaps, from rectangles (u0, v0, u1, v1) with v0 at the top."""
    header = struct.pack("<4s7I44x", b"DDS ", 124, CAPS_HEIGHT_WIDTH_PITCH_FORMAT, side, side, 4 * side, 0, 0)
    pixel_format = struct.pack(
        "<8I", 32, UNCOMPRESSED | HAS_ALPHA, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000
    )
    header += pixel_format + struct.pack("<5I", TEXTURE_CAPS, 0, 0, 0, 0)
    pixels = bytearray(4 * side * side)
    for u0, v0, u1, v1 in rectangles:
        left, top, right, bottom = (min(max(round(x * side), 0), side) for x in (u0, v0, u1, v1))
        for row in range(top, bottom):
            band = BANDS - 1 - (row - top) * BANDS // (bottom - top)
            colour = COLOURS[band % len(COLOURS)]
            dimmed = [channel // RIGHT_HALF_DIMMING for channel in colour]
            middle = (left + right) // 2
            line = bytes([*colour, alphas[band]]) * (middle - left) + bytes([*dimmed, alphas[band]]) * (right - middle)
            pixels[4 * (row * side + left) : 4 * (row * side + right)] = line
    return header + bytes(pixels)


test_atlas.__test__ = False  # type: ignore[attr-defined]


def read_from_mesh_archives(data: Path, name: str) -> bytes:
    for path in sorted(data.glob(MESH_ARCHIVES)):
        try:
            return Archive(path).read(name)
        except KeyError:
            continue
    raise FileNotFoundError(f"no {MESH_ARCHIVES} in {data} has {name}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("data", type=Path, help="either edition's Data folder")
    parser.add_argument("output", type=Path)
    parser.add_argument("--lowest", type=int, default=0, help="alpha of the lowest band")
    parser.add_argument("--step", type=int, default=17, help="how much each band adds")
    arguments = parser.parse_args()
    types = read_tree_types(read_from_mesh_archives(arguments.data, TAMRIEL_TYPES))
    alphas = band_alphas(arguments.lowest, arguments.step)
    with arguments.output.open("xb") as file:
        file.write(test_atlas([(t.u0, t.v0, t.u1, t.v1) for t in types], SIDE, alphas))
    print(f"{arguments.output}: bands from the foot up have alpha {' '.join(map(str, alphas))}")


if __name__ == "__main__":
    main()
