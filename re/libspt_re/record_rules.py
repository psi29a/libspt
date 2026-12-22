# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run what each game does with a tree record before growth: its values, its textures and who shares the tree.

    uv run --project re python -m libspt_re.record_rules

notes/spt-in-play.md says what each address is.
"""

from __future__ import annotations

import struct
from collections.abc import Callable
from dataclasses import dataclass, field

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders

METHOD_TABLE = 0x300
MODEL_SIZE, MODEL_TREE = 0x60, 0x0C
ROOM_FOR_PATH = 0x104
RETURN_TWO_ARGUMENTS = b"\x31\xc0\xc2\x08\x00"


@dataclass(frozen=True)
class RecordCode:
    apply_record: int  # thiscall on the shared tree (record)
    settings: tuple[int, ...]  # branch dimming, leaf dimming, corner bend, least and greatest bud angle
    getters: tuple[int, ...]  # the record's own values, in the same order
    setters: tuple[int, int, int, int]  # on the library's tree: all but the corner bend
    corner_bend: int  # in the shared tree
    icon: int  # in the record
    model_path: int  # in the record
    get_path_slot: int
    read_header: int  # (what the file says; its first word is the branch texture)
    normal_map_path: int  # (out, path, suffix, …)
    find_tree: int
    make_tree: int
    tree_seed: int
    constants: dict[int, int] = field(default_factory=dict)  # functions that only return a number, and their arguments


OBLIVION = RecordCode(
    apply_record=0x00560AC0,
    settings=(0x00B12610, 0x00B12618, 0x00B12608, 0x00B12620, 0x00B12628),
    getters=(0x14C, 0x154, 0x134, 0x13C, 0x144),
    setters=(0x007870E0, 0x00787100, 0x00787160, 0x00787180),
    corner_bend=0x44,
    icon=0x40,
    model_path=0x24,
    get_path_slot=0x14,
    read_header=0x0078A890,
    normal_map_path=0x007B4160,
    find_tree=0x0055ED30,
    make_tree=0x00560960,
    tree_seed=0x48,
    constants={0x0055E2A0: 1, 0x007016A0: 0, 0x00786FA0: 0, 0x00786FC0: 0},
)
FALLOUT3 = RecordCode(
    apply_record=0x006CBAA0,
    settings=(0x01105114, 0x01105120, 0x01105108, 0x0110512C, 0x01105138),
    getters=(0x1AC, 0x1B4, 0x194, 0x19C, 0x1A4),
    setters=(0x00C65F20, 0x00C66670, 0x00C66A80, 0x00C66A60),
    corner_bend=0x3C,
    icon=0x4C,
    model_path=0x30,
    get_path_slot=0x14,
    read_header=0x00C64520,
    normal_map_path=0x00B606A0,
    find_tree=0x006CAE90,
    make_tree=0x006CB6F0,
    tree_seed=0x40,
    constants={0x00C61790: 0, 0x00C61E50: 0},
)
GET_TEXTURE, GET_TEXTURE_ARGUMENTS = 0x00442890, 4
FO3_GET_TEXTURE, FO3_GET_TEXTURE_ARGUMENTS = 0x006DD9A0, 4
FO3_MAKE_TEXTURE_SET, FO3_SET_TEXTURE_SLOT, FO3_ALLOCATORS = 0x006CB680, 0x94, (0x00C81250, 0x00C81110)
LENGTH_NOT_KNOWN = 0xFFFF

Record = tuple[float, float, float, float, float]


def text_at(emu: Emu, address: int) -> str:
    characters = bytearray()
    while (character := emu.read(address + len(characters), 1)) != b"\0":
        characters += character
    return characters.decode("ascii")


@dataclass
class RecordMachine:
    emu: Emu
    zeroed: Callable[[int], int]
    code: RecordCode
    branch_texture: str = ""
    paths: list[str] = field(default_factory=list)
    given: dict[int, float] = field(default_factory=dict)

    @classmethod
    def oblivion(cls, exe: GameExe) -> RecordMachine:
        readers = GameReaders(exe)
        emu = readers.emu
        for name in ("InterlockedDecrement", "InterlockedIncrement"):
            emu.hook_import(f"KERNEL32.dll!{name}", lambda _e: (1, 1))
        for name, arguments in (("EnterCriticalSection", 1), ("LeaveCriticalSection", 1), ("GetCurrentThreadId", 0)):
            emu.hook_import(f"KERNEL32.dll!{name}", lambda _e, pops=arguments: (1, pops))
        made = cls(emu, readers.zeroed, OBLIVION)
        made.set_up()

        def get_texture(e: Emu) -> tuple[int, int]:
            made.paths.append(text_at(e, e.stack_arg(1)))
            e.w32(e.stack_arg(0), 0)
            return e.stack_arg(0), GET_TEXTURE_ARGUMENTS

        emu.replace_function(GET_TEXTURE, get_texture)
        return made

    @classmethod
    def fallout3(cls, exe: GameExe) -> RecordMachine:
        fallout3 = Fallout3(exe)
        emu = fallout3.emu
        emu.hook_import("KERNEL32.dll!GetCurrentThreadId", lambda _e: (1, 0))
        made = cls(emu, fallout3.zeroed, FALLOUT3)
        made.set_up()
        for allocator in FO3_ALLOCATORS:
            emu.replace_function(allocator, lambda e: (fallout3.zeroed(e.stack_arg(0)), 0))

        def get_texture(e: Emu) -> tuple[int, int]:
            made.paths.append(text_at(e, e.stack_arg(0)))
            return 0, FO3_GET_TEXTURE_ARGUMENTS

        emu.replace_function(FO3_GET_TEXTURE, get_texture)

        def set_slot(e: Emu) -> tuple[int, int]:
            made.paths.append(text_at(e, e.stack_arg(1)))
            return 0, 2

        slot, methods, textures = made.zeroed(16), made.zeroed(METHOD_TABLE), made.zeroed(0x40)
        emu.write(slot, RETURN_TWO_ARGUMENTS)
        emu.replace_function(slot, set_slot)
        emu.w32(methods + FO3_SET_TEXTURE_SLOT, slot)
        emu.w32(textures, methods)
        emu.replace_function(FO3_MAKE_TEXTURE_SET, lambda _e: (textures, 0))
        return made

    def set_up(self) -> None:
        for address, arguments in self.code.constants.items():
            self.emu.replace_function(address, lambda _e, pops=arguments: (0, pops))
        for number, setter in enumerate(self.code.setters):

            def record(e: Emu, number: int = number) -> tuple[int, int]:
                self.given[number] = struct.unpack("<f", struct.pack("<I", e.stack_arg(0)))[0]
                return 0, 1

            self.emu.replace_function(setter, record)

        def read_header(e: Emu) -> tuple[int, int]:
            e.w32(e.stack_arg(0), self.text(self.branch_texture))
            return e.stack_arg(0), 1

        self.emu.replace_function(self.code.read_header, read_header)

    def text(self, value: str) -> int:
        address = self.zeroed(ROOM_FOR_PATH)
        self.emu.write(address, value.encode("ascii") + b"\0")
        return address

    def make_record(self, values: Record, *, icon: str = "leaves.dds", model: str = "\\tree.spt") -> int:
        emu, code = self.emu, self.code
        record, methods = self.zeroed(0x100), self.zeroed(METHOD_TABLE)
        emu.w32(record, methods)
        for slot, value in zip(code.getters, values, strict=True):
            number, getter = self.zeroed(4), self.zeroed(16)
            emu.wf32(number, value)
            emu.write(getter, b"\xd9\x05" + struct.pack("<I", number) + b"\xc3")
            emu.w32(methods + slot, getter)
        path_methods, get_path = self.zeroed(METHOD_TABLE), self.zeroed(16)
        emu.write(get_path, b"\xb8" + struct.pack("<I", self.text(model)) + b"\xc3")
        emu.w32(path_methods + code.get_path_slot, get_path)
        emu.w32(record + code.model_path, path_methods)
        emu.w32(record + code.icon, self.text(icon))
        emu.w32(record + code.icon + 4, LENGTH_NOT_KNOWN)
        return record

    def apply(self, record: int) -> list[object]:
        self.given.clear()
        self.paths.clear()
        shared = self.zeroed(MODEL_SIZE)
        self.emu.w32(shared + MODEL_TREE, self.zeroed(0x200))
        self.emu.wf32(shared + self.code.corner_bend, float("inf"))
        self.emu.call(self.code.apply_record, record, ecx=shared)
        bend = self.emu.rf32(shared + self.code.corner_bend)
        branch, leaf, least, greatest = (self.given.get(i, "") for i in range(4))
        return [branch, leaf, "" if bend == float("inf") else bend, least, greatest]


UNSET: Record = (-1.0, -1.0, -1.0, -1.0, -1.0)
RECORD: Record = (0.5, 0.75, 1.0, 10.0, 40.0)
VALUE_CASES: tuple[tuple[Record, Record], ...] = (  # the INI's values, the record's
    (UNSET, RECORD),
    (UNSET, (0.0, 1.0, 0.0, 0.0, 90.0)),
    (UNSET, (-0.25, 1.25, -2.0, 20.0, 10.0)),
    (UNSET, (1.0000001, -0.0, 250.0, 30.0, 30.0)),
    (UNSET, (0.5, 0.75, 1.0, -1.0, 40.0)),
    (UNSET, (0.5, 0.75, 1.0, 10.0, 90.5)),
    ((0.25, 0.125, 3.0, 5.0, 60.0), RECORD),
    ((0.0, 1.0, 0.0, 0.0, 90.0), RECORD),
    ((1.5, 1.0000001, -0.5, 60.0, 5.0), RECORD),
    ((-1.0, -1.0, -1.0, 5.0, -1.0), RECORD),
    ((-1.0, -1.0, -1.0, 5.0, 95.0), RECORD),
    ((2.0, 2.0, -1.0, 95.0, 95.0), (-1.0, 2.0, -1.0, 95.0, 95.0)),
)
VALUE_NAMES = ("branch_dimming", "leaf_dimming", "corner_bend", "least_bud_angle", "greatest_bud_angle")
VALUE_COLUMNS = ["game", *(f"{what}_{name}" for what in ("ini", "record", "used") for name in VALUE_NAMES)]


def record_values(game: str, machine: RecordMachine) -> list[list[object]]:
    machine.branch_texture = "bark.tga"
    rows: list[list[object]] = []
    for ini, values in VALUE_CASES:
        for address, value in zip(machine.code.settings, ini, strict=True):
            machine.emu.wf32(address, value)
        rows.append([game, *ini, *values, *machine.apply(machine.make_record(values))])
    for address in machine.code.settings:
        machine.emu.wf32(address, -1.0)
    return rows


PATH_CASES = (  # the branch texture without its folders, the record's ICON and MODL
    ("PineBark.tga", "PineLeaves.dds", "\\TreePine.spt"),
    ("Pine_Bark.tga", "sub\\Pine.dds", "\\sub\\Tree.Pine.spt"),
    ("bark.targa", "leaves", "TreePine.spt"),
    ("bark", "leaves.dds", "\\TreePine"),
    ("BARK.DDS", "Leaves.DDS", "\\sub.d\\TreePine.spt"),
)
PATH_COLUMNS = ["game", "branch_texture", "icon", "model", "branch_path", "normal_map_path", "leaf_path"]
PATH_COLUMNS += ["billboard_path"]


def texture_paths(game: str, machine: RecordMachine) -> list[list[object]]:
    rows: list[list[object]] = []
    for branch, icon, model in PATH_CASES:
        machine.branch_texture = branch
        machine.apply(machine.make_record(RECORD, icon=icon, model=model))
        paths = list(machine.paths)
        if machine.code is OBLIVION:
            normal_map = machine.zeroed(ROOM_FOR_PATH)
            machine.emu.call(machine.code.normal_map_path, normal_map, machine.text(paths[0]), machine.text("_n"))
            paths.insert(1, text_at(machine.emu, normal_map))
        rows.append([game, branch, icon, model, *paths])
    return rows


REQUESTS = ((1, 10), (1, 10), (1, 20), (2, 20), (2, 10), (1, 20), (3, 0), (3, 7))  # record, seed
SHARING_COLUMNS = ["game", "request", "record", "seed", "trees_grown", "seed_of_shown_tree"]


def sharing(game: str, machine: RecordMachine) -> list[list[object]]:
    emu, code = machine.emu, machine.code
    grown: list[int] = []
    wanted = [0]

    def make_tree(e: Emu) -> tuple[int, int]:
        tree = machine.zeroed(MODEL_SIZE)
        e.w32(tree + code.tree_seed, wanted[0])
        grown.append(tree)
        return tree, 0

    emu.replace_function(code.make_tree, make_tree)
    manager = machine.zeroed(0x100)
    records = {number: machine.make_record(RECORD) for number, _ in REQUESTS}
    rows: list[list[object]] = []
    for i, (number, seed) in enumerate(REQUESTS):
        wanted[0], out = seed, machine.zeroed(4)
        arguments = (out, records[number], seed) if code is OBLIVION else (records[number], seed, out)
        emu.call(code.find_tree, *arguments, ecx=manager)
        rows.append([game, i, number, seed, len(grown), emu.r32(emu.r32(out) + code.tree_seed)])
    return rows


def main() -> None:
    exes = (GameExe.locate(), locate_fallout3())
    games = ("oblivion", "fallout3")
    machines = (RecordMachine.oblivion(exes[0]), RecordMachine.fallout3(exes[1]))
    for table, columns, make in (
        ("record-values", VALUE_COLUMNS, record_values),
        ("texture-paths", PATH_COLUMNS, texture_paths),
        ("tree-sharing", SHARING_COLUMNS, sharing),
    ):
        for prefix, exe, game, machine in zip(("spt", "spt-fo3"), exes, games, machines, strict=True):
            name = f"{prefix}-{table}"
            rows = [row[1:] for row in make(game, machine)]
            generator = f"re/libspt_re/record_rules.py ({name})"
            written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns[1:], rows=rows)
            print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
