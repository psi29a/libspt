# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import struct

import pytest

from libspt_re.oracle import format_value, read_cases, write_cases


def test_round_trip(tmp_path):
    path = write_cases(
        "example",
        generator="re/example.py",
        exe_sha256="ab" * 32,
        columns=["seed", "value"],
        rows=[[1, 0.5], [2, -3]],
        directory=tmp_path,
    )
    header, columns, rows = read_cases(path)
    assert header == {"generator": "re/example.py", "exe-sha256": "ab" * 32}
    assert columns == ["seed", "value"]
    assert rows == [["1", "0.5"], ["2", "-3"]]


def test_nine_digits_round_trip_a_float32():
    value = struct.unpack("<f", struct.pack("<f", 0.1))[0]
    assert struct.unpack("<f", struct.pack("<f", float(format_value(value))))[0] == value


def test_row_width_checked(tmp_path):
    with pytest.raises(ValueError, match="expected 2"):
        write_cases("bad", generator="gen", exe_sha256="00", columns=["a", "b"], rows=[[1]], directory=tmp_path)


def test_no_tabs_in_values():
    with pytest.raises(ValueError):
        format_value("a\tb")
