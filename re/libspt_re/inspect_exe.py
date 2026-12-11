# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Quick looks into the game executable, without Ghidra.

    spt-inspect strings <regex>           printable strings in .rdata matching a regex
    spt-inspect refs <address> [...]      places in .text holding the address as a 4-byte value
    spt-inspect disasm <address> [...]    disassembly up to the first ret
    spt-inspect value <address> [...]     the bytes there as float, double and int

refs finds what Ghidra's cross-references miss: code the analysis never reached.
"""

import argparse
import re
import struct
import sys

import capstone

from libspt_re.exe import ExeNotFoundError, GameExe, Section


def _section(exe: GameExe, address: int) -> Section:
    for section in exe.sections:
        if section.virtual_address <= address < section.virtual_address + len(section.data):
            return section
    sys.exit(f"0x{address:08x} is in no section")


def _named(exe: GameExe, name: str) -> Section:
    return next(section for section in exe.sections if section.name == name)


def strings(exe: GameExe, pattern: str) -> None:
    rdata = _named(exe, ".rdata")
    wanted = re.compile(pattern)
    for match in re.finditer(rb"[\x20-\x7e]{4,}", rdata.data):
        text = match.group().decode()
        if wanted.search(text):
            print(f"0x{rdata.virtual_address + match.start():08x} {text[:120]}")


def refs(exe: GameExe, address: int) -> None:
    text = _named(exe, ".text")
    needle = struct.pack("<I", address)
    offset = text.data.find(needle)
    while offset >= 0:
        print(f"0x{address:08x} <- 0x{text.virtual_address + offset:08x}")
        offset = text.data.find(needle, offset + 1)


def disasm(exe: GameExe, address: int) -> None:
    section = _section(exe, address)
    start = address - section.virtual_address
    decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for instruction in decoder.disasm(section.data[start : start + 0x1000], address):
        print(f"0x{instruction.address:08x} {instruction.mnemonic} {instruction.op_str}")
        if instruction.mnemonic in ("ret", "int3"):
            break


def value(exe: GameExe, address: int) -> None:
    section = _section(exe, address)
    raw = section.data[address - section.virtual_address :][:8].ljust(8, b"\0")
    as_float = struct.unpack("<f", raw[:4])[0]
    as_double = struct.unpack("<d", raw)[0]
    as_int = struct.unpack("<i", raw[:4])[0]
    print(f"0x{address:08x} float {as_float!r} double {as_double!r} int {as_int} bytes {raw.hex()}")


def main() -> None:
    parser = argparse.ArgumentParser(prog="spt-inspect", description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("strings").add_argument("pattern")
    for name in ("refs", "disasm", "value"):
        commands.add_parser(name).add_argument("addresses", nargs="+", type=lambda text: int(text, 16))
    arguments = parser.parse_args()
    try:
        exe = GameExe.locate()
    except ExeNotFoundError as error:
        sys.exit(str(error))
    if arguments.command == "strings":
        strings(exe, arguments.pattern)
        return
    run = {"refs": refs, "disasm": disasm, "value": value}[arguments.command]
    for address in arguments.addresses:
        run(exe, address)
