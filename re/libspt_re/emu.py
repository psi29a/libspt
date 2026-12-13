# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Call single functions of a 32-bit x86 Windows executable under Unicorn.

The oracle side of research: run the original function on inputs we choose and
record what it returns. Only the sections are mapped. The entry point, the
loader and any copy-protection wrapper are never executed (CLEANROOM.md).
"""

from __future__ import annotations

import math
import struct
from collections.abc import Callable
from dataclasses import dataclass

from unicorn import UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32, UC_PROT_ALL, Uc, UcError
from unicorn.x86_const import (
    UC_X86_REG_DS,
    UC_X86_REG_EAX,
    UC_X86_REG_ECX,
    UC_X86_REG_EDX,
    UC_X86_REG_EIP,
    UC_X86_REG_ES,
    UC_X86_REG_ESP,
    UC_X86_REG_FP0,
    UC_X86_REG_FPCW,
    UC_X86_REG_FPSW,
    UC_X86_REG_FS,
    UC_X86_REG_GDTR,
    UC_X86_REG_SS,
)

from libspt_re.exe import GameExe

PAGE = 0x1000
THUNKS, THUNKS_SIZE = 0x7F000000, 0x10000  # 16 bytes per import, the last slot is where calls return to
RETURN_ADDRESS = THUNKS + THUNKS_SIZE - 16
STACK, STACK_SIZE = 0x7E000000, 0x100000
GDT, GDT_SIZE = 0x7EFF0000, 0x1000
TEB, TEB_SIZE = 0x7EF00000, 0x1000
HEAP, HEAP_SIZE = 0x20000000, 0x10000000
DEFAULT_INSTRUCTION_LIMIT = 50_000_000
# What a Windows process starts with: all exceptions masked, rounding to nearest, 53-bit precision.
WINDOWS_FPU_CONTROL = 0x027F

# An import handler returns (eax, the number of stack arguments it pops: 0 for cdecl).
ImportHandler = Callable[["Emu"], tuple[int, int]]


class EmuError(RuntimeError):
    pass


class StoppedAtError(EmuError):
    """The code reached a function marked with `stop_at`: the game would have failed there."""

    def __init__(self, name: str, return_address: int):
        super().__init__(f"{name}, called from 0x{return_address:08x}")
        self.name = name
        self.return_address = return_address


class ImportCalledError(EmuError):
    """The function called an import nobody stubbed: decide whether its result matters."""

    def __init__(self, name: str, return_address: int):
        super().__init__(f"unstubbed import {name}, called from 0x{return_address:08x}")
        self.name = name
        self.return_address = return_address


@dataclass(frozen=True)
class Double:
    """A 64-bit floating point stack argument; a plain float is passed as 32 bits."""

    value: float


def _align(value: int, alignment: int = PAGE) -> int:
    return (value + alignment - 1) // alignment * alignment


def _gdt_entry(base: int, limit: int, access: int, flags: int) -> int:
    return (
        (limit & 0xFFFF)
        | (base & 0xFFFFFF) << 16
        | access << 40
        | ((limit >> 16) & 0xF) << 48
        | flags << 52
        | ((base >> 24) & 0xFF) << 56
    )


class Emu:
    def __init__(self) -> None:
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self._imports: dict[int, str] = {}
        self._handlers: dict[str, ImportHandler] = {}
        self._next_thunk = THUNKS
        self._heap_top = HEAP
        self.fpu_control = WINDOWS_FPU_CONTROL  # the x87 control word each call starts with
        self._pending_error: EmuError | None = None
        self._returned = False
        for base, size in ((THUNKS, THUNKS_SIZE), (STACK, STACK_SIZE), (HEAP, HEAP_SIZE)):
            self.uc.mem_map(base, size, UC_PROT_ALL)
        self.uc.mem_write(RETURN_ADDRESS, b"\xf4")
        self._setup_segments()
        self.uc.hook_add(UC_HOOK_CODE, self._on_thunk, begin=THUNKS, end=THUNKS + THUNKS_SIZE - 1)

    @classmethod
    def from_exe(cls, exe: GameExe) -> Emu:
        emu = cls()
        mapped: set[int] = set()
        for section in exe.sections:
            start = section.virtual_address // PAGE * PAGE
            end = _align(section.virtual_address + section.virtual_size)
            for page in range(start, end, PAGE):
                if page not in mapped:
                    emu.uc.mem_map(page, PAGE, UC_PROT_ALL)
                    mapped.add(page)
            emu.uc.mem_write(section.virtual_address, section.data[: section.virtual_size])
        for slot, name in exe.imports.items():
            emu.add_import(name, slot)
        return emu

    @classmethod
    def from_code(cls, code: bytes, base: int = 0x10000000) -> tuple[Emu, int]:
        """An emulator holding only `code` at `base`, for tests of the harness itself."""
        emu = cls()
        emu.uc.mem_map(base, _align(len(code) + PAGE), UC_PROT_ALL)
        emu.uc.mem_write(base, code)
        return emu, base

    def _setup_segments(self) -> None:
        """A flat 32-bit GDT and an FS segment pointing at a TEB, for code that touches the SEH chain."""
        self.uc.mem_map(GDT, GDT_SIZE, UC_PROT_ALL)
        self.uc.mem_map(TEB, TEB_SIZE, UC_PROT_ALL)
        entries = [
            0,
            _gdt_entry(0, 0xFFFFF, 0x9A, 0xC),  # code
            _gdt_entry(0, 0xFFFFF, 0x92, 0xC),  # data and stack
            _gdt_entry(TEB, TEB_SIZE - 1, 0x92, 0x4),  # fs
        ]
        self.uc.mem_write(GDT, b"".join(struct.pack("<Q", entry) for entry in entries))
        self.uc.reg_write(UC_X86_REG_GDTR, (0, GDT, len(entries) * 8 - 1, 0))
        for register in (UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS):
            self.uc.reg_write(register, 2 << 3)
        self.uc.reg_write(UC_X86_REG_FS, 3 << 3)
        self.w32(TEB + 0x00, 0xFFFFFFFF)  # end of the SEH chain
        self.w32(TEB + 0x04, STACK + STACK_SIZE)
        self.w32(TEB + 0x08, STACK)
        self.w32(TEB + 0x18, TEB)

    # Imports

    def add_import(self, name: str, slot: int) -> None:
        """Point the import address table slot at a thunk that stops (or runs a handler) when called."""
        if self._next_thunk >= RETURN_ADDRESS:
            raise EmuError("too many imports for the thunk area")
        thunk = self._next_thunk
        self._next_thunk += 16
        self.uc.mem_write(thunk, b"\xf4")
        self._imports[thunk] = name
        self.w32(slot, thunk)

    def hook_import(self, name: str, handler: ImportHandler) -> None:
        self._handlers[name] = handler

    def _on_thunk(self, uc: Uc, address: int, _size: int, _data: object) -> None:
        if address == RETURN_ADDRESS:
            self._returned = True
            uc.emu_stop()
            return
        name = self._imports.get(address)
        esp = uc.reg_read(UC_X86_REG_ESP)
        return_address = self.r32(esp)
        handler = self._handlers.get(name) if name else None
        if handler is None:
            self._pending_error = ImportCalledError(name or f"thunk 0x{address:08x}", return_address)
            uc.emu_stop()
            return
        eax, popped_args = handler(self)
        uc.reg_write(UC_X86_REG_EAX, eax & 0xFFFFFFFF)
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + 4 * popped_args)
        uc.reg_write(UC_X86_REG_EIP, return_address)

    def replace_function(self, address: int, handler: ImportHandler) -> None:
        """Run `handler` instead of the function at `address`; it returns (eax, stack arguments to pop)."""

        def on_entry(uc: Uc, _address: int, _size: int, _data: object) -> None:
            esp = uc.reg_read(UC_X86_REG_ESP)
            return_address = self.r32(esp)
            eax, popped_args = handler(self)
            uc.reg_write(UC_X86_REG_EAX, eax & 0xFFFFFFFF)
            uc.reg_write(UC_X86_REG_ESP, esp + 4 + 4 * popped_args)
            uc.reg_write(UC_X86_REG_EIP, return_address)

        self.uc.hook_add(UC_HOOK_CODE, on_entry, begin=address, end=address)

    def stop_at(self, address: int, name: str) -> None:
        """Stop with StoppedAtError when the code reaches `address`, such as the game's error handler."""

        def on_entry(uc: Uc, _address: int, _size: int, _data: object) -> None:
            self._pending_error = StoppedAtError(name, self.r32(uc.reg_read(UC_X86_REG_ESP)))
            uc.emu_stop()

        self.uc.hook_add(UC_HOOK_CODE, on_entry, begin=address, end=address)

    def stack_arg(self, index: int) -> int:
        """Argument `index` of a function just entered (before it pushes anything)."""
        return self.r32(self.uc.reg_read(UC_X86_REG_ESP) + 4 + 4 * index)

    # Calls

    def call(
        self,
        address: int,
        *args: int | float | Double,
        ecx: int | None = None,
        edx: int | None = None,
        instruction_limit: int = DEFAULT_INSTRUCTION_LIMIT,
    ) -> int:
        """Call a function, cdecl or stdcall (or thiscall with ecx=), and return eax."""
        stack_words: list[int] = []
        for arg in args:
            if isinstance(arg, Double):
                low, high = struct.unpack("<II", struct.pack("<d", arg.value))
                stack_words += [low, high]
            elif isinstance(arg, float):
                stack_words.append(struct.unpack("<I", struct.pack("<f", arg))[0])
            else:
                stack_words.append(arg & 0xFFFFFFFF)
        esp = STACK + STACK_SIZE - 0x100
        for word in reversed(stack_words):
            esp -= 4
            self.w32(esp, word)
        esp -= 4
        self.w32(esp, RETURN_ADDRESS)
        self.uc.reg_write(UC_X86_REG_ESP, esp)
        self.uc.reg_write(UC_X86_REG_FPCW, self.fpu_control)
        if ecx is not None:
            self.uc.reg_write(UC_X86_REG_ECX, ecx & 0xFFFFFFFF)
        if edx is not None:
            self.uc.reg_write(UC_X86_REG_EDX, edx & 0xFFFFFFFF)
        self._pending_error = None
        self._returned = False
        try:
            self.uc.emu_start(address, RETURN_ADDRESS + 1, count=instruction_limit)
        except UcError as error:
            eip = self.uc.reg_read(UC_X86_REG_EIP)
            raise EmuError(f"{error} at 0x{eip:08x}") from error
        if self._pending_error is not None:
            raise self._pending_error
        if not self._returned:
            eip = self.uc.reg_read(UC_X86_REG_EIP)
            raise EmuError(f"stopped after {instruction_limit} instructions at 0x{eip:08x}")
        return self.uc.reg_read(UC_X86_REG_EAX)

    def st0(self) -> float:
        """The top of the x87 stack, where a function returns a float or double."""
        top = (self.uc.reg_read(UC_X86_REG_FPSW) >> 11) & 7
        mantissa, exponent_and_sign = self.uc.reg_read(UC_X86_REG_FP0 + top)
        sign = -1.0 if exponent_and_sign & 0x8000 else 1.0
        exponent = exponent_and_sign & 0x7FFF
        if exponent == 0 and mantissa == 0:
            return 0.0 * sign
        if exponent == 0x7FFF:
            return sign * math.inf if mantissa == 1 << 63 else math.nan
        return sign * mantissa / (1 << 63) * 2.0 ** (exponent - 16383)

    # Memory

    def alloc(self, size: int, alignment: int = 16) -> int:
        address = _align(self._heap_top, alignment)
        if address + size > HEAP + HEAP_SIZE:
            raise EmuError("emulator heap exhausted")
        self._heap_top = address + size
        return address

    def read(self, address: int, size: int) -> bytes:
        return bytes(self.uc.mem_read(address, size))

    def write(self, address: int, data: bytes) -> None:
        self.uc.mem_write(address, data)

    def r32(self, address: int) -> int:
        return struct.unpack("<I", self.read(address, 4))[0]

    def w32(self, address: int, value: int) -> None:
        self.write(address, struct.pack("<I", value & 0xFFFFFFFF))

    def rf32(self, address: int) -> float:
        return struct.unpack("<f", self.read(address, 4))[0]

    def wf32(self, address: int, value: float) -> None:
        self.write(address, struct.pack("<f", value))
