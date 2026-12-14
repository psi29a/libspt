# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Fallout 3's distant tree files (docs/spec/fo3-distant-trees.md): TreeTypes.lst and the .DTL blocks."""

from __future__ import annotations

import struct
from dataclasses import dataclass

RECORD = struct.Struct("<I6fI")
TREE = struct.Struct("<5f3I")


@dataclass
class TreeType:
    number: int
    width: float
    height: float
    rectangle: tuple[float, float, float, float]  # u0, v0, u1, v1


@dataclass
class DistantTree:
    type: int
    position: tuple[float, float, float]
    rotation: float
    scale: float
    form_id: int


def read_tree_types(data: bytes) -> tuple[list[TreeType], int]:
    """The types, and how many bytes after the last one the game ignores."""
    (count,) = struct.unpack_from("<I", data)
    types = []
    for i in range(count):
        number, width, height, u0, v0, u1, v1, _ = RECORD.unpack_from(data, 4 + RECORD.size * i)
        types.append(TreeType(number, width, height, (u0, v0, u1, v1)))
    return types, len(data) - 4 - RECORD.size * count


def read_block(data: bytes) -> tuple[list[DistantTree], int]:
    """The trees of a block, and how many bytes after the last group the game ignores."""
    (groups,) = struct.unpack_from("<I", data)
    offset, trees = 4, []
    for _ in range(groups):
        kind, count = struct.unpack_from("<2I", data, offset)
        offset += 8
        for _ in range(count):
            x, y, z, rotation, scale, form_id, _, _ = TREE.unpack_from(data, offset)
            offset += TREE.size
            trees.append(DistantTree(kind, (x, y, z), rotation, scale, form_id))
    return trees, len(data) - offset
