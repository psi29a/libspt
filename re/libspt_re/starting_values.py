# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What each number of a tree is when the file doesn't give it, read from both games' memory.

    uv run --project re spt-starting-value-oracles

Two values of a field show where the game keeps it; loading the file without the field shows what is there.
Loading with different junk in the game's memory shows whether anything set it.
"""

from __future__ import annotations

import struct
from concurrent.futures import ProcessPoolExecutor
from itertools import chain

from libspt_re.emu import HEAP
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.made_up import (
    COMPOSITE,
    FROND_TEXTURE,
    FRONDS,
    LEAF,
    LEAF_MAPS,
    LEVELS,
    LIGHTING,
    LOD,
    LOD_ENGINE,
    PROPERTIES,
    SHADOW,
    TEXTURE_CONTROLS,
    WIND,
    Edit,
    edited,
    flares,
    made_up_file,
    valued,
)
from libspt_re.malformed import JUNK, PROCESSES, Tree
from libspt_re.oracle import write_cases
from libspt_re.spt_models import FIELD_TYPES, VECTOR

SAME_LENGTH = 0x1200  # a tag 0 ends reading, so zeros after the file change nothing but its length
CHUNK = 4096
SAMPLES: dict[str, tuple[object, object]] = {"int": (5, 11), "float": (0.8125, 0.3203125), "byte": (0, 1)}
FLOATS = {VECTOR: 3, "13 floats": 13, "8 floats": 8}
BLOCKS = {
    "1002": PROPERTIES,
    "level 1": LEVELS[1],
    "1004": LEAF,
    "map 0": LEAF_MAPS[0],
    "1011": WIND,
    "8000": LIGHTING,
    "9000": LOD,
    "9005": LOD_ENGINE,
    "10000": COMPOSITE,
    "13000": FRONDS,
    "frond texture 0": FROND_TEXTURE,
    "18000": SHADOW,
}
WHOLE_BLOCKS = {  # these have no optional fields: a file gives the block whole or not at all
    "15000 entry 1": ("15000", TEXTURE_CONTROLS[1]),
    "16000 entry 1": ("16000", flares(0)),
    "11000": ("11000", [(11002, 1)]),
    "": ("", [(16013, 99), (16014, 0.05), (21000, 1.0), (21001, 1.0)]),
}
COLUMNS = ["block", "tag", "part", "kept", "starts_as"]


def _loaded(game: str, junk: int, data: bytes) -> bytes:
    """The game's own memory after loading the file, blank where the game copied the file itself."""
    tree = Tree(game, junk)
    data = data.ljust(SAME_LENGTH, b"\0")
    state = tree.load(data)
    if state != "ok":
        raise ValueError(f"loading: {state}")
    used = tree.emu.alloc(1) - HEAP
    return tree.emu.read(HEAP, used).replace(data, bytes(SAME_LENGTH))


def _differences(first: bytes, second: bytes) -> list[int]:
    if len(first) != len(second):
        raise ValueError("the field's value changed how much memory the game uses")
    chunks = (at for at in range(0, len(first), CHUNK) if first[at : at + CHUNK] != second[at : at + CHUNK])
    return [at for chunk in chunks for at in range(chunk, min(chunk + CHUNK, len(first))) if first[at] != second[at]]


def _samples(tag: int, part: int) -> tuple[object, object]:
    kind = FIELD_TYPES[tag]
    if kind in FLOATS:
        first, second = SAMPLES["float"]
        others = [0.0] * FLOATS[kind]
        return tuple(tuple([*others[:part], value, *others[part + 1 :]]) for value in (first, second))
    return SAMPLES[kind]


def _shown(kind: str, data: bytes) -> str:
    if kind == "byte":
        return str(data[0])
    if kind == "int":
        return str(struct.unpack("<i", data)[0])
    return f"{struct.unpack('<f', data)[0]:.9g}"


def _start(job: tuple[str, str, int]) -> list[list[object]]:
    game, block, tag = job
    made = made_up_file()
    name = f"{block}/{tag}" if block else str(tag)
    absent_part = WHOLE_BLOCKS[block][0] or name if block in WHOLE_BLOCKS else name
    kind = FIELD_TYPES[tag]

    def load(junk: int, edit: Edit) -> bytes:
        return _loaded(game, junk, edited(made.data, (edit,)))

    absent = [load(junk, made.without(absent_part)) for junk in JUNK]
    rows: list[list[object]] = []
    for part in range(FLOATS.get(kind, 1)):
        first, second = (load(0, made.replaced(name, valued(tag, value))) for value in _samples(tag, part))
        width = 1 if kind == "byte" else 4
        places = {at // width * width for at in _differences(first, second)}
        found = {
            tuple(_shown("float" if kind in FLOATS else kind, memory[at : at + width]) for memory in absent)
            for at in places
        }
        starts = sorted({a if a == b else "never set" for a, b in found})
        rows.append([block, tag, part if kind in FLOATS else "", int(bool(places)), " or ".join(starts)])
    return rows


def main() -> None:
    blocks = BLOCKS | {name: fields for name, (_, fields) in WHOLE_BLOCKS.items()}
    fields = [(block, tag) for block, given in blocks.items() for tag, _ in given]
    numbers = [(block, tag) for block, tag in fields if FIELD_TYPES[tag] in (*SAMPLES, *FLOATS)]
    games = {"spt-starting-values": "oblivion", "spt-fo3-starting-values": "fallout3"}
    with ProcessPoolExecutor(PROCESSES) as pool:
        for table, game in games.items():
            rows = list(chain.from_iterable(pool.map(_start, [(game, *number) for number in numbers])))
            exe = GameExe.locate() if game == "oblivion" else locate_fallout3()
            generator = f"re/libspt_re/starting_values.py ({table})"
            written = write_cases(table, generator=generator, exe_sha256=exe.sha256, columns=COLUMNS, rows=rows)
            print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
