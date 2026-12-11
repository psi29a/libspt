# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Ghidra, headless through PyGhidra: import the executable, decompile and cross-reference.

Everything it writes goes to re/work/, which git ignores: the Ghidra project
holds the executable's bytes and the decompiled output is the original's
expression, so neither leaves this machine (LEGAL.md).

    uv run --project re --group ghidra spt-ghidra import
    uv run --project re --group ghidra spt-ghidra decompile 0x00a1b2c3 [...]
    uv run --project re --group ghidra spt-ghidra xrefs 0x00a1b2c3
"""

from __future__ import annotations

import argparse
import os
import sys
from collections.abc import Iterator
from contextlib import contextmanager
from pathlib import Path
from typing import Any

from libspt_re.exe import ExeNotFoundError, GameExe

WORK = Path(__file__).resolve().parents[1] / "work"
PROJECT_DIR = WORK / "ghidra"
PROJECT_NAME = "libspt"
DEFAULT_INSTALL_DIRS = (Path("/snap/ghidra/current/ghidra"),)


def _parse_address(text: str) -> int:
    return int(text, 16)


@contextmanager
def _program(exe: GameExe, analyze: bool) -> Iterator[Any]:
    if not os.environ.get("GHIDRA_INSTALL_DIR"):
        found = next((path for path in DEFAULT_INSTALL_DIRS if (path / "support/analyzeHeadless").exists()), None)
        if found is None:
            sys.exit("set GHIDRA_INSTALL_DIR to your Ghidra 12 installation")
        os.environ["GHIDRA_INSTALL_DIR"] = str(found)
    import pyghidra  # noqa: PLC0415 - starting the JVM is slow, only when asked

    pyghidra.start()
    PROJECT_DIR.mkdir(parents=True, exist_ok=True)
    with pyghidra.open_program(
        str(exe.path), project_location=str(PROJECT_DIR), project_name=PROJECT_NAME, analyze=analyze
    ) as flat_api:
        yield flat_api


def _import(exe: GameExe) -> None:
    with _program(exe, analyze=True) as flat_api:
        program = flat_api.getCurrentProgram()
        print(f"imported {exe.path.name}: {program.getFunctionManager().getFunctionCount()} functions")


def _function_start(exe: GameExe, address: int) -> int:
    """Where the code around `address` starts: a 16-byte boundary after padding or a return."""
    section = next(s for s in exe.sections if s.virtual_address <= address < s.virtual_address + len(s.data))
    candidate = address & ~0xF
    while candidate > section.virtual_address:
        before = section.data[candidate - section.virtual_address - 1]
        here = section.data[candidate - section.virtual_address]
        if before in (0xCC, 0xC3) and here != 0xCC:
            return candidate
        candidate -= 0x10
    return address


def _define(exe: GameExe, flat_api: Any, address: int) -> Any:
    """Define the function holding `address`, which the analysis left as undefined bytes.

    PyGhidra keeps a transaction open and saves the program when it closes it.
    """
    start = flat_api.toAddr(_function_start(exe, address))
    wrong = flat_api.getFunctionContaining(flat_api.toAddr(address))
    if wrong is not None and wrong.getEntryPoint() != start:
        flat_api.removeFunction(wrong)
    flat_api.disassemble(start)
    return flat_api.createFunction(start, None)


def _decompile(exe: GameExe, addresses: list[int]) -> None:
    with _program(exe, analyze=False) as flat_api:
        from ghidra.app.decompiler import DecompInterface  # noqa: PLC0415 - exists only once the JVM runs

        program = flat_api.getCurrentProgram()
        decompiler = DecompInterface()
        decompiler.openProgram(program)
        for address in addresses:
            function = flat_api.getFunctionContaining(flat_api.toAddr(address))
            if function is None or function.getEntryPoint().getOffset() & 0xF:
                function = _define(exe, flat_api, address)
            if function is None:
                print(f"0x{address:08x}: no function")
                continue
            result = decompiler.decompileFunction(function, 60, None)
            out = WORK / f"{function.getEntryPoint().getOffset():08x}.c"
            out.write_text(result.getDecompiledFunction().getC(), encoding="utf-8")
            print(out)


def _xrefs(exe: GameExe, addresses: list[int]) -> None:
    with _program(exe, analyze=False) as flat_api:
        for address in addresses:
            for reference in flat_api.getReferencesTo(flat_api.toAddr(address)):
                source = reference.getFromAddress()
                caller = flat_api.getFunctionContaining(source)
                print(
                    f"0x{address:08x} <- {source} {caller.getName() if caller else ''} {reference.getReferenceType()}"
                )


def main() -> None:
    parser = argparse.ArgumentParser(prog="spt-ghidra", description=__doc__.split("\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("import", help="import and analyse the executable (a few minutes, once)")
    for name in ("decompile", "xrefs"):
        command = commands.add_parser(name)
        command.add_argument("addresses", nargs="+", type=_parse_address)
    arguments = parser.parse_args()
    try:
        exe = GameExe.locate()
    except ExeNotFoundError as error:
        sys.exit(str(error))
    WORK.mkdir(exist_ok=True)
    if arguments.command == "import":
        _import(exe)
    elif arguments.command == "decompile":
        _decompile(exe, arguments.addresses)
    else:
        _xrefs(exe, arguments.addresses)
