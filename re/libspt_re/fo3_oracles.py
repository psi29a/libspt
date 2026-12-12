# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Oracle cases from Fallout 3's own SpeedTree code, which computes in single precision (SSE).

The executable is read from the person's own installation (LEGAL.md); Fallout 3 has no copy
protection to work around. Addresses were matched to Oblivion's (re/notes/spt-reader.md).
"""

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
from pathlib import Path

from libspt_re.emu import TEB, Emu
from libspt_re.exe import ExeNotFoundError, GameExe
from libspt_re.oracle import write_cases

ENV_VAR = "LIBSPT_FO3_EXE"
DEFAULT_PATH = Path.home() / ".local/share/Steam/steamapps/common/Fallout 3/Fallout3.exe"

ALLOCATE = 0x009D9E20  # thiscall on the game's heap (size)
FREE = 0x009D9F40  # thiscall on the game's heap (pointer)
NEW = 0x0057AA10  # C++ operator new (size)
DELETE = 0x0057AA30
REGISTER_AT_EXIT = 0x00D79708
INIT_CURVE_CACHE = 0x00576A80  # static initializer of the global curve cache
INIT_THREAD_DATA = 0x00D93798  # C runtime: fill in a thread's data (data, locale)
THREAD_LOCALE = 0x01329690
GET_THREAD_DATA = 0x00D9396A
THREAD_DATA_SIZE = 0x364
TLS_TEMPLATE = (0x01087178, 0x01087424)  # implicit thread-local storage: the template's bytes
TLS_INDEX = 0x01328F70
TEB_TLS_ARRAY = 0x2C

TREE_CONSTRUCTOR = 0x00C60DE0
TREE_OBJECT_SIZE = 0xA0
LOAD_TREE = 0x00C64CA0  # thiscall (buffer, size)
COMPUTE = 0x00C61F50  # thiscall (transform or 0, seed rule, composite flag)
GET_GEOMETRY = 0x00C63A10  # thiscall (out, parts, branch LOD, frond LOD, leaf LOD)
GEOMETRY_BRANCHES, GEOMETRY_LEAVES = 1, 4
GEOMETRY_OUT_SIZE = 0x200
FIXED_CLOCK = 132_000_000_000_000_000


def locate() -> GameExe:
    path = Path(os.environ.get(ENV_VAR, DEFAULT_PATH))
    if not path.is_file():
        raise ExeNotFoundError(f"no Fallout 3 executable: set {ENV_VAR} to your own copy")
    return GameExe.load(path)


class Fallout3:
    """Fallout 3's tree code, with its heap replaced by the emulator's and one thread set up."""

    def __init__(self, exe: GameExe) -> None:
        self.emu = emu = Emu.from_exe(exe)
        emu.replace_function(ALLOCATE, lambda e: (self._zeroed(e, e.stack_arg(0)), 1))
        emu.replace_function(FREE, lambda _e: (0, 1))
        emu.replace_function(NEW, lambda e: (self._zeroed(e, e.stack_arg(0)), 0))
        emu.replace_function(DELETE, lambda _e: (0, 0))
        emu.replace_function(REGISTER_AT_EXIT, lambda _e: (0, 0))
        for name in ("EnterCriticalSection", "LeaveCriticalSection", "SetEvent", "ResetEvent"):
            emu.hook_import(f"KERNEL32.dll!{name}", lambda _e: (1, 1))
        emu.hook_import("KERNEL32.dll!GetModuleHandleA", lambda _e: (0, 1))

        def fixed_clock(e: Emu) -> tuple[int, int]:
            e.write(e.stack_arg(0), struct.pack("<Q", FIXED_CLOCK))
            return 0, 1

        emu.hook_import("KERNEL32.dll!GetSystemTimeAsFileTime", fixed_clock)
        start, end = TLS_TEMPLATE
        block = self.zeroed(end - start)
        emu.write(block, emu.read(start, end - start))
        array = self.zeroed(16)
        emu.w32(array, block)
        emu.w32(TLS_INDEX, 0)
        emu.w32(TEB + TEB_TLS_ARRAY, array)
        emu.call(INIT_CURVE_CACHE)
        thread_data = self.zeroed(THREAD_DATA_SIZE)
        emu.call(INIT_THREAD_DATA, thread_data, THREAD_LOCALE)
        emu.replace_function(GET_THREAD_DATA, lambda _e: (thread_data, 0))

    @staticmethod
    def _zeroed(emu: Emu, size: int) -> int:
        address = emu.alloc(max(size, 1))
        emu.write(address, bytes(max(size, 1)))
        return address

    def zeroed(self, size: int) -> int:
        return self._zeroed(self.emu, size)

    def grow(self, data: bytes) -> int:
        """Load and grow the tree with the file's own seed; return the tree object."""
        emu = self.emu
        tree = self.zeroed(TREE_OBJECT_SIZE)
        emu.call(TREE_CONSTRUCTOR, ecx=tree)
        buffer = emu.alloc(len(data))
        emu.write(buffer, data)
        if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
            raise ValueError("the game's reader refused the file")
        if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
            raise ValueError("the game's growth failed")
        return tree


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16]


def growth(fallout3: Fallout3, name: str, data: bytes) -> list[object]:
    """Branch vertices and leaves of the highest detail, as Fallout 3 grows the file."""
    emu = fallout3.emu
    tree = fallout3.grow(data)
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = struct.unpack("<H", emu.read(out + 0x10, 2))[0]
    positions = emu.read(words[9], 12 * vertices) if vertices else b""
    out = fallout3.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
    leaves = table[3] if table[0] & 0xFF else 0
    centres = emu.read(table[6], 12 * leaves) if leaves else b""
    return [name, vertices, leaves, _digest(positions), _digest(centres)]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("directories", nargs="+", type=Path)
    arguments = parser.parse_args()
    try:
        exe = locate()
    except ExeNotFoundError as error:
        sys.exit(str(error))
    files = sorted(
        (path for directory in arguments.directories for path in directory.rglob("*") if path.suffix.lower() == ".spt"),
        key=lambda path: (path.parent.parent.name, path.name),
    )
    rows = [growth(Fallout3(exe), f"{path.parent.parent.name}/{path.name}", path.read_bytes()) for path in files]
    written = write_cases(
        "spt-fo3-growth",
        generator="re/libspt_re/fo3_oracles.py (spt-fo3-growth)",
        exe_sha256=exe.sha256,
        columns=["file", "vertices", "leaves", "positions_sha256", "centres_sha256"],
        rows=rows,
    )
    print(f"{written}: {len(rows)} cases")
