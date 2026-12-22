# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""A small `.spt` file of our own making, and edits that break it in chosen ways.

No game file goes into it, so its bytes and the edits can be kept in tests/oracles for anyone to use.
"""

from __future__ import annotations

import struct
from collections.abc import Iterator
from contextlib import contextmanager
from dataclasses import dataclass, field

from libspt_re.spt_models import FIELD_TYPES, VECTOR

Fields = list[tuple[int, object]]
FORMATS = {"int": "<i", "float": "<f", "byte": "<B", VECTOR: "<3f", "8 floats": "<8f", "13 floats": "<13f"}


def number(value: int) -> bytes:
    return struct.pack("<i", value)


def text(value: str) -> bytes:
    return number(len(value)) + value.encode("latin-1")


def valued(tag: int, value: object) -> bytes:
    """A field: its tag and its value, as FIELD_TYPES says it is stored."""
    kind = FIELD_TYPES[tag]
    if kind == "string":
        return number(tag) + text(str(value))
    if kind == "8 bytes":
        return number(tag) + bytes(value)
    if kind == "quads":
        return number(tag) + number(len(value)) + b"".join(struct.pack("<8f", *quad) for quad in value)
    values = value if isinstance(value, tuple) else (value,)
    return number(tag) + struct.pack(FORMATS[kind], *values)


def curve(low: float, high: float, spread: float, *points: tuple[float, float, float, float, float]) -> str:
    points = points or ((0, 1, 0.8, -0.6, 0.1), (1, 0, 0.6, -0.8, 0.15))
    lines = "\n".join(" ".join(f"{value:g}" for value in point) for point in points)
    return f"BezierSpline {low:g} {high:g} {spread:g}\n{{\n{len(points)}\n{lines}\n}}\n"


RISING = ((0, 0.2, 0.8, 0.6, 0.12), (1, 1, 0.6, 0.8, 0.1))


def _level(**changes: object) -> Fields:
    fields: dict[int, object] = {
        6000: curve(0, 12, 8, *RISING),
        6001: curve(0.05, 0.3, 0.02),
        6002: curve(0.1, 0.7, 0.05, *RISING),
        6003: curve(0, 1, 0, *RISING),
        6004: curve(0.2, 0.45, 0.03),
        6005: curve(0.006, 0.02, 0.001),
        6006: curve(0.1, 1, 0),
        6007: curve(35, 80, 6),
        6008: 4,
        6009: 3,
        6010: 0.15,
        6011: 0.95,
        6012: 12.0,
        6013: 1.5,
        6014: 3.0,
        6015: 0,
        6016: 1,
        6017: curve(0, 1, 0, *RISING),
    }
    return list((fields | {int(tag[1:]): value for tag, value in changes.items()}).items())


PROPERTIES: Fields = [
    (2000, "bark.dds"),
    (2001, 900.0),
    (2002, 0),
    (2003, 120.0),
    (2004, 0),
    (2005, 4711),
    (2006, 20.0),
    (2007, 2.5),
]
LEVELS = [
    _level(_6004=curve(0.8, 1, 0.05), _6005=curve(0.03, 0.04, 0.002), _6007=curve(-88, -88, 2), _6008=5, _6009=4),
    _level(),
    _level(_6004=curve(0, 1, 0, *RISING), _6005=curve(0.001, 0, 0), _6007=curve(40, 70, 9), _6008=6, _6009=1),
]
LEAF: Fields = [
    (3000, 0.6),
    (3001, 1),
    (3002, 0.5),
    (3003, 1),
    (3004, 0.8),
    (3005, 0.3),
    (3006, 1),
    (3007, 0.1),
    (3008, 1),
    (3009, 1),
    (3010, 0.4),
]
LEAF_MAPS: list[Fields] = [
    [
        (4000, blossom),
        (4001, colour),
        (4002, 0.15),
        (4003, name),
        (4004, origin),
        (4005, size),
        (4006, (0.08, 0.08, 0.0)),
        (4007, 1.0),
    ]
    for blossom, colour, name, origin, size in (
        (0, (0.9, 0.8, 0.7), "leaf_a.dds", (0.45, 0.3, 0.0), (0.12, 0.1, 0.0)),
        (0, (0.6, 0.9, 0.5), "leaf_b.dds", (0.5, 0.25, 0.0), (0.09, 0.11, 0.0)),
        (1, (1.0, 0.5, 0.6), "blossom.dds", (0.55, 0.5, 0.0), (0.05, 0.06, 0.0)),
    )
]
WIND: Fields = [
    (5000, (1.0, 0.0, 0.0)),
    (5001, (0.0, 0.0, 0.0)),
    (5002, (0.0, 0.0, 0.0)),
    (5003, (0.5, 0.5, 0.0)),
    (5004, (0.02, 1.5, 0.0)),
    (5005, 0.25),
    (5006, 1),
]
MATERIAL = (1.0, 0.9, 0.8, 0.6, 0.5, 0.4, 0.3, 0.2, 0.1, 0.05, 0.04, 0.03, 7.0)
LIGHTING: Fields = [
    (8002, 0),
    (8003, MATERIAL),
    (8004, 0),
    (8005, MATERIAL),
    (8006, 0.2),
    (8007, 3),
    (8008, 0),
    (8009, MATERIAL),
]
LOD: Fields = [(9002, 1), (9003, 0.08), (9004, 1.5), (9009, 0.6)]
LOD_ENGINE: Fields = [(9007, 3), (9008, 0.2), (9010, 0.1), (9011, 3), (9012, 0.9), (9013, 0.1), (9014, 0.2)]
QUADS = [
    (0.5, 0.75, 0.0, 0.75, 0.0, 0.5, 0.5, 0.5),
    (1.0, 0.75, 0.5, 0.75, 0.5, 0.5, 1.0, 0.5),
    (0.5, 1.0, 0.25, 1.0, 0.25, 0.75, 0.5, 0.75),
]
COMPOSITE: Fields = [(10002, QUADS), (10003, []), (10004, []), (10005, "all.dds"), (10006, 1), (10007, 0)]
FRONDS: Fields = [
    (13002, 1),
    (13003, 0),
    (13004, 3),
    (13005, curve(0, 1, 0)),
    (13006, 3),
    (13007, 0),
    (13009, 2),
    (13010, 1.0),
    (13011, 0.3),
    (13012, 0.1),
    (13013, 0.2),
    (14007, 2),
    (14008, 1),
]
FROND_TEXTURE: Fields = [(14002, "frond.dds"), (14003, 0.4), (14004, 1.2), (14005, -0.1), (14006, 0.2)]
TEXTURE_CONTROLS: list[Fields] = [[(15002, 1), (15003, 0.75)], [(15002, 0), (15003, 1.0)], [(15002, 0), (15003, 0.0)]]


def flares(count: int) -> Fields:
    values = (1.2, count, 0.8, 40.0, 10.0, 1.5, 0.9, 0.2, 0.3, 0.05, 2.0)
    return list(zip(range(16002, 16013), values, strict=True))


SHADOW: Fields = [
    (18002, (0.02, 0.0, 0.01)),
    (18003, (0.0, 0.03, 0.0)),
    (18004, (0.0, 0.0, -1.0)),
    (18005, "shadow.dds"),
]

Edit = tuple[int, int, bytes]  # position in the file as it was, bytes removed there, bytes put there


@dataclass
class MadeUpFile:
    """The file's bytes, and where each named part of it starts and ends."""

    data: bytes = b""
    parts: dict[str, tuple[int, int]] = field(default_factory=dict)

    def add(self, name: str, data: bytes) -> None:
        self.parts[name] = (len(self.data), len(self.data) + len(data))
        self.data += data

    def fields(self, name: str, fields: Fields) -> None:
        for tag, value in fields:
            self.add(f"{name}{tag}", valued(tag, value))

    def close(self, name: str, first: str) -> None:
        """Name everything from part `first` to here."""
        self.parts[name] = (self.parts[first][0], len(self.data))

    def block(self, tag: int, fields: Fields) -> None:
        with self.part(str(tag), number(tag), number(tag + 1)):
            self.fields(f"{tag}/", fields)

    @contextmanager
    def part(self, name: str, opening: bytes, closing: bytes) -> Iterator[None]:
        self.add(f"{name} start", opening)
        yield
        self.add(f"{name} end", closing)
        self.close(name, f"{name} start")

    # Edits

    def without(self, name: str) -> Edit:
        start, end = self.parts[name]
        return start, end - start, b""

    def replaced(self, name: str, data: bytes) -> Edit:
        start, end = self.parts[name]
        return start, end - start, data

    def after(self, name: str, data: bytes) -> Edit:
        return self.parts[name][1], 0, data

    def before(self, name: str, data: bytes) -> Edit:
        return self.parts[name][0], 0, data

    def emptied(self, name: str) -> Edit:
        """The block `name` without anything between its start and its end."""
        start, end = self.parts[f"{name} start"][1], self.parts[f"{name} end"][0]
        return start, end - start, b""

    def bytes_of(self, name: str) -> bytes:
        start, end = self.parts[name]
        return self.data[start:end]


def edited(data: bytes, edits: tuple[Edit, ...]) -> bytes:
    for position, removed, inserted in sorted(edits, reverse=True):
        data = data[:position] + inserted + data[position + removed :]
    return data


def _header(made: MadeUpFile) -> None:
    made.add("start", number(1000) + text("__IdvSpt_02_"))
    with made.part("1002", number(1002), number(1003)):
        made.fields("1002/", PROPERTIES)
        with made.part("1014", number(1014), number(1015)):
            made.add("level count", number(len(LEVELS)))
            for index, level in enumerate(LEVELS):
                with made.part(f"level {index}", number(1016), number(1017)):
                    made.fields(f"level {index}/", level)
    with made.part("1004", number(1004), number(1005)):
        made.fields("1004/", LEAF)
        with made.part("1009", number(1009) + number(1006), number(1010)):
            made.add("map count", number(len(LEAF_MAPS)))
            for index, fields in enumerate(LEAF_MAPS):
                with made.part(f"map {index}", number(1007), number(1008)):
                    made.fields(f"map {index}/", fields)
    made.block(1011, WIND)
    made.add("header end", number(1001))


def made_up_file() -> MadeUpFile:
    made = MadeUpFile()
    _header(made)
    made.block(8000, LIGHTING)
    with made.part("9000", number(9000), number(9001)):
        made.fields("9000/", LOD)
        made.block(9005, LOD_ENGINE)
    made.block(11000, [(11002, 1)])
    made.block(10000, COMPOSITE)
    with made.part("13000", number(13000), number(13001)):
        made.fields("13000/", FRONDS)
        with made.part("13008", number(13008), b""):
            made.add("frond texture count", number(1))
            with made.part("frond texture 0", number(14000), number(14001)):
                made.fields("frond texture 0/", FROND_TEXTURE)
    for tag, entries in ((15000, TEXTURE_CONTROLS), (16000, [flares(2), flares(0), flares(0)])):
        with made.part(str(tag), number(tag), number(tag + 1)):
            for index, fields in enumerate(entries):
                made.fields(f"{tag} entry {index}/", fields)
                made.close(f"{tag} entry {index}", f"{tag} entry {index}/{fields[0][0]}")
    made.fields("", [(16013, 99), (16014, 0.05)])
    made.block(18000, SHADOW)
    made.add("19000", number(19000) + number(19002) + text("made up") + number(19001))
    made.fields("", [(21000, 1.0), (21001, 1.0)])
    made.add("22000", number(22000) + b"\x01")
    return made
