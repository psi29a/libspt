# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Python models of what docs/spec/spt-growth.md describes, checked against the oracles.

They show the specification's formulas are enough to get the game's numbers bit for bit.
"""

import itertools
import math
import re
import struct
from collections.abc import Callable, Iterable
from dataclasses import dataclass, field
from fractions import Fraction

MODULUS = 2**31 - 1
MULTIPLIER = 16807
SCALE = 2.0**-31
TABLE_SIZE = 128
SCHRAGE_QUOTIENT = MODULUS // MULTIPLIER
FALLOUT3_PAST_TABLE = 106.0  # what Fallout 3's float after the table holds when the game starts
CURVE_TABLE_SIZE = 500
CURVE_READ_STEP = struct.unpack("<f", struct.pack("<f", 1.0 / 499.0))[0]  # 1/499 rounded to a float


# What an invalid x87 operation (0/0, infinity times 0) produces: a quiet NaN with the sign bit set.
X87_NAN = struct.unpack("<f", bytes.fromhex("0000c0ff"))[0]


def x87(value: float) -> float:
    """A result as the x87 gives it: a NaN made by an invalid operation is the negative one."""
    return X87_NAN if math.isnan(value) else value


def rounded(value: float) -> float:
    """Round a double to the nearest float."""
    try:
        return struct.unpack("<f", struct.pack("<f", value))[0]
    except OverflowError:
        return math.copysign(math.inf, value)


def float_bits(value: float) -> str:
    return struct.pack(">f", value).hex()


def _int32(value: int) -> int:
    return (value + 2**31) % 2**32 - 2**31


def _schrage_step(x: int) -> int:
    """x · 16807 mod 2^31 - 1 as the games compute it: in 32-bit integers, which keeps x = 2^31 - 1 there."""
    result = _int32(x * MULTIPLIER - x // SCHRAGE_QUOTIENT * MODULUS)
    return result + MODULUS if result < 1 else result


def _truncated(value: float) -> int:
    """Truncation to a 32-bit integer as x86 does it: NaN and values out of range give -2^31."""
    if math.isnan(value) or not -(2.0**31) <= value < 2.0**31:
        return -(2**31)
    return int(value)


def _low_half(value: float) -> int:
    """Truncation to a 64-bit integer as x86 does it, and of that the low 32 bits."""
    return int(value) & 0xFFFFFFFF if abs(value) < 2.0**63 else 0


def _remainder(value: int, divisor: int) -> int:
    """The remainder as x86 takes it, with the sign of `value`."""
    return int(math.fmod(value, divisor))


class Generator:
    """The tree generator's random numbers: Park and Miller's step with a 128-entry shuffle table."""

    def __init__(self, seed: int, past_table: list[float] | None = None) -> None:
        """`past_table`: Fallout 3's float after the table, shared by every seeding; None for Oblivion's rule."""
        self.state = float(max(_int32(seed), 1))
        self.table = [self.step() for _ in range(TABLE_SIZE)]
        self.past_table = past_table

    def step(self) -> float:
        x = _schrage_step(int(self.state))
        self.state = float(x)
        return rounded(rounded(float(x)) * SCALE)

    def draw(self) -> float:
        index = int(self.step() * 128.0)
        if index < TABLE_SIZE:
            value = self.table[index]
            self.table[index] = self.step()
            return value
        if self.past_table is not None:
            value = self.past_table[0]
            self.past_table[0] = self.step()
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
    single: bool = False  # Fallout 3's build: every step rounded to float

    def read(self, x: float, generator: Generator) -> float:
        if self.single:
            return self._read_single(x, generator)
        index = _truncated(x * 499.0)
        if not 0 <= index < CURVE_TABLE_SIZE:
            raise SptError(f"a curve is read at {x}, where Oblivion stops")
        if index == CURVE_TABLE_SIZE - 1:
            y = self.table[index][1]
        else:
            fraction = rounded((x - index * CURVE_READ_STEP) / CURVE_READ_STEP)
            y0, y1 = self.table[index][1], self.table[index + 1][1]
            y = rounded(y0 + fraction * (y1 - y0))
        value = rounded((self.maximum - self.minimum) * y + self.minimum)
        return rounded(value + generator.uniform(-self.variance, self.variance))

    def _read_single(self, x: float, generator: Generator) -> float:
        index = int(rounded(x * 499.0))
        if index == CURVE_TABLE_SIZE - 1:
            y = self.table[index][1]
        else:
            fraction = rounded(rounded(x - rounded(index * CURVE_READ_STEP)) / CURVE_READ_STEP)
            y0, y1 = self.table[index][1], self.table[index + 1][1]
            y = rounded(rounded(rounded(y1 - y0) * fraction) + y0)
        value = rounded(rounded(rounded(self.maximum - self.minimum) * y) + self.minimum)
        # The draw is added unrounded: uniform's result stays on the x87 stack.
        low, high = -self.variance, self.variance
        return rounded(value + (generator.draw() * (high - low) + low))

    def spread(self, x: float, generator: Generator) -> float:
        place = rounded(rounded(x * 499.0) + 0.5) if self.single else x * 499.0 + 0.5
        y = self.table[int(place)][1]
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


def _power(base: float, exponent: float) -> float:
    """C's pow, for a base that isn't negative."""
    return math.inf if base == 0 and exponent < 0 else math.pow(base, exponent)


def _lerp(p: float, q: float, u: float, single: bool = False) -> float:
    if single:
        return rounded(rounded(rounded(q - p) * u) + p)
    return rounded(p + u * (q - p))


NUMBER = re.compile(r"[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?")


def _number(token: str) -> float:
    """The number a token starts with, or 0: how C's atof reads it."""
    found = NUMBER.match(token)
    return float(found.group()) if found else 0.0


CURVE_TAGS = (*range(6000, 6008), 6017, 13005)


def curve_tokens(text: str) -> tuple[list[str], int]:
    """The words of a curve and its number of points."""
    tokens = text.split()
    if not tokens or tokens[0] != "BezierSpline" or len(tokens) < 6 or tokens[4] != "{":
        raise CurveError("the game fails on this curve")
    count = int(_number(tokens[5]))
    if count < 1:
        raise CurveError("the game fails on a curve without points")
    return tokens, count


def parse_curve(text: str, *, single: bool = False) -> Curve:
    tokens, count = curve_tokens(text)
    minimum, maximum, variance = (rounded(_number(token)) for token in tokens[1:4])
    points = []
    given = [rounded(_number(token)) for token in tokens[6 : 6 + 5 * count]]
    given += [0.0] * (5 * count - len(given))
    for k in range(count):
        x, y, dx, dy, length = given[5 * k : 5 * k + 5]
        norm = rounded(math.sqrt(rounded(rounded(dx * dx) + (rounded(dy * dy) if single else dy * dy))))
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
            ab, bc, cd = (_lerp(p[axis], q[axis], u, single) for p, q in ((a, b), (b, c), (c, d)))
            result.append(_lerp(_lerp(ab, bc, u, single), _lerp(bc, cd, u, single), u, single))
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
        if single:
            fraction = rounded(_divide(rounded(x - x0), rounded(x1 - x0)))
            table.append((x, rounded(x87(rounded(x87(fraction * rounded(y1 - y0))) + y0))))
        else:
            table.append((x, rounded(x87(y0 + rounded(_divide(x - x0, x1 - x0)) * (y1 - y0)))))
    table.append(points[-1][0])
    return Curve(minimum, maximum, variance, table, single)


# The file format, as docs/spec/spt-format.md describes it.

VECTOR = "vector"
FIELD_TYPES = {
    # tree properties
    2000: "string",
    2001: "float",
    2002: "byte",
    2003: "float",
    2004: "int",
    2005: "int",
    2006: "float",
    2007: "float",
    # level
    **{tag: "string" for tag in (*range(6000, 6008), 6017)},
    6008: "int",
    6009: "int",
    **{tag: "float" for tag in range(6010, 6015)},
    6015: "byte",
    6016: "byte",
    # leaf data and maps
    3000: "float",
    3001: "int",
    3002: "float",
    3003: "byte",
    3004: "float",
    3005: "float",
    3006: "byte",
    3007: "float",
    3008: "int",
    3009: "byte",
    3010: "float",
    4000: "byte",
    4001: VECTOR,
    4002: "float",
    4003: "string",
    4004: VECTOR,
    4005: VECTOR,
    4006: VECTOR,
    4007: "float",
    # general wind
    **{tag: VECTOR for tag in range(5000, 5005)},
    5005: "float",
    5006: "byte",
    # leaf LOD cards
    7006: "8 bytes",
    7007: "byte",
    7008: "byte",
    7010: VECTOR,
    7011: "byte",
    7012: "byte",
    7013: "int",
    7015: VECTOR,
    7016: "float",
    # lighting
    8002: "int",
    8003: "13 floats",
    8004: "int",
    8005: "13 floats",
    8006: "float",
    8007: "int",
    8008: "int",
    8009: "13 floats",
    # LOD
    9002: "int",
    9003: "float",
    9004: "float",
    9009: "float",
    9007: "int",
    9008: "float",
    9010: "float",
    9011: "int",
    9012: "float",
    9013: "float",
    9014: "float",
    # composite map
    10002: "quads",
    10003: "quads",
    10004: "quads",
    10005: "string",
    10006: "byte",
    10007: "byte",
    11002: "int",
    # fronds
    13002: "int",
    13003: "int",
    13004: "int",
    13005: "string",
    13006: "int",
    13007: "byte",
    13009: "int",
    13010: "float",
    13011: "float",
    13012: "float",
    13013: "float",
    14007: "int",
    14008: "int",
    14002: "string",
    14003: "float",
    14004: "float",
    14005: "float",
    14006: "float",
    # texture controls and flares, per level
    15002: "byte",
    15003: "float",
    16002: "float",
    16003: "int",
    **{tag: "float" for tag in range(16004, 16013)},
    # shadow, user data, global composite map
    18002: VECTOR,
    18003: VECTOR,
    18004: VECTOR,
    18005: "string",
    19002: "string",
    20002: "string",
    20003: "byte",
    20004: "byte",
    20005: "8 floats",
    # single values
    16013: "int",
    16014: "float",
    21000: "float",
    21001: "float",
    22000: "byte",
}


class SptError(ValueError):
    pass


class Stream:
    def __init__(self, data: bytes) -> None:
        self.data = data
        self.position = 0

    def take(self, size: int) -> bytes:
        if self.position + size > len(self.data):
            raise SptError("data ends early")
        chunk = self.data[self.position : self.position + size]
        self.position += size
        return chunk

    def int(self) -> int:
        return struct.unpack("<i", self.take(4))[0]

    def float(self) -> float:
        return struct.unpack("<f", self.take(4))[0]

    def at_end(self) -> bool:
        return self.position >= len(self.data)

    def value(self, kind: str) -> object:
        simple = {"int": "<i", "float": "<f", "byte": "<B", VECTOR: "<3f", "8 floats": "<8f", "13 floats": "<13f"}
        if kind in simple:
            values = struct.unpack(simple[kind], self.take(struct.calcsize(simple[kind])))
            return values[0] if len(values) == 1 else values
        if kind == "string":
            length = self.int()
            return self.take(length).decode("latin-1") if length > 0 else ""
        if kind == "8 bytes":
            return self.take(8)
        if kind == "quads":
            return [struct.unpack("<8f", self.take(32)) for _ in range(max(self.int(), 0))]
        raise AssertionError(kind)

    def first_tag(self, end: int) -> int:
        """The first tag of a block; both games refuse an empty one."""
        tag = self.int()
        if tag == end:
            raise SptError(f"nothing before {end}")
        return tag

    def field(self, tag: int) -> object:
        value = self.value(FIELD_TYPES[tag])
        if tag in CURVE_TAGS:
            try:
                curve_tokens(value)
            except CurveError as error:
                raise SptError(f"{tag}: {error}") from error
        return value

    def fields(self, end: int, allowed: range | tuple[int, ...] | None = None) -> dict[int, object]:
        """Tag and value pairs until `end`. A block's first tag must be a field."""
        values: dict[int, object] = {}
        tag = self.int()
        while True:
            if tag not in FIELD_TYPES or (allowed is not None and tag not in allowed):
                raise SptError(f"unknown tag {tag}")
            values[tag] = self.field(tag)
            tag = self.int()
            if tag == end:
                return values


@dataclass
class Tree:
    properties: dict[int, object]
    levels: list[dict[int, object]]
    blocks: list[tuple[int, int, int]]  # tag, start, end: as the spt-blocks oracle has them
    level_extras: list[dict[int, object]]
    lod: dict[int, object] = field(default_factory=dict)
    leaf: dict[int, object] = field(default_factory=dict)  # 3000-3010
    leaf_maps: list[dict[int, object]] = field(default_factory=list)  # 4000-4007 each
    lighting: dict[int, object] = field(default_factory=dict)  # 8002-8009
    composite: dict[int, object] = field(default_factory=dict)  # 10002-10007
    global_composite: dict[int, object] = field(default_factory=dict)  # 20002-20005
    fronds: dict[int, object] = field(default_factory=dict)  # 13002-14008
    shadow: dict[int, object] = field(default_factory=dict)  # 18002-18005
    wind: dict[int, object] = field(default_factory=dict)  # 5000-5006
    frond_textures: list[dict[int, object]] = field(default_factory=list)  # 14002-14006 each
    leaf_cards: list[list[dict[int, object]]] | None = None  # block 7000: 7006-7016 of each card of each LOD


def _levels(stream: Stream) -> list[dict[int, object]]:
    levels = []
    for _ in range(stream.int()):
        if stream.int() != 1016:
            raise SptError("level does not start with 1016")
        levels.append(stream.fields(1017, (*range(6000, 6018),)))
    if stream.int() != 1015:
        raise SptError("malformed branch data")
    return levels


def _tree_properties(stream: Stream, tree: Tree) -> None:
    tag = stream.first_tag(1003)
    while tag != 1003:
        if tag == 1014:
            tree.levels = _levels(stream)
        elif tag in range(2000, 2008):
            tree.properties[tag] = stream.value(FIELD_TYPES[tag])
        else:
            raise SptError(f"malformed general tree information: {tag}")
        tag = stream.int()


def _leaf_data(stream: Stream, tree: Tree) -> None:
    tag = stream.first_tag(1005)
    while tag != 1005:
        if tag == 1009:
            stream.take(4)
            tree.leaf_maps = []
            count = stream.int()
            if count < 0:
                raise SptError("a negative number of leaf maps")
            for _ in range(count):
                stream.take(4)
                tree.leaf_maps.append(stream.fields(1008, range(4000, 4008)))
            stream.take(4)
        elif tag in range(3000, 3011):
            tree.leaf[tag] = stream.value(FIELD_TYPES[tag])
        else:
            raise SptError(f"unknown leaf tag {tag}")
        tag = stream.int()


def _leaf_lod(stream: Stream) -> list[list[dict[int, object]]]:
    count = stream.int()
    if count < 0:
        raise SptError("a negative number of leaf LODs")
    levels: list[list[dict[int, object]]] = []
    tag = stream.int()
    while tag != 7001:
        if tag != 7002 or len(levels) >= count:
            raise SptError("malformed leaf lod data")
        levels.append([])
        tag = stream.int()
        while tag != 7003:
            if tag != 7004:
                raise SptError("malformed billboard leaf")
            levels[-1].append(stream.fields(7005, range(7006, 7017)))
            tag = stream.int()
        tag = stream.int()
    return levels


def read_spt(data: bytes) -> Tree:
    stream = Stream(data)
    tree = Tree({}, [], [], [])
    if stream.int() != 1000:
        raise SptError("missing begin_file token")
    if stream.value("string") != "__IdvSpt_02_":
        raise SptError("not a valid SpeedTree SPT file")
    tag = stream.int()
    while tag != 1001:
        if tag == 1002:
            _tree_properties(stream, tree)
        elif tag == 1004:
            _leaf_data(stream, tree)
        elif tag == 1011:
            tree.wind = stream.fields(1012, range(5000, 5007))
        else:
            raise SptError("malformed SpeedTree SPT file")
        tag = stream.int()
    if not stream.at_end() and struct.unpack_from("<i", data, stream.position)[0] == 7000:
        stream.int()
        tree.lod[9011] = struct.unpack_from("<i", data, stream.position)[0]  # a 9011 further on replaces it
        tree.leaf_cards = _leaf_lod(stream)
    tree.blocks.append((1000, 0, stream.position))
    tree.level_extras = [{} for _ in tree.levels]
    while not stream.at_end():
        start = stream.position
        tag = stream.int()
        composite_seen = any(block[0] == 10000 for block in tree.blocks)
        if tag not in _BLOCKS or (tag == 20000 and not composite_seen):
            break
        _BLOCKS[tag](stream, tree)
        tree.blocks.append((tag, start, stream.position))
    return tree


STARTING_LEVEL = {
    6008: 6,
    6009: 3,
    6010: rounded(0.3),
    6011: 1.0,
    6012: rounded(0.3),
    6013: 1.0,
    6014: 1.0,
    6015: 1,
    6016: 0,
}
STARTING_LEVEL_EXTRAS = {
    **{15002: 0, 15003: 0.0, 16002: 1.0, 16003: 0, 16004: 1.0, 16005: 30.0, 16006: 10.0, 16007: 1.0},
    **{16008: 0.5, 16009: 0.25, 16010: rounded(0.3), 16011: rounded(0.1), 16012: 1.0},
}
STARTING_FROND_TEXTURE = {14002: "", 14003: 0.5, 14004: 1.0, 14005: 0.0, 14006: 0.0}
STARTING_FROND_PROFILE = (
    "BezierSpline 0.0 1.0 0.0 { 3 0 0.00138887 0.337009 0.941501 0.132767 "
    "0.493215 0.998903 1 0.00102074 0.23702 1 -6.24607e-008 0.307222 -0.951638 0.126974 }"
)
STARTING_VALUES: dict[str, dict[int, object]] = {
    "properties": {2001: 1100.0, 2003: 100.0, 2005: 1200, 2006: 50.0, 2007: 0.0, 11002: 1, 16013: 444, 16014: 0.0},
    "leaf": {3000: 0.75, 3001: 1, 3002: rounded(0.8), 3007: 0.5, 3008: 2, 3009: 1, 3010: 1.0},
    "wind": {5002: (-22.5, 22.5, 1.0), 5004: (0.5, 0.5, 0.0), 5005: 0.25},
    "lighting": {8004: 0, 8006: 0.5, 8007: 0},
    "lod": {
        9002: 1,
        9003: rounded(0.07),
        9004: rounded(0.7),
        9009: 0.5,
        9007: 6,
        9008: 0.5,
        9010: rounded(0.3),
        9011: 4,
        9012: 1.0,
        9013: 0.0,
        9014: rounded(0.05),
    },
    "fronds": {
        13002: 1,
        13003: 1,
        13004: 2,
        13005: STARTING_FROND_PROFILE,
        13006: 4,
        13007: 0,
        13009: 4,
        13010: 1.0,
        13011: 0.0,
        13012: 0.0,
        13013: rounded(0.05),
        14007: 2,
        14008: 1,
    },
    "shadow": {18002: (0.0, 0.0, 0.0), 18003: (0.0, 0.0, 0.0), 18004: (0.0, 0.0, 0.0)},
}


def with_starting_values(tree: Tree) -> Tree:
    """The tree with everything its file doesn't give as the games start it. Curves of levels stay missing."""
    for name, values in STARTING_VALUES.items():
        setattr(tree, name, values | getattr(tree, name))
    tree.level_extras = [STARTING_LEVEL_EXTRAS | extras for extras in tree.level_extras]
    tree.levels = [STARTING_LEVEL | level for level in tree.levels]
    tree.frond_textures = [STARTING_FROND_TEXTURE | texture for texture in tree.frond_textures]
    return tree


def _per_level_block(end: int, entry: tuple[int, ...]) -> Callable[[Stream, Tree], None]:
    def read(stream: Stream, tree: Tree) -> None:
        for extra in tree.level_extras:
            for expected in entry:
                if stream.int() != expected:
                    raise SptError(f"expected {expected}")
                extra[expected] = stream.value(FIELD_TYPES[expected])
        if stream.int() != end:
            raise SptError(f"expected {end}")

    return read


def _field_block(end: int, allowed: range | tuple[int, ...]) -> Callable[[Stream, Tree], None]:
    return lambda stream, _tree: stream.fields(end, allowed)


def _kept_block(end: int, allowed: range, name: str) -> Callable[[Stream, Tree], None]:
    return lambda stream, tree: getattr(tree, name).update(stream.fields(end, allowed))


def _value(kind: str) -> Callable[[Stream, Tree], None]:
    return lambda stream, _tree: stream.value(kind)


def _lod(stream: Stream, tree: Tree) -> None:
    tag = stream.first_tag(9001)
    while tag != 9001:
        if tag == 9005:
            tree.lod.update(stream.fields(9006, (9007, *range(9008, 9015))))
        elif tag in (9002, 9003, 9004, 9009):
            tree.lod[tag] = stream.value(FIELD_TYPES[tag])
        else:
            raise SptError("malformed lod info")
        tag = stream.int()


def _collision(stream: Stream) -> None:
    sizes = {12002: 1, 12003: 2, 12004: 3}
    tag = stream.first_tag(12001)
    while tag != 12001:
        if tag not in sizes:
            raise SptError("malformed collision object info")
        stream.take(12 + 4 * sizes[tag])
        tag = stream.int()


def _fronds(stream: Stream, tree: Tree) -> None:
    tag = stream.first_tag(13001)
    while tag != 13001:
        if tag == 13008:
            tree.frond_textures = []
            for _ in range(stream.int()):
                stream.take(4)
                tree.frond_textures.append(stream.fields(14001, range(14002, 14007)))
        elif tag in FIELD_TYPES and 13002 <= tag <= 14008:
            tree.fronds[tag] = stream.field(tag)
        else:
            raise SptError(f"unknown frond tag {tag}")
        tag = stream.int()


def _user_data(stream: Stream) -> None:
    tag = stream.int()
    while True:
        if tag == 19002:
            stream.value("string")
        tag = stream.int()
        if tag == 19001:
            return


_BLOCKS: dict[int, Callable[[Stream, Tree], None]] = {
    8000: _kept_block(8001, range(8002, 8010), "lighting"),
    9000: _lod,
    10000: _kept_block(10001, range(10002, 10008), "composite"),
    11000: lambda stream, tree: tree.properties.update(stream.fields(11001, (11002,))),
    12000: lambda stream, _tree: _collision(stream),
    13000: _fronds,
    15000: _per_level_block(15001, (15002, 15003)),
    16000: _per_level_block(16001, (16002, 16003, *range(16004, 16013))),
    16013: lambda stream, tree: tree.properties.__setitem__(16013, stream.value("int")),
    16014: lambda stream, tree: tree.properties.__setitem__(16014, stream.value("float")),
    18000: _kept_block(18001, range(18002, 18006), "shadow"),
    19000: lambda stream, _tree: _user_data(stream),
    20000: _kept_block(20001, range(20002, 20006), "global_composite"),
    21000: _value("float"),
    21001: _value("float"),
    22000: lambda stream, tree: tree.properties.__setitem__(22000, stream.value("byte")),
}


# Geometry. Vectors are tuples of 3 floats, matrices tuples of 9 (rows).

DEGREES = rounded(180.0 / math.pi)  # 57.295780181884766, used in double
UP = (1.0, 0.0, 0.0)
GRAVITY = (0.0, 0.0, -1.0)
ONE_OVER_90 = rounded(1.0 / 90.0)
IDENTITY = (1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0)

Vector = tuple[float, float, float]
Matrix = tuple[float, ...]


def _dot(pairs: Iterable[tuple[float, float]], single: bool) -> float:
    """A sum of products in the given order: x87 rounds once at the end, SSE every step."""
    total: float | None = None
    for a, b in pairs:
        product = rounded(a * b) if single else a * b
        total = product if total is None else total + product
        if single:
            total = rounded(total)
    return rounded(total)


def multiply(a: Matrix, b: Matrix, *, single: bool = False) -> Matrix:
    return tuple(_dot(((a[3 * i + k], b[3 * k + j]) for k in range(3)), single) for i in range(3) for j in range(3))


def transform(m: Matrix, v: Vector, *, single: bool = False) -> Vector:
    """Each row of `m` dotted with `v`."""
    return tuple(_dot(((m[3 * i + k], v[k]) for k in range(3)), single) for i in range(3))


def direction(m: Matrix, *, single: bool = False) -> Vector:
    """The up axis carried by `m`: UP as a row vector times `m`."""
    return tuple(_dot(((m[3 * k + j], UP[k]) for k in range(3)), single) for j in range(3))


LARGE_ANGLE = 2.0**63  # where the processor's sine gives up, and the C runtime takes a remainder first
RUNTIMES_PI = 0xC90FDAA22168C235  # pi times 2^62, rounded to 64 bits
PROCESSORS_PI = Fraction(0x3243F6A8885A308D3, 2**64)


def nearest_remainder(value: Fraction, divisor: Fraction | int) -> Fraction:
    """`value` less the multiple of `divisor` nearest to it, the even one of two."""
    return value - round(value / divisor) * divisor


def _reduced(radians: float) -> float:
    """The angle whose cosine and sine the game gets for `radians`."""
    if not LARGE_ANGLE <= abs(radians) < math.inf:
        return radians
    remainder = nearest_remainder(Fraction(radians), RUNTIMES_PI)
    return float(nearest_remainder(remainder, 2 * PROCESSORS_PI))


def _cos_sin(angle: float, *, in_double: bool = False) -> tuple[float, float]:
    radians = _reduced(angle / DEGREES if in_double else rounded(angle / DEGREES))
    if not math.isfinite(radians):
        return X87_NAN, X87_NAN
    return rounded(math.cos(radians)), rounded(math.sin(radians))


def axis_rotation(angle: float, axis: Vector, *, single: bool = False, radians: float | None = None) -> Matrix:
    """`radians`, when given, replaces angle / DEGREES."""
    if radians is None:
        c, s = _cos_sin(angle)
    else:
        c, s = rounded(math.cos(radians)), rounded(math.sin(radians))
    t = rounded(1.0 - c)
    x, y, z = axis
    if single:
        r = rounded
        tx, ty, tz = r(x * t), r(y * t), r(z * t)
        txy, txz, tyz = r(tx * y), r(tx * z), r(ty * z)
        return (
            r(r(tx * x) + c), r(r(s * z) + txy), r(txz - r(s * y)),
            r(txy - r(s * z)), r(r(ty * y) + c), r(r(s * x) + tyz),
            r(r(s * y) + txz), r(tyz - r(s * x)), r(r(tz * z) + c),
        )  # fmt: skip
    tx, ty, tz = t * x, t * y, t * z
    txy, txz, tyz = tx * y, tx * z, ty * z
    return (
        rounded(tx * x + c), rounded(z * s + txy), rounded(txz - y * s),
        rounded(txy - z * s), rounded(ty * y + c), rounded(tyz + x * s),
        rounded(txz + y * s), rounded(tyz - x * s), rounded(tz * z + c),
    )  # fmt: skip


def turn(first: float, second: float, *, first_in_double: bool = False) -> Matrix:
    """`first_in_double`: Fallout 3's section loop divides the first angle on the x87, keeping a double."""
    c1, s1 = _cos_sin(first, in_double=first_in_double)
    c2, s2 = _cos_sin(second)
    return (
        rounded(c1 * c2), rounded(c1 * s2), -s1,
        -s2, c2, 0.0,
        rounded(s1 * c2), rounded(s1 * s2), c1,
    )  # fmt: skip


def _angle_to(v: Vector, w: Vector, *, single: bool = False) -> float:
    dot = _dot(zip(v, w, strict=True), single)
    return rounded(math.acos(min(max(dot, -1.0), 1.0)))


def _cross(v: Vector, w: Vector, *, single: bool = False) -> Vector:
    if single:
        r = rounded
        return (
            x87(r(r(v[1] * w[2]) - r(v[2] * w[1]))),
            x87(r(r(v[2] * w[0]) - r(v[0] * w[2]))),
            x87(r(r(v[0] * w[1]) - r(v[1] * w[0]))),
        )
    return (
        x87(rounded(v[1] * w[2] - v[2] * w[1])),
        x87(rounded(v[2] * w[0] - v[0] * w[2])),
        x87(rounded(v[0] * w[1] - v[1] * w[0])),
    )


def _normalized(v: Vector, *, single: bool = False) -> Vector:
    """`single`: as Fallout 3's gravity bend has it, the squares summed y, x, z."""
    squares = _dot(((v[1], v[1]), (v[0], v[0]), (v[2], v[2])), True) if single else _dot(zip(v, v, strict=True), False)
    inverse = rounded(_divide(1.0, rounded(math.sqrt(squares))))
    return (x87(rounded(v[0] * inverse)), x87(rounded(v[1] * inverse)), x87(rounded(inverse * v[2])))


def bend_toward_gravity(frame: Matrix, gravity: float, profile: float, *, single: bool = False) -> Matrix:
    """`gravity`: the level's 6001 at the branch's x; `profile`: its 6017 at the cross-section."""
    d = direction(frame, single=single)
    degrees = rounded(_angle_to(d, GRAVITY, single=single) * DEGREES)
    axis = _normalized(_cross(d, GRAVITY, single=single), single=single)
    off_level = rounded(abs(rounded(90.0 - degrees))) * ONE_OVER_90
    upright = rounded(1.0 - (rounded(off_level) if single else off_level))
    if single:
        r = rounded
        pull = r(profile - 0.5)
        radians = r(r(upright * r(r(r(r(pull + pull) * -1.0) * gravity) * degrees)) / DEGREES)
        return multiply(frame, axis_rotation(0.0, axis, single=True, radians=radians), single=True)
    pull = rounded((profile - 0.5) * 2.0 * -1.0)
    angle = rounded(pull * gravity * degrees * upright)
    return multiply(frame, axis_rotation(angle, axis))


@dataclass
class CrossSection:
    direction: Vector
    position: Vector
    radius: float
    frame: Matrix
    distance: float
    wind_weight: float

    def values(self) -> tuple[float, ...]:
        return (*self.direction, *self.position, self.radius, *self.frame, self.distance, self.wind_weight)


@dataclass
class BranchStart:
    """Where a branch starts, as its parent hands it over."""

    position: Vector = (0.0, 0.0, 0.0)
    frame: Matrix = IDENTITY
    axis: Vector = (0.0, 0.0, 1.0)
    wind_weight: float = 1.0
    parent_radius: float = -1.0
    position_factor: float = 0.0


# Flares and the ring of vertices around each cross-section.

TWO_PI = rounded(2.0 * math.pi)
PI = rounded(math.pi)
RAND_MAX = 32767.0


class LibraryRandom:
    """The C library's rand(), which the games seed with the tree's seed for flares."""

    def __init__(self, seed: int, *, single: bool = False) -> None:
        self.state = seed & 0xFFFFFFFF
        self.single = single

    def next(self) -> int:
        self.state = (self.state * 214013 + 2531011) & 0xFFFFFFFF
        return (self.state >> 16) & 0x7FFF

    def fraction(self) -> float:
        return rounded(self.next() / RAND_MAX)

    def between(self, low: float, high: float) -> float:
        fraction = self.fraction()
        if self.single:
            return rounded(rounded(fraction * rounded(high - low)) + low)
        return rounded(low + fraction * rounded(high - low))


@dataclass
class Flare:
    angle: float
    width: float
    falloff: float  # 16007
    length: float
    length_falloff: float  # 16012
    amplitude: float

    def at(self, angle: float, x: float, *, single: bool = False) -> float:
        own = self.angle
        if abs(rounded(angle - own)) > PI:
            if own <= angle:
                own = rounded(own + TWO_PI)
            else:
                angle = rounded(angle + TWO_PI)
        distance = abs(rounded(angle - own))
        left = rounded(self.length - x)
        if not distance < self.width or not left > 0.0:
            return 0.0
        if single:
            across = rounded(rounded(rounded(1.0 - rounded(distance / self.width)) ** self.falloff) * self.amplitude)
            return rounded(across * rounded(rounded(left / self.length) ** self.length_falloff))
        across = rounded(rounded(1.0 - distance / self.width) ** self.falloff) * self.amplitude
        return rounded(rounded(rounded(left / self.length) ** self.length_falloff) * across)


def make_flares(extras: dict[int, object], source: LibraryRandom) -> list[Flare]:
    count = extras[16003]
    if count == 0:
        return []
    phase = rounded(0.0 + source.fraction() * TWO_PI)
    step = rounded(TWO_PI / count)
    flares = []
    for i in range(count):
        low = rounded(step * extras[16004])
        turned = source.between(low, step) * i
        angle = rounded((rounded(turned) if source.single else turned) + phase)
        if angle > TWO_PI:
            angle = rounded(angle - TWO_PI)
        width = rounded(
            source.between(rounded(extras[16005] - extras[16006]), rounded(extras[16006] + extras[16005])) / DEGREES
        )
        length = source.between(rounded(extras[16010] - extras[16011]), rounded(extras[16011] + extras[16010]))
        amplitude = source.between(rounded(extras[16008] - extras[16009]), rounded(extras[16009] + extras[16008]))
        flares.append(Flare(angle, width, extras[16007], length, extras[16012], amplitude))
    return flares


HALF_PI = rounded(math.pi / 2.0)


@dataclass
class TextureMapping:
    around: float
    along: float
    twist: float
    offset: float


@dataclass
class Vertex:
    position: Vector
    tangent: Vector
    binormal: Vector
    texture: tuple[float, float]


def _around(frame: Matrix, angle: float, single: bool) -> Vector:
    c, s = rounded(math.cos(angle)), rounded(math.sin(angle))
    if single:
        return tuple(_dot(((frame[3 + i], c), (frame[6 + i], s)), True) for i in range(3))
    return tuple(rounded(s * frame[6 + i] + c * frame[3 + i]) for i in range(3))


def ring(
    section: CrossSection,
    segments: int,
    x: float,
    flares: list[Flare],
    texture: TextureMapping,
    *,
    single: bool = False,
) -> list[Vertex]:
    if single:
        return _ring_single(section, segments, x, flares, texture)
    step = rounded(_divide(1.0, segments))
    u = 0.0
    vertices = []
    frame, r = section.frame, section.radius
    for _ in range(segments + 1):
        angle = rounded(u * TWO_PI)
        coordinates = (
            rounded(x * texture.twist + rounded(u * texture.around)),
            rounded(texture.along * (x + texture.offset)),
        )
        normal = _around(frame, angle, False)
        tangent = _around(frame, rounded(HALF_PI + angle), False)
        binormal = (
            rounded(tangent[1] * normal[2] - tangent[2] * normal[1]),
            rounded(tangent[2] * normal[0] - tangent[0] * normal[2]),
            rounded(tangent[0] * normal[1] - tangent[1] * normal[0]),
        )
        total = 0.0
        for flare in flares:
            total = rounded(flare.at(angle, x) + total)
        scale = rounded(total + 1.0)
        if scale == 1.0:
            position = tuple(rounded(r * normal[i] + section.position[i]) for i in range(3))
        else:
            position = tuple(rounded((normal[i] * r) * scale + section.position[i]) for i in range(3))
        vertices.append(Vertex(position, tangent, binormal, coordinates))
        u = rounded(step + u)
    return vertices


def _ring_single(
    section: CrossSection, segments: int, x: float, flares: list[Flare], texture: TextureMapping
) -> list[Vertex]:
    """Fallout 3's ring: as `ring`, every step rounded to float."""
    step = rounded(_divide(1.0, segments))
    u = 0.0
    vertices = []
    frame, r = section.frame, section.radius
    for _ in range(segments + 1):
        angle = rounded(u * TWO_PI)
        coordinates = (
            rounded(rounded(u * texture.around) + rounded(x * texture.twist)),
            rounded(rounded(x + texture.offset) * texture.along),
        )
        normal = _around(frame, angle, True)
        tangent = _around(frame, rounded(HALF_PI + angle), True)
        binormal = _cross(tangent, normal, single=True)
        total = 0.0
        for flare in flares:
            total = rounded(flare.at(angle, x, single=True) + total)
        scale = rounded(total + 1.0)
        if scale == 1.0:
            position = tuple(rounded(rounded(r * normal[i]) + section.position[i]) for i in range(3))
        else:
            position = tuple(rounded(rounded(rounded(r * normal[i]) * scale) + section.position[i]) for i in range(3))
        vertices.append(Vertex(position, tangent, binormal, coordinates))
        u = rounded(step + u)
    return vertices


def ring_normals(rings: list[list[Vertex]], *, single: bool = False) -> list[Vector]:
    """Normals of one branch's vertices, from their neighbours around and along the branch."""
    normals = []
    last_section, segments = len(rings) - 1, len(rings[0]) - 1
    if segments == 0:
        return [(0.0, 0.0, 0.0)] * len(rings)  # the games read a neighbour that isn't there
    for k, vertices in enumerate(rings):
        for j in range(segments + 1):
            before = vertices[segments - 1 if j == 0 else j - 1].position
            after = vertices[1 if j == segments else j + 1].position
            around = _normalized(tuple(rounded(after[i] - before[i]) for i in range(3)), single=single)
            below = rings[k - 1 if k > 0 else k][j].position
            above = rings[k + 1 if k < last_section else k][j].position
            along = _normalized(tuple(rounded(above[i] - below[i]) for i in range(3)), single=single)
            normals.append(_cross(around, along, single=single))
    return normals


# Branch LOD: which branches' strips each LOD keeps.


def approximate_root(value: float) -> float:
    """The games' bit-trick square root: the float's bits halved, plus 0x1fc00000."""
    bits = struct.unpack("<i", struct.pack("<f", x87(value)))[0]
    return struct.unpack("<f", struct.pack("<i", ((bits >> 1) + 0x1FC00000) & 0xFFFFFFFF))[0]


def branch_weight(sections: list[CrossSection], *, single: bool = False) -> float:
    weight = 0.0
    for here, there in itertools.pairwise(sections):
        d = _difference(there.position, here.position, single)
        root = approximate_root(_dot(((d[1], d[1]), (d[0], d[0]), (d[2], d[2])), single))
        if single:
            weight = rounded(rounded(rounded(here.radius + there.radius) * root) + weight)
        else:
            weight = rounded((here.radius + there.radius) * root + weight)
    return weight


def branch_strip(first_vertex: int, segments: int, sections: int) -> list[int]:
    strip = []
    for row in range(sections - 1):
        start = first_vertex + row * (segments + 1)
        for j in range(segments + 1):
            strip += [start + j + segments + 1, start + j]
        strip += [start + segments + 1, start + segments + 1]
    return strip


def lod_branches(weights: list[float], lod: dict[int, object], keys: list[float]) -> list[list[int]]:
    """Branch indices whose strips each LOD keeps, in strip order. `keys`: the key of each branch."""
    total, largest = 0.0, 0.0
    for weight in weights:
        total = rounded(weight + total)
        largest = max(largest, weight)
    cut = rounded(1.0 - lod[9014])
    big = [i for i, weight in enumerate(weights) if cut * largest < weight]
    rest = [i for i in range(len(weights)) if i not in big]
    library_sort(rest, lambda a, b: keys[a] > keys[b])
    order = list(reversed(big)) + rest
    count = lod[9007]
    chosen = []
    for level in range(count):
        if count < 2:
            fraction = 1.0
        else:
            share = rounded(level / (count - 1))
            fraction = rounded((lod[9008] - lod[9012]) * share + lod[9012])
        target = rounded(fraction * total)
        kept, reached = [], 0.0
        for i in order:
            if not target > reached:
                break
            kept.append(i)
            reached = rounded(weights[i] + reached)
        chosen.append(kept)
    return chosen


# Growth order: the readings, spreads and direct uniform draws, as spt-growth-trace records them.

TraceRow = tuple[str, str, str, str, str]  # kind, level, tag, x or low, high: as in the oracle

MIN_LEAF_DISTANCE = 0.01  # a double
LEAF_TILT = 60.0
LEAF_PICK = 1_000_000.0
BLOSSOM_PICK = 100_000.0
ROCK_GROUP_PICK = 10_000.0
LEAF_MAP_DEFAULTS = {
    4001: (rounded(0.8), rounded(0.8), rounded(0.8)),
    4002: rounded(0.2),
    4004: (0.5, 1.0, 0.0),
    4005: (rounded(0.12), rounded(0.12), 0.0),
    4006: (10.0, 10.0, 0.0),
}


@dataclass
class GuidePoint:
    position: Vector
    frame: Matrix
    wind_weight: float
    wind_input: int


@dataclass
class Guide:
    """A frond branch, as the frond engine keeps it."""

    points: list[GuidePoint]
    length: float
    size: float = 0.0
    texture: int = 0
    offset: float = 0.0
    weight: float = 0.0
    key: float = 0.0


DEFAULT_LEAF_GROUPS = 3  # not in the file: an engine setting
LEAF_NORMAL_MINIMUM = 0.0001  # a double


@dataclass
class Leaf:
    centre: Vector
    entry: int  # 2 * leaf map + 1, or + 0 for the mirrored card
    group: int = 0
    shade: int = 255
    colour: int = 0  # bytes red, green, blue, alpha
    normal: Vector = (0.0, 0.0, 0.0)
    wind_weight: float = 0.0
    wind_input: int = 0


def pack_colour(colour: Vector, shade: int | None = None) -> int:
    if shade is not None:
        factor = rounded(shade / 255.0)
        colour = tuple(rounded(value * factor) for value in colour)
    channels = [int(min(max(value, 0.0), 1.0) * 255.0) for value in colour]
    return 0xFF000000 | channels[2] << 16 | channels[1] << 8 | channels[0]


def branch_colours(order: "GrowthOrder", dimming: float) -> list[int]:
    """Branch vertex colours with the branch dimming the games take from the tree record (0 in the file)."""
    colours: list[int] = []
    first_children = order.tree.levels[0][6010]
    step = rounded if order.single_precision else float
    for factor, x, level, count in order.ring_inputs:
        shade_start = factor
        if level == 0:
            if x == 0.0:
                shade_start = 0.0
            elif x >= first_children:
                shade_start = (
                    rounded(-first_children / step(1.0 - first_children)) if first_children != 1.0 else -math.inf
                )
            else:
                shade_start = 1.0
        shade = rounded(step(step(1.0 - shade_start) * x) + shade_start)
        if level == 0:
            shade = rounded(shade * shade)
        value = rounded(step(dimming * shade) + step(1.0 - dimming))
        colours += [pack_colour((value, value, value))] * count
    return colours


def unpack_colour(colour: int) -> Vector:
    return tuple(rounded(((colour >> shift) & 0xFF) / 255.0) for shift in (0, 8, 16))


def y_rotation(angle: float) -> Matrix:
    c, s = _cos_sin(angle)
    return (c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c)


FIRST_CHILD_LOW = rounded(0.85)  # float values, stored as doubles
FIRST_CHILD_HIGH = rounded(0.95)
BASE_RADIUS_LIMIT = rounded(0.85)


def _uniform_row(low: float, high: float) -> TraceRow:
    return ("uniform", "", "", float_bits(low), float_bits(high))


@dataclass(frozen=True)
class WindSettings:
    phase: float
    strength: float
    x: float  # 5004 x
    y: float  # 5004 y
    rate_y: float  # 8 · strength · y
    rate_x: float  # 180 · strength · x


def general_wind_settings(tree: Tree, phase: float = 0.0, *, single: bool = False) -> WindSettings:
    """The wind settings as Compute leaves them: 5004 x and y, strength 5005, and the two rates."""
    x, y, _ = tree.wind[5004]
    strength = tree.wind[5005]
    if single:
        rate_y, rate_x = rounded(rounded(strength * 8.0) * y), rounded(rounded(strength * 180.0) * x)
        return WindSettings(phase, strength, x, y, rate_y, rate_x)
    return WindSettings(phase, strength, x, y, rounded(strength * 8.0 * y), rounded(strength * 180.0 * x))


def set_wind_strength(
    settings: WindSettings,
    time: float,
    strength: float,
    previous_strength: float = -1.0,
    previous_phase: float = -1.0,
    *,
    single: bool = False,
) -> WindSettings:
    """SetWindStrength: new rates, and a phase moved so that phase + time · rate_y stays where it was.
    -1 stands for the settings' own strength or phase."""
    if previous_strength == -1.0:
        previous_strength = settings.strength
    if previous_phase == -1.0:
        previous_phase = settings.phase
    if single:
        r = rounded
        rate_y = r(r(strength * 8.0) * settings.y)
        rate_x = r(r(strength * 180.0) * settings.x)
        previous_rate = r(r(8.0 * previous_strength) * settings.y)
        phase = r(r(previous_phase + r(time * previous_rate)) - r(time * rate_y))
        return WindSettings(phase, strength, settings.x, settings.y, rate_y, rate_x)
    rate_y = rounded(strength * 8.0 * settings.y)
    rate_x = rounded(strength * 180.0 * settings.x)
    previous_rate = rounded(8.0 * previous_strength * settings.y)
    phase = rounded((previous_phase + time * previous_rate) - time * rate_y)
    return WindSettings(phase, strength, settings.x, settings.y, rate_y, rate_x)


def tree_wind_level(tree: Tree) -> int:
    """Field 11002; the game's tree starts with 1 when the file has no 11000 block."""
    return tree.properties.get(11002, 1)


def flare_seed(tree: Tree) -> int:
    """Field 16013; the game's tree starts with 444 when the file has none."""
    return tree.properties.get(16013, 444)


class GrowthOrder:
    def __init__(self, tree: Tree, *, single_precision: bool = False) -> None:
        self.tree = tree
        self.single_precision = single_precision  # Fallout 3's build: SSE, every step rounded to float
        self.parents: list[int | None] = []
        self.branch_xs: list[float] = []
        self.current: int | None = None
        self.leaves: list[Leaf] = []
        self.branch_leaves: list[Leaf] = []  # the current branch's, for collision mode 1
        self.leaf_groups = DEFAULT_LEAF_GROUPS
        self.wind_inputs: list[int] = []  # per branch: the input of its leaves' wind matrix
        self.fronds_grown: list[bool] = []  # per branch: grown as a frond guide, not as a branch
        self.guides: list[Guide] = []
        self.curves = [
            {
                tag: parse_curve(level[tag], single=single_precision)
                for tag in (*range(6000, 6008), 6017)
                if tag in level
            }
            for level in tree.levels
        ]
        self.rows: list[TraceRow] = []
        self.sections: list[list[CrossSection]] = []
        self.starts: list[BranchStart] = []
        self.branch_levels: list[int] = []
        self.vertices: list[Vertex] = []
        self.ring_inputs: list[tuple[float, float, int, int]] = []
        self.normals: list[Vector] = []
        self.branch_start: Callable[[int, int], BranchStart | None] = lambda level, index: None
        self.past_table = [FALLOUT3_PAST_TABLE] if single_precision else None

    def emit(self, row: TraceRow) -> None:
        self.rows.append(row)

    def uniform(self, low: float, high: float) -> float:
        self.emit(_uniform_row(low, high))
        return self.generator.uniform(low, high)

    def read(self, level: int, tag: int, x: float) -> float:
        self.emit(("reading", str(level), str(tag), float_bits(x), ""))
        if tag not in self.curves[level]:
            return 0.0
        return self.curves[level][tag].read(x, self.generator)

    def spread(self, level: int, tag: int, x: float) -> float:
        self.emit(("spread", str(level), str(tag), float_bits(x), ""))
        return self.curves[level][tag].spread(x, self.generator)

    def grow(self, seed: int) -> list[TraceRow]:
        properties = self.tree.properties
        self.generator = Generator(seed, self.past_table)
        size = self.uniform(rounded(properties[2006] - properties[2007]), rounded(properties[2006] + properties[2007]))
        self.generator = Generator(seed, self.past_table)
        self.library_random = LibraryRandom(flare_seed(self.tree), single=self.single_precision)
        self.next_wind_input = seed
        self.branch(0, seed, 0.0, size)
        return self.rows

    def branch(self, level: int, seed: int, x: float, size: float, start: BranchStart | None = None) -> None:
        start = start or BranchStart()
        start = self.branch_start(level, len(self.sections)) or start
        parent = self.enter(x, level)
        self.starts.append(start)
        self.branch_levels.append(level)
        frond = self.is_frond_level(level)
        flares = [] if frond else make_flares(self.tree.level_extras[level], self.library_random)
        values = self.tree.levels[level]
        length = rounded(self.read(level, 6004, x) * size)
        rotation = self.uniform(-180.0, 180.0)
        start_angle = self.read(level, 6007, x)
        gravity = self.read(level, 6001, x)
        radius = rounded(self.read(level, 6005, x) * size)
        texture = self.texture_mapping(level, seed, x, size, length=length, radius=radius, rotation=rotation)
        flexibility = self.read(level, 6002, x)
        base = rounded(self.read(level, 6006, 0.0) * radius)
        limit = start.parent_radius * BASE_RADIUS_LIMIT
        if start.parent_radius > 0.0 and base > limit:
            radius = rounded(limit)
        first_spread, second_spread = self.spread(level, 6000, 0.0), self.spread(level, 6000, 0.0)
        single = self.single_precision
        frame = self.turned_start(start, rotation, rounded(second_spread + start_angle), first_spread)
        sections = values[6009] + 1
        exponent = self.tree.level_extras[level][16002]
        made: list[CrossSection] = []
        rings: list[list[Vertex]] = []
        if sections < 2:
            self.end_without_sections(frond=frond, parent=parent)
            return
        distance = 0.0
        for k in range(sections):
            at = rounded(rounded(k / (sections - 1)) ** exponent) if k > 0 else 0.0
            step = rounded(rounded(at * length) - distance) if single else rounded(at * length - distance)
            section_radius = rounded(self.read(level, 6006, at) * radius)
            flex = rounded(self.read(level, 6003, at) * flexibility)
            frame = bend_toward_gravity(frame, gravity, self.read(level, 6017, at), single=single)
            if k > 0:
                first_spread, second_spread = self.spread(level, 6000, at), self.spread(level, 6000, at)
                frame = multiply(turn(second_spread, first_spread, first_in_double=single), frame, single=single)
                previous = made[-1]
                position = tuple(
                    rounded(previous.position[i] + rounded(previous.direction[i] * step)) for i in range(3)
                )
                distance = rounded(distance + step)
            else:
                position = start.position
            weight = self.wind_weight(level, start, flex, at)
            made.append(
                CrossSection(direction(frame, single=single), position, section_radius, frame, distance, weight)
            )
            if not frond:
                self.add_ring(rings, ring(made[-1], values[6008], at, flares, texture, single=single), start, at, level)
        self.finish_sections(made, rings, radius=radius, frond=frond, incoming_wind=start.wind_weight)
        self.children(level, seed, size, length, made=made, start=start)
        self.current = parent

    def end_without_sections(self, *, frond: bool, parent: int) -> None:
        self.sections.append([])
        self.fronds_grown.append(frond)
        self.current = parent

    def add_ring(self, rings: list[list[Vertex]], made: list[Vertex], start: BranchStart, x: float, level: int) -> None:
        rings.append(made)
        self.vertices += made
        self.ring_inputs.append((start.position_factor, x, level, len(made)))

    def turned_start(self, start: BranchStart, rotation: float, first: float, second: float) -> Matrix:
        """The parent's frame, rotated about the axis it hands over, then turned."""
        single = self.single_precision
        axis = transform(start.frame, start.axis, single=single)
        frame = multiply(axis_rotation(rotation, axis, single=single), start.frame, single=single)
        return multiply(turn(first, second), frame, single=single)

    def finish_sections(
        self, made: list[CrossSection], rings: list[list[Vertex]], *, radius: float, frond: bool, incoming_wind: float
    ) -> None:
        self.sections.append(made)
        self.fronds_grown.append(frond)
        if frond:
            self.add_guide(made, radius, incoming_wind)
        else:
            self.normals += ring_normals(rings, single=self.single_precision)

    @property
    def frond_curve(self) -> Curve:
        return parse_curve(self.tree.fronds[13005], single=self.single_precision)

    def is_frond_level(self, level: int) -> bool:
        fronds = self.tree.fronds
        return bool(fronds.get(13007)) and level >= fronds.get(13002, 0)

    def add_guide(self, sections: list[CrossSection], radius: float, incoming_wind: float) -> None:
        """A frond branch's guide: its sections, its length, its texture and size, and its weight."""
        level = self.branch_levels[self.current]
        keeps_wind = level <= tree_wind_level(self.tree) or self.tree.properties.get(22000)
        points = [
            GuidePoint(
                s.position, s.frame, s.wind_weight if keeps_wind else incoming_wind, self.wind_inputs[self.current]
            )
            for s in sections
        ]
        single = self.single_precision
        length = 0.0
        for here, there in itertools.pairwise(points):
            d = _difference(there.position, here.position, single)
            length = rounded(approximate_root(_squares(d, single)) + length)
        guide = Guide(points, length)
        textures = self.tree.frond_textures
        if not textures:
            guide.size = rounded(length * 0.5)
        else:
            guide.texture = (int(self.uniform(0.0, BLOSSOM_PICK)) % len(textures)) & 0xFF
            texture = textures[guide.texture]
            half = rounded(texture.get(14003, 0.5) * length) if single else texture.get(14003, 0.5) * length
            guide.size = rounded(half * 0.5)
            guide.size = rounded(texture.get(14004, 1.0) * guide.size)
            guide.offset = self.uniform(texture.get(14005, 0.0), texture.get(14006, 0.0))
            if (len(self.guides) + 1) & 1:
                guide.offset = -guide.offset
        guide.weight = rounded(radius * length)
        self.guides.append(guide)

    def enter(self, x: float, level: int) -> int | None:
        """Make the next branch current; return the one it grows on."""
        parent, self.current = self.current, len(self.starts)
        self.parents.append(parent)
        self.branch_xs.append(x)
        if level == tree_wind_level(self.tree):
            self.wind_inputs.append(self.next_wind_input)
            self.next_wind_input += 1
        else:
            self.wind_inputs.append(self.wind_inputs[parent] if parent is not None else self.next_wind_input)
        return parent

    def wind_weight(self, level: int, start: BranchStart, flex: float, at: float) -> float:
        wind_level = tree_wind_level(self.tree)
        if level < wind_level:
            return 1.0
        single = self.single_precision
        if level == wind_level:
            return rounded(1.0 - (rounded(flex * at) if single else flex * at))
        if self.tree.properties.get(22000):
            return _lerp(start.wind_weight, 0.0, flex, single)
        return 0.0

    def texture_mapping(
        self, level: int, seed: int, x: float, size: float, *, length: float, radius: float, rotation: float
    ) -> TextureMapping:
        values, extras = self.tree.levels[level], self.tree.level_extras[level]
        if self.single_precision:
            r = rounded
            return TextureMapping(
                values[6013] if values[6015] else r(r(values[6013] * radius) * TWO_PI),
                values[6014] if values[6016] else r(r(length / size) * values[6014]),
                -extras[15003] if seed & 1 else extras[15003],
                r(r(rotation + 0.5) + x) if extras[15002] else 0.0,
            )
        return TextureMapping(
            values[6013] if values[6015] else rounded(values[6013] * radius * TWO_PI),
            values[6014] if values[6016] else rounded(length / size * values[6014]),
            -extras[15003] if seed & 1 else extras[15003],
            rounded(rotation + 0.5 + x) if extras[15002] else 0.0,
        )

    def child_start(
        self, level: int, made: list[CrossSection], start: BranchStart, along: float, x: float
    ) -> BranchStart:
        single = self.single_precision
        index = next((j - 1 for j in range(1, len(made)) if made[j].distance > along), 0)
        here, there = made[index], made[index + 1]
        if single:
            fraction = rounded(rounded(along - here.distance) / rounded(there.distance - here.distance))
        else:
            fraction = rounded((along - here.distance) / (there.distance - here.distance))
        position = tuple(_lerp(here.position[i], there.position[i], fraction, True) for i in range(3))
        wind_weight = start.wind_weight
        if level == tree_wind_level(self.tree) or self.tree.properties.get(22000):
            wind_weight = _lerp(here.wind_weight, there.wind_weight, fraction, single)
        radius = _lerp(here.radius, there.radius, fraction, single)
        factor = _lerp(start.position_factor, 1.0, x, single)
        if level + 1 <= 1:
            factor = rounded(factor * factor)
        return BranchStart(position, here.frame, here.direction, wind_weight, radius, factor)

    def children(
        self, level: int, seed: int, size: float, length: float, *, made: list[CrossSection], start: BranchStart
    ) -> None:
        values = self.tree.levels[level]
        first, last = values[6010], values[6011]
        if self.single_precision:
            count = _truncated(rounded(rounded(values[6012] / size) * length))
        else:
            count = _truncated(values[6012] / size * length)
        leaves = level + 1 >= len(self.tree.levels) - 1
        if leaves and self.tree.leaf_cards is not None:
            return
        for child in range(count):
            if leaves:
                low, high = first, last
            else:
                seed = _int32(seed + 3)
                self.generator = Generator(seed, self.past_table)
                low, high = first, last
                if child == 0:
                    low = _lerp(first, last, FIRST_CHILD_LOW, self.single_precision)
                    high = _lerp(first, last, FIRST_CHILD_HIGH, self.single_precision)
            position = self.uniform(low, high)
            x = self.share_between(first, last, position)
            if leaves:
                self.leaf(level + 1, x, size, self.child_start(level, made, start, rounded(position * length), x))
            else:
                self.generator = Generator(seed, self.past_table)
                self.uniform(0.0, 100.0)
                self.branch(
                    level + 1, seed, x, size, self.child_start(level, made, start, rounded(position * length), x)
                )
        if leaves:
            self.branch_leaves.clear()

    def share_between(self, first: float, last: float, position: float) -> float:
        if first == last:
            return 1.0
        if self.single_precision:
            return rounded(rounded(position - first) / rounded(last - first))
        return rounded((position - first) / (last - first))

    def leaf(self, level: int, x: float, size: float, at: BranchStart) -> None:
        """One leaf of the current branch; `at`: the point, frame and direction where it grows."""
        distance = rounded(self.read(level, 6004, x) * size)
        distance = rounded(_divide(distance, self.tree.levels[level][6009]))
        # Not a number: Oblivion takes the minimum, Fallout 3 keeps it.
        too_near = distance < MIN_LEAF_DISTANCE if self.single_precision else not distance > MIN_LEAF_DISTANCE
        distance = rounded(MIN_LEAF_DISTANCE) if too_near else distance
        angle = self.uniform(-180.0, 180.0)
        single = self.single_precision
        axis = transform(at.frame, at.axis, single=single)
        frame = multiply(axis_rotation(angle, axis, single=single), at.frame, single=single)
        outward = direction(multiply(y_rotation(LEAF_TILT), frame, single=single), single=single)
        centre = tuple(rounded(at.position[i] + rounded(outward[i] * distance)) for i in range(3))
        outward = _normalized(tuple(rounded(centre[i] - at.position[i]) for i in range(3)), single=single)
        base = self.sections[self.leaf_ancestor(self.current)][0].position
        from_base = _normalized(tuple(rounded(centre[i] - base[i]) for i in range(3)), single=single)
        self.place_leaf(centre, x, outward, from_base, at.wind_weight)

    def leaf_ancestor(self, branch: int) -> int:
        """The branch 3001 levels up, or `branch` itself when the tree isn't that deep."""
        ancestor: int | None = branch
        for _ in range(self.tree.leaf.get(3001, 0)):
            ancestor = self.parents[ancestor]
            if ancestor is None:
                return branch
        return ancestor

    def depth(self, branch: int | None) -> float:
        """0 for the trunk and its children's parent chain end; grows toward 1 out along the branches."""
        if branch is None or self.parents[branch] is None:
            return 0.0
        inner = self.depth(self.parents[branch])
        return rounded((1.0 - inner) * self.branch_xs[branch] + inner)

    def leaf_shading(self, branch: int, x: float) -> float:
        data = self.tree.leaf
        if not data.get(3009):
            return 1.0
        d = self.depth(branch)
        t = rounded((1.0 - d) * x + d)
        cube = rounded(t * t * t)
        return rounded(cube + rounded(1.0 - data.get(3010, 0.0)) * (1.0 - cube))

    def blossom(self, branch: int, x: float) -> bool:
        data = self.tree.leaf
        value = x if data.get(3001, 0) else self.branch_xs[branch]
        if not data.get(3000, 0.0) < value:
            return False
        return not data.get(3002, 0.0) < self.uniform(0.0, 1.0)

    def place_leaf(self, centre: Vector, x: float, outward: Vector, from_base: Vector, wind_weight: float) -> None:
        data, maps = self.tree.leaf, self.tree.leaf_maps
        if not maps:
            return
        blossoms = [entry for i, m in enumerate(maps) if m.get(4000) for entry in (2 * i, 2 * i + 1)]
        others = [entry for i, m in enumerate(maps) if not m.get(4000) for entry in (2 * i, 2 * i + 1)]
        branch = self.current
        if blossoms and self.blossom(branch, x):
            choices, scale = blossoms, BLOSSOM_PICK
        else:
            choices, scale = others, LEAF_PICK
        if not choices:
            return
        entry = choices[_low_half(self.uniform(0.0, scale)) % len(choices) if len(choices) > 1 else 0]
        leaf_map = maps[entry // 2]
        mode = data.get(3008, 0)
        if mode in (1, 2):
            others_placed = self.branch_leaves if mode == 1 else self.leaves
            width, height = leaf_size(self.tree, entry)
            reach = rounded(data.get(3007, 0.0) * max(width, height))
            near = rounded if self.single_precision else float
            for placed in others_placed:
                if all(near(placed.centre[i] - reach) < centre[i] < near(placed.centre[i] + reach) for i in range(3)):
                    return
        group = _remainder(_truncated(self.uniform(0.0, ROCK_GROUP_PICK)), self.leaf_groups)
        shade = int(self.leaf_shading(branch, x) * 255.0) & 0xFF
        variance = leaf_map.get(4002, LEAF_MAP_DEFAULTS[4002])
        normal = from_base
        if not approximate_root(_dot(zip(outward, outward, strict=True), self.single_precision)) < LEAF_NORMAL_MINIMUM:
            normal = tuple(
                rounded(from_base[i] + rounded(rounded(outward[i] - from_base[i]) * variance)) for i in range(3)
            )
        offset = self.uniform(-variance, variance)
        base_colour = leaf_map.get(4001, LEAF_MAP_DEFAULTS[4001])
        colour = tuple(rounded(base_colour[i] + offset) for i in range(3))
        leaf = Leaf(
            centre,
            entry,
            group,
            shade,
            pack_colour(colour, shade),
            _normalized(normal, single=self.single_precision),
            wind_weight,
            self.wind_inputs[branch],
        )
        self.leaves.append(leaf)
        if mode == 1:
            self.branch_leaves.append(leaf)


# Leaf LOD: each level merges pairs of near leaves of the level before.

LEAF_LOD_REACH_FACTOR = 10.0  # a double
FLOAT_MAX = struct.unpack("<f", bytes.fromhex("ffff7f7f"))[0]
NO_LEAF_MAP_REACH = 10.0
DEFAULT_MERGE_SHARE = rounded(0.1)  # stands in for 9010 = 0
TEXCOORDS = (0.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0)


def leaf_size(tree: Tree, entry: int) -> tuple[float, float]:
    leaf_map = tree.leaf_maps[entry // 2]
    if tree.properties[2006] <= 0.0:
        return leaf_map.get(4006, LEAF_MAP_DEFAULTS[4006])[:2]
    size = leaf_map.get(4005, LEAF_MAP_DEFAULTS[4005])
    return rounded(size[0] * tree.properties[2006]), rounded(size[1] * tree.properties[2006])


def leaf_origin(tree: Tree, entry: int) -> Vector:
    return tree.leaf_maps[entry // 2].get(4004, LEAF_MAP_DEFAULTS[4004])


def leaf_lod_reach(tree: Tree) -> float:
    reach = -1.0
    for i in range(len(tree.leaf_maps)):
        candidate = tree.leaf.get(3007, 0.0) * max(leaf_size(tree, 2 * i))
        if reach < candidate:
            reach = rounded(candidate)
    if reach == -1.0:
        reach = NO_LEAF_MAP_REACH
    return rounded(reach * LEAF_LOD_REACH_FACTOR)


def leaf_lod_scale(tree: Tree, level: int) -> float:
    return 1.0 if level == 0 else rounded(level * tree.lod.get(9009, 0.5) + 1.0)


def pair_leaves(leaves: list[Leaf], reach: float, *, single: bool = False) -> list[tuple[Leaf, Leaf]]:
    """Each leaf with its nearest later leaf inside `reach`; the search stops at a leaf already taken."""
    taken = [False] * len(leaves)
    pairs = []
    for i, leaf in enumerate(leaves):
        best, partner = FLOAT_MAX, None
        for j in range(i + 1, len(leaves)):
            if taken[j]:
                break
            a, b = leaf.centre, leaves[j].centre
            if single:
                gap = [rounded(b[k] - a[k]) for k in range(3)]
                squared = _dot(zip(gap, gap, strict=True), True)
            else:
                squared = rounded(
                    ((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])) + (b[2] - a[2]) * (b[2] - a[2])
                )
            distance = approximate_root(squared)
            if distance < reach and distance < best:
                best, partner = distance, j
        if partner is not None:
            taken[partner] = True
            pairs.append((leaf, leaves[partner]))
    return pairs


def merge_leaves(tree: Tree, first: Leaf, second: Leaf, scale: float, *, single: bool = False) -> Leaf:
    total = [rounded(second.centre[i] + first.centre[i]) for i in range(3)]
    height = leaf_size(tree, first.entry)[1]
    above_middle = leaf_origin(tree, first.entry)[1] - 0.5
    if single:
        lift = rounded(rounded(rounded(height * scale) * 0.5) * rounded(above_middle))
    else:
        lift = rounded(height * scale * 0.5 * above_middle)
    centre = (rounded(total[0] * 0.5), rounded(total[1] * 0.5), rounded(lift + rounded(total[2] * 0.5)))
    a, b = unpack_colour(first.colour), unpack_colour(second.colour)
    colour = pack_colour(tuple(rounded(rounded(a[i] + b[i]) * 0.5) for i in range(3)))
    return Leaf(
        centre, first.entry, first.group, first.shade, colour, first.normal, first.wind_weight, first.wind_input
    )


def _leaf_of_card(card: dict[int, object]) -> Leaf:
    return Leaf(
        centre=card.get(7015, (0.0, 0.0, 0.0)),
        entry=card.get(7011, 0),
        group=card.get(7007, 0),
        shade=card.get(7008, 0),
        colour=struct.unpack("<I", card[7006][:4])[0] if 7006 in card else 0xFFFFFFFF,
        normal=card.get(7010, (0.0, 0.0, 0.0)),
        wind_weight=rounded(card.get(7012, 0) / 255.0),
        wind_input=card.get(7013, 0),
    )


def leaf_lods(order: GrowthOrder) -> list[list[Leaf]]:
    """The leaves of each leaf LOD; the merge draws continue the generator where growth left it."""
    tree = order.tree
    if tree.leaf_cards is not None:
        count = max(tree.lod[9011], 0)
        given = [*tree.leaf_cards, *([] for _ in range(count))][:count]
        return [[_leaf_of_card(card) for card in cards] for cards in given]
    reach = leaf_lod_reach(tree)
    share = tree.lod.get(9010, 0.0) or DEFAULT_MERGE_SHARE
    count = tree.lod.get(9011, 1)
    if count == 0:
        return []
    levels = [order.leaves]
    for level in range(1, count):
        scale = leaf_lod_scale(tree, level)
        merged = []
        for first, second in pair_leaves(levels[-1], reach, single=order.single_precision):
            if share < order.uniform(0.0, 1.0):
                merged.append(merge_leaves(tree, first, second, scale, single=order.single_precision))
        levels.append(merged)
    return levels


def leaf_corners(tree: Tree, entry: int, scale: float, *, single: bool = False) -> tuple[float, ...]:
    """The card's four corners as (0, x, y, 0), counter-clockwise from the upper right."""
    width, height = leaf_size(tree, entry)
    origin = leaf_origin(tree, entry)
    across = origin[0] if entry & 1 else rounded(1.0 - origin[0])
    if single:
        r = rounded
        right = r(r(r(1.0 - across) * scale) * width)
        top = r(r(r(1.0 - origin[1]) * scale) * height)
        left = r(-r(r(across * width) * scale))
        bottom = r(-r(r(origin[1] * height) * scale))
        return (0.0, right, top, 0.0, 0.0, left, top, 0.0, 0.0, left, bottom, 0.0, 0.0, right, bottom, 0.0)
    right = rounded((1.0 - across) * scale * width)
    top = rounded((1.0 - origin[1]) * scale * height)
    left = rounded(-(across * width * scale))
    bottom = rounded(-(origin[1] * height * scale))
    return (0.0, right, top, 0.0, 0.0, left, top, 0.0, 0.0, left, bottom, 0.0, 0.0, right, bottom, 0.0)


def branch_lod_keys(order: GrowthOrder, weights: list[float]) -> list[float]:
    """The LOD key of each branch: draws for the branches that aren't big, in branch order."""
    lod = order.tree.lod
    largest = max(weights, default=0.0)
    cut = rounded(1.0 - lod[9014])
    r = rounded if order.single_precision else float
    keys = list(weights)
    for i, weight in enumerate(weights):
        if not r(cut * largest) < weight:
            u = order.uniform(0.0, lod.get(9013, 0.0))
            keys[i] = max(rounded(r(r(1.0 - u) * weight) + r(largest * u)), 0.0)
    return keys


BOX_CENTRE = (0.5, 0.5, 0.5)  # the tree's box when lighting runs on the first compute: (0, 0, 0) to (1, 1, 1)
NO_LIGHT_POSITION = (0.0, 0.0, 0.0)


@dataclass
class Light:
    """One of the engine's 8 lights, as the games store it (16 floats)."""

    position: Vector  # or direction, when not positional
    diffuse: Vector
    specular: Vector
    unused: Vector = (1.0, 1.0, 1.0)
    positional: float = 1.0
    attenuation: Vector = (1.0, 0.0, 0.0)  # constant, linear, quadratic


def _light_sum(tree: Tree, leaf: Leaf, lights: list[Light], single: bool) -> tuple[Vector, Vector]:
    """The lit colour by the lights that are on, and the position of the one facing the leaf most."""
    material = tree.lighting.get(8005, (0.0,) * 13)
    ambient = tree.lighting.get(8006, 0.0)
    colour = unpack_colour(leaf.colour)
    best, brightest = -1.0, NO_LIGHT_POSITION
    total = [0.0, 0.0, 0.0]
    for light in lights:
        towards = light.position
        if light.positional != 0.0:
            towards = tuple(rounded(light.position[i] - leaf.centre[i]) for i in range(3))
        towards = _normalized(towards, single=single)
        n = leaf.normal
        facing = _dot(((n[2], towards[2]), (towards[0], n[0]), (n[1], towards[1])), single)
        if best < facing:
            best, brightest = facing, light.position
        facing = max(facing, 0.0)
        level = rounded(ambient + (rounded(rounded(1.0 - ambient) * facing) if single else (1.0 - ambient) * facing))
        specular = tuple(rounded(light.specular[i] * material[3 + i]) for i in range(3))
        gain = 1.0
        if light.positional != 0.0:
            d = [rounded(light.position[i] - leaf.centre[i]) for i in range(3)]
            r = approximate_root(_squares(d, single))
            a0, a1, a2 = light.attenuation
            if single:
                denominator = rounded(rounded(rounded(rounded(a2 * r) * r) + a0) + rounded(r * a1))
            else:
                denominator = rounded(a2 * r * r + a0 + r * a1)
            if denominator != 0.0:
                gain = rounded(1.0 / denominator)
        triples = (
            (colour[0], level, light.diffuse[0]),
            (light.diffuse[1], level, colour[1]),
            (level, light.diffuse[2], colour[2]),
        )
        if single:
            lit = tuple(rounded(rounded(a * b) * c) for a, b, c in triples)
        else:
            lit = tuple(rounded(a * b * c) for a, b, c in triples)
        for i in range(3):
            total[i] = rounded(rounded(rounded(gain * rounded(lit[i] + specular[i])) + material[9 + i]) + total[i])
    return tuple(total), brightest


def light_leaf(tree: Tree, leaf: Leaf, lights: list[Light] | None = None, *, single: bool = False) -> int:
    """A leaf's colour after static lighting by the engine's lights that are on (none by default)."""
    lights = lights or []
    flags = tree.lighting.get(8007, 0)
    total, brightest = _light_sum(tree, leaf, lights, single)
    colour = leaf.colour
    if flags & 1:
        colour = pack_colour(total)
    if flags & 2:
        towards_leaf = _normalized(tuple(rounded(leaf.centre[i] - BOX_CENTRE[i]) for i in range(3)), single=single)
        towards_light = _normalized(tuple(rounded(brightest[i] - BOX_CENTRE[i]) for i in range(3)), single=single)
        cosine = rounded(math.cos(_angle_to(towards_leaf, towards_light, single=single)))
        half = rounded((rounded(cosine + 1.0) if single else cosine + 1.0) * 0.5)
        ambient = tree.lighting.get(8006, 0.0)
        level = rounded(ambient + (rounded(half * rounded(1.0 - ambient)) if single else half * (1.0 - ambient)))
        colour = pack_colour(tuple(rounded(level * value) for value in unpack_colour(colour)), leaf.shade)
    return colour


def leaf_texcoords(tree: Tree, entry: int, *, flip: bool = False) -> tuple[float, ...]:
    quads = tree.composite.get(10002) or []
    if entry // 2 >= len(quads):
        return TEXCOORDS
    q = tuple(-value if flip and index % 2 else value for index, value in enumerate(quads[entry // 2]))
    return q if entry % 2 == 0 else (q[2], q[1], q[0], q[3], q[6], q[5], q[4], q[7])


ALPHA_TEST = 84.0  # the games' leaf alpha-test value, a setting of theirs
OPAQUE = 255.0


def lod_level(distance_squared: float, near: float, far: float) -> float:
    """The tree's LOD level from the squared camera distance: 1 at `near` or closer, 0 at `far` or beyond."""
    level = rounded(1.0 - (approximate_root(rounded(distance_squared)) - near) / (far - near))
    return min(max(level, 0.0), 1.0)


HALF_FADE_OFFSET = 0.5


def lod_mode(tree: Tree) -> tuple[int, float]:
    """9002 and the fade offset as the games keep them after loading: 9002 = 2 becomes 1 with offset 0.5."""
    mode, offset = tree.lod.get(9002, 1), tree.properties.get(16014, 0.0)
    return (1, HALF_FADE_OFFSET) if mode == 2 else (mode, offset)


def _fade(
    lod: dict[int, object], level: float, count: int, offset: float, single: bool = False
) -> list[tuple[int, float]]:
    """The games' fade between two LODs of `count`: one (LOD, alpha), or two while fading."""
    r = rounded if single else float
    far = r(1.0 - level)
    step = rounded(1.0 / count)
    position = rounded(far / step)
    near = int(position)
    if rounded(position - near) >= 0.5:
        near += 1
    distance = rounded(far - r(near * step))
    width = lod.get(9003, rounded(0.07))
    if near in (0, count) or width < abs(distance):
        return [(min(int(r(far * count)), count - 1), ALPHA_TEST)]
    blend = rounded(1.0 - r(_divide(r(width - distance), r(width + width))))
    spread = r(1.0 - offset)
    chosen = []
    for index, part in (
        (near - 1, rounded(1.0 - r(_divide(r(blend - offset), spread)))),
        (near, rounded(_divide(blend, spread))),
    ):
        shown = rounded(1.0 - part) if part < 1.0 else 0.0  # not a number counts as 1
        fade = rounded(_power(shown, lod.get(9004, rounded(0.7))))
        chosen.append((index, rounded(r(fade * (OPAQUE - ALPHA_TEST)) + ALPHA_TEST)))
    return chosen


def leaf_lod_choice(
    tree: Tree, level: float, *, billboard: bool = False, single: bool = False
) -> list[tuple[int, float]]:
    """The leaf LODs to draw at `level`, each with its alpha-test value: one, or two while fading.
    `billboard`: the engine counts its billboard as one more LOD."""
    lod = tree.lod
    count = lod.get(9011, 1)
    total = count + (1 if billboard else 0)
    mode, offset = lod_mode(tree)
    if mode == 3:
        return [(0, ALPHA_TEST)]
    if mode != 1:
        far = rounded(rounded(1.0 - level) * total) if single else (1.0 - level) * total
        index = round(far)  # to nearest, ties to even, as the x87 and SSE round
        if index == total:
            index -= 1
        return [(index, ALPHA_TEST)] if index < count else []
    return [(index, alpha) for index, alpha in _fade(lod, level, total, offset, single) if 0 <= index < count]


def _part_lod(level: float, count: int, single: bool) -> int:
    index = int(rounded(rounded(1.0 - level) * count) if single else (1.0 - level) * count)
    return index - 1 if index == count else index


def branch_and_frond_choice(
    tree: Tree, level: float, frond_count: int, *, billboard: bool = False, single: bool = False
) -> tuple[tuple[int, float], tuple[int, float]]:
    """The branch LOD and the frond LOD at `level`, each with its alpha-test value; LOD -1 draws nothing."""
    alpha, hidden = ALPHA_TEST, False
    if billboard:
        total = tree.lod.get(9011, 1) + 1
        first, alpha = _fade(tree.lod, level, total, lod_mode(tree)[1], single)[0]
        if first == total - 1:
            alpha, hidden = OPAQUE, True
        elif first != total - 2:
            alpha = ALPHA_TEST
    branch = -1 if hidden else _part_lod(level, tree.lod.get(9007, 1), single)
    frond = -1 if hidden else _part_lod(level, frond_count, single)
    return (branch, alpha), (frond, alpha)


def leaf_wind_phases(order: GrowthOrder) -> list[float]:
    """One draw per leaf group, after the leaf LODs: the groups' wind phases."""
    return [order.uniform(0.0, ROCK_GROUP_PICK) for _ in range(order.leaf_groups)]


def leaf_wind_matrix(leaf: Leaf, start: int, count: int) -> int:
    """A leaf's wind matrix: the low byte of its input, modulo the engine's matrix count, from its first."""
    return (leaf.wind_input & 0xFF) % count + start


def leaf_arrays(
    order: GrowthOrder, leaves: list[Leaf], level: int, lights: list[Light] | None = None
) -> dict[str, bytes]:
    """The per-leaf arrays the games hand out for one leaf LOD; `lights`: the engine's lights that are on."""
    tree = order.tree
    scale = leaf_lod_scale(tree, level)
    dynamic = tree.lighting.get(8004) != 1

    def corners(entry: int) -> tuple[float, ...]:
        return leaf_corners(tree, entry, scale, single=order.single_precision)

    lit = tree.lighting.get(8004) == 1
    single = order.single_precision
    colours = [light_leaf(tree, leaf, lights, single=single) if lit else leaf.colour for leaf in leaves]
    return {
        "entries": bytes(leaf.entry for leaf in leaves),
        "cards": bytes((order.leaf_groups * leaf.entry + leaf.group) & 0xFF for leaf in leaves),
        "centres": b"".join(struct.pack("<3f", *leaf.centre) for leaf in leaves),
        "texcoords": b"".join(struct.pack("<8f", *leaf_texcoords(tree, leaf.entry)) for leaf in leaves),
        "corners": b"".join(
            struct.pack("<16f", *corners((order.leaf_groups * leaf.entry + leaf.group) // order.leaf_groups))
            for leaf in leaves
        ),
        "colours": b"".join(struct.pack("<I", colour) for colour in colours),
        "normals": b"".join(struct.pack("<3f", *leaf.normal) for leaf in leaves) if dynamic else b"",
        "binormals": struct.pack("<3f", X87_NAN, X87_NAN, X87_NAN) * len(leaves) if dynamic else b"",
        "tangents": b"".join(struct.pack("<3f", *leaf.normal) for leaf in leaves) if dynamic else b"",
        "wind_weights": b"".join(struct.pack("<f", rounded(1.0 - leaf.wind_weight)) for leaf in leaves),
    }


def frond_lods(order: GrowthOrder) -> list[list[Guide]]:
    """The guides each frond LOD draws, in order; key draws continue the generator after the leaf LODs."""
    fronds = order.tree.fronds
    r = rounded if order.single_precision else float
    guides = list(order.guides)
    total, largest = 0.0, 0.0
    for guide in guides:
        total = rounded(guide.weight + total)
        largest = max(largest, guide.weight)
    squared = rounded(largest * largest)
    big, rest = [], []
    for guide in guides:
        if guide.weight <= r(r(1.0 - fronds.get(13013, 0.0)) * largest):
            u = order.uniform(0.0, fronds.get(13012, 0.0))
            guide.key = rounded(r(r(1.0 - u) * guide.weight) + rounded(squared * u))
            rest.append(guide)
        else:
            big.append(guide)
    library_sort(rest, lambda a, b: a.key > b.key)
    ordered = list(reversed(big)) + rest
    count = fronds.get(13009, 1)
    levels = []
    for level in range(count):
        if count == 1:
            share = fronds.get(13010, 1.0)
        else:
            fraction = rounded(level / (count - 1))
            spread = r(r(fronds.get(13011, 0.0) - fronds.get(13010, 1.0)) * fraction)
            share = rounded(spread + fronds.get(13010, 1.0))
        kept, reached = [], 0.0
        if 0.0 < r(share * total):
            for guide in ordered:
                if not reached <= r(share * total):
                    break
                reached = rounded(guide.weight + reached)
                kept.append(guide)
        levels.append(kept)
    return levels


def leaf_reach(tree: Tree, leaf_map: int, *, single: bool = False) -> float:
    """The largest approximate distance from a leaf map's card pivot to its corners."""
    width, height = leaf_size(tree, 2 * leaf_map)
    origin = leaf_origin(tree, 2 * leaf_map)
    px, py = rounded(origin[0] * width), rounded(origin[1] * height)

    def root(a: float, b: float) -> float:
        return approximate_root(_dot(((a, a), (b, b), (0.0, 0.0)), single))

    right, top = (rounded(width - px), rounded(height - py)) if single else (width - px, height - py)
    reach = 0.0
    for candidate in (root(-py, -px), root(right, -py), root(right, top), root(top, -px)):
        reach = max(reach, candidate)
    return reach


def tree_bounds(order: GrowthOrder, leaf_levels: list[list[Leaf]]) -> tuple[float, ...]:
    """Min x, y, z, max x, y, z over branch vertices and each leaf of each LOD widened by its card's
    reach, then twice the largest approximate horizontal distance of the box's corners."""
    points = [vertex.position for vertex in order.vertices]
    for leaves in leaf_levels:
        for leaf in leaves:
            reach = leaf_reach(order.tree, leaf.entry // 2, single=order.single_precision)
            x, y, z = leaf.centre
            points += [
                (rounded(x + reach), y, z),
                (rounded(x - reach), y, z),
                (x, rounded(y + reach), z),
                (x, rounded(y - reach), z),
                (x, y, rounded(z + reach)),
                (x, y, rounded(z - reach)),
            ]
    low = [min(p[i] for p in points) for i in range(3)]
    high = [max(p[i] for p in points) for i in range(3)]

    def corner(a: float, b: float) -> float:
        return approximate_root(_dot(((a, a), (b, b), (0.0, 0.0)), order.single_precision))

    radius = corner(low[1], low[0])
    for candidate in (corner(high[1], low[0]), corner(low[1], high[0]), corner(high[0], high[1])):
        radius = max(candidate, radius)
    return (*low, *high, rounded(radius + radius))


def _project_on_axis(point: Vector, centre: Vector, half: float, axis: Vector, single: bool) -> float:
    low = [rounded(centre[i] - rounded(half * axis[i])) for i in range(3)]
    high = [rounded(rounded(half * axis[i]) + centre[i]) for i in range(3)]
    foot = low
    if low != high:
        along = _normalized(tuple(rounded(high[i] - low[i]) for i in range(3)), single=single)
        offset = [rounded(point[i] - low[i]) for i in range(3)]
        t = _dot(zip(offset, along, strict=True), single)
        foot = [rounded(low[i] + rounded(t * along[i])) for i in range(3)]
    e = _difference(foot, low, single)
    distance = approximate_root(_squares(e, single))
    return rounded(distance / (rounded(half + half) if single else half + half))


def self_shadow_coordinates(
    points: list[Vector],
    bounds: tuple[float, ...],
    shadow: dict[int, object],
    *,
    single: bool = False,
    rectangle: tuple[float, ...] | None = None,
    flip: bool = False,
) -> list[float]:
    """Each point's (u, v) on the self-shadow map: its place along 18002 and 18003 across the tree's box.
    `rectangle`: 20005, the part of a larger texture they are mapped into. `flip`: the games' setting."""
    low, high = bounds[:3], bounds[3:6]
    d = _difference(high, low, single)
    half = rounded(approximate_root(_dot(((d[1], d[1]), (d[0], d[0]), (d[2], d[2])), single)) * 0.5)
    centre = tuple(rounded(rounded(high[i] + low[i]) * 0.5) for i in range(3))
    coordinates = []
    for point in points:
        coordinates += [
            _project_on_axis(point, centre, half, shadow[18002], single),
            _project_on_axis(point, centre, half, shadow[18003], single),
        ]
    if rectangle:
        spans = ((rectangle[2], rectangle[0]), (rectangle[5], rectangle[1]))
        coordinates = [_lerp(*spans[i % 2], value, single) for i, value in enumerate(coordinates)]
    return [-value if flip and i % 2 else value for i, value in enumerate(coordinates)]


def branch_wind_arrays(order: GrowthOrder, start: int, count: int) -> tuple[list[float], bytes]:
    """Per branch vertex: 1 - the section's wind weight (the branch's incoming weight above the wind
    level with 22000 off), and the wind matrix of the branch's input, as the engine's settings place it."""
    tree = order.tree
    wind_level = tree_wind_level(tree)
    weights: list[float] = []
    matrices = bytearray()
    for index, (level, sections) in enumerate(zip(order.branch_levels, order.sections, strict=True)):
        if order.fronds_grown[index]:
            continue
        ring = tree.levels[level][6008] + 1
        own = level <= wind_level or tree.properties.get(22000)
        for section in sections:
            weight = section.wind_weight if own else order.starts[index].wind_weight
            weights += [rounded(1.0 - weight)] * ring
            matrices += bytes([(order.wind_inputs[index] & 0xFF) % count + start]) * ring
    return weights, bytes(matrices)


SORT_INSERTION_LIMIT = 32


class _LibrarySort:
    """The games' C++ library sort: introsort, so equal items end up where the games put them."""

    def __init__(self, items: list, before: Callable[[object, object], bool]) -> None:
        self.items, self.before = items, before

    def swap(self, a: int, b: int) -> None:
        self.items[a], self.items[b] = self.items[b], self.items[a]

    def median3(self, a: int, b: int, c: int) -> None:
        items, before = self.items, self.before
        if before(items[b], items[a]):
            self.swap(a, b)
        if before(items[c], items[b]):
            self.swap(b, c)
            if before(items[b], items[a]):
                self.swap(a, b)

    def median(self, first: int, mid: int, last: int) -> None:
        if last - first > 40:
            step = (last - first + 1) // 8
            self.median3(first, first + step, first + 2 * step)
            self.median3(mid - step, mid, mid + step)
            self.median3(last - 2 * step, last - step, last)
            self.median3(first + step, mid, last - step)
        else:
            self.median3(first, mid, last)

    def equal(self, a: object, b: object) -> bool:
        return not self.before(a, b) and not self.before(b, a)

    def scan_up(self, pivot: int, plast: int, gfirst: int, last: int) -> tuple[int, int]:
        while gfirst < last:
            if self.before(self.items[pivot], self.items[gfirst]):
                pass
            elif self.before(self.items[gfirst], self.items[pivot]):
                break
            else:
                self.swap(plast, gfirst)
                plast += 1
            gfirst += 1
        return plast, gfirst

    def scan_down(self, pivot: int, first: int, glast: int) -> tuple[int, int]:
        while first < glast:
            if self.before(self.items[glast - 1], self.items[pivot]):
                pass
            elif self.before(self.items[pivot], self.items[glast - 1]):
                break
            else:
                pivot -= 1
                self.swap(pivot, glast - 1)
            glast -= 1
        return pivot, glast

    def partition(self, first: int, last: int) -> tuple[int, int]:
        mid = first + (last - first) // 2
        self.median(first, mid, last - 1)
        pfirst, plast = mid, mid + 1
        while first < pfirst and self.equal(self.items[pfirst - 1], self.items[pfirst]):
            pfirst -= 1
        while plast < last and self.equal(self.items[plast], self.items[pfirst]):
            plast += 1
        gfirst, glast = plast, pfirst
        while True:
            plast, gfirst = self.scan_up(pfirst, plast, gfirst, last)
            pfirst, glast = self.scan_down(pfirst, first, glast)
            if glast == first and gfirst == last:
                return pfirst, plast
            if glast == first:
                if plast != gfirst:
                    self.swap(pfirst, plast)
                plast += 1
                self.swap(pfirst, gfirst)
                pfirst, gfirst = pfirst + 1, gfirst + 1
            elif gfirst == last:
                glast, pfirst = glast - 1, pfirst - 1
                if glast != pfirst:
                    self.swap(glast, pfirst)
                plast -= 1
                self.swap(pfirst, plast)
            else:
                glast -= 1
                self.swap(gfirst, glast)
                gfirst += 1

    def insertion(self, first: int, last: int) -> None:
        items = self.items
        for following in range(first + 1, last):
            value = items[following]
            if self.before(value, items[first]):
                items[first + 1 : following + 1] = items[first:following]
                items[first] = value
            else:
                hole = following
                while self.before(value, items[hole - 1]):
                    items[hole] = items[hole - 1]
                    hole -= 1
                items[hole] = value

    def sort(self, first: int, last: int, ideal: int) -> None:
        while last - first > SORT_INSERTION_LIMIT and ideal > 0:
            low, high = self.partition(first, last)
            ideal = ideal // 2 + (ideal // 2) // 2
            if low - first < last - high:
                self.sort(first, low, ideal)
                first = high
            else:
                self.sort(high, last, ideal)
                last = low
        if last - first > SORT_INSERTION_LIMIT:
            raise NotImplementedError("heap sort fallback: not reached by any shipped tree")
        if last - first > 1:
            self.insertion(first, last)


def library_sort(items: list, before: Callable[[object, object], bool]) -> None:
    """Sort `items` in place as the games' C++ library does; `before(a, b)`: a goes before b."""
    _LibrarySort(items, before).sort(0, len(items), len(items))


ARC_LENGTH_SCALE = 0.9990000128746033  # a double


@dataclass
class FrondVertex:
    position: Vector
    texcoord: tuple[float, float]
    normal: Vector
    along: Vector  # the guide's direction at the vertex
    across: Vector  # normal x along, normalised


def x_rotation(angle: float) -> Matrix:
    c, s = _cos_sin(angle)
    return (1.0, 0.0, 0.0, 0.0, c, s, 0.0, -s, c)


def _through(m: Matrix, p: Vector, *, single: bool = False) -> Vector:
    return tuple(_dot(((m[3 + i], p[1]), (m[i], p[0]), (m[6 + i], p[2])), single) for i in range(3))


def _difference(a: Vector, b: Vector, single: bool) -> list[float]:
    """a - b; rounded per component in single precision, else kept for the sum of squares."""
    return [rounded(a[i] - b[i]) if single else a[i] - b[i] for i in range(3)]


def _squares(d: list[float], single: bool, double_order: tuple[int, ...] = (2, 0, 1)) -> float:
    """Oblivion sums the squares in `double_order`; Fallout 3 sums them x, y, z."""
    order = (0, 1, 2) if single else double_order
    return _dot(((d[i], d[i]) for i in order), single)


def _arc_coordinate(length: float, total: float, single: bool) -> float:
    share = rounded(length / total) if single else length / total
    return rounded(share * ARC_LENGTH_SCALE)


def frond_profile(order: GrowthOrder, guide: Guide) -> tuple[list[Vector], list[Vector]]:
    """The extrusion profile of a guide, points and normals: 13006 points from one edge to the middle,
    mirrored; the curve 13005 gives the height. Each reading takes its draw."""
    curve = order.frond_curve
    single = order.single_precision
    count = order.tree.fronds.get(13006, 2)
    base = rounded(curve.read(0.0, order.generator) * guide.size)
    points = []
    for i in range(count):
        part = _divide(i, count - 1.0)
        t = rounded(1.0 - (rounded(part) if single else part))
        y = rounded(-t * guide.size)
        z = rounded(curve.read(t, order.generator) * guide.size - base)
        points.append((0.0, y, z))
    points += [(p[0], rounded(p[1] * -1.0), p[2]) for p in reversed(points[:-1])]

    def angle(a: Vector, b: Vector) -> float:
        return rounded(math.atan2(rounded(b[2] - a[2]), rounded(b[1] - a[1])))

    normals = []
    last = len(points) - 1
    for j in range(len(points)):
        if j == count - 1:
            theta = rounded(HALF_PI)
        elif j == 0:
            theta = rounded(angle(points[0], points[1]) + HALF_PI)
        elif j == last:
            theta = rounded(angle(points[j - 1], points[j]) + HALF_PI)
        else:
            both = angle(points[j - 1], points[j]) + angle(points[j], points[j + 1])
            middle = rounded(rounded(both) * 0.5) if single else both * 0.5
            theta = rounded(middle + HALF_PI)
        c, s = rounded(math.cos(theta)), rounded(math.sin(theta))
        inverse = rounded(1.0 / rounded(math.sqrt(_dot(((c, c), (0.0, 0.0), (s, s)), single))))
        normals.append((rounded(0.0 * inverse), rounded(c * inverse), rounded(s * inverse)))
    return points, normals


def frond_extrusion(order: GrowthOrder, guides: list[Guide]) -> list[FrondVertex]:
    """The vertices of extruded fronds, guide by guide in the order of frond LOD 0."""
    single = order.single_precision
    vertices: list[FrondVertex] = []
    for guide in guides:
        profile, normals = frond_profile(order, guide)
        turn = x_rotation(guide.offset)
        count, first = len(profile), len(vertices)
        m = len(guide.points)
        for k, point in enumerate(guide.points):
            v = rounded(k / (m - 1.0)) if m > 1 else 0.0
            here = multiply(turn, point.frame, single=single)
            before = multiply(turn, guide.points[k - 1].frame, single=single) if k else here
            for j, (p, n) in enumerate(zip(profile, normals, strict=True)):
                a, b = _through(here, p, single=single), _through(before, p, single=single)
                s = tuple(rounded(b[i] + a[i]) for i in range(3))
                position = tuple(rounded(point.position[i] + rounded(s[i] * 0.5)) for i in range(3))
                along = _normalized(s, single=single)
                na, nb = _through(here, n, single=single), _through(before, n, single=single)
                normal = _normalized(tuple(rounded(rounded(nb[i] + na[i]) * 0.5) for i in range(3)), single=single)
                across = _normalized(_cross(normal, along, single=single), single=single)
                u = rounded(j / (count - 1.0))
                vertices.append(FrondVertex(position, (u, v), normal, along, across))
        for j in range(count):
            lengths = [0.0]
            for k in range(1, m):
                p, q = vertices[first + k * count + j].position, vertices[first + (k - 1) * count + j].position
                d = _difference(q, p, single)
                lengths.append(rounded(approximate_root(_squares(d, single)) + lengths[-1]))
            for k in range(1, m):
                vertex = vertices[first + k * count + j]
                vertex.texcoord = (vertex.texcoord[0], _arc_coordinate(lengths[k], lengths[-1], single))
    return vertices


def extrusion_strip(fronds: dict[int, object], level: int, start: int, points: int, columns: int) -> list[int]:
    """One extruded frond's strip at frond LOD `level`; its vertices begin at `start`, `columns` per point."""
    count = fronds.get(13009, 1)
    f = 1.0 if count == 1 else rounded(1.0 - level / (count - 1.0))
    least_rows = fronds.get(14007, 1) + 1.0
    rows = int(rounded((points - least_rows) * f + least_rows))
    row_step = rounded(points / (rows - 1))
    least_columns = 2.0 * fronds.get(14008, 1) + 1.0
    kept = int(rounded((columns - least_columns) * f + least_columns))
    column_step = rounded(columns / (kept - 1))
    strip: list[int] = []
    for r in range(rows - 1):
        a = int(row_step * r)
        b = int(row_step * (r + 1))
        if r == rows - 2 or b > points - 1:
            b = points - 1
        order = range(kept) if r % 2 == 0 else range(kept - 1, -1, -1)
        for c in order:
            column = columns - 1 if c == kept - 1 else int(c * column_step)
            column = min(column, columns - 1)
            strip += [start + columns * a + column, columns * (b - a) + start + columns * a + column]
        if r < rows - 2:
            strip.append(strip[-1])
    return strip


def join_strips(strips: list[list[int]]) -> list[int]:
    joined: list[int] = []
    for strip in strips:
        if joined and strip:
            joined += [joined[-1], strip[0]]
        joined += strip
    return joined


BLADE_SPREAD = 180.0  # degrees shared out between a guide's blades
ACROSS_MINIMUM = rounded(0.1)


def _blade_across(e: Vector, n: Vector, single: bool) -> Vector:
    """e x n, with the products in the order the games write them."""
    terms = ((e[1] * n[2], e[2] * n[1]), (n[0] * e[2], e[0] * n[2]), (n[1] * e[0], e[1] * n[0]))
    if single:
        return tuple(rounded(rounded(a) - rounded(b)) for a, b in terms)
    return tuple(rounded(a - b) for a, b in terms)


def frond_blades(order: GrowthOrder, guides: list[Guide]) -> list[FrondVertex]:
    """The vertices of bladed fronds: per guide, per blade, two per guide point."""
    single = order.single_precision
    blades = order.tree.fronds.get(13004, 1)
    step = rounded(_divide(BLADE_SPREAD, blades))
    vertices: list[FrondVertex] = []
    for guide in guides:
        m = len(guide.points)
        guide_first = len(vertices)
        for blade in range(blades):
            turn = x_rotation(rounded(guide.offset + rounded(blade * step)))
            first = len(vertices)
            sides: list[Vector] = []
            for k, point in enumerate(guide.points):
                frame = multiply(turn, guide.points[k if k < m - 1 else k - 1].frame, single=single)
                e = (frame[3], frame[4], frame[5])
                sides.append(e)
                p, z = point.position, guide.size
                origin = guide.points[1].position if k == 0 else p
                d = tuple(rounded(origin[i] - guide.points[0].position[i]) for i in range(3))
                normal = _normalized(d, single=single)
                ze = [rounded(z * e[i]) for i in range(3)]
                if k == 0:
                    left = tuple(rounded(ze[i] + p[i]) for i in range(3))
                    right = tuple(rounded(p[i] - ze[i]) for i in range(3))
                else:
                    zp = [rounded(z * sides[k - 1][i]) for i in range(3)]
                    a = [rounded(zp[i] + p[i]) for i in range(3)]
                    c = [rounded(p[i] - zp[i]) for i in range(3)]
                    left = tuple(rounded(rounded(rounded(p[i] + ze[i]) + a[i]) * 0.5) for i in range(3))
                    right = tuple(rounded(rounded(rounded(p[i] - ze[i]) + c[i]) * 0.5) for i in range(3))
                across = _blade_across(e, normal, single)
                size = approximate_root(_dot(zip(across, across, strict=True), single))
                across = _normalized(across, single=single) if ACROSS_MINIMUM <= size else normal
                v = rounded(k / (m - 1.0)) if m > 1 else 0.0
                vertices.append(FrondVertex(left, (1.0, v), normal, e, across))
                vertices.append(FrondVertex(right, (0.0, v), normal, e, across))
            for side in (0, 1):
                lengths = [0.0]
                for k in range(1, m):
                    # the games measure every blade along the guide's first one
                    a = vertices[guide_first + 2 * (k - 1) + side].position
                    b = vertices[guide_first + 2 * k + side].position
                    d = _difference(b, a, single)
                    squares = _squares(d, single, double_order=(2, 1, 0))
                    lengths.append(rounded(approximate_root(squares) + lengths[-1]))
                for k in range(1, m - 1):
                    vertex = vertices[first + 2 * k + side]
                    vertex.texcoord = (vertex.texcoord[0], _arc_coordinate(lengths[k], lengths[-1], single))
    return vertices


def blade_strips(fronds: dict[int, object], start: int, points: int) -> list[list[int]]:
    """One bladed frond's strips, a strip per blade: its 2 vertices per point in order."""
    return [[start + 2 * points * blade + i for i in range(2 * points)] for blade in range(fronds.get(13004, 1))]


def frond_geometry(order: GrowthOrder, levels: list[list[Guide]]) -> tuple[list[FrondVertex], list[list[int]]]:
    """The frond vertices (made for LOD 0) and each frond LOD's joined strip."""
    fronds = order.tree.fronds
    extruded = fronds.get(13003) == 1
    vertices = (frond_extrusion if extruded else frond_blades)(order, levels[0])
    columns = 2 * fronds.get(13006, 2) - 1
    starts = [0]
    for guide in levels[0]:
        per_point = columns if extruded else 2 * fronds.get(13004, 1)
        starts.append(starts[-1] + len(guide.points) * per_point)
    strips = []
    for level, guides in enumerate(levels):
        pieces: list[list[int]] = []
        for q, guide in enumerate(guides):
            if extruded:
                pieces.append(extrusion_strip(fronds, level, starts[q], len(guide.points), columns))
            else:
                pieces += blade_strips(fronds, starts[q], len(guide.points))
        strips.append(join_strips(pieces))
    return vertices, strips


def wind_matrix_times(matrix: tuple[float, ...], c: Vector, *, single: bool = False) -> Vector:
    """The engine's 4 x 4 wind matrix applied to a point, as a row vector with the translation."""
    if single:
        orders = (((4, 1), (0, 0), (8, 2)), ((1, 0), (5, 1), (9, 2)), ((2, 0), (6, 1), (10, 2)))
        return tuple(
            rounded(_dot(((matrix[m], c[k]) for m, k in order), True) + matrix[12 + i])
            for i, order in enumerate(orders)
        )
    return (
        rounded(((matrix[4] * c[1] + matrix[0] * c[0]) + matrix[8] * c[2]) + matrix[12]),
        rounded(((matrix[1] * c[0] + matrix[5] * c[1]) + matrix[9] * c[2]) + matrix[13]),
        rounded(((matrix[2] * c[0] + matrix[6] * c[1]) + matrix[10] * c[2]) + matrix[14]),
    )


def leaf_centre_in_wind(
    leaf: Leaf, matrices: list[tuple[float, ...]], start: int, count: int, *, single: bool = False
) -> Vector:
    """A leaf's centre moved by its wind matrix on the CPU, scaled by 1 - its wind weight."""
    weight = rounded(1.0 - leaf.wind_weight)
    moved = wind_matrix_times(matrices[leaf_wind_matrix(leaf, start, count)], leaf.centre, single=single)
    c = leaf.centre
    if single:
        d = [rounded(moved[i] - c[i]) for i in range(3)]
        return (
            rounded(rounded(weight * d[0]) + c[0]),
            rounded(c[1] + rounded(weight * d[1])),
            rounded(c[2] + rounded(d[2] * weight)),
        )
    return (
        rounded(weight * (moved[0] - c[0]) + c[0]),
        rounded(c[1] + weight * (moved[1] - c[1])),
        rounded(c[2] + (moved[2] - c[2]) * weight),
    )
