# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Where the games' billboard replaces a grown tree, and which thread of Fallout 3 decides it."""

import struct
from typing import NamedTuple

import pytest

from libspt_re.oracle import ORACLES, read_cases

NOT_DRAWN = "437f0000"
STEP = 1 / 64


def _cases(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


class Play(NamedTuple):
    """How far a game's trees go, and between which distances the billboard shows up."""

    folders: tuple[str, ...]
    trees: int
    near: float
    far: float
    appears: tuple[int, int]
    alone: tuple[int, int]


OBLIVION = Play(("obl", "si"), 13, 614.4, 9830.4, (4500, 7700), (5750, 9000))
FALLOUT3 = Play(("fo3",), 4, 1024.0, 8192.0, (5050, 6300), (6250, 7300))


def _nearest_levels(cases: list[dict[str, str]], folders: tuple[str, ...]) -> dict[str, float]:
    levels: dict[str, float] = {}
    for case in cases:
        if case["file"].split("/")[0] in folders:
            (level,) = struct.unpack(">f", bytes.fromhex(case["lod_level"]))
            levels[case["file"]] = max(level, levels.get(case["file"], 0.0))
    return levels


@pytest.mark.parametrize(("game", "play"), [("spt", OBLIVION), ("spt-fo3", FALLOUT3)])
def test_distances(game: str, play: Play) -> None:
    drawn = [case for case in _cases(f"{game}-billboard-choice") if case["billboard_alpha"] not in ("", NOT_DRAWN)]
    without_branches = [
        case for case in _cases(f"{game}-lod-choice") if case["billboard"] == "1" and case["branch_alpha"] == NOT_DRAWN
    ]
    for cases, (nearest, farthest) in ((drawn, play.appears), (without_branches, play.alone)):
        levels = _nearest_levels(cases, play.folders)
        assert len(levels) == play.trees
        for file, level in levels.items():
            assert nearest <= play.far - (level + STEP) * (play.far - play.near), file
            assert play.far - level * (play.far - play.near) <= farthest, file


def test_a_helper_thread_updates_the_scene() -> None:
    for case in _cases("spt-fo3-scene-update-thread"):
        assert int(case["threads"]) == max(2, int(case["processors"]))
        assert (case["updates_by_main_thread"], case["updates_by_helpers"]) == ("0", "1")


def test_a_tree_in_view_chooses_its_lod_when_updated() -> None:
    for case in _cases("spt-fo3-tree-update"):
        assert case["lod_chosen"] == str(int(case["in_view"] == "1" or float(case["time"]) == 0))
