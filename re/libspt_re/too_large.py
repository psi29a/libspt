# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What Oblivion does with a tree too large for its 16-bit counts: the made-up file with more sides, pieces or branches.

    uv run --project re spt-too-large-oracles

The last columns come from the game's mesh builders, with every write checked against the buffer it goes to.
"""

from __future__ import annotations

import struct
from bisect import bisect_right
from concurrent.futures import ProcessPoolExecutor
from itertools import chain

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_WRITE
from unicorn.x86_const import UC_X86_REG_ESP

from libspt_re import spt_oracles as game
from libspt_re.emu import HEAP, HEAP_SIZE, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.leaf_drawing import OBLIVION, TREE_MODEL_SIZE, TREE_MODEL_TREE, LeafMeshes
from libspt_re.made_up import Edit, edited, made_up_file, valued
from libspt_re.malformed import edits_text
from libspt_re.oracle import write_cases

PROCESSES = 8
WRAP = 1 << 16
ADD_STRIP = 0x00796100  # thiscall on the branch geometry (LOD, indices, count)
CHOOSE_BRANCHES = 0x007A3C80  # throws growth's own strips away and adds those of each LOD
MAKE_BRANCH_MESHES, VERTICES_IN_USE_MARKED = 0x005616F0, 0x00561B12
LARGE_BUFFER = 1000
ROOM_WHILE_GROWING, ROOM_FOR_MESHES = 300_000, 1 << 21  # bytes behind each large buffer, for what goes past it

SIDES, PIECES, CHILDREN = "level 0/6008", "level 0/6009", "level 0/6012"
ONE_SIDED = {"level 1/6008": 1, "level 1/6009": 2}
BRANCH_CASES: dict[str, dict[str, float]] = {
    "as made up": {},
    "65,534 indices in one branch": {SIDES: 149, PIECES: 217, CHILDREN: 0.0},
    "65,536 indices in one branch": {SIDES: 254, PIECES: 128, CHILDREN: 0.0},
    "66,048 indices in one branch": {SIDES: 254, PIECES: 129, CHILDREN: 0.0},
    "a trunk over the limit with branches": {SIDES: 255, PIECES: 140},
    "many branches, too many indices": {CHILDREN: 3000.0},
    "65,535 vertices": {SIDES: 254, PIECES: 256, CHILDREN: 0.0},
    "65,536 vertices": {SIDES: 255, PIECES: 255, CHILDREN: 0.0},
    "65,792 vertices": {SIDES: 255, PIECES: 256, CHILDREN: 0.0},
    "many branches, too many vertices": {CHILDREN: 4000.0},
}
LEAF_CASES: dict[str, dict[str, float]] = {
    "as made up": {},
    "fewer than 16,384 leaves": {CHILDREN: 800.0, "level 1/6012": 60.0, **ONE_SIDED},
    "more than 16,384 leaves": {CHILDREN: 900.0, "level 1/6012": 70.0, **ONE_SIDED},
}
COLUMNS = [
    *("case", "edits", "part", "lod", "grown", "handed_out", "indices_grown", "indices_handed_out"),
    *("indices_sha256", "mesh_vertices", "growth_past_the_end", "mesh_past_the_end"),
]


def edits_of(changes: dict[str, float]) -> tuple[Edit, ...]:
    made = made_up_file()
    return tuple(made.replaced(name, valued(int(name.split("/")[1]), value)) for name, value in changes.items())


class GuardedGame(game.GameReaders):
    """The game's code, noting how far past the end of a buffer it writes."""

    def __init__(self) -> None:
        self.starts: list[int] = []
        self.ends: list[int] = []
        self.room = 0
        self.furthest = 0
        super().__init__(GameExe.locate())
        allocate = self.emu.alloc

        def noted(size: int, alignment: int = 16) -> int:
            address = allocate(size, alignment)
            self.starts.append(address)
            self.ends.append(address + size)
            if self.room and size > LARGE_BUFFER:
                allocate(self.room)
            return address

        self.emu.alloc = noted

        self.emu.uc.hook_add(UC_HOOK_MEM_WRITE, self._on_write, begin=HEAP, end=HEAP + HEAP_SIZE - 1)

    def furthest_since(self) -> int:
        """The most bytes past the end of a buffer since the last time this was asked."""
        furthest, self.furthest = self.furthest, 0
        return furthest

    def _on_write(self, _uc: object, _access: int, address: int, size: int, _value: int, _data: object) -> None:
        end = self.ends[bisect_right(self.starts, address) - 1]
        self.furthest = max(self.furthest, address + size - end)

    def grow(self, data: bytes) -> int:
        emu = self.emu
        emu.write(game.SEEDED_FROM_CLOCK, b"\x01")
        tree = self.zeroed(game.TREE_OBJECT_SIZE)
        emu.call(game.TREE_CONSTRUCTOR, ecx=tree)
        buffer = emu.alloc(len(data))
        emu.write(buffer, data)
        if not emu.call(game.LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
            raise ValueError("the game's reader refused the file")
        for part, wind_on, wind_settings in (
            (game.BRANCH_MESH, game.BRANCH_WIND_ON, game.BRANCH_WIND_SETTINGS),
            (game.LEAF_MESH, game.LEAF_WIND_ON, game.LEAF_WIND_SETTINGS),
        ):
            geometry = emu.r32(tree + part)
            emu.write(geometry + wind_on, b"\x01")
            settings = emu.r32(geometry + wind_settings)
            emu.write(settings + game.WIND_MATRIX_START, bytes([game.CHOSEN_MATRIX_START]))
            emu.write(settings + game.WIND_MATRIX_COUNT, bytes([game.CHOSEN_MATRIX_COUNT]))
        self.furthest_since()
        self.room = ROOM_WHILE_GROWING
        if not emu.call(game.COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
            raise ValueError("the game's growth failed")
        self.room = ROOM_FOR_MESHES
        return tree

    def geometry(self, tree: int, parts: int, branch: int = -1, leaf: int = -1) -> int:
        out = self.zeroed(game.GEOMETRY_OUT_SIZE)
        self.emu.call(game.GET_GEOMETRY, out, parts, branch, -1, leaf, ecx=tree)
        return out


def joined(strips: list[bytes]) -> bytes:
    """Strips as one, with the two indices between each pair that spt-growth.md describes."""
    whole = bytearray()
    for strip in strips:
        whole += (whole[-2:] + strip[:2] if whole and strip else b"") + strip
    return bytes(whole)


def _branches(case: str) -> list[list[object]]:
    edits = edits_of(BRANCH_CASES[case])
    guarded = GuardedGame()
    emu = guarded.emu
    strips: dict[int, list[tuple[int, int]]] = {}

    def on_strip(uc, _address: int, _size: int, _data: object) -> None:
        lod, indices, count = struct.unpack("<III", uc.mem_read(uc.reg_read(UC_X86_REG_ESP) + 4, 12))
        strips.setdefault(lod, []).append((indices, count))

    emu.uc.hook_add(UC_HOOK_CODE, on_strip, begin=ADD_STRIP, end=ADD_STRIP)
    emu.uc.hook_add(UC_HOOK_CODE, lambda *_: strips.clear(), begin=CHOOSE_BRANCHES, end=CHOOSE_BRANCHES)
    tree = guarded.grow(edited(made_up_file().data, edits))
    past_growing = guarded.furthest_since()
    geometry = emu.r32(tree + game.BRANCH_MESH)
    grown = (emu.r32(geometry + 0x70) - emu.r32(geometry + 0x6C)) // 12
    rows: list[list[object]] = []
    for lod in range(emu.r32(emu.r32(tree) + game.BRANCH_LOD_COUNT)):
        out = guarded.geometry(tree, game.GEOMETRY_BRANCHES, branch=lod)
        words = struct.unpack("<16I", emu.read(out, 64))
        if words[1] & 0xFFFF > 1:
            raise ValueError("more than one strip")
        handed_out = emu.r32(words[2]) & 0xFFFF if words[1] & 0xFFFF and words[2] else 0
        indices = emu.read(emu.r32(words[3]), 2 * handed_out) if handed_out else b""
        added = strips.get(lod, [])
        cut = joined([emu.read(at, 2 * (count % WRAP)) for at, count in added])
        if (len(cut) // 2 % WRAP, cut[: len(indices)]) != (handed_out, indices):
            raise ValueError(f"{case}, LOD {lod}: not the start of the joined strips")
        whole = sum(count for _, count in added) + 2 * max(len(added) - 1, 0)
        row = [case, edits_text(edits), "branches", lod, grown, words[4] & 0xFFFF, whole, handed_out]
        past = max((index + 1 for (index,) in struct.iter_unpack("<H", indices)), default=0) - (words[4] & 0xFFFF)
        rows.append([*row, game._digest(indices), "", past_growing, max(past, 0)])
    if _past_the_end_of_first_mesh(guarded, tree) != rows[0][-1]:
        raise ValueError(f"{case}: the mesh builder writes elsewhere")
    return rows


def _past_the_end_of_first_mesh(guarded: GuardedGame, tree: int) -> int:
    model = guarded.zeroed(TREE_MODEL_SIZE)
    guarded.emu.w32(model + TREE_MODEL_TREE, tree)
    guarded.emu.stop_at(VERTICES_IN_USE_MARKED, "marked")
    guarded.furthest_since()
    try:
        guarded.emu.call(MAKE_BRANCH_MESHES, 0, ecx=model)
    except StoppedAtError:
        pass
    return guarded.furthest_since()


def _leaves(case: str) -> list[list[object]]:
    edits = edits_of(LEAF_CASES[case])
    guarded = GuardedGame()
    emu = guarded.emu
    emu.hook_import("KERNEL32.dll!InterlockedDecrement", lambda _emu: (1, 1))
    tree = guarded.grow(edited(made_up_file().data, edits))
    past_growing = guarded.furthest_since()
    counts = []
    for lod in range(emu.r32(emu.r32(tree) + game.LEAF_LOD_COUNT) & 0xFFFF):
        out = guarded.geometry(tree, game.GEOMETRY_LEAVES, leaf=lod) + 0x78
        counts.append(emu.r32(out + 12) & 0xFFFF if emu.read(out, 1) != b"\0" else 0)
    furthest: list[int] = []
    at = OBLIVION.mesh_data
    emu.uc.hook_add(UC_HOOK_CODE, lambda *_: furthest.append(guarded.furthest_since()), begin=at, end=at)
    meshes = LeafMeshes(emu, guarded.zeroed, OBLIVION)
    guarded.furthest_since()
    meshes.build(tree)
    sizes = {struct.unpack("<I", a["lod"])[0]: len(a["positions"]) // 12 for a in meshes.arrays}
    past = dict(zip(sizes, furthest, strict=True))
    given = [case, edits_text(edits), "leaves"]
    return [
        [*given, lod, count, count, "", "", "", sizes.get(lod, 0), past_growing, past.get(lod, 0)]
        for lod, count in enumerate(counts)
    ]


def main() -> None:
    with ProcessPoolExecutor(PROCESSES) as pool:
        leaves = pool.map(_leaves, LEAF_CASES)
        rows = list(chain.from_iterable([*pool.map(_branches, BRANCH_CASES), *leaves]))
    written = write_cases(
        "spt-too-large",
        generator="re/libspt_re/too_large.py",
        exe_sha256=GameExe.locate().sha256,
        columns=COLUMNS,
        rows=rows,
    )
    print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
