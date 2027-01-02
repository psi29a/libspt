# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What both games do with files no game ships: a made-up file, broken or changed in one way per case.

    uv run --project re spt-malformed-oracles

Every case runs twice, with the memory the game allocates holding different junk: a result that changes
with it comes from a value nothing ever set.
"""

from __future__ import annotations

import copy
import hashlib
import struct
from collections.abc import Callable, Iterable
from concurrent.futures import ProcessPoolExecutor

from libspt_re import fo3_oracles, spt_oracles
from libspt_re.emu import STACK, STACK_SIZE, Emu, EmuError, ImportCalledError, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.made_up import (
    FRONDS,
    LEAF,
    LEAF_MAPS,
    LEVELS,
    LIGHTING,
    LOD,
    LOD_ENGINE,
    PROPERTIES,
    QUADS,
    Edit,
    MadeUpFile,
    curve,
    edited,
    made_up_file,
    number,
    text,
    valued,
)
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import (
    BRANCH_MESH,
    BRANCH_WIND_ON,
    BRANCH_WIND_SETTINGS,
    CARD_CORNERS,
    CARD_TEXCOORDS,
    CHOSEN_MATRIX_COUNT,
    CHOSEN_MATRIX_START,
    LEAF_MESH,
    LEAF_WIND_ON,
    LEAF_WIND_SETTINGS,
    SEEDED_FROM_CLOCK,
    WIND_MATRIX_COUNT,
    WIND_MATRIX_START,
    GameReaders,
)

PROCESSES = 8
JUNK = (0x00, 0xCD)
CLOCKS = {0x00: 132_000_000_000_000_000, 0xCD: 133_123_456_789_000_000}  # as Windows counts
INSTRUCTION_LIMIT = 60_000_000  # over ten times what the whole made-up file takes
OBLIVION_THROW, FALLOUT3_THROW = 0x00983F4C, 0x00D7C102  # the C++ runtime's: cdecl (object, type)
FALLOUT3_MALLOC = 0x00D93E58
BRANCH_DIMMING = {"oblivion": 0x007870E0, "fallout3": 0x00C65F20}  # thiscall (float); only the engine sets it
LOD_COUNTS = {"oblivion": (0x70, 0xC0), "fallout3": (0x68, 0xB0)}  # branches, leaves: in the inner tree object
MOST_LODS = 12
FILE_ROOM = 1 << 16  # the file, and junk after it
MOST_BYTES = 1 << 22  # far more than any array of the made-up file

Case = tuple[Edit, ...]


def _cards() -> dict[str, bytes]:
    def card(*changes: tuple[int, object], without: tuple[int, ...] = ()) -> bytes:
        fields: dict[int, object] = {
            7006: bytes((10, 20, 30, 255, 1, 2, 3, 4)),
            7007: 0,
            7008: 200,
            7010: (0.6, 0.0, 0.8),
            7011: 2,
            7012: 51,
            7013: 3,
            7015: (1.5, -2.5, 7.25),
            7016: 9.0,
        }
        fields |= dict(changes)
        inside = b"".join(valued(tag, value) for tag, value in fields.items() if tag not in without)
        return number(7004) + inside + number(7005)

    def level(*cards: bytes) -> bytes:
        return number(7002) + b"".join(cards) + number(7003)

    def block(count: int, *levels: bytes) -> bytes:
        return number(7000) + number(count) + b"".join(levels) + number(7001)

    other = card((7011, 5), (7012, 255), (7013, 6), (7015, (-3.0, 4.0, 9.5)), (7008, 17), (7010, (0.0, 1.0, 0.0)))
    grouped = card((7007, 1), (7011, 0), (7012, 0), (7013, 0), (7006, bytes(range(200, 208))))
    full = block(2, level(card(), other, grouped), level(other))
    without = {
        f"a card without {tag}": block(1, level(card(without=(tag,)))) for tag in range(7006, 7017) if tag in CARD
    }
    return without | {
        "two LODs": full,
        "a map entry past the maps": block(1, level(card((7011, 99)))),
        "a group of 7": block(1, level(card((7007, 7)))),
        "count 0 and no LODs": block(0),
        "count 0 and a LOD": block(0, level(card())),
        "count -1 and no LODs": block(-1),
        "count -1 and a LOD": block(-1, level(card())),
        "fewer LODs than the count": block(3, level(card(), other)),
        "more LODs than the count": block(1, level(card()), level(other)),
        "no LODs, count 2": block(2),
        "a LOD without cards": block(2, level(), level(other)),
        "a card without fields": block(1, level(number(7004) + number(7005))),
        "a field twice in a card": block(1, level(card()[:-4] + valued(7008, 99) + number(7005))),
        "twice": full + block(1, level(other)),
    }


CARD = (7006, 7007, 7008, 7010, 7011, 7012, 7013, 7015, 7016)


def _card_cases(made: MadeUpFile) -> dict[str, Case]:
    found: dict[str, Case] = {}
    for name, data in _cards().items():
        found[f"7000: {name}"] = (made.after("header end", data),)
        found[f"7000: {name}, no 9011"] = (made.after("header end", data), made.without("9005/9011"))
    two = _cards()["two LODs"]
    found["7000: two LODs, fixed leaf light"] = (
        made.after("header end", two),
        made.replaced("8000/8004", valued(8004, 1)),
    )
    for lods in (1, 2):
        found[f"7000: two LODs, 9011 = {lods}"] = (
            made.after("header end", two),
            made.replaced("9005/9011", valued(9011, lods)),
        )
    for block in ("8000", "13000", "22000"):
        found[f"7000 after {block}"] = (made.after(block, two),)
    found["7000 before the header's end"] = (made.before("header end", two),)
    found["7000: two LODs, no leaf level fields"] = (made.after("header end", two), made.emptied("level 2"))
    return found


def _repeated_cases(made: MadeUpFile) -> dict[str, Case]:
    found: dict[str, Case] = {}
    repeated: tuple[tuple[str, int, object], ...] = (
        ("1002", 2005, 815),
        ("1002", 2006, 31.0),
        ("level 0", 6004, curve(0.4, 0.5, 0)),
        ("level 1", 6009, 5),
        ("1004", 3010, 0.9),
        ("map 0", 4001, (0.1, 0.2, 0.3)),
        ("map 1", 4005, (0.2, 0.2, 0.0)),
        ("1011", 5005, 0.75),
        ("8000", 8006, 0.7),
        ("9000", 9009, 0.1),
        ("9005", 9007, 2),
        ("11000", 11002, 0),
        ("10000", 10002, []),
        ("10000", 10002, [(0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8)]),
        ("13000", 13007, 1),
        ("18000", 18002, (0.5, 0.5, 0.5)),
    )
    for block, tag, value in repeated:
        amount = f", {len(value)} quads" if isinstance(value, list) else ""
        found[f"{tag} twice in {block}{amount}"] = (made.after(f"{block}/{tag}", valued(tag, value)),)
    found["1014 twice"] = (made.after("1014", made.bytes_of("1014")),)
    found["1014 twice, the second with two levels"] = (
        made.after(
            "1014", number(1014) + number(2) + made.bytes_of("level 0") + made.bytes_of("level 2") + number(1015)
        ),
    )
    found["1009 twice"] = (made.after("1009", made.bytes_of("1009")),)
    one_map = number(1009) + number(1006) + number(1) + made.bytes_of("map 1") + number(1010)
    found["1009 twice, the second with one map"] = (made.after("1009", one_map),)
    found["1009 twice, the second with one map, no quads"] = (
        *found["1009 twice, the second with one map"],
        made.replaced("10000/10002", valued(10002, [])),
    )
    found["9005 twice"] = (made.after("9005", number(9005) + valued(9007, 1) + number(9006)),)
    found["13008 twice"] = (made.after("13008", made.bytes_of("13008")), _fronds_on(made))
    other_texture = number(14000) + valued(14003, 0.9) + valued(14005, -5.0) + valued(14006, 5.0) + number(14001)
    other_textures = number(13008) + number(1) + other_texture
    found["13008 twice, the second another"] = (made.after("13008", other_textures), _fronds_on(made))
    found["13008 with another"] = (made.replaced("13008", other_textures), _fronds_on(made))
    partial: dict[str, bytes] = {
        "1002": number(1002) + valued(2006, 31.0) + number(1003),
        "1004": number(1004) + valued(3010, 0.9) + number(1005),
        "1011": number(1011) + valued(5005, 0.75) + number(1012),
        "8000": number(8000) + valued(8004, 1) + number(8001),
        "9000": number(9000) + valued(9009, 0.1) + number(9001),
        "11000": number(11000) + valued(11002, 0) + number(11001),
        "10000": number(10000) + valued(10002, []) + number(10001),
        "12000": number(12000) + number(12002) + struct.pack("<4f", 1, 2, 3, 4) + number(12001),
        "13000": number(13000) + valued(13007, 1) + number(13001),
        "16013": number(16013) + number(7),
        "16014": number(16014) + struct.pack("<f", 0.4),
        "18000": number(18000) + valued(18002, (0.5, 0.5, 0.5)) + number(18001),
        "21000": number(21000) + struct.pack("<f", 3.0),
        "22000": number(22000) + b"\x00",
    }
    for block, data in partial.items():
        found[f"{block} twice, the second with one value"] = (
            made.after(block if block in made.parts else "11000", data),
        )
    for block in ("15000", "16000", "19000", "8000", "13000"):
        found[f"{block} twice, the same"] = (made.after(block, made.bytes_of(block)),)
    found["16000 twice, the second with other flares"] = (
        made.after("16000", made.bytes_of("16000").replace(number(16003) + number(2), number(16003) + number(4))),
    )
    return found


def _missing_cases(made: MadeUpFile) -> dict[str, Case]:
    found: dict[str, Case] = {}
    for block in ("1002", "1004", "1011", "8000", "9000", "9005", "11000", "10000", "13000", "15000", "16000", "18000"):
        found[f"{block} without fields"] = (made.emptied(block),)
    found["12000 without objects"] = (made.after("11000", number(12000) + number(12001)),)
    found["a leaf level without fields"] = (made.emptied("level 2"),)
    found["a branch level without fields"] = (made.emptied("level 1"),)
    found["a leaf map without fields"] = (made.emptied("map 1"),)
    found["a frond texture without fields"] = (made.emptied("frond texture 0"), _fronds_on(made))
    found["a header without blocks"] = tuple(made.without(block) for block in ("1002", "1004", "1011"))
    for block in ("1002", "1004", "1011", "1014", "1009"):
        found[f"no {block}"] = (made.without(block),)
    for block in (
        "8000",
        "9000",
        "9005",
        "11000",
        "10000",
        "13000",
        "13008",
        "15000",
        "16000",
        "16013",
        "16014",
        "18000",
    ):
        found[f"no {block}"] = (made.without(block),)
    found["no 13000, fronds everywhere else"] = (made.without("13000"), made.without("8000"))
    return found


def _count_cases(made: MadeUpFile) -> dict[str, Case]:
    found: dict[str, Case] = {}
    levels = tuple(f"level {index}" for index in range(len(LEVELS)))
    no_levels = (made.replaced("level count", number(0)), *(made.without(level) for level in levels))
    no_entries = (made.emptied("15000"), made.emptied("16000"))
    found["0 levels, 15000 and 16000 with entries"] = no_levels
    found["0 levels, 15000 and 16000 without entries"] = (*no_levels, *no_entries)
    found["0 levels, no 15000 and 16000"] = (*no_levels, made.without("15000"), made.without("16000"))
    found["-1 levels"] = (made.replaced("level count", number(-1)), *no_levels[1:], *no_entries)
    one_level = (
        made.replaced("level count", number(1)),
        *(made.without(level) for level in levels[1:]),
        *(made.without(f"{block} entry {index}") for block in (15000, 16000) for index in (1, 2)),
    )
    found["1 level"] = one_level
    maps = tuple(made.without(f"map {index}") for index in range(len(LEAF_MAPS)))
    found["1 leaf map"] = (made.replaced("map count", number(1)), *maps[1:])
    found["1 leaf map, no quads"] = (*found["1 leaf map"], made.replaced("10000/10002", valued(10002, [])))
    found["1 leaf map, 1 quad"] = (*found["1 leaf map"], made.replaced("10000/10002", valued(10002, QUADS[:1])))
    found["no quads"] = (made.replaced("10000/10002", valued(10002, [])),)
    found["2 quads for 3 leaf maps"] = (made.replaced("10000/10002", valued(10002, QUADS[:2])),)
    for count in (0, -1):
        found[f"{count} leaf maps"] = (made.replaced("map count", number(count)), *maps)
        found[f"{count} frond textures"] = (
            made.replaced("frond texture count", number(count)),
            made.without("frond texture 0"),
        )
        found[f"{count} frond textures, fronds on"] = (*found[f"{count} frond textures"], _fronds_on(made))
    return found


def cases() -> dict[str, Case]:
    made = made_up_file()
    found: dict[str, Case] = {"as made up": ()}
    parts = (_card_cases, _repeated_cases, _missing_cases, _count_cases, _curves, _missing_values, _numbers)
    for part in parts:
        found |= part(made)
    return found


def _fronds_on(made: MadeUpFile) -> Edit:
    return made.replaced("13000/13007", valued(13007, 1))


POINTS = "0 1 0.8 -0.6 0.1\n1 0 0.6 -0.8 0.15\n"


def _curves(made: MadeUpFile) -> dict[str, Case]:
    texts = {
        "empty": "",
        "another first word": "Bezier 0.2 0.4 0.03\n{\n2\n" + POINTS + "}\n",
        "only its name": "BezierSpline",
        "one number": "BezierSpline 0.2",
        "two numbers": "BezierSpline 0.2 0.4",
        "three numbers": "BezierSpline 0.2 0.4 0.03",
        "an open brace and the end": "BezierSpline 0.2 0.4 0.03\n{\n",
        "0 points": "BezierSpline 0.2 0.4 0.03\n{\n0\n}\n",
        "-1 points": "BezierSpline 0.2 0.4 0.03\n{\n-1\n}\n",
        "1 point": "BezierSpline 0.2 0.4 0.03\n{\n1\n0 0.7 0.8 -0.6 0.1\n}\n",
        "1 point in the middle": "BezierSpline 0.2 0.4 0.03\n{\n1\n0.5 0.7 0.8 -0.6 0.1\n}\n",
        "2 points promised, 1 given": "BezierSpline 0.2 0.4 0.03\n{\n2\n0 0.7 0.8 -0.6 0.1\n",
        "2 points promised, 1 and a half given": "BezierSpline 0.2 0.4 0.03\n{\n2\n0 0.7 0.8 -0.6 0.1\n1 0.2 0.5",
        "3 points promised, 2 given": "BezierSpline 0.2 0.4 0.03\n{\n3\n" + POINTS + "}\n",
        "words for numbers": "BezierSpline low high spread\n{\n2\n" + POINTS + "}\n",
        "a number too large": "BezierSpline 0.2 1e99 0\n{\n2\n" + POINTS + "}\n",
        "a spread too large": "BezierSpline 0.2 0.4 1e99\n{\n2\n" + POINTS + "}\n",
        "a number too small": "BezierSpline 1e-99 0.4 0.03\n{\n2\n" + POINTS + "}\n",
        "points from right to left": "BezierSpline 0.2 0.4 0.03\n{\n2\n1 0 0.6 -0.8 0.15\n0 1 0.8 -0.6 0.1\n}\n",
        "points in one place": "BezierSpline 0.2 0.4 0.03\n{\n2\n0.5 0.3 1 0 0.1\n0.5 0.6 1 0 0.1\n}\n",
        "the largest first": "BezierSpline 0.4 0.2 0.03\n{\n2\n" + POINTS + "}\n",
        "a negative spread": "BezierSpline 0.2 0.4 -0.03\n{\n2\n" + POINTS + "}\n",
    }
    found = {f"6004 of level 1: {name}": (made.replaced("level 1/6004", valued(6004, t)),) for name, t in texts.items()}
    for name in ("empty", "0 points", "1 point"):
        for tag in (*range(6000, 6008), 6017):
            found[f"{tag} of level 1: {name}"] = (made.replaced(f"level 1/{tag}", valued(tag, texts[name])),)
        found[f"6004 of level 2: {name}"] = (made.replaced("level 2/6004", valued(6004, texts[name])),)
        found[f"13005: {name}, extrusions"] = (
            made.replaced("13000/13005", valued(13005, texts[name])),
            made.replaced("13000/13003", valued(13003, 1)),
            _fronds_on(made),
        )
    found["6004 of level 1: a string length past the end"] = (
        made.replaced("level 1/6004", number(6004) + number(20_000) + text("BezierSpline")[4:]),
    )
    return found


def _missing_values(made: MadeUpFile) -> dict[str, Case]:
    found: dict[str, Case] = {}
    blocks: tuple[tuple[str, Iterable[int]], ...] = (
        ("1002", (tag for tag, _ in PROPERTIES)),
        *((f"level {index}", [tag for tag, _ in LEVELS[index]]) for index in range(len(LEVELS))),
        ("1004", (tag for tag, _ in LEAF)),
        *((f"map {index}", [tag for tag, _ in LEAF_MAPS[index]]) for index in (0, 2)),
        ("1011", range(5000, 5007)),
        ("9000", (tag for tag, _ in LOD)),
        ("9005", (tag for tag, _ in LOD_ENGINE)),
        ("10000", range(10002, 10008)),
        ("18000", range(18002, 18006)),
    )
    for block, tags in blocks:
        for tag in tags:
            found[f"no {tag} in {block}"] = (made.without(f"{block}/{tag}"),)
    for tag, _ in LIGHTING:
        found[f"no {tag} in 8000"] = (made.without(f"8000/{tag}"),)
        if tag != 8004:
            fixed = made.replaced("8000/8004", valued(8004, 1))
            found[f"no {tag} in 8000, fixed leaf light"] = (made.without(f"8000/{tag}"), fixed)
    for tag, _ in FRONDS:
        found[f"no {tag} in 13000"] = (made.without(f"13000/{tag}"),)
        if tag != 13007:
            extrusions = made.replaced("13000/13003", valued(13003, 1))
            found[f"no {tag} in 13000, fronds on"] = (made.without(f"13000/{tag}"), _fronds_on(made))
            if tag != 13003:
                found[f"no {tag} in 13000, extrusions"] = (
                    made.without(f"13000/{tag}"),
                    extrusions,
                    _fronds_on(made),
                )
    for tag in range(14002, 14007):
        found[f"no {tag} in the frond texture, fronds on"] = (made.without(f"frond texture 0/{tag}"), _fronds_on(made))
    found["fronds on"] = (_fronds_on(made),)
    found["extrusions"] = (made.replaced("13000/13003", valued(13003, 1)), _fronds_on(made))
    found["fixed leaf light"] = (made.replaced("8000/8004", valued(8004, 1)),)
    return found


def _numbers(made: MadeUpFile) -> dict[str, Case]:
    changes: tuple[tuple[str, int, tuple[object, ...]], ...] = (
        ("1002", 2005, (-1, -(1 << 31), (1 << 31) - 1)),
        ("1002", 2006, (0.0, -20.0)),
        ("1002", 2007, (0.0, -2.5, 60.0)),
        ("level 0", 6008, (2, 1, 0, -1)),
        ("level 0", 6009, (1, 0, -1)),
        ("level 1", 6008, (2, 1, 0, -1)),
        ("level 1", 6009, (1, 0, -1)),
        ("level 2", 6008, (0, -1)),
        ("level 2", 6009, (3, 0, -1)),
        ("level 1", 6010, (0.95, 1.5, -0.5)),
        ("level 0", 6012, (0.0, -3.0)),
        ("level 1", 6012, (0.0, -3.0)),
        ("1004", 3000, (-1.0, 0.0, 2.0)),
        ("1004", 3001, (0, -1, 2, 9)),
        ("1004", 3008, (0, 2, 3, -1)),
        ("9000", 9003, (0.0, -0.1)),
        ("9000", 9004, (0.0, -1.0)),
        ("9000", 9002, (0, 2, 3, 4, -1)),
        ("9005", 9007, (1, 0, -1)),
        ("9005", 9011, (1, 0, -1)),
        ("9005", 9010, (0.0, -0.5, 1.5)),
        ("9005", 9012, (0.0, 2.0)),
        ("9005", 9008, (1.0, -1.0)),
        ("11000", 11002, (-1, 0, 2, 7)),
    )
    found: dict[str, Case] = {}
    for block, tag, values in changes:
        for value in values:
            found[f"{tag} = {value:g} in {block}"] = (made.replaced(f"{block}/{tag}", valued(tag, value)),)
    fronds: tuple[tuple[int, tuple[object, ...]], ...] = (
        (13002, (-1, 0, 2, 9)),
        (13003, (2, -1)),
        (13004, (0, -1)),
        (13009, (1, 0, -1)),
    )
    for tag, values in fronds:
        for value in values:
            found[f"{tag} = {value:g} in 13000, fronds on"] = (
                made.replaced(f"13000/{tag}", valued(tag, value)),
                _fronds_on(made),
            )
    for tag, values in ((13006, (1, 0, -1)), (14007, (0, -1)), (14008, (0, -1))):
        for value in values:
            found[f"{tag} = {value:g} in 13000, extrusions"] = (
                made.replaced(f"13000/{tag}", valued(tag, value)),
                made.replaced("13000/13003", valued(13003, 1)),
                _fronds_on(made),
            )
    for count in (0, -1, 40):
        entry = made.bytes_of("16000 entry 0").replace(number(16003) + number(2), number(16003) + number(count))
        found[f"16003 = {count} for level 0"] = (made.replaced("16000 entry 0", entry),)
    size = len(made.data)
    for name, end in {
        "the last flag": size - 1,
        "the last tag": size - 3,
        "a float": made.parts["21000"][1] - 2,
        "a string": made.parts["19000"][1] - 7,
        "a string's length": made.parts["19000"][0] + 10,
        "a vector": made.parts["18000/18002"][1] - 5,
        "an int": made.parts["16013"][1] - 1,
        "a block, after a field": made.parts["18000/18002"][1],
        "a list of quads": made.parts["10000/10002"][1] - 20,
        "a curve": made.parts["13000/13005"][1] - 9,
        "the header": made.parts["1011"][0],
        "a level": made.parts["level 1/6009"][1],
    }.items():
        found[f"the file ends inside {name}"] = ((end, size - end, b""),)
    found["the header alone"] = ((made.parts["header end"][1], len(made.data) - made.parts["header end"][1], b""),)
    found["an unknown tag after the header"] = (made.after("8000", number(23000)),)
    found["an unknown field in 8000"] = (made.after("8000/8002", number(8010) + number(1)),)
    return found


class DirtyOblivion(GameReaders):
    junk = 0
    room_behind_arrays = 0

    def _allocate(self, emu: Emu) -> tuple[int, int]:
        size = max(emu.stack_arg(0), 1) + self.room_behind_arrays
        address = emu.alloc(size)
        emu.write(address, bytes([self.junk]) * size)
        return address, 0


class DirtyFallout3(Fallout3):
    junk = 0
    room_behind_arrays = 0

    def _zeroed(self, emu: Emu, size: int) -> int:
        size = max(size, 1) + self.room_behind_arrays
        address = emu.alloc(size)
        emu.write(address, bytes([self.junk]) * size)
        return address


ARRAYS = {  # in GetGeometry's branch and frond words: the pointer's index and the bytes per vertex
    "positions": (9, 12),
    "normals": (6, 12),
    "colours": (5, 4),
    "texcoords": (10, 8),
    "wind_weights": (12, 4),
    "wind_matrices": (13, 1),
}
COLUMNS = [
    *("case", "edits", "loading", "growth", "undefined"),
    *("vertices", *(f"{name}_sha256" for name in ARRAYS), "branch_lod_indices", "branch_indices_sha256"),
    *("frond_vertices", "frond_positions_sha256"),
    "leaves",
    *(f"leaf_{name}_sha256" for name in ("centres", "cards", "texcoords", "corners", "colours", "normals")),
    *("leaf_wind_weights_sha256", "leaf_wind_matrices_sha256"),
]
RESULTS = len(COLUMNS) - 5


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16] if data else ""


def _read(emu: Emu, address: int, size: int) -> bytes:
    if size > MOST_BYTES:
        raise EmuError(f"an array of {size} bytes: its count was never set")
    return emu.read(address, size) if address and size else b""


class Tree:
    """One game's tree object, its memory holding `junk` wherever the game doesn't write."""

    def __init__(self, game: str, junk: int) -> None:
        self.game = game
        spt_oracles.FIXED_CLOCK = fo3_oracles.FIXED_CLOCK = CLOCKS[junk]
        if game == "oblivion":
            self.code = spt_oracles
            readers = DirtyOblivion(GameExe.locate())
            readers.emu.write(SEEDED_FROM_CLOCK, b"\x01")
        else:
            self.code = fo3_oracles
            readers = DirtyFallout3(locate_fallout3())
            readers.emu.replace_function(FALLOUT3_MALLOC, lambda emu: (emu.alloc(emu.stack_arg(0) + 1), 0))
        self.readers, self.emu = readers, readers.emu
        self.emu.stop_at(OBLIVION_THROW if game == "oblivion" else FALLOUT3_THROW, "error")
        readers.junk = junk
        self.emu.write(STACK, bytes([junk]) * STACK_SIZE)
        self._construct()

    def _construct(self) -> None:
        self.tree = self.emu.alloc(self.code.TREE_OBJECT_SIZE)
        self.emu.write(self.tree, bytes([self.readers.junk]) * self.code.TREE_OBJECT_SIZE)
        self.emu.call(self.code.TREE_CONSTRUCTOR, ecx=self.tree)

    def another(self) -> Tree:
        """A second tree in the same running game."""
        second = copy.copy(self)
        second._construct()
        return second

    def _attempt(self, call: Callable[[], int]) -> str:
        try:
            return "ok" if call() & 0xFF else "refused"
        except StoppedAtError as stop:
            return stop.name
        except ImportCalledError:
            raise
        except EmuError as error:
            if "exhausted" in str(error):
                return "memory"
            return "endless" if "instructions" in str(error) else "crash"

    def load(self, data: bytes) -> str:
        buffer = self.emu.alloc(FILE_ROOM)
        self.emu.write(buffer, data.ljust(FILE_ROOM, bytes([self.readers.junk])))
        return self._attempt(lambda: self.emu.call(self.code.LOAD_TREE, buffer, len(data), ecx=self.tree))

    def grow(self, seed: int = 1) -> str:
        emu = self.emu
        emu.call(BRANCH_DIMMING[self.game], 0.0, ecx=self.tree)
        for mesh, on, settings in (
            (emu.r32(self.tree + BRANCH_MESH), BRANCH_WIND_ON, BRANCH_WIND_SETTINGS),
            (emu.r32(self.tree + LEAF_MESH), LEAF_WIND_ON, LEAF_WIND_SETTINGS),
        ):
            emu.write(mesh + on, b"\x01")
            emu.write(emu.r32(mesh + settings) + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
            emu.write(emu.r32(mesh + settings) + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
        return self._attempt(
            lambda: emu.call(self.code.COMPUTE, 0, seed, 1, ecx=self.tree, instruction_limit=INSTRUCTION_LIMIT)
        )

    def _geometry(self, parts: int, branch: int = -1, frond: int = -1, leaf: int = -1) -> int:
        out = self.emu.alloc(self.code.GEOMETRY_OUT_SIZE)
        self.emu.write(out, bytes(self.code.GEOMETRY_OUT_SIZE))
        self.emu.call(self.code.GET_GEOMETRY, out, parts, branch, frond, leaf, ecx=self.tree)
        return out

    def lod_counts(self) -> tuple[int, int]:
        inner = self.emu.r32(self.tree)
        branches, leaves = (self.emu.r32(inner + at) & 0xFFFF for at in LOD_COUNTS[self.game])
        return branches, leaves

    def branches(self) -> list[object]:
        emu = self.emu
        out = self._geometry(self.code.GEOMETRY_BRANCHES, branch=0)
        words = struct.unpack("<16I", emu.read(out, 64))
        vertices = words[4] & 0xFFFF
        found: list[object] = [vertices]
        found += [_digest(_read(emu, words[index], size * vertices)) for index, size in ARRAYS.values()]
        counts, indices = [], b""
        for lod in range(min(self.lod_counts()[0], MOST_LODS)):
            words = struct.unpack("<16I", emu.read(self._geometry(self.code.GEOMETRY_BRANCHES, branch=lod), 64))
            strips = fo3_oracles._strip_indices(emu, words)
            counts.append(str(len(strips) // 2))
            indices += strips
        return [*found, " ".join(counts), _digest(indices)]

    def fronds(self) -> list[object]:
        out = self._geometry(self.code.GEOMETRY_FRONDS, frond=0)
        words = struct.unpack("<16I", self.emu.read(out + 0x3C, 64))
        vertices = words[4] & 0xFFFF
        return [vertices, _digest(_read(self.emu, words[9], 12 * vertices))]

    def leaf_tables(self) -> list[dict[str, bytes]]:
        emu = self.emu
        found = []
        for lod in range(min(self.lod_counts()[1], MOST_LODS)):
            out = self._geometry(self.code.GEOMETRY_LEAVES, leaf=lod)
            table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
            count = table[3] & 0xFFFF if table[0] & 0xFF else 0
            found.append(
                {
                    "centres": _read(emu, table[6], 12 * count),
                    "cards": _read(emu, table[5], count),
                    "texcoords": fo3_oracles._behind(emu, table[7], count, CARD_TEXCOORDS),
                    "corners": fo3_oracles._behind(emu, table[8], count, CARD_CORNERS),
                    "colours": _read(emu, table[9], 4 * count),
                    "normals": _read(emu, table[10], 12 * count),
                    "wind_weights": _read(emu, table[13], 4 * count),
                    "wind_matrices": _read(emu, table[14], count),
                }
            )
        return found

    def leaves(self) -> list[object]:
        tables = self.leaf_tables()
        names = list(tables[0]) if tables else ["" for _ in range(8)]
        joined = [_digest(b"".join(table[name] for table in tables)) for name in names]
        return [" ".join(str(len(table["cards"])) for table in tables), *joined]


def _part(read: Callable[[], list[object]], columns: int) -> list[object]:
    try:
        return read()
    except ImportCalledError:
        raise
    except EmuError:
        return ["crash", *[""] * (columns - 1)]


def outcome(game: str, data: bytes, junk: int) -> list[object]:
    tree = Tree(game, junk)
    loading = tree.load(data)
    if loading != "ok":
        return [loading, "", *[""] * RESULTS]
    growth = tree.grow()
    if growth != "ok":
        return [loading, growth, *[""] * RESULTS]
    parts = [*_part(tree.branches, 9), *_part(tree.fronds, 2), *_part(tree.leaves, 9)]
    return [loading, growth, *parts]


def edits_text(edits: Case) -> str:
    return " ".join(f"{position}:{removed}:{inserted.hex()}" for position, removed, inserted in sorted(edits))


def _run(job: tuple[str, str, bytes, Case]) -> list[object]:
    game, name, data, edits = job
    first, second = (outcome(game, edited(data, edits), junk) for junk in JUNK)
    results = COLUMNS[2:4] + COLUMNS[5:]
    undefined = [column for column, a, b in zip(results, first, second, strict=True) if a != b]
    kept = [("" if a != b else a) for a, b in zip(first, second, strict=True)]
    return [name, edits_text(edits), *kept[:2], " ".join(undefined), *kept[2:]]


# These truncate a number that doesn't fit an integer, and the C runtime does that with SSE2 where the processor has it.
DIFFERENT_WITH_SSE2 = ("13006 = 1 in 13000, extrusions", "14008 = -1 in 13000, extrusions")


def write_with_sse2(data: bytes, every: dict[str, Case]) -> None:
    DirtyOblivion.processor_has_sse2 = True
    rows = [_run(("oblivion", name, data, every[name])) for name in DIFFERENT_WITH_SSE2]
    DirtyOblivion.processor_has_sse2 = False
    write_cases(
        "spt-malformed-sse2",
        generator="re/libspt_re/malformed.py (spt-malformed-sse2)",
        exe_sha256=GameExe.locate().sha256,
        columns=COLUMNS[:4],
        rows=[row[:4] for row in rows],
    )


def main() -> None:
    data = made_up_file().data
    every = cases()
    write_with_sse2(data, every)
    jobs = [(game, name, data, edits) for game in ("oblivion", "fallout3") for name, edits in every.items()]
    with ProcessPoolExecutor(PROCESSES) as pool:
        rows = list(pool.map(_run, jobs, chunksize=4))
    write_cases(
        "spt-made-up-file",
        generator="re/libspt_re/made_up.py",
        exe_sha256="none: the file is made up, no game's code or data is in it",
        columns=["bytes", "file"],
        rows=[[len(data), data.hex()]],
    )
    for table, sha256, first in (
        ("spt-malformed", GameExe.locate().sha256, 0),
        ("spt-fo3-malformed", locate_fallout3().sha256, len(every)),
    ):
        written = write_cases(
            table,
            generator=f"re/libspt_re/malformed.py ({table})",
            exe_sha256=sha256,
            columns=COLUMNS,
            rows=rows[first : first + len(every)],
        )
        print(f"{written}: {len(every)} cases")


if __name__ == "__main__":
    main()
