# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Which outputs of the library each little-known field changes, also those the games never ask for.

    uv run --project re spt-unread-field-oracles

One field of the made-up file at a time gets another value, and every output of the grown tree is
compared. Then the library's own billboards, with chosen quads, flags, views and camera directions.
"""

from __future__ import annotations

import itertools
import struct
from multiprocessing import Pool

from libspt_re import fo3_oracles, spt_oracles
from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.made_up import FROND_TEXTURE, MATERIAL, Edit, MadeUpFile, edited, made_up_file, number, valued
from libspt_re.made_up_extras import FLIP, GAMES, _bits, _global_map
from libspt_re.malformed import JUNK, MOST_LODS, Tree, _cards, _digest, _fronds_on, _read, edits_text
from libspt_re.oracle import write_cases

GET_TEXTURES = {"oblivion": 0x0078A890, "fallout3": 0x00C64520}  # thiscall (out)
CAMERA_DIRECTION = {"oblivion": 0x00B2B6D8, "fallout3": 0x01200A58}
VIEW_COUNT = 0x54  # a word in the tree object; the constructor's 0 stays, no code in the games sets it
PROCESSES = 4
TREES_PER_PROCESS = 8  # an emulator's memory isn't all given back while its process runs
WIND_SETTINGS = 0x10  # pointer in the tree object
GEOMETRY_BILLBOARD = 8
BILLBOARD, SECOND_BILLBOARD, FLAT_BILLBOARD = 0xF0, 0x104, 0x118  # in GetGeometry's output, 20 bytes each

BEFORE_THE_LIST = 0xFFFFFFE0  # where the last of 0 quads is

VERTEX_ARRAYS = {  # in GetGeometry's branch and frond words: the pointer's index and the bytes per vertex
    "colours": (5, 4),
    "normals": (6, 12),
    "binormals": (7, 12),
    "tangents": (8, 12),
    "positions": (9, 12),
    "texcoords": (10, 8),
    "shadow_texcoords": (11, 8),
    "wind_weights": (12, 4),
    "wind_matrices": (13, 1),
}
Fields = tuple[tuple[str, int, object], ...]
OTHER_MATERIAL = (0.1, 0.2, 0.3, 0.25, 0.35, 0.45, 0.9, 0.8, 0.7, 0.15, 0.25, 0.35, 64.0)
OTHER_QUAD = (0.9, 0.8, 0.1, 0.8, 0.1, 0.2, 0.9, 0.2)

CHANGES: Fields = (
    ("1002", 2002, 1),
    ("1002", 2004, 7),
    ("1004", 3003, 0),
    ("1004", 3004, -1.0),
    ("1004", 3005, -1.0),
    ("1004", 3006, 0),
    ("map 0", 4007, 0.25),
    ("1011", 5000, (0.0, 1.0, 0.5)),
    ("1011", 5001, (0.0, 1.0, 0.5)),
    ("1011", 5002, (-20.25, 20.25, 0.48)),
    ("1011", 5003, (0.0, 0.25, 1.0)),
    ("1011", 5006, 0),
    ("8000", 8002, 1),
    ("8000", 8002, 2),
    ("8000", 8003, OTHER_MATERIAL),
    ("8000", 8005, OTHER_MATERIAL),
    ("8000", 8008, 1),
    ("8000", 8008, 2),
    ("8000", 8009, OTHER_MATERIAL),
    ("10000", 10003, [OTHER_QUAD]),
    ("10000", 10004, [OTHER_QUAD]),
    ("10000", 10005, "other.dds"),
    ("10000", 10006, 0),
    ("10000", 10007, 1),
    ("18000", 18004, (0.3, 0.4, 0.5)),
    ("18000", 18005, "other.dds"),
)
MATERIAL_PARTS = ("diffuse", "ambient", "specular", "emissive", "shininess")
CARD_FIELDS = {7006: bytes(range(90, 98)), 7008: 90, 7016: 1.0}
EFFECT_COLUMNS = ["leaf_light", "leaves_from", "case", "edits", "changed"]


def _vertex_arrays(tree: Tree, kind: str, words: tuple[int, ...]) -> dict[str, object]:
    vertices = words[4] & 0xFFFF
    return {
        f"{kind}_{name}": _digest(_read(tree.emu, words[index], size * vertices))
        for name, (index, size) in VERTEX_ARRAYS.items()
    }


def _string(tree: Tree, address: int) -> str:
    return tree.emu.read(address, 64).split(b"\0")[0].decode("latin-1") if address else ""


def _textures(tree: Tree) -> dict[str, object]:
    out = tree.emu.alloc(0x20)
    tree.emu.write(out, bytes(0x20))
    tree.emu.call(GET_TEXTURES[tree.game], out, ecx=tree.tree)
    bark, leaves, leaf_names, fronds, frond_names, composite, shadow = struct.unpack("<7I", tree.emu.read(out, 28))
    names = {"bark_name": [bark], "composite_name": [composite], "shadow_name": [shadow]}
    for kind, count, table in (("leaf_names", leaves, leaf_names), ("frond_names", fronds, frond_names)):
        names[kind] = [tree.emu.r32(table + 4 * index) for index in range(count & 0xFFFF)]
    return {name: [_string(tree, address) for address in addresses] for name, addresses in names.items()}


def _handed_out(emu: Emu, out: int) -> list[list[object]]:
    """Of each of the library's billboards that is drawn: its quad, its corners and its alpha."""
    found: list[list[object]] = []
    for at in (BILLBOARD, SECOND_BILLBOARD, FLAT_BILLBOARD):
        drawn, quad, corners, alpha = struct.unpack("<B3xIIf", emu.read(out + at, 16))
        if not drawn:
            found.append(["", "", ""])
            continue
        if quad >= BEFORE_THE_LIST:
            values = "outside the list"
        else:
            values = " ".join(f"{value:g}" for value in struct.unpack("<8f", emu.read(quad, 32))) if quad else "none"
        held = " ".join(_bits(value) for value in struct.unpack("<12f", emu.read(corners, 48))) if corners else ""
        found.append([values, held, _bits(alpha)])
    return found


def _billboards(tree: Tree) -> dict[str, object]:
    """What the library hands out for its own billboards, with the tree at its farthest."""
    emu, code = tree.emu, tree.code
    emu.write(code.BILLBOARD_IS_A_LOD, b"\x01")
    level = emu.r32(tree.tree) + code.LOD_LEVEL
    before = emu.read(level, 4)
    emu.write(level, struct.pack("<f", 0.0))
    out = tree._geometry(GEOMETRY_BILLBOARD)
    emu.write(level, before)
    emu.write(code.BILLBOARD_IS_A_LOD, b"\x00")
    return dict(zip(("billboard", "second_billboard", "flat_billboard"), _handed_out(emu, out), strict=True))


def _outputs(tree: Tree) -> dict[str, object]:
    emu, code = tree.emu, tree.code
    found = _textures(tree) | _billboards(tree)
    branches, _ = tree.lod_counts()
    for kind, at, parts, argument, lods in (
        ("branch", 0, code.GEOMETRY_BRANCHES, "branch", branches),
        ("frond", 0x3C, code.GEOMETRY_FRONDS, "frond", 2),
    ):
        strips = []
        for lod in range(min(lods, MOST_LODS)):
            words = struct.unpack("<16I", emu.read(tree._geometry(parts, **{argument: lod}) + at, 64))
            strips.append(_digest(fo3_oracles._strip_indices(emu, words)))
            if lod == 0:
                found |= _vertex_arrays(tree, kind, words)
        found[f"{kind}_indices"] = strips
    for name in ("centres", "cards", "texcoords", "corners", "colours", "normals", "wind_weights", "wind_matrices"):
        found[f"leaf_{name}"] = [_digest(table[name]) for table in tree.leaf_tables()]
    settings = emu.r32(tree.tree + WIND_SETTINGS)
    found["wind_settings"] = [emu.read(settings + at, 4)[::-1].hex() for at in (0, 4, 0x18, 0x1C, 0x20, 0x24)]
    found["bounds"] = emu.read(emu.r32(tree.tree + code.TREE_BOUNDS), 28).hex()
    return found


def _card(made: MadeUpFile, changed: int | None) -> Edit:
    """A 7000 block whose first card has another value for field `changed`."""
    block = _cards()["two LODs"]
    if changed is not None:
        start = block.index(number(changed)) + 4
        value = valued(changed, CARD_FIELDS[changed])[4:]
        block = block[:start] + value + block[start + len(value) :]
    return made.after("header end", block)


def _effect_cases(light: int, leaves: str) -> dict[str, tuple[Edit, ...]]:
    made = made_up_file()
    always = [_fronds_on(made)]
    if leaves == "the 7000 block":
        always.append(made.replaced("9005/9011", valued(9011, 2)))
        found = {"base": (_card(made, None),)}
        found |= {f"{tag} of the first card": (_card(made, tag),) for tag in CARD_FIELDS}
    else:
        found = {"base": ()}
        for block, tag, value in CHANGES:
            shown = value if isinstance(value, int) else "another"
            found[f"{tag} = {shown}"] = (made.replaced(f"{block}/{tag}", valued(tag, value)),)
        found["20002"] = (made.after("10000", _global_map(valued(20002, "global.dds"))),)
        found["20003 = 0"] = (made.after("10000", _global_map(valued(20003, 0))),)
        found["20004 = 1"] = (made.after("10000", _global_map(valued(20004, 1))),)
        for index, part in enumerate(MATERIAL_PARTS):
            floats = slice(3 * index, 3 * index + 3)
            material = list(MATERIAL)
            material[floats] = OTHER_MATERIAL[floats]
            found[f"8005, only its {part}"] = (made.replaced("8000/8005", valued(8005, tuple(material))),)
    lighting = made.replaced("8000/8004", valued(8004, light))
    every = {name: (*always, lighting, *edits) for name, edits in found.items()}
    for other in (2, -1) if light == 0 else ():
        every[f"8004 = {other}"] = (*always, made.replaced("8000/8004", valued(8004, other)), *found["base"])
    return every


def _lit_tree(game: str, edits: tuple[Edit, ...], junk: int = JUNK[0]) -> Tree:
    tree = Tree(game, junk)
    for index, values in spt_oracles.CHOSEN_LIGHTS.items():
        tree.emu.write(tree.code.LIGHT_ON + index, b"\x01")
        tree.emu.write(tree.code.LIGHTS + 0x40 * index, struct.pack("<16f", *values))
    if (tree.load(edited(made_up_file().data, edits)), tree.grow()) != ("ok", "ok"):
        raise ValueError("the made-up file doesn't grow")
    return tree


def _effects(job: tuple[str, int, str, str]) -> tuple[list[object], dict[str, object]]:
    game, light, leaves, name = job
    edits = _effect_cases(light, leaves)[name]
    return [light, leaves, name, edits_text(edits)], _outputs(_lit_tree(game, edits))


def _numbered_quads(count: int) -> list[tuple[float, ...]]:
    return [tuple(view + corner / 16 for corner in range(1, 9)) for view in range(1, count + 1)]


QUAD_COUNTS = (0, 1, 5)
DIRECTIONS = ((1.0, 0.0), (0.6, 0.8), (0.0, 1.0), (-0.8, 0.6), (-1.0, 0.0), (-0.6, -0.8), (0.0, -1.0), (0.8, -0.6))
BILLBOARD_COLUMNS = ["10003", "20003", "20004", "flip", "views", "nearest_only", "direction_x", "direction_y"]
BILLBOARD_COLUMNS += [f"{name}{part}" for name in ("", "second_", "flat_") for part in ("quad", "corners", "alpha")]


def _own_billboards(job: tuple[str, int, int, int, int]) -> list[list[object]]:
    game, count, flat, around, flip = job
    made = made_up_file()
    tree = Tree(game, JUNK[0])
    emu, code = tree.emu, tree.code
    emu.write(FLIP[game], bytes([flip]))
    data = edited(
        made.data,
        (
            made.replaced("10000/10003", valued(10003, _numbered_quads(count))),
            made.after("10000", _global_map(valued(20003, flat) + valued(20004, around))),
        ),
    )
    if (tree.load(data), tree.grow()) != ("ok", "ok"):
        raise ValueError(f"{job}: the made-up file doesn't grow")
    rows = []
    view_counts = (0, 4) if around and count == 5 else (0,)
    for views, nearest in ((0, 0), *((4, nearest) for nearest in (0, 1) if 4 in view_counts)):
        emu.write(tree.tree + VIEW_COUNT, struct.pack("<H", views))
        for x, y in DIRECTIONS if views else DIRECTIONS[:1]:
            emu.write(CAMERA_DIRECTION[game], struct.pack("<3f", x, y, 0.0))
            emu.write(code.BILLBOARD_IS_A_LOD, b"\x01")
            emu.write(emu.r32(tree.tree) + code.LOD_LEVEL, struct.pack("<f", 0.0))
            out = tree._geometry(GEOMETRY_BILLBOARD | (0x20 if nearest else 0))
            row: list[object] = [count, flat, around, flip, views, nearest, _bits(x), _bits(y)]
            row += [value for billboard in _handed_out(emu, out) for value in billboard]
            rows.append(row)
    return rows


SHADES = (None, 0, 90, 200, 255)
SHADE_COLUMNS = ["7008", "junk", "first_card_colour"]


def _shades(job: tuple[str, int]) -> list[list[object]]:
    """A 7000 block's card in static light: what its shade does, and what it is when the file has none."""
    game, junk = job
    made = made_up_file()
    rows = []
    for shade in SHADES:
        card = _cards()["two LODs"]
        given = valued(7008, 200)
        at = card.index(given)
        card = card[:at] + (b"" if shade is None else valued(7008, shade)) + card[at + len(given) :]
        edits = (
            made.after("header end", card),
            made.replaced("9005/9011", valued(9011, 2)),
            made.replaced("8000/8004", valued(8004, 1)),
            made.replaced("8000/8006", valued(8006, 1.0)),
            made.replaced("8000/8007", valued(8007, 2)),
        )
        tree = _lit_tree(game, edits, junk)
        rows.append(["none" if shade is None else shade, junk, tree.leaf_tables()[0]["colours"][:4].hex()])
    return rows


FROND_QUADS = [
    (0.75, 0.875, 0.25, 0.8125, 0.3125, 0.125, 0.6875, 0.0625),
    (1.75, 1.875, 1.25, 1.8125, 1.3125, 1.125, 1.6875, 1.0625),
]
FROND_COLUMNS = ["10004", "flip", "vertices", "texcoords"]


def _frond_quads(job: tuple[str, int, int]) -> list[object]:
    """The texture coordinates of the fronds, with two frond textures and some quads for them."""
    game, quads, flip = job
    made = made_up_file()
    texture = number(14000) + b"".join(valued(tag, value) for tag, value in FROND_TEXTURE) + number(14001)
    edits = (
        _fronds_on(made),
        made.replaced("frond texture count", number(2)),
        made.after("frond texture 0", texture),
        made.replaced("10000/10004", valued(10004, FROND_QUADS[:quads])),
    )
    tree = Tree(game, JUNK[0])
    tree.emu.write(FLIP[game], bytes([flip]))
    if (tree.load(edited(made.data, edits)), tree.grow()) != ("ok", "ok"):
        raise ValueError(f"{job}: the made-up file doesn't grow")
    words = struct.unpack("<16I", tree.emu.read(tree._geometry(tree.code.GEOMETRY_FRONDS, frond=0) + 0x3C, 64))
    vertices = words[4] & 0xFFFF
    return [quads, flip, vertices, tree.emu.read(words[VERTEX_ARRAYS["texcoords"][0]], 8 * vertices).hex()]


def main() -> None:
    effects = [
        (game, light, leaves, name)
        for game in GAMES
        for light, leaves in itertools.product((0, 1), ("growth", "the 7000 block"))
        for name in _effect_cases(light, leaves)
    ]
    own = [(game, *rest) for game in GAMES for rest in itertools.product(QUAD_COUNTS, (0, 1), (0, 1), (0, 1))]
    with Pool(PROCESSES, maxtasksperchild=TREES_PER_PROCESS) as pool:
        outcomes = pool.map(_effects, effects, chunksize=1)
        billboards = pool.map(_own_billboards, own, chunksize=1)
        shades = pool.map(_shades, list(itertools.product(GAMES, JUNK)), chunksize=1)
        frond_jobs = list(itertools.product(GAMES, range(3), (0, 1)))
        frond_quads = pool.map(_frond_quads, frond_jobs, chunksize=1)
    for game, prefix in GAMES.items():
        rows: list[list[object]] = []
        base: dict[str, object] = {}
        for job, (given, outputs) in zip(effects, outcomes, strict=True):
            if job[0] == game:
                base = outputs if job[3] == "base" else base
                rows.append([*given, " ".join(name for name in outputs if outputs[name] != base[name])])
        sha256 = (GameExe.locate() if game == "oblivion" else locate_fallout3()).sha256
        own_rows = [row for job, found in zip(own, billboards, strict=True) if job[0] == game for row in found]
        shade_rows = [
            row
            for (of, _), found in zip(itertools.product(GAMES, JUNK), shades, strict=True)
            if of == game
            for row in found
        ]
        frond_rows = [row for (of, *_), row in zip(frond_jobs, frond_quads, strict=True) if of == game]
        for table, columns, table_rows in (
            (f"{prefix}-field-effects", EFFECT_COLUMNS, rows),
            (f"{prefix}-library-billboards", BILLBOARD_COLUMNS, own_rows),
            (f"{prefix}-card-shades", SHADE_COLUMNS, shade_rows),
            (f"{prefix}-frond-quads", FROND_COLUMNS, frond_rows),
        ):
            written = write_cases(
                table,
                generator=f"re/libspt_re/unread_fields.py ({table})",
                exe_sha256=sha256,
                columns=columns,
                rows=table_rows,
            )
            print(f"{written}: {len(table_rows)} cases")


if __name__ == "__main__":
    main()
