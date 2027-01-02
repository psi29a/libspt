# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The rules docs/spec/tree-bridge.md gives for trees too large for 16-bit counts, against what the game did."""

from __future__ import annotations

from pathlib import Path

import pytest

from libspt_re.malformed import edits_text
from libspt_re.oracle import read_cases
from libspt_re.too_large import BRANCH_CASES, LEAF_CASES, WRAP, edits_of

ORACLE = Path(__file__).resolve().parents[2] / "tests" / "oracles" / "spt-too-large.tsv"
LEAF_VERTEX_BYTES = 16  # the widest of the leaf mesh's arrays per vertex


def _rows(part: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLE)
    return [row for values in rows if (row := dict(zip(columns, values, strict=True)))["part"] == part]


@pytest.mark.parametrize(("part", "cases"), [("branches", BRANCH_CASES), ("leaves", LEAF_CASES)])
def test_the_edits_are_those_of_the_cases(part: str, cases: dict[str, dict[str, float]]):
    assert {row["case"]: row["edits"] for row in _rows(part)} == {
        case: edits_text(edits_of(changes)) for case, changes in cases.items()
    }


def test_branch_counts_wrap():
    for row in _rows("branches"):
        assert int(row["handed_out"]) == int(row["grown"]) % WRAP
        assert int(row["indices_handed_out"]) == int(row["indices_grown"]) % WRAP


def test_only_a_branch_with_a_long_strip_of_its_own_breaks_growth():
    broken = {row["case"] for row in _rows("branches") if int(row["growth_past_the_end"])}
    assert broken == {
        "65,536 indices in one branch",
        "66,048 indices in one branch",
        "a trunk over the limit with branches",
        "65,535 vertices",
        "65,536 vertices",
        "65,792 vertices",
    }


def test_the_branch_mesh_only_breaks_with_too_many_vertices():
    for row in _rows("branches"):
        if int(row["mesh_past_the_end"]):
            assert int(row["grown"]) >= WRAP


def test_the_leaf_mesh_has_room_for_the_wrapped_count():
    for row in _rows("leaves"):
        vertices = 4 * int(row["grown"])
        assert int(row["mesh_vertices"]) == vertices % WRAP
        written = min(vertices, WRAP)  # the numbers of the vertices wrap as well
        past = (written - vertices % WRAP) * LEAF_VERTEX_BYTES if vertices >= WRAP else 0
        assert int(row["mesh_past_the_end"]) == past
