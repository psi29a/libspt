# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Measure every tree's trunk and build its collision capsule with both games' own code.

    uv run --project re spt-trunk-collision-oracles <folder with <game>/trees/*.spt>

Each tree is grown at ten times its size, as in play. The physics engine's own classes are never entered.
"""

from __future__ import annotations

import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass
from itertools import chain
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_ESP

from libspt_re import fo3_play, spt_oracles
from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.physics_shapes import X87_CONTROL
from libspt_re.spt_oracles import GameReaders, _bits, float_bits, rounded

PROCESSES = 6
CAPSULE_SHAPE = "capsule"
REFERENCE_SCALES = (1.0, 0.5, 1.37, 2.0)
MADE_UP_TRUNKS = ((64.0, 32.0), (64.0, 32.5), (100.0, 0.0), (65.0, 400.0), (0.0, 0.0), (300.1, 17.3))
COLUMNS = ["file", "branches_from", "trunk_length", "first_radius", "height", "thickness"]
CAPSULE_COLUMNS = ["height", "radius", "capsule"]


@dataclass(frozen=True)
class Trunk:
    """Where a game measures the trunk, and what turns the measures into a capsule."""

    measured: int  # in the branch generator, for the trunk only
    level_register: int
    section_register: int
    length_on_stack: int
    get_height: int  # thiscall on the tree
    get_thickness: int
    make_body: int  # cdecl (height, radius)
    capsule_constructor: int  # its first argument: the capsule's numbers


OBLIVION = Trunk(0x00792DC3, UC_X86_REG_EDX, UC_X86_REG_EBX, 0x68, 0x00787140, 0x00787120, 0x008AFDC0, 0x00563BB0)
FALLOUT3 = Trunk(0x00C7BAB7, UC_X86_REG_ESI, UC_X86_REG_ECX, 0x48, 0x00C64940, 0x00C64960, 0x009F2460, 0x009F57D0)
FALLOUT3_NEW, FALLOUT3_SHAPE_BASE = 0x00C81250, 0x00A04C40


def _grown(game: str, data: bytes, measured: list[list[str]]) -> tuple[Emu, int]:
    """The tree grown at the size it has in play."""
    where = FALLOUT3 if game == "fo3" else OBLIVION
    readers = Fallout3(locate_fallout3()) if game == "fo3" else GameReaders(GameExe.locate())
    emu = readers.emu

    def on_measured(*_: object) -> None:
        read = emu.uc.reg_read
        measured.append(
            [
                _bits(emu, read(where.level_register) + 8, 1),
                _bits(emu, read(UC_X86_REG_ESP) + where.length_on_stack, 1),
                _bits(emu, read(where.section_register) + 0x18, 1),
            ]
        )

    emu.uc.hook_add(UC_HOOK_CODE, on_measured, begin=where.measured, end=where.measured)
    names = fo3_play if game == "fo3" else spt_oracles
    if game == "fo3":
        tree = fo3_play._loaded(readers, data)
    else:
        emu.write(spt_oracles.SEEDED_FROM_CLOCK, b"\x01")
        tree = readers.zeroed(spt_oracles.TREE_OBJECT_SIZE)
        emu.call(spt_oracles.TREE_CONSTRUCTOR, ecx=tree)
        buffer = emu.alloc(len(data))
        emu.write(buffer, data)
        if not emu.call(spt_oracles.LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
            raise ValueError("the game's reader refused the file")
    sizes = readers.zeroed(8)
    emu.call(names.GET_TREE_SIZE, sizes, sizes + 4, ecx=tree)
    in_play = [rounded(spt_oracles.TREE_SIZE_CONVERSION * value) for value in struct.unpack("<2f", emu.read(sizes, 8))]
    emu.call(names.SET_TREE_SIZE, *in_play, ecx=tree)
    if not emu.call(names.COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    return emu, tree


def _measures(job: tuple[str, Path]) -> list[list[object]]:
    name, path = job
    game = name.split("/")[0]
    where = FALLOUT3 if game == "fo3" else OBLIVION
    trunks: list[list[str]] = []
    emu, tree = _grown(game, path.read_bytes(), trunks)
    measures = []
    for getter in (where.get_height, where.get_thickness):
        emu.call(getter, ecx=tree)
        measures.append(float_bits(emu.st0()))
    if len(trunks) != 1:
        raise ValueError(f"{name} has {len(trunks)} trunks")
    return [[name, *trunks[0], *measures]]


def _capsules(game: str) -> list[list[object]]:
    where = FALLOUT3 if game == "fo3" else OBLIVION
    readers = Fallout3(locate_fallout3()) if game == "fo3" else GameReaders(GameExe.locate())
    emu = readers.emu
    if game == "fo3":
        emu.replace_function(FALLOUT3_NEW, lambda e: (readers.zeroed(e.stack_arg(0)), 0))
        emu.replace_function(FALLOUT3_SHAPE_BASE, lambda _e: (0, 0))
    emu.stop_at(where.capsule_constructor, CAPSULE_SHAPE)
    rows: list[list[object]] = []
    for bits, control in (X87_CONTROL if game != "fo3" else {"": emu.fpu_control}).items():
        emu.fpu_control = control
        for height, radius in MADE_UP_TRUNKS:
            for scale in REFERENCE_SCALES:
                arguments = rounded(height * scale), rounded(radius * scale)
                try:
                    emu.call(where.make_body, *arguments)
                except StoppedAtError:
                    numbers = emu.stack_arg(0)
                else:
                    raise ValueError("no capsule was made")
                capsule = ",".join(_bits(emu, numbers + at, count) for at, count in ((0x20, 3), (0x10, 3), (4, 1)))
                rows.append([*([bits] if bits else []), *map(float_bits, arguments), capsule])
    return rows


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    files = sorted((f"{path.parent.parent.name}/{path.name}", path) for path in Path(sys.argv[1]).rglob("*.spt"))
    with ProcessPoolExecutor(PROCESSES) as pool:
        rows = list(chain.from_iterable(pool.map(_measures, files)))
        oblivion_capsules, fallout3_capsules = pool.map(_capsules, ("obl", "fo3"))
    oblivion, fallout3 = GameExe.locate().sha256, locate_fallout3().sha256
    tables = {
        "spt-trunk-measures": (oblivion, COLUMNS, [row for row in rows if not row[0].startswith("fo3/")]),
        "spt-fo3-trunk-measures": (fallout3, COLUMNS, [row for row in rows if row[0].startswith("fo3/")]),
        "spt-trunk-capsules": (oblivion, ["x87_bits", *CAPSULE_COLUMNS], oblivion_capsules),
        "spt-fo3-trunk-capsules": (fallout3, CAPSULE_COLUMNS, fallout3_capsules),
    }
    for table, (sha256, columns, cases) in tables.items():
        generator = f"re/libspt_re/trunk_collision.py ({table})"
        written = write_cases(table, generator=generator, exe_sha256=sha256, columns=columns, rows=cases)
        print(f"{written}: {len(cases)} cases")


if __name__ == "__main__":
    main()
