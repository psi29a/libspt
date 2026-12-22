# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run both games' own leaf-mesh code on grown trees and keep the vertices they would draw as oracle cases.

    uv run --project re spt-leaf-drawing-oracles <folder with <game>/trees/*.spt>

The game's mesh classes are replaced where they take over finished arrays, so the cases hold exactly
what the renderer gets. notes/spt-in-play.md says what each address is.
"""

from __future__ import annotations

import struct
import sys
from collections.abc import Callable
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass
from itertools import chain
from pathlib import Path

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.spt_models import read_spt
from libspt_re.spt_oracles import (
    CHOSEN_MATRIX_COUNT,
    CHOSEN_MATRIX_START,
    COMPUTE,
    LEAF_MESH,
    LEAF_WIND_ON,
    LEAF_WIND_SETTINGS,
    LOAD_TREE,
    SEEDED_FROM_CLOCK,
    TREE_CONSTRUCTOR,
    TREE_OBJECT_SIZE,
    WIND_MATRIX_COUNT,
    WIND_MATRIX_START,
    GameReaders,
    _digest,
)

PROCESSES = 6
TREE_MODEL_SIZE, TREE_MODEL_TREE = 0x80, 0xC
MESH_SIZE, VIRTUAL_FUNCTIONS = 0x100, 0x80
RETURN_ZERO_POP_ONE = b"\x33\xc0\xc2\x04\x00"
TEXTURES_OUT_SIZE, LEAF_TEXTURES = 0x20, 1  # count at word 1, name pointers at word 2
CORNERS = 4
FALLOUT3_RENDERER_ALLOCATORS = (0x00C81250, 0x00C81110)  # cdecl (size): objects, arrays
FALLOUT3_RENDERER_FREES = (0x00C81290, 0x00C810F0)  # cdecl


@dataclass(frozen=True)
class Builder:
    build: int  # thiscall on the game's tree model, (tree record)
    textures: int  # thiscall on the tree, (out): the texture names the library hands out
    mesh_data: int  # thiscall (vertices, positions, normals, colours, texcoords, sets, method, triangles, indices)
    mesh_data_arguments: int
    make_mesh: int  # thiscall (LOD, vertex blend data, leaf shader data)
    set_mesh_properties: dict[int, int]  # renderer set-up without effect on the arrays, and its argument count


OBLIVION = Builder(0x005622B0, 0x0078A890, 0x0071FB40, 9, 0x007F1960, {0x006C61E0: 1})
FALLOUT3 = Builder(0x006CD6A0, 0x00C64520, 0x00C9E000, 9, 0x00BB1E10, {0x00C96780: 1, 0x00C967F0: 1})

COLUMNS = [
    *("file", "texture_names", "names_handed_out", "lod", "vertices", "triangles"),
    *(f"first_leaf_{name}" for name in ("texcoords", "wind_and_corner")),
    *(f"{name}_sha256" for name in ("positions", "normals", "texcoords", "wind_and_corner", "indices")),
]


def _renamed(data: bytes, change: Callable[[str], str]) -> bytes:
    """The file with its last leaf map's texture name changed, to one of the same length."""
    old = str(read_spt(data).leaf_maps[-1][4003])
    new = change(old)
    if len(new) != len(old):
        raise ValueError("the new name must be as long as the old one")
    at = data.rfind(old.encode("latin-1"), 0, data.find(struct.pack("<I", 1005)))
    if at < 0:
        raise ValueError("the last leaf map's texture name isn't in the file as read")
    return data[:at] + new.encode("latin-1") + data[at + len(old) :]


def _with_dynamic_leaf_lighting(data: bytes) -> bytes:
    """The file with field 8004 at 0, which is what the games set before growth."""
    field = struct.pack("<I", 8004)
    if data.count(field) != 1:
        raise ValueError("the file doesn't hold field 8004 exactly once")
    at = data.find(field) + len(field)
    return data[:at] + bytes(4) + data[at + 4 :]


NAME_CHANGES: dict[str, Callable[[str], str]] = {
    "as shipped": lambda name: name,
    "last one in capitals": lambda name: name[: name.rfind("\\") + 1] + name[name.rfind("\\") + 1 :].upper(),
    "last one in another folder": lambda name: "X" + name[1:],
    "last one with another extension": lambda name: name[:-3] + "dds",
    "last one after a forward slash": lambda name: "/".join(name.rsplit("\\", 1)),
}
RENAMED_FILE = "obl/shrubgenericelderberrysu.spt"
FILES = {
    "oblivion": (
        RENAMED_FILE,
        "obl/shrubboxwood.spt",
        "obl/shrubms14boxwood.spt",
        "obl/treems14willowoakyoungsu.spt",
        "si/dbush03.spt",
    ),
    "fallout3": (RENAMED_FILE, "fo3/wastelandshrub01.spt", "fo3/wastelandundergrowth01.spt", "fo3/euonymusbush01.spt"),
}


class LeafMeshes:
    """Hooks where the builder hands its arrays to the renderer's classes, and what it handed over."""

    def __init__(self, emu: Emu, zeroed: Callable[[int], int], builder: Builder) -> None:
        self.emu, self.zeroed, self.builder = emu, zeroed, builder
        self.arrays: list[dict[str, bytes]] = []
        stub = zeroed(16)
        emu.write(stub, RETURN_ZERO_POP_ONE)
        self.virtual_table = zeroed(4 * VIRTUAL_FUNCTIONS)
        emu.write(self.virtual_table, struct.pack("<I", stub) * VIRTUAL_FUNCTIONS)
        emu.replace_function(builder.mesh_data, self._take_mesh_data)
        emu.replace_function(builder.make_mesh, self._take_blend_data)
        for address, arguments in builder.set_mesh_properties.items():
            emu.replace_function(address, lambda _emu, arguments=arguments: (0, arguments))

    def _object(self) -> int:
        address = self.zeroed(MESH_SIZE)
        self.emu.w32(address, self.virtual_table)
        return address

    def _take_mesh_data(self, emu: Emu) -> tuple[int, int]:
        vertices, triangles = emu.stack_arg(0) & 0xFFFF, emu.stack_arg(7) & 0xFFFF
        self.arrays.append(
            {
                "positions": emu.read(emu.stack_arg(1), 12 * vertices),
                "normals": emu.read(emu.stack_arg(2), 12 * vertices),
                "texcoords": emu.read(emu.stack_arg(4), 8 * vertices),
                "indices": emu.read(emu.stack_arg(8), 6 * triangles),
            }
        )
        return self._object(), self.builder.mesh_data_arguments

    def _take_blend_data(self, emu: Emu) -> tuple[int, int]:
        blend = emu.stack_arg(1)
        vertices = emu.r32(blend + 0xC) & 0xFFFF
        self.arrays[-1] |= {
            "lod": struct.pack("<I", emu.stack_arg(0) & 0xFFFF),
            "wind_and_corner": emu.read(emu.r32(blend + 8), 16 * vertices),
        }
        return self._object(), 3

    def build(self, tree: int) -> None:
        model = self.zeroed(TREE_MODEL_SIZE)
        self.emu.w32(model + TREE_MODEL_TREE, tree)
        self.emu.call(self.builder.build, 0, ecx=model)

    def names(self, tree: int) -> list[str]:
        out = self.zeroed(TEXTURES_OUT_SIZE)
        self.emu.call(self.builder.textures, out, ecx=tree)
        count, pointers = self.emu.r32(out + 4) & 0xFFFF, self.emu.r32(out + 8)
        read = (self.emu.read(self.emu.r32(pointers + 4 * i), 256) for i in range(count))
        return [name.split(b"\0", 1)[0].decode("latin-1") for name in read]


def _numbers(data: bytes, count: int) -> str:
    return " ".join(f"{value:.9g}" for value in struct.unpack(f"<{count}f", data[: 4 * count]))


def _grow_oblivion(data: bytes) -> tuple[Emu, Callable[[int], int], int]:
    readers = GameReaders(GameExe.locate())
    emu = readers.emu
    emu.hook_import("KERNEL32.dll!InterlockedDecrement", lambda _emu: (1, 1))
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    mesh = emu.r32(tree + LEAF_MESH)
    emu.write(mesh + LEAF_WIND_ON, b"\x01")
    settings = emu.r32(mesh + LEAF_WIND_SETTINGS)
    emu.write(settings + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
    emu.write(settings + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    return emu, readers.zeroed, tree


def _grow_fallout3(data: bytes) -> tuple[Emu, Callable[[int], int], int]:
    fallout3 = Fallout3(locate_fallout3())
    for allocator in FALLOUT3_RENDERER_ALLOCATORS:
        fallout3.emu.replace_function(allocator, lambda emu: (fallout3.zeroed(emu.stack_arg(0)), 0))
    for free in FALLOUT3_RENDERER_FREES:
        fallout3.emu.replace_function(free, lambda _emu: (0, 0))
    return fallout3.emu, fallout3.zeroed, fallout3.grow(data, wind=True)


def _cases(job: tuple[str, str, str, bytes]) -> list[list[object]]:
    game, file, names, data = job
    grow, builder = (_grow_oblivion, OBLIVION) if game == "oblivion" else (_grow_fallout3, FALLOUT3)
    emu, zeroed, tree = grow(_with_dynamic_leaf_lighting(_renamed(data, NAME_CHANGES[names])))
    meshes = LeafMeshes(emu, zeroed, builder)
    handed_out = "|".join(meshes.names(tree))
    meshes.build(tree)
    return [
        [
            *(file, names, handed_out),
            struct.unpack("<I", arrays["lod"])[0],
            len(arrays["positions"]) // 12,
            len(arrays["indices"]) // 6,
            _numbers(arrays["texcoords"], 2 * CORNERS),
            _numbers(arrays["wind_and_corner"], 4 * CORNERS),
            *(_digest(arrays[c.removesuffix("_sha256")]) for c in COLUMNS if c.endswith("_sha256")),
        ]
        for arrays in meshes.arrays
    ]


def main() -> None:
    folder = Path(sys.argv[1])
    jobs = [
        (game, file, names, (folder / file.replace("/", "/trees/")).read_bytes())
        for game, files in FILES.items()
        for file in files
        for names in (NAME_CHANGES if file == RENAMED_FILE else ("as shipped",))
    ]
    with ProcessPoolExecutor(PROCESSES) as pool:
        results = list(zip(jobs, pool.map(_cases, jobs), strict=True))
    for game, name, exe in (
        ("oblivion", "spt-leaf-drawing", GameExe.locate()),
        ("fallout3", "spt-fo3-leaf-drawing", locate_fallout3()),
    ):
        rows = list(chain.from_iterable(cases for job, cases in results if job[0] == game))
        generator = f"re/libspt_re/leaf_drawing.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=COLUMNS, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
