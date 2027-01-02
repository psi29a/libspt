# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run both games' code that turns a grown tree into parts to draw.

    uv run --project re spt-tree-part-oracles

Which parts get an alpha test, which normal maps bring highlights, what becomes of a NaN in a branch's
vertices, whether the texture flip setting reaches their texture coordinates, and what Oblivion does with a
stand-in billboard when the grown tree arrives.
notes/tree-lighting.md says what each address is.
"""

from __future__ import annotations

import itertools
import struct
from collections.abc import Callable
from dataclasses import dataclass

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ECX

from libspt_re import billboard_states, fo3_oracles, spt_oracles
from libspt_re.billboards import (
    ALPHA_FLAGS,
    BLENDING,
    COMPARISON_SHIFT,
    GREATER,
    LOD_ALPHAS,
    TESTING,
)
from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.made_up import made_up_file
from libspt_re.made_up_extras import FLIP
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders

IMPORTS = {
    "TlsAlloc": (1, 0),
    "TlsGetValue": (0, 1),
    "TlsSetValue": (1, 2),
    "GetCurrentThreadId": (1, 0),
    "InterlockedDecrement": (1, 1),
    "InitializeCriticalSection": (0, 1),
    "InitializeCriticalSectionAndSpinCount": (1, 2),
}
METHOD_TABLE = 0x400
OBJECT_SIZE = 0x400

MODEL_KIND, MODEL_TREE = 0x08, 0x0C
WITHOUT_LIGHTING_SET_UP = 2  # the model's kind for which the parts' shaders are left for later
BRANCH_SHAPES, LEAF_SHAPES = 0x14, 0x18

NORMALS, BINORMALS, TANGENTS, TEXTURE_COORDINATES = 6, 7, 8, 10  # words of the library's geometry record
GEOMETRY_RECORD = 0x200
VECTOR, PAIR = 12, 8
SURE_MATCH = 20  # vertices whose coordinates together are in the drawn mesh only once
SPOILT_VERTEX = 5
NOT_A_NUMBER = struct.pack("<I", 0xFFC00000)


@dataclass(frozen=True)
class PartCode:
    """Where one game keeps the code and fields this module needs."""

    allocate: tuple[int, ...]
    make_parts: int  # thiscall on the tree model (scale)
    attach_property: int  # thiscall on the shape (property)
    other_arrays: tuple[int, ...]
    model_scale: int
    branch_lods: int
    leaf_lods: int
    unused: dict[int, int]  # functions of no interest here, with the number of their arguments
    free: tuple[int, ...]
    find_shader: int
    renderer: int
    prepare_slot: int
    set_branch_alpha: int  # thiscall on the drawn tree (LOD, alpha)
    set_leaf_alpha: int
    shape_flags: int
    pixel_format: int  # (Direct3D format, out)
    find_highlights: int  # thiscall on the shader property
    find_highlights_arguments: int
    property_flags: int
    property_normal_maps: int
    property_other_maps: tuple[int, ...]
    make_mesh: int  # thiscall on the tree model
    mesh_made: int
    flip: int


OBLIVION = PartCode(
    allocate=(),
    make_parts=0x005610C0,
    attach_property=0x00405680,
    other_arrays=(0x24, 0x28, 0x2C, 0x30),
    model_scale=0x50,
    branch_lods=0x007871F0,
    leaf_lods=0x00787200,
    unused={0x00564E30: 1, 0x00565510: 2},
    free=(),
    find_shader=0x007B4290,
    renderer=0x00B3F928,
    prepare_slot=0xB0,
    set_branch_alpha=0x00563D90,
    set_leaf_alpha=0x00563DE0,
    shape_flags=0x18,
    pixel_format=0x0076C3B0,
    find_highlights=0x007D8160,
    find_highlights_arguments=3,
    property_flags=0x1C,
    property_normal_maps=0xC0,
    property_other_maps=(0xBC,),
    make_mesh=0x005616F0,
    mesh_made=0x00719CB0,
    flip=FLIP["oblivion"],
)
FALLOUT3 = PartCode(
    allocate=(0x00C81250, 0x00C81110),
    make_parts=0x006CC210,
    attach_property=0x00589850,
    other_arrays=(0x24, 0x28),
    model_scale=0x48,
    branch_lods=0x00C64110,
    leaf_lods=0x00C64120,
    unused={0x006CF9F0: 2, 0x006D0540: 1},
    free=(0x00C810F0,),
    find_shader=0x00B60400,
    renderer=0x013256A8,
    prepare_slot=0xEC,
    set_branch_alpha=0x006D04A0,
    set_leaf_alpha=0x006D04F0,
    shape_flags=0x30,
    pixel_format=0x00D57830,
    find_highlights=0x00B83390,
    find_highlights_arguments=0,
    property_flags=0x20,
    property_normal_maps=0xB0,
    property_other_maps=(),
    make_mesh=0x006CCA30,
    mesh_made=0x00CA7400,
    flip=FLIP["fallout3"],
)
FO3_SHARED_NAME = 0x01318E00

NAME_WITH_SUFFIX = 0x007B4160  # (out, name, suffix)
TEXTURE_DATA, DATA_FORMAT_SLOT, DATA_FORMAT = 0x24, 0x0C, 0x14
HIGHLIGHTS = 1

ATTACH_REFERENCE = 0x00441EF0  # thiscall (reference, cell, model, flag)
REFERENCE_MODEL, REFERENCE_BASE_SLOT, REFERENCE_MODEL_SLOT = 0x3C, 0x170, 0x154
BASE_KIND, TREE_KIND = 0x04, 0x1E
ATTACH_TO_CELL = 0x004CEAD0  # thiscall on the cell (reference)
ALREADY_ASKED_FOR, ASK_FOR_REFERENCE = 0x004354F0, 0x00438060
ARRIVAL_CALLEES = {
    0x0043F240: 1,
    0x004D58B0: 0,
    0x007C5D00: 1,
    0x007B4280: 0,
    0x004D70E0: 0,
    0x0045A500: 0,
    0x004F9EC0: 0,
    0x004FBF90: 0,
    0x00440C80: 2,
    0x004D9310: 1,
    0x00707370: 2,
    0x009832E6: 0,
    0x005790E0: 0,
    0x00667420: 1,
    0x00707610: 0,
    0x007C7050: 0,
    0x00977C50: 0,
}


@dataclass
class Game:
    code: PartCode
    emu: Emu
    zeroed: Callable[[int], int]
    grow: Callable[[bytes], int]
    get_geometry: int

    @classmethod
    def oblivion(cls, exe: GameExe) -> Game:
        readers = GameReaders(exe)
        emu = readers.emu
        return cls(
            OBLIVION,
            emu,
            readers.zeroed,
            lambda data: spt_oracles.grow(readers, data, branch_wind=True),
            spt_oracles.GET_GEOMETRY,
        )._ready()

    @classmethod
    def fallout3(cls, exe: GameExe) -> Game:
        fallout3 = Fallout3(exe)
        fallout3.emu.w32(FO3_SHARED_NAME, fallout3.zeroed(16))
        return cls(
            FALLOUT3,
            fallout3.emu,
            fallout3.zeroed,
            lambda data: fallout3.grow(data, wind=True),
            fo3_oracles.GET_GEOMETRY,
        )._ready()

    def _ready(self) -> Game:
        for name, (value, arguments) in IMPORTS.items():
            self.emu.hook_import(f"KERNEL32.dll!{name}", lambda _e, made=(value, arguments): made)
        for address in self.code.allocate:
            self.emu.replace_function(address, lambda emu: (self.zeroed(max(emu.stack_arg(0), 1)), 0))
        for address in self.code.free:
            self.emu.replace_function(address, lambda _e: (0, 0))
        return self

    def method(self, value: int, arguments: int) -> int:
        address = self.zeroed(16)
        self.emu.write(address, b"\xb8" + struct.pack("<I", value) + b"\xc2" + struct.pack("<H", 4 * arguments))
        return address

    def instance(self, methods: dict[int, int]) -> int:
        made, table, nothing = self.zeroed(OBJECT_SIZE), self.zeroed(METHOD_TABLE), self.method(0, 0)
        for slot in range(0, METHOD_TABLE, 4):
            self.emu.w32(table + slot, methods.get(slot, nothing))
        self.emu.w32(made, table)
        return made

    def pointer_to(self, value: int) -> int:
        address = self.zeroed(16)
        self.emu.w32(address, value)
        return address


def part_alpha_tests(game: Game) -> list[list[object]]:
    """Each part of a grown tree after the game gives it each of LOD_ALPHAS, in order."""
    emu, code, zeroed = game.emu, game.code, game.zeroed
    attached: list[tuple[int, int]] = []
    emu.uc.hook_add(
        UC_HOOK_CODE,
        lambda uc, *_: attached.append((uc.reg_read(UC_X86_REG_ECX), emu.stack_arg(0))),
        begin=code.attach_property,
        end=code.attach_property,
    )
    for address in (code.branch_lods, code.leaf_lods):
        emu.replace_function(address, lambda _e: (1, 0))
    for address, arguments in code.unused.items():
        emu.replace_function(address, lambda _e, pops=arguments: (0, pops))
    shader = zeroed(0x20)
    emu.w32(shader + 4, game.instance({0x18: game.method(0, 1)}))
    emu.replace_function(code.find_shader, lambda _e: (shader, 0))
    emu.w32(code.renderer, game.instance({code.prepare_slot: game.method(0, 4)}))
    model = zeroed(OBJECT_SIZE)
    emu.w32(model + MODEL_KIND, WITHOUT_LIGHTING_SET_UP)
    emu.w32(model + MODEL_TREE, zeroed(OBJECT_SIZE))
    emu.wf32(model + code.model_scale, -1.0)
    for shapes in (BRANCH_SHAPES, LEAF_SHAPES):
        emu.w32(model + shapes, game.pointer_to(game.instance({})))
    for array in code.other_arrays:
        emu.w32(model + array, zeroed(16))
    drawn_tree = emu.call(code.make_parts, struct.unpack("<I", struct.pack("<f", 1.0))[0], ecx=model)
    branch, leaf = attached[-2:]
    rows: list[list[object]] = []
    for part, (shape, alpha), set_alpha in (
        ("branch", branch, code.set_branch_alpha),
        ("leaf", leaf, code.set_leaf_alpha),
    ):
        for value in LOD_ALPHAS:
            emu.call(set_alpha, 0, value, ecx=drawn_tree)
            flags = emu.r32(alpha + ALPHA_FLAGS)
            if flags >> COMPARISON_SHIFT & 7 != GREATER:
                raise ValueError(f"unexpected comparison in 0x{flags:x}")
            drawn = 1 - (emu.r32(shape + code.shape_flags) & 1)
            blending, tested, reference = flags & BLENDING, int(bool(flags & TESTING)), flags >> 16 & 0xFF
            rows.append([part, value, drawn, blending, tested, "greater", reference])
    return rows


PART_COLUMNS = ["part", "lod_alpha", "drawn", "blending", "alpha_test", "comparison", "reference"]

FORMATS = {
    "R8G8B8": 20,
    "A8R8G8B8": 21,
    "X8R8G8B8": 22,
    "R5G6B5": 23,
    "X1R5G5B5": 24,
    "A1R5G5B5": 25,
    "A4R4G4B4": 26,
    "A8": 28,
    "X4R4G4B4": 30,
    "A8B8G8R8": 32,
    "X8B8G8R8": 33,
    "P8": 41,
    "L8": 50,
    "A8L8": 51,
    "V8U8": 60,
    **{name: struct.unpack("<I", name.encode())[0] for name in ("DXT1", "DXT2", "DXT3", "DXT4", "DXT5")},
}


def highlight_formats(game: Game) -> list[list[object]]:
    """Whether a normal map of each Direct3D format makes the game draw highlights, before and after another one."""
    emu, code, zeroed = game.emu, game.code, game.zeroed
    emu.replace_function(NAME_WITH_SUFFIX, lambda e: (e.write(e.stack_arg(0), b"\0") or 0, 0))
    rows: list[list[object]] = []
    for name, number in FORMATS.items():
        with_highlights = set()
        for before in (0, HIGHLIGHTS):
            data = game.instance({})
            pixel_format = data + DATA_FORMAT
            emu.call(code.pixel_format, number, pixel_format)
            emu.w32(emu.r32(data) + DATA_FORMAT_SLOT, game.method(pixel_format, 0))
            normal_map, shader_property = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE)
            emu.w32(normal_map + TEXTURE_DATA, data)
            for maps, texture in ((code.property_normal_maps, normal_map), *((m, 0) for m in code.property_other_maps)):
                emu.w32(shader_property + maps, game.pointer_to(texture))
            emu.w32(shader_property + code.property_flags, before)
            emu.call(code.find_highlights, *([0] * code.find_highlights_arguments), ecx=shader_property)
            with_highlights.add(emu.r32(shader_property + code.property_flags) & HIGHLIGHTS)
        rows.append([name, *with_highlights])
    return rows


HIGHLIGHT_COLUMNS = ["normal_map_format", "highlights"]


def _drawn_mesh(game: Game, tree: int) -> bytes:
    """What the game's branch mesh maker allocated and filled, until it stops at `mesh_made`."""
    emu = game.emu
    model = game.zeroed(OBJECT_SIZE)
    emu.w32(model + MODEL_TREE, tree)
    start = emu.alloc(16)
    try:
        emu.call(game.code.make_mesh, ecx=model)
    except StoppedAtError:
        return emu.read(start, emu.alloc(16) - start)
    raise ValueError("the game made no mesh")


def _vertices_in_strips(emu: Emu, record: int) -> set[int]:
    strips, lengths, indices = emu.r32(record + 4) & 0xFFFF, emu.r32(record + 8), emu.r32(record + 12)
    vertices: set[int] = set()
    for strip in range(strips):
        (length,) = struct.unpack("<H", emu.read(lengths + 2 * strip, 2))
        vertices.update(struct.unpack(f"<{length}H", emu.read(emu.r32(indices + 4 * strip), 2 * length)))
    return vertices


def branch_coordinates(make: Callable[[], Game]) -> list[list[object]]:
    """The drawn vertices' texture coordinates as grown and as drawn, without and with the texture flip setting."""
    rows: list[list[object]] = []
    for flip in (0, 1):
        game = make()
        emu = game.emu
        emu.write(game.code.flip, bytes([flip]))
        tree = game.grow(made_up_file().data)
        record = game.zeroed(GEOMETRY_RECORD)
        emu.call(game.get_geometry, record, spt_oracles.GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
        vertices = sorted(_vertices_in_strips(emu, record))
        coordinates = emu.r32(record + 4 * TEXTURE_COORDINATES)
        grown = [emu.read(coordinates + PAIR * vertex, PAIR) for vertex in vertices]
        emu.stop_at(game.code.mesh_made, "made")
        mesh = _drawn_mesh(game, tree)
        start = mesh.index(b"".join(grown[1:SURE_MATCH])) - PAIR
        drawn = [mesh[start + PAIR * i :][:PAIR] for i in range(len(grown))]
        for vertex, *pairs in zip(vertices, grown, drawn, strict=True):
            rows.append([flip, vertex, *(number for pair in pairs for number in struct.unpack("<2f", pair))])
    return rows


COORDINATE_COLUMNS = ["flip", "vertex", "grown_u", "grown_v", "drawn_u", "drawn_v"]


def spoilt_vertices(game: Game) -> list[list[object]]:
    """One vertex of a grown branch mesh, with a component of one of its vectors made NaN, as the game draws it."""
    emu, code = game.emu, game.code
    tree = game.grow(made_up_file().data)
    record = game.zeroed(GEOMETRY_RECORD)
    emu.call(game.get_geometry, record, spt_oracles.GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    vectors = {"normal": NORMALS, "tangent": TANGENTS, "binormal": BINORMALS}
    arrays = {name: emu.r32(record + 4 * word) for name, word in vectors.items()}
    emu.stop_at(code.mesh_made, "made")
    clean = _drawn_mesh(game, tree)
    places = {name: clean.index(emu.read(address, VECTOR * (SPOILT_VERTEX + 1))) for name, address in arrays.items()}
    rows: list[list[object]] = []
    for name, component in itertools.product(vectors, range(3)):
        address = arrays[name] + VECTOR * SPOILT_VERTEX
        before = emu.read(address, VECTOR)
        emu.write(address + 4 * component, NOT_A_NUMBER)
        made = _drawn_mesh(game, tree)
        emu.write(address, before)
        row: list[object] = [name, "xyz"[component]]
        for place in places.values():
            row += struct.unpack_from("<3f", made, place + VECTOR * SPOILT_VERTEX)
        rows.append(row)
    return rows


SPOILT_COLUMNS = [
    *("nan_vector", "nan_component"),
    *(f"{vector}_{axis}" for vector in ("normal", "tangent", "binormal") for axis in "xyz"),
]


def arriving_trees(exe: GameExe) -> list[list[object]]:
    """What a reference shows after Oblivion puts a grown tree in place, by its flags and what it showed before."""
    machine = billboard_states.Machine.from_exe(exe)
    emu = machine.emu
    emu.replace_function(billboard_states.RELEASE, lambda _e: (0, 0))
    detach = machine.method(0, 2)
    asked: list[int] = []
    attached: list[int] = []
    rows: list[list[object]] = []
    for address, arguments in ARRIVAL_CALLEES.items():
        emu.replace_function(address, lambda _e, pops=arguments: (0, pops))
    emu.replace_function(ALREADY_ASKED_FOR, lambda _e: (0, 1))
    emu.replace_function(ASK_FOR_REFERENCE, lambda _e: (asked.append(1) or 0, 2))
    emu.replace_function(ATTACH_TO_CELL, lambda e: (attached.append(e.r32(e.stack_arg(0) + REFERENCE_MODEL)) or 0, 1))
    for distant, stand_in in itertools.product((0, 1), repeat=2):
        parent = machine.instance(OBJECT_SIZE, {billboard_states.NODE_DETACH_CHILD: detach})
        shown, grown = (machine.instance(OBJECT_SIZE, {}) for _ in range(2))
        emu.w32(shown + billboard_states.NODE_PARENT, parent)
        base = machine.zeroed(OBJECT_SIZE)
        emu.write(base + BASE_KIND, bytes([TREE_KIND]))
        get_model = machine.zeroed(16)
        emu.write(get_model, b"\x8b\x41" + bytes([REFERENCE_MODEL]) + b"\xc3")  # mov eax, [ecx + model]; ret
        reference = machine.instance(
            OBJECT_SIZE, {REFERENCE_BASE_SLOT: machine.method(base, 0), REFERENCE_MODEL_SLOT: get_model}
        )
        flags = billboard_states.VISIBLE_WHEN_DISTANT * distant | billboard_states.HAS_STAND_IN * stand_in
        emu.w32(reference + billboard_states.REFERENCE_FLAGS, flags)
        emu.w32(reference + REFERENCE_MODEL, shown if stand_in else 0)
        asked.clear()
        attached.clear()
        emu.call(ATTACH_REFERENCE, reference, machine.instance(OBJECT_SIZE, {}), grown, 0, ecx=machine.zeroed(0x100))
        drawn = {shown: "stand-in", grown: "grown tree"}
        rows.append([distant, stand_in, " and ".join(drawn[model] for model in attached), int(bool(asked))])
    return rows


ARRIVAL_COLUMNS = ["visible_when_distant", "stand_in", "attached", "asked_for_again"]


def main() -> None:
    oblivion, fallout3 = GameExe.locate(), fo3_oracles.locate()
    for prefix, exe, make in (("spt", oblivion, Game.oblivion), ("spt-fo3", fallout3, Game.fallout3)):
        for name, columns, run in (
            ("part-alpha-test", PART_COLUMNS, part_alpha_tests),
            ("highlight-formats", HIGHLIGHT_COLUMNS, highlight_formats),
            ("spoilt-branch-vertices", SPOILT_COLUMNS, spoilt_vertices),
        ):
            _write(f"{prefix}-{name}", exe, columns, run(make(exe)))
        coordinates = branch_coordinates(lambda exe=exe, make=make: make(exe))
        _write(f"{prefix}-branch-texture-flip", exe, COORDINATE_COLUMNS, coordinates)
    _write("spt-stand-in-replaced", oblivion, ARRIVAL_COLUMNS, arriving_trees(oblivion))


def _write(name: str, exe: GameExe, columns: list[str], rows: list[list[object]]) -> None:
    written = write_cases(
        name, generator=f"re/libspt_re/tree_parts.py ({name})", exe_sha256=exe.sha256, columns=columns, rows=rows
    )
    print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
