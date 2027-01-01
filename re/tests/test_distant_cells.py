# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The .cmp files decide what Oblivion loads far away as docs/spec/spt-in-play.md says."""

import struct

from libspt_re.oracle import ORACLES, read_cases

TREES, OTHERS = 1, 2
LOADED_SQUARE, TREES_END = 2, 5
EVERYTHING = 7


def _cases(name):
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    assert rows, name
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _flags(text):
    return EVERYTHING if text == "no file" else int(text)


def test_trees_follow_the_flag_and_never_the_list():
    for case in _cases("spt-distant-cells"):
        distance = int(case["cells_from_centre"])
        has_trees = _flags(case["cmp_flags"]) & TREES and case["show_trees"] == "1" and distance > LOADED_SQUARE
        assert ("trees" in case["asked_first"]) == bool(has_trees and distance <= TREES_END), case
        assert ("trees" in case["asked_when_trees_reach_it"]) == bool(has_trees and distance > TREES_END), case


def test_other_objects_need_the_list_unless_they_come_with_trees():
    for case in _cases("spt-distant-cells"):
        distance = int(case["cells_from_centre"])
        has_others = _flags(case["cmp_flags"]) & OTHERS and case["show_others"] == "1"
        with_trees = "trees" in case["asked_first"]
        listed = case["cmp_flags"] == "no file" or case["cell_listed"] == "1"
        assert ("others" in case["asked_first"]) == bool(has_others and (listed or with_trees)), (case, distance)


def test_a_parent_changes_nothing_about_the_trees():
    for case in _cases("spt-distant-cells-parent"):
        assert ("trees" in case["asked_near"]) == bool(_flags(case["cmp_flags"]) & TREES), case
        both_list = case["cells_listed"] != "0" and case["parent_cells_listed"] != "0"
        has_others = bool(_flags(case["cmp_flags"]) & OTHERS)
        assert case["asked_far"] == ("others" if both_list and has_others else "nothing"), case


def test_the_size_says_how_many_cells_there_are():
    for case in _cases("spt-distant-cells-file-sizes"):
        data = bytes.fromhex(case["bytes"])
        count = len(data) // 4 - 1
        assert (case["ends"] == "1") == (count >= 0), case
        if count < 0:
            continue
        cells = [struct.unpack_from("<2h", data, 4 * i) for i in range(count)]
        assert int(case["flags"]) == struct.unpack_from("<I", data, 4 * count)[0]
        assert case["listed_cells"] == " ".join(f"{x},{y}" for x, y in sorted((x, y) for y, x in cells))


def test_entries_are_taken_by_record_type():
    for case in _cases("spt-distant-cells-entries"):
        wanted = case["record"] in case["asked"] and case["places"] != "0"
        assert (case["taken"] == "1") == wanted, case
