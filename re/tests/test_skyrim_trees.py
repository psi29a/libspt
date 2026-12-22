# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The Skyrim specifications agree with the game's compiled shaders and, with a copy of the game, its files."""

import math
import os
import re
import struct
from pathlib import Path

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.skyrim_test_atlas import band_alphas, test_atlas
from libspt_re.skyrim_trees import Archive, lz4_frame, read_tree_block, read_tree_types

DATA = os.environ.get("LIBSPT_SKYRIM_DATA")
SUN_UP, SUN, AMBIENT, FACTOR = 0.65, (0.9, 0.8, 0.7), (0.15, 0.2, 0.25), 1.25
FOG_NEAR, FOG_FAR = (0.2, 0.3, 0.4), (0.7, 0.6, 0.5)
TEXTURE = (0.4, 0.55, 0.3, 0.6)


def _cases(name: str) -> list[dict[str, float]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, map(float, row), strict=True)) for row in rows]


def test_distant_trees():
    for case in _cases("skyrim-distant-trees"):
        x, y = case["corner_x"] * case["scale"], case["corner_y"] * case["scale"]
        placed = (
            case["x"] + case["cosine"] * x - case["sine"] * y,
            case["y"] + case["sine"] * x + case["cosine"] * y,
            case["z"] + case["corner_z"] * case["scale"],
        )
        assert [case[f"placed_{axis}"] for axis in "xyz"] == pytest.approx(placed, abs=1e-5)
        distance = math.hypot(*placed)
        reach = min(max(distance * case["fog_scale"] - case["fog_offset"], 0.0), 1.0)
        fog = min(reach ** case["fog_power"], case["fog_most"])
        assert case["fog_amount"] == pytest.approx(fog, abs=1e-6)
        for i, channel in enumerate(("red", "green", "blue")):
            lit = TEXTURE[i] * (AMBIENT[i] + SUN[i] * SUN_UP)
            fog_colour = FOG_NEAR[i] + fog * (FOG_FAR[i] - FOG_NEAR[i])
            assert case[channel] == pytest.approx((lit + fog * (fog_colour - lit)) * FACTOR, abs=1e-6)
        assert case["alpha"] == pytest.approx(TEXTURE[3])


def _wave(phase: float) -> float:
    folded = abs(2 * ((phase + 0.5) % 1) - 1)
    return folded * folded * (3 - 2 * folded)


def test_leaf_sway():
    for case in _cases("skyrim-leaf-sway"):
        phase, along = case["time"] * case["rate"], case["x"] + case["y"] + case["z"]
        wave = _wave(0.1 * phase + along) + 0.1 * _wave(0.25 * phase + along)
        for axis in "xyz":
            moved = case[axis] + case[f"normal_{axis}"] * case["amplitude"] * case["vertex_alpha"] * wave
            assert case[f"moved_{axis}"] == pytest.approx(moved, abs=2e-4)


def test_lz4_frame():
    block = b"\x35abc\x03\x00\x20de"  # three literals, nine bytes from three back, two literals
    frame = b"\x04\x22\x4d\x18\x60\x40\x82" + struct.pack("<I", len(block)) + block + bytes(4)
    assert lz4_frame(frame) == b"abc" * 4 + b"de"


def test_made_up_lists_and_blocks():
    assert read_tree_types(bytes(4)) == []
    record = struct.pack("<5f3I", 1, 2, 3, 0.5, 1, 77, 0, 256)
    block = read_tree_block(struct.pack("<iii", 1, 5, 1) + record + b"left over")
    assert block.extra_bytes == len(b"left over")
    [(tree_type, [tree])] = block.groups
    assert (tree_type, tree.form_id, tree.z) == (5, 77, 3.0)


def test_atlas_bands():
    alphas = band_alphas(120, 1)
    picture = test_atlas([(0.25, 0.0, 0.5, 1.0)], 64, alphas)[128:]
    rows = [picture[4 * (64 * row + 20) + 3] for row in range(64)]
    assert rows[0] == alphas[-1]
    assert rows[-1] == alphas[0]
    assert picture[3] == 0


@pytest.mark.skipif(not DATA, reason="set LIBSPT_SKYRIM_DATA to the 2011 edition's Data folder")
def test_shipped_files():
    archives = [Archive(path) for path in sorted(Path(DATA or "").glob("*.bsa"))]
    lists, blocks, corners = {}, {}, {}
    for archive in archives:
        for name in archive.files:
            stem = name.rsplit("\\", 1)[-1].rsplit(".", 1)[0]
            if name.endswith(".btt"):
                blocks[stem] = read_tree_block(archive.read(name))
            elif name.endswith(".lst") and "\\trees\\" in name:
                lists[stem] = read_tree_types(archive.read(name))
            elif name.startswith("lodsettings\\") and name.endswith(".lod"):
                corners[stem] = struct.unpack_from("<2h", archive.read(name))
    assert (len(lists), len(blocks)) == (9, 386)
    for stem, block in blocks.items():
        world, level, *corner = re.fullmatch(r"(.+)\.(\d+)\.(-?\d+)\.(-?\d+)", stem).groups()
        assert level == "4"
        assert all((int(a) - b) % 4 == 0 for a, b in zip(corner, corners[world], strict=True))
        assert all(tree_type < len(lists[world]) for tree_type, _ in block.groups)
