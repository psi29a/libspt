# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run the game's own .spt readers on game files and keep what they read as oracle cases.

    uv run --project re spt-oracles <directory with .spt files> [...]

Addresses are in the Steam build of Oblivion.exe (notes/targets.md); notes/spt-reader.md
says what each function is.
"""

import argparse
import struct
from collections.abc import Callable
from pathlib import Path

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases

ALLOCATE = 0x00401F00
FREE = 0x00401F20
READ_TREE_PROPERTIES = 0x007A4950
REGISTER_AT_EXIT = 0x00981FB4
INIT_CURVE_CACHE = 0x00A10C00  # static initializer of the global curve cache
GET_THREAD_DATA = 0x0098C072  # C runtime: this thread's data, from thread-local storage
INIT_THREAD_DATA = 0x0098BFBE  # C runtime: fill in a new thread's data
THREAD_DATA_SIZE = 0x214
RUNTIME_LOCK = 0x0098C9D3  # C runtime: take one of its global locks
RUNTIME_UNLOCK = 0x0098C8FB

READ_FILE_START = 0x007A4DF0  # version and header, then the 7000 block if one follows

# Blocks after the header: the game's reader, and which object it fills.
BLOCK_READERS = {
    8000: (0x00794340, "lighting"),
    9000: (0x00789610, "loader"),
    10000: (0x007898D0, "loader"),
    11000: (0x007897B0, "loader"),
    12000: (0x0078DD10, "loader"),
    13000: (0x0079F1E0, "fronds"),
    15000: (0x007A2A40, "tree"),
    16000: (0x007A2C60, "tree"),
    16013: (0x007A2540, "tree"),
    18000: (0x00787400, "loader"),
    19000: (0x00788DA0, "loader"),
    20000: (0x0078AB60, "loader"),
}
# Values the outer loop reads itself, with no reader function: their size in bytes.
INLINE_VALUES = {16014: 4, 21000: 4, 21001: 4, 22000: 1}

STREAM_SIZE = 16
TREE_SIZE = 0x400
LOADER_SIZE = 0x200
LIGHTING_SIZE = 0x200
FRONDS_SIZE = 0x200


class GameReaders:
    """The game's readers, with its allocator replaced by the emulator's heap."""

    def __init__(self, exe: GameExe) -> None:
        self.exe = exe
        self.emu = Emu.from_exe(exe)
        self.emu.replace_function(ALLOCATE, self._allocate)
        self.emu.replace_function(FREE, lambda _emu: (0, 0))
        self.emu.replace_function(REGISTER_AT_EXIT, lambda _emu: (0, 0))
        self._stub_windows()
        self.emu.call(INIT_CURVE_CACHE)
        thread_data = self.zeroed(THREAD_DATA_SIZE)
        self.emu.call(INIT_THREAD_DATA, thread_data, 0)
        self.emu.replace_function(GET_THREAD_DATA, lambda _emu: (thread_data, 0))

    def _stub_windows(self) -> None:
        """The C runtime's locks and the few Windows calls it makes on this path: one thread, nothing to look up."""

        def interlocked_increment(emu: Emu) -> tuple[int, int]:
            address = emu.stack_arg(0)
            value = (emu.r32(address) + 1) & 0xFFFFFFFF
            emu.w32(address, value)
            return value, 1

        self.emu.replace_function(RUNTIME_LOCK, lambda _emu: (0, 0))
        self.emu.replace_function(RUNTIME_UNLOCK, lambda _emu: (0, 0))
        self.emu.hook_import("KERNEL32.dll!GetModuleHandleA", lambda _emu: (0, 1))
        self.emu.hook_import("KERNEL32.dll!InterlockedIncrement", interlocked_increment)
        self.emu.hook_import("KERNEL32.dll!EnterCriticalSection", lambda _emu: (0, 1))
        self.emu.hook_import("KERNEL32.dll!LeaveCriticalSection", lambda _emu: (0, 1))

    def _allocate(self, emu: Emu) -> tuple[int, int]:
        address = emu.alloc(max(emu.stack_arg(0), 1))
        emu.write(address, bytes(emu.stack_arg(0)))
        return address, 0

    def stream(self, data: bytes, position: int) -> int:
        """The game's stream: read position, unused, start and end of the buffer."""
        buffer = self.emu.alloc(len(data))
        self.emu.write(buffer, data)
        stream = self.emu.alloc(STREAM_SIZE)
        self.emu.write(stream, struct.pack("<IIII", position, 0, buffer, buffer + len(data)))
        return stream

    def position(self, stream: int) -> int:
        return self.emu.r32(stream)

    def zeroed(self, size: int) -> int:
        address = self.emu.alloc(size)
        self.emu.write(address, bytes(size))
        return address


def tree_properties(readers: GameReaders, name: str, data: bytes) -> list[object]:
    version_length = struct.unpack_from("<i", data, 4)[0]
    block = 8 + version_length
    if struct.unpack_from("<i", data, block)[0] != 1002:
        raise ValueError(f"{name}: no tree properties block after the version")
    stream = readers.stream(data, block + 4)
    tree = readers.zeroed(TREE_SIZE)
    readers.emu.call(READ_TREE_PROPERTIES, stream, ecx=tree)
    emu = readers.emu
    return [
        name,
        readers.position(stream),
        emu.rf32(tree + 0x40),
        emu.rf32(tree + 0x44),
        struct.unpack("<i", emu.read(tree + 0x48, 4))[0],
        emu.rf32(tree + 0x4C),
        emu.rf32(tree + 0x50),
    ]


def blocks(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Where the game's readers start and stop for each block of the file."""
    emu = readers.emu
    tree = readers.zeroed(TREE_SIZE)
    loader = readers.zeroed(LOADER_SIZE)
    objects = {"tree": tree, "loader": loader, "lighting": readers.zeroed(LIGHTING_SIZE)}
    objects["fronds"] = readers.zeroed(FRONDS_SIZE)
    emu.w32(loader, tree)
    emu.w32(loader + 0x0C, objects["lighting"])
    emu.w32(loader + 0x5C, objects["fronds"])
    stream = readers.stream(data, 0)
    emu.call(READ_FILE_START, stream, ecx=tree)
    rows: list[list[object]] = [[name, 1000, 0, readers.position(stream)]]
    while readers.position(stream) < len(data):
        start = readers.position(stream)
        tag = struct.unpack_from("<i", data, start)[0]
        if tag in INLINE_VALUES:
            emu.w32(stream, start + 4 + INLINE_VALUES[tag])
        elif tag in BLOCK_READERS:
            reader, target = BLOCK_READERS[tag]
            emu.w32(stream, start + 4)
            emu.call(reader, stream, ecx=objects[target])
        else:
            rows.append([name, tag, start, start])
            break
        rows.append([name, tag, start, readers.position(stream)])
    return rows


ORACLES: dict[str, tuple[list[str], Callable[[GameReaders, str, bytes], list[list[object]]]]] = {
    "spt-tree-properties": (
        ["file", "end_position", "far_lod", "near_lod", "seed", "size", "size_variance"],
        lambda readers, name, data: [tree_properties(readers, name, data)],
    ),
    "spt-blocks": (["file", "tag", "start", "end"], blocks),
}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("directories", nargs="+", type=Path)
    arguments = parser.parse_args()
    exe = GameExe.locate()
    files = sorted(
        (path for directory in arguments.directories for path in directory.rglob("*") if path.suffix.lower() == ".spt"),
        key=lambda path: (path.parent.parent.name, path.name),
    )
    for oracle_name, (columns, run) in ORACLES.items():
        rows = []
        for path in files:
            readers = GameReaders(exe)
            rows += run(readers, f"{path.parent.parent.name}/{path.name}", path.read_bytes())
        written = write_cases(
            oracle_name,
            generator=f"re/libspt_re/spt_oracles.py ({oracle_name})",
            exe_sha256=exe.sha256,
            columns=columns,
            rows=rows,
        )
        print(f"{written}: {len(rows)} cases")
