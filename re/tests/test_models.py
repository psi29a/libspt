# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The models in spt_models agree with the game, through the oracle cases."""

import hashlib
import os
import struct
from pathlib import Path

import pytest

from libspt_re.oracle import read_cases
from libspt_re.spt_models import MODULUS, CurveError, Generator, float_bits, parse_curve, rounded

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
CURVE_READ_POINTS = tuple(rounded(x) for x in (0.0, 0.1, 0.25, 0.333, 0.5, 0.77, 0.999, 1.0))


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def test_random_numbers():
    sequences: dict[str, list[str]] = {}
    for row in _rows("spt-random"):
        sequences.setdefault(row["seed"], []).append(row["bits"])
    for label, expected in sequences.items():
        if label.isdigit():
            generator = Generator(int(label))
        else:
            seed, state = label.split(", then x=")
            generator = Generator(int(seed))
            generator.state = float(int(state))
        assert [float_bits(generator.draw()) for _ in expected] == expected, label


def test_largest_state_steps_without_overflow():
    generator = Generator(MODULUS - 1)
    assert 0 < generator.state < MODULUS


def _nan_as_one(bits: str) -> str:
    """NaN signs and payloads don't survive a trip through a Python float; any NaN is just NaN."""
    return ",".join(
        "nan" if int(word, 16) & 0x7F800000 == 0x7F800000 and int(word, 16) & 0x7FFFFF else word
        for word in bits.split(",")
    )


def _table_digest(table: list[tuple[float, float]]) -> str:
    return hashlib.sha256(b"".join(struct.pack("<ff", x, y) for x, y in table)).hexdigest()[:16]


@pytest.mark.parametrize("row", _rows("spt-curves"), ids=lambda row: row["text_sha256"])
def test_curves(row: dict[str, str]):
    text = row["text"].encode().decode("unicode_escape")
    if row["table_size"].startswith("error"):
        with pytest.raises(CurveError):
            parse_curve(text)
        return
    curve = parse_curve(text)
    assert _table_digest(curve.table) == row["table_sha256"]
    generator = Generator(12345)
    readings = [float_bits(curve.read(x, generator)) for x in CURVE_READ_POINTS]
    assert _nan_as_one(",".join(readings)) == _nan_as_one(row["evaluations"])
    spreads = [float_bits(curve.spread(x, generator)) for x in CURVE_READ_POINTS]
    assert _nan_as_one(",".join(spreads)) == _nan_as_one(row["spreads"])


SPT_DIR = os.environ.get("LIBSPT_SPT_DIR")


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_every_shipped_curve():
    """Needs the game files, so it runs only on a research machine."""
    mismatches = []
    for row in _rows("spt-file-curves"):
        game, name = row["file"].split("/")
        data = (Path(SPT_DIR) / game / "trees" / name).read_bytes()
        offset = int(row["offset"])
        length = struct.unpack_from("<i", data, offset)[0]
        curve = parse_curve(data[offset + 4 : offset + 4 + length].decode())
        generator = Generator(12345)
        readings = ",".join(float_bits(curve.read(x, generator)) for x in CURVE_READ_POINTS)
        spreads = ",".join(float_bits(curve.spread(x, generator)) for x in CURVE_READ_POINTS)
        expected = (row["table_sha256"], row["evaluations"], row["spreads"])
        if (_table_digest(curve.table), readings, spreads) != expected:
            mismatches.append((row["file"], offset))
    assert not mismatches
