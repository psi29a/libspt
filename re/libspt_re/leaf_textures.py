# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Which quad of 10002 and which leaf map each leaf gets, and the shade its vertices carry.

    uv run --project re spt-leaf-texture-oracles

The quad cases run with room behind every array: with more quads than leaf maps the games write past
the end of one (notes/spt-reader.md, "Leaf textures").
"""

from __future__ import annotations

import itertools
import struct
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass

from libspt_re.emu import EmuError, ImportCalledError
from libspt_re.fo3_play import SET_LEAF_GROUPS as FALLOUT3_SET_LEAF_GROUPS
from libspt_re.leaf_drawing import FALLOUT3, OBLIVION, LeafMeshes, _grow_fallout3, _grow_oblivion, _numbers
from libspt_re.made_up import LEAF_MAPS, Edit, MadeUpFile, edited, made_up_file, number, valued
from libspt_re.made_up_extras import FLIP, GAMES, _write
from libspt_re.malformed import JUNK, PROCESSES, Tree, edits_text
from libspt_re.spt_oracles import CARD_CORNERS, CARD_TEXCOORDS, SET_LEAF_GROUPS
from libspt_re.unread_fields import numbered_quads

ROOM = 4096
SETTERS = {"oblivion": SET_LEAF_GROUPS, "fallout3": FALLOUT3_SET_LEAF_GROUPS}
LIBRARY_LEAF_GROUPS = 3
SHOWN = ("texcoords", "corners")
TEXTURE_COLUMNS = ["leaf_maps", "quads", "leaves_from", "edits", "groups", "flip", "without_room"]
TEXTURE_COLUMNS += ["leaf", "7011", "7007", "card", "undefined", *SHOWN]

GREEN_CARDS = ((0, 0), (3, 2))  # 7011 and 7007
SHADE_COLUMNS = ["7006", "green", "card", "third_numbers"]


@dataclass(frozen=True)
class Case:
    leaf_maps: int
    quads: int
    cards: tuple[tuple[int, int], ...] = ()  # 7011 and 7007 of a 7000 block's; none: the leaves are grown
    groups: int = LIBRARY_LEAF_GROUPS
    flip: int = 0

    def edits(self) -> tuple[Edit, ...]:
        made = made_up_file()
        found = [made.replaced("10000/10002", valued(10002, numbered_quads(self.quads)))]
        if self.leaf_maps < len(LEAF_MAPS):
            found.append(made.replaced("map count", number(self.leaf_maps)))
            found += [made.without(f"map {index}") for index in range(self.leaf_maps, len(LEAF_MAPS))]
        return (*found, *(_block(made, [[_card(*card) for card in self.cards]]) if self.cards else ()))


def _card(entry: int, group: int, colour: bytes = bytes(4)) -> bytes:
    fields = ((7006, colour + bytes(4)), (7007, group), (7010, (0.0, 0.0, 1.0)), (7011, entry))
    return number(7004) + b"".join(valued(tag, value) for tag, value in fields) + number(7005)


def _block(made: MadeUpFile, lods: list[list[bytes]]) -> tuple[Edit, ...]:
    levels = b"".join(number(7002) + b"".join(cards) + number(7003) for cards in lods)
    return (
        made.after("header end", number(7000) + number(len(lods)) + levels + number(7001)),
        made.replaced("9005/9011", valued(9011, len(lods))),
    )


def _every_entry(leaf_maps: int) -> tuple[tuple[int, int], ...]:
    return tuple((entry, 0) for entry in range(2 * leaf_maps))


TOO_LARGE = ((0, 0), (0, 1), (0, 2), (0, 3), (0, 7), (1, 2), (2, 2), (2, 7), (3, 5))
TEXTURE_CASES = [
    *(Case(maps, quads, _every_entry(maps)) for maps in (1, 2, 3) for quads in range(maps + 3)),
    *(Case(3, quads, _every_entry(3), flip=1) for quads in range(4)),
    *(Case(maps, quads) for maps, quads in ((3, 1), (3, 2), (1, 2))),
    *(Case(3, 3, TOO_LARGE, groups) for groups in (3, 2, 1)),
    Case(3, 1, TOO_LARGE, 2),
]


def _grown(game: str, case: Case, junk: int, room: int) -> dict[str, bytes]:
    """The first leaf LOD's arrays."""
    tree = Tree(game, junk)
    tree.readers.room_behind_arrays = room
    tree.emu.write(FLIP[game], bytes([case.flip]))
    loading = tree.load(edited(made_up_file().data, case.edits()))
    tree.emu.call(SETTERS[game], case.groups, ecx=tree.tree)
    if (loading, tree.grow()) != ("ok", "ok"):
        raise ValueError(f"{game}, {case}: the file doesn't grow")
    return tree.leaf_tables()[0]


def _without_room(game: str, case: Case) -> str:
    try:
        _grown(game, case, JUNK[0], room=0)
    except ImportCalledError:
        raise
    except EmuError:
        return "crash"
    return "ok"


def _leaf(table: dict[str, bytes], name: str, leaf: int) -> bytes:
    size = 4 * {"texcoords": CARD_TEXCOORDS, "corners": CARD_CORNERS}[name]
    return table[name][size * leaf : size * (leaf + 1)]


def _textures(job: tuple[str, Case]) -> list[list[object]]:
    game, case = job
    first, second = (_grown(game, case, junk, ROOM) for junk in JUNK)
    given = [case.leaf_maps, case.quads, "7000" if case.cards else "growth", edits_text(case.edits())]
    given += [case.groups, case.flip, _without_room(game, case)]
    rows = []
    for leaf, card in enumerate(first["cards"]):
        entry, group = case.cards[leaf] if case.cards else divmod(card, case.groups)
        shown = {name: _leaf(first, name, leaf) for name in SHOWN}
        undefined = [name for name in SHOWN if shown[name] != _leaf(second, name, leaf)]
        values = ["" if name in undefined else _numbers(data, len(data) // 4) for name, data in shown.items()]
        rows.append([*given, leaf, entry, group, card, " ".join(undefined), *values])
    return rows


def _greens() -> list[bytes]:
    """Every green byte, among others that would show if a game read one of them instead."""
    return [bytes((255 - green, green, green ^ 0x55, green ^ 0xAA)) for green in range(256)]


def _shades(game: str) -> list[list[object]]:
    made = made_up_file()
    lods = [[_card(*card, colour) for colour in _greens()] for card in GREEN_CARDS]
    grow, builder = (_grow_oblivion, OBLIVION) if game == "oblivion" else (_grow_fallout3, FALLOUT3)
    emu, zeroed, tree = grow(edited(made.data, _block(made, lods)))
    meshes = LeafMeshes(emu, zeroed, builder)
    meshes.build(tree)
    rows = []
    for (entry, group), arrays in zip(GREEN_CARDS, meshes.arrays, strict=True):
        numbers = struct.unpack(f"<{16 * len(lods[0])}f", arrays["wind_and_corner"])
        for leaf, colour in enumerate(_greens()):
            thirds = numbers[16 * leaf + 2 : 16 * (leaf + 1) : 4]
            card = LIBRARY_LEAF_GROUPS * entry + group
            rows.append([colour.hex(), colour[1], card, _numbers(struct.pack("<4f", *thirds), 4)])
    return rows


def main() -> None:
    jobs = list(itertools.product(GAMES, TEXTURE_CASES))
    with ProcessPoolExecutor(PROCESSES) as pool:
        textures = list(pool.map(_textures, jobs))
        shades = list(pool.map(_shades, GAMES))
    for game, shade_rows in zip(GAMES, shades, strict=True):
        rows = [row for (of, _), found in zip(jobs, textures, strict=True) if of == game for row in found]
        _write(game, "leaf-textures", TEXTURE_COLUMNS, rows, script="leaf_textures.py")
        _write(game, "leaf-shades", SHADE_COLUMNS, shade_rows, script="leaf_textures.py")


if __name__ == "__main__":
    main()
