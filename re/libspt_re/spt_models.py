# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Python models of what docs/spec/spt-growth.md describes, checked against the oracles.

They show the specification's formulas are enough to get the game's numbers bit for bit.
"""

import math
import struct
from dataclasses import dataclass

MODULUS = 2**31 - 1
MULTIPLIER = 16807
SCALE = 2.0**-31
TABLE_SIZE = 128
CURVE_TABLE_SIZE = 500
CURVE_READ_STEP = struct.unpack("<f", struct.pack("<f", 1.0 / 499.0))[0]  # 1/499 rounded to a float


# What an invalid x87 operation (0/0, infinity times 0) produces: a quiet NaN with the sign bit set.
X87_NAN = struct.unpack("<f", bytes.fromhex("0000c0ff"))[0]


def x87(value: float) -> float:
    """A result as the x87 gives it: a NaN made by an invalid operation is the negative one."""
    return X87_NAN if math.isnan(value) else value


def rounded(value: float) -> float:
    """Round a double to the nearest float."""
    return struct.unpack("<f", struct.pack("<f", value))[0]


def float_bits(value: float) -> str:
    return struct.pack(">f", value).hex()


class Generator:
    """The tree generator's random numbers: Park and Miller's step with a 128-entry shuffle table."""

    def __init__(self, seed: int) -> None:
        self.state = float(max(seed, 1))
        self.table = [self.step() for _ in range(TABLE_SIZE)]

    def step(self) -> float:
        x = int(self.state) * MULTIPLIER % MODULUS
        self.state = float(x)
        return rounded(rounded(float(x)) * SCALE)

    def draw(self) -> float:
        index = int(self.step() * 128.0)
        if index < TABLE_SIZE:
            value = self.table[index]
            self.table[index] = self.step()
            return value
        # One past the table: the low half of the state's double stands in for entry 128.
        low, high = struct.unpack("<II", struct.pack("<d", self.state))
        value = struct.unpack("<f", struct.pack("<I", low))[0]
        refill = self.step()
        _, high = struct.unpack("<II", struct.pack("<d", self.state))
        self.state = struct.unpack("<d", struct.pack("<II", struct.unpack("<I", struct.pack("<f", refill))[0], high))[0]
        return value

    def uniform(self, low: float, high: float) -> float:
        return rounded(self.draw() * (high - low) + low)


@dataclass
class Curve:
    minimum: float
    maximum: float
    variance: float
    table: list[tuple[float, float]]

    def read(self, x: float, generator: Generator) -> float:
        index = int(x * 499.0)
        if index == CURVE_TABLE_SIZE - 1:
            y = self.table[index][1]
        else:
            fraction = rounded((x - index * CURVE_READ_STEP) / CURVE_READ_STEP)
            y0, y1 = self.table[index][1], self.table[index + 1][1]
            y = rounded(y0 + fraction * (y1 - y0))
        value = rounded((self.maximum - self.minimum) * y + self.minimum)
        return rounded(value + generator.uniform(-self.variance, self.variance))

    def spread(self, x: float, generator: Generator) -> float:
        y = self.table[int(x * 499.0 + 0.5)][1]
        return generator.uniform(rounded(-self.variance * y), rounded(y * self.variance))


class CurveError(ValueError):
    pass


def _divide(numerator: float, denominator: float) -> float:
    """IEEE division, as the game's x87 code does it: no exception for 0."""
    if denominator != 0:
        return numerator / denominator
    if numerator == 0 or math.isnan(numerator):
        return X87_NAN
    return math.copysign(math.inf, numerator) * math.copysign(1.0, denominator)


def _lerp(p: float, q: float, u: float) -> float:
    return rounded(p + u * (q - p))


def parse_curve(text: str) -> Curve:
    tokens = text.split()
    if not tokens or tokens[0] != "BezierSpline" or len(tokens) < 6 or tokens[4] != "{":
        raise CurveError("the game fails on this curve")
    minimum, maximum, variance = (rounded(float(token)) for token in tokens[1:4])
    count = int(tokens[5].split(".")[0])
    if count < 1:
        raise CurveError("the game fails on a curve without points")
    points = []
    for k in range(count):
        x, y, dx, dy, length = (rounded(float(token)) for token in tokens[6 + 5 * k : 11 + 5 * k])
        norm = rounded(math.sqrt(rounded(rounded(dx * dx) + dy * dy)))
        if norm != 0:
            dx, dy = rounded(dx / norm), rounded(dy / norm)
        points.append(((x, y), (dx, dy), length))
    control: list[tuple[float, float]] = []
    for k, (position, direction, length) in enumerate(points):
        if k:
            (px, py), (pdx, pdy), plength = points[k - 1]
            control.append((rounded(px + rounded(pdx * plength)), rounded(py + rounded(pdy * plength))))
            control.append(
                (
                    rounded(position[0] - rounded(direction[0] * length)),
                    rounded(position[1] - rounded(direction[1] * length)),
                )
            )
        control.append(position)

    def bezier(t: float) -> tuple[float, float]:
        t = min(max(t, 0.0), 1.0)
        s = rounded((count - 1) * t)
        k = int(s)
        if k >= count - 1:
            return points[-1][0]
        u = rounded(s - k)
        a, b, c, d = control[3 * k : 3 * k + 4]
        result = []
        for axis in range(2):
            ab, bc, cd = _lerp(a[axis], b[axis], u), _lerp(b[axis], c[axis], u), _lerp(c[axis], d[axis], u)
            result.append(_lerp(_lerp(ab, bc, u), _lerp(bc, cd, u), u))
        return result[0], result[1]

    samples = [bezier(rounded(j / CURVE_TABLE_SIZE)) for j in range(CURVE_TABLE_SIZE)]
    table = [points[0][0]]
    found = 0
    for j in range(1, CURVE_TABLE_SIZE - 1):
        x = rounded(j / CURVE_TABLE_SIZE)
        for m in range(found, CURVE_TABLE_SIZE - 1):
            if samples[m][0] <= x < samples[m + 1][0]:
                found = m
                break
        (x0, y0), (x1, y1) = samples[found], samples[found + 1]
        table.append((x, rounded(x87(y0 + rounded(_divide(x - x0, x1 - x0)) * (y1 - y0)))))
    table.append(points[-1][0])
    return Curve(minimum, maximum, variance, table)
