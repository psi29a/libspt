# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Packs trees that `sptviewer --mesh` grew for stand_in_bridge.cpp.

pack_trees.py VIEWER FOLDER CASES: CASES is a JSON list of [file, seed, branch dimming, leaf dimming].
"""

from __future__ import annotations

import json
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from libspt_re.spt_models import read_spt

MOST_MAPS_WITH_TWO_GROUPS = 3
WIND_MATRICES = 4


def digest(data: bytes) -> int:
    value = 2166136261
    for byte in data:
        value = (value ^ byte) * 16777619 & 0xFFFFFFFF
    return value


def _array(kind: str, values: list[float]) -> bytes:
    numbers = values if kind == "f" else [int(value) for value in values]
    data = struct.pack(f"<{len(numbers)}{kind}", *numbers)
    data += bytes(-len(data) % 4)
    return struct.pack("<I", len(data)) + data


def _columns(rows: list[list[float]], first: int, last: int) -> list[float]:
    return [value for row in rows for value in row[first:last]]


def pack(mesh: str, maps: int) -> bytes:
    groups = 2 if maps <= MOST_MAPS_WITH_TWO_GROUPS else 1
    vertices, strips, coordinates, levels = [], [], [], []
    bounds: list[float] = []
    for line in mesh.splitlines():
        kind, *words = line.split()
        if kind == "bounds":
            bounds = [float(word) for word in words]
        elif kind == "v":
            vertices.append([float(word) for word in words])
        elif kind == "strip":
            strips.append([float(word) for word in words[1:]])
        elif kind == "uv":
            coordinates.append([float(word) for word in words])
        elif kind == "leaflod":
            levels.append(([], []))
        elif kind == "card":
            levels[-1][0].append([float(word) for word in words])
        elif kind == "leaf":
            levels[-1][1].append([float(word) for word in words])
    out = struct.pack("<I", len(vertices))
    for kind, first, last in (
        ("f", 0, 3),
        ("f", 3, 6),
        ("f", 6, 9),
        ("f", 9, 12),
        ("f", 12, 14),
        ("B", 14, 17),
        ("f", 17, 18),
    ):
        out += _array(kind, _columns(vertices, first, last))
    out += _array("B", [int(row[18]) % WIND_MATRICES for row in vertices])
    out += struct.pack("<I", len(strips))
    for strip in strips:
        lengths = [float(len(strip))] if strip else []
        out += struct.pack("<I", len(lengths)) + _array("H", lengths) + _array("H", strip)
    out += struct.pack("<I", len(levels))
    for cards, leaves in levels:
        out += struct.pack("<I", len(leaves))
        for kind, first, last in (("f", 0, 3), ("f", 3, 6), ("B", 6, 9)):
            out += _array(kind, _columns(leaves, first, last))
        out += _array("B", [row[9] * groups + row[10] for row in leaves])
        out += _array("B", _columns(leaves, 9, 10))
        out += _array("f", [value for row in leaves for value in cards[int(row[9])]])
        out += _array("f", [value for row in leaves for value in coordinates[int(row[9])]])
        out += _array("f", _columns(leaves, 11, 12))
        out += _array("B", [int(row[12]) % WIND_MATRICES for row in leaves])
    return out + _array("f", bounds)


def main() -> None:
    viewer, folder, cases = sys.argv[1], Path(sys.argv[2]), json.loads(Path(sys.argv[3]).read_text(encoding="utf-8"))
    folder.mkdir(parents=True, exist_ok=True)
    data = {file: Path(file).read_bytes() for file, *_ in cases}
    digests = {file: digest(content) for file, content in data.items()}
    maps = {file: len(read_spt(content).leaf_maps) for file, content in data.items()}

    def one(case: tuple[str, int, float, float]) -> None:
        file, seed, branch_dimming, leaf_dimming = case
        with tempfile.NamedTemporaryFile(suffix=".txt") as mesh:
            dimming = ["--branch-dimming", repr(branch_dimming), "--leaf-dimming", repr(leaf_dimming)]
            subprocess.run(
                [viewer, "--seed", str(seed), *dimming, "--mesh", mesh.name, file], check=True, capture_output=True
            )
            packed = pack(Path(mesh.name).read_text(encoding="ascii"), maps[file])
        (folder / f"{digests[file]:08x}-{seed & 0xFFFFFFFF}.tree").write_bytes(packed)

    with ThreadPoolExecutor() as pool:
        list(pool.map(one, cases))
    print(f"{folder}: {len(cases)} trees")


if __name__ == "__main__":
    main()
