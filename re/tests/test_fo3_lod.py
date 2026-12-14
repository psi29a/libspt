# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Fallout 3's distant tree files read as docs/spec/fo3-distant-trees.md says."""

import os
from pathlib import Path

import pytest

from libspt_re.fo3_lod import read_block, read_tree_types

LOD_DIR = os.environ.get("LIBSPT_FO3_LOD_DIR")


@pytest.mark.skipif(not LOD_DIR, reason="set LIBSPT_FO3_LOD_DIR to Fallout 3's meshes/landscape/lod folder")
def test_every_shipped_distant_tree_file():
    root = Path(LOD_DIR)
    lists = sorted(root.glob("*/trees/treetypes.lst"))
    blocks = sorted(root.glob("*/trees/*.dtl"))
    assert (len(lists), len(blocks)) == (4, 75)
    trailing = []
    for path in lists:
        types, rest = read_tree_types(path.read_bytes())
        assert [t.number for t in types] == list(range(len(types)))
        trailing.append(rest)
        counts = len(types)
        for block in path.parent.glob("*.dtl"):
            trees, extra = read_block(block.read_bytes())
            assert extra >= 0
            assert all(tree.type < counts for tree in trees)
    assert sorted(trailing) == [0, 0, 0, 32]
    assert sum(read_block(path.read_bytes())[1] > 0 for path in blocks) == 37
