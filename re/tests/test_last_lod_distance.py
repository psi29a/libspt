# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Where the games' billboard replaces a grown tree, and which thread of Fallout 3 decides it."""

import struct
from typing import NamedTuple

import pytest

from libspt_re.oracle import ORACLES, read_cases

NOT_DRAWN, FULLY_DRAWN = "437f0000", "42a80000"
STEP = 1 / 64


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


class Play(NamedTuple):
    """How far a game's trees go, and between which distances the billboard shows up."""

    folders: tuple[str, ...]
    near: float
    far: float
    appears: tuple[int, int]
    alone: tuple[int, int]


OBLIVION = Play(("obl", "si"), 614.4, 9830.4, (5200, 8150), (5750, 9000))
FALLOUT3 = Play(("fo3",), 1024.0, 8192.0, (5350, 6550), (6250, 7300))


@pytest.mark.parametrize(("name", "play"), [("spt-lod-choice", OBLIVION), ("spt-fo3-lod-choice", FALLOUT3)])
def test_distances(name: str, play: Play) -> None:
    cases = [case for case in _cases(name) if case["billboard"] == "1" and case["file"].split("/")[0] in play.folders]
    for file in {case["file"] for case in cases}:
        levels: dict[str, float] = {}
        for case in cases:
            if case["file"] == file and case["branch_alpha"] != FULLY_DRAWN:
                (level,) = struct.unpack(">f", bytes.fromhex(case["lod_level"]))
                state = "alone" if case["branch_alpha"] == NOT_DRAWN else "appears"
                levels[state] = max(level, levels.get(state, 0.0))
        for state, (nearest, farthest) in (("appears", play.appears), ("alone", play.alone)):
            assert nearest <= play.far - (levels[state] + STEP) * (play.far - play.near), file
            assert play.far - levels[state] * (play.far - play.near) <= farthest, file


def test_a_helper_thread_updates_the_scene() -> None:
    for case in _cases("spt-fo3-scene-update-thread"):
        assert int(case["threads"]) == max(2, int(case["processors"]))
        assert (case["updates_by_main_thread"], case["updates_by_helpers"]) == ("0", "1")


def test_a_tree_in_view_chooses_its_lod_when_updated() -> None:
    for case in _cases("spt-fo3-tree-update"):
        assert case["lod_chosen"] == str(int(case["in_view"] == "1" or float(case["time"]) == 0))
