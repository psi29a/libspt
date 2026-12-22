# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What docs/spec/spt-growth.md (The x87's precision in the games) says about growth at 24 bits."""

import pytest

from libspt_re.oracle import ORACLES, read_cases
from libspt_re.thread_precision import farthest_move


def _rows(name: str) -> dict[str, dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return {row[0]: dict(zip(columns, row, strict=True)) for row in rows}


def test_farthest_move():
    assert farthest_move([(0.0, 0.0, 0.0), (1.0, 0.0, 0.0)], [(0.0, 0.0, 0.0), (1.0, 3.0, 4.0)]) == 5.0
    assert farthest_move([], []) == 0.0
    with pytest.raises(ValueError, match="shorter"):
        farthest_move([(0.0, 0.0, 0.0)], [])


@pytest.mark.parametrize(
    ("at_24_bits", "at_53_bits", "leaves_at_53_bits"),
    [
        ("spt-main-thread-growth", "spt-branches", "spt-leaves"),
        ("spt-fo3-main-thread-growth", "spt-fo3-growth", "spt-fo3-growth"),
    ],
)
def test_measured_against_the_53_bit_tables(at_24_bits: str, at_53_bits: str, leaves_at_53_bits: str):
    """The columns about 53 bits agree with the tables made at 53 bits."""
    branches, leaves = _rows(at_53_bits), _rows(leaves_at_53_bits)
    rows = _rows(at_24_bits)
    assert rows.keys() == branches.keys()
    for file, row in rows.items():
        counts = (branches[file]["vertices"], leaves[file]["leaves"])
        assert ((row["vertices"], row["leaves"]) == counts) == (row["same_counts_at_53_bits"] == "1"), file
        if row["same_counts_at_53_bits"] == "1":
            unmoved = row["positions_sha256"] == branches[file]["positions_sha256"]
            assert unmoved or float(row["farthest_vertex_moved"]) >= 0, file
            assert not unmoved or float(row["farthest_vertex_moved"]) == 0, file


def test_oblivion_gets_fallout3s_counts_at_24_bits():
    at_24_bits, fallout3 = _rows("spt-main-thread-growth"), _rows("spt-fo3-growth")
    different = [
        file
        for file, row in at_24_bits.items()
        if any(row[column] != fallout3[file][column] for column in ("vertices", "leaves"))
    ]
    assert different == ["si/maniatree09.spt"]
    assert sum(row["same_counts_at_53_bits"] == "0" for row in at_24_bits.values()) == 28
