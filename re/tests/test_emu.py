# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import math

import pytest

from libspt_re.emu import TEB, WINDOWS_FPU_CONTROL, Double, Emu, EmuError, ImportCalledError, StoppedAtError

# Hand-assembled x86 snippets, so the harness is tested without any game's code.
ADD_ARGS = bytes.fromhex("8b44240403442408c3")  # mov eax,[esp+4]; add eax,[esp+8]; ret
LOAD_THIS = bytes.fromhex("8b01c3")  # mov eax,[ecx]; ret
LOAD_FLOAT = bytes.fromhex("d9442404c3")  # fld dword [esp+4]; ret
LOAD_DOUBLE = bytes.fromhex("dd442404c3")  # fld qword [esp+4]; ret
READ_TEB = bytes.fromhex("64a118000000c3")  # mov eax,fs:[0x18]; ret
LOOP_FOREVER = bytes.fromhex("ebfe")  # jmp $


def call_import_code(slot: int) -> bytes:
    # push 5; call [slot]; ret
    return bytes.fromhex("6a05ff15") + slot.to_bytes(4, "little") + bytes.fromhex("c3")


def test_cdecl_arguments():
    emu, code = Emu.from_code(ADD_ARGS)
    assert emu.call(code, 2, 3) == 5


def test_negative_arguments_wrap_to_32_bits():
    emu, code = Emu.from_code(ADD_ARGS)
    assert emu.call(code, -1, 3) == 2


def test_thiscall_reads_ecx():
    emu, code = Emu.from_code(LOAD_THIS)
    this = emu.alloc(4)
    emu.w32(this, 42)
    assert emu.call(code, ecx=this) == 42


def test_float_return_in_st0():
    emu, code = Emu.from_code(LOAD_FLOAT)
    emu.call(code, 1.5)
    assert emu.st0() == 1.5


def test_double_argument_takes_two_words():
    emu, code = Emu.from_code(LOAD_DOUBLE)
    emu.call(code, Double(-0.1))
    assert emu.st0() == -0.1


def test_fs_points_at_teb():
    emu, code = Emu.from_code(READ_TEB)
    assert emu.call(code) == TEB


def test_unstubbed_import_stops_with_its_name():
    emu, code = Emu.from_code(b"\x90" * 64)
    slot = emu.alloc(4)
    emu.write(code, call_import_code(slot))
    emu.add_import("kernel32.dll!Sleep", slot)
    with pytest.raises(ImportCalledError, match=r"kernel32\.dll!Sleep"):
        emu.call(code)


def test_stubbed_stdcall_import_pops_its_arguments():
    emu, code = Emu.from_code(b"\x90" * 64)
    slot = emu.alloc(4)
    emu.write(code, call_import_code(slot))
    emu.add_import("kernel32.dll!Sleep", slot)
    emu.hook_import("kernel32.dll!Sleep", lambda e: (7, 1))
    assert emu.call(code) == 7


def test_instruction_limit():
    emu, code = Emu.from_code(LOOP_FOREVER)
    with pytest.raises(EmuError, match="stopped after 1000 instructions"):
        emu.call(code, instruction_limit=1000)


def test_float_memory_round_trip():
    emu, _ = Emu.from_code(b"\xc3")
    address = emu.alloc(4)
    emu.wf32(address, 0.25)
    assert emu.rf32(address) == 0.25


def test_replace_function():
    # main: push 5; call helper; add esp, 4; ret     helper: mov eax, 1; ret
    code = bytes.fromhex("6a05e80400000083c404c3b801000000c3")
    emu, base = Emu.from_code(code)
    seen = []

    def helper(emu: Emu) -> tuple[int, int]:
        seen.append(emu.stack_arg(0))
        return 42, 0

    emu.replace_function(base + 11, helper)
    assert emu.call(base) == 42
    assert seen == [5]


def test_stop_at():
    # main: push 5; call helper; add esp, 4; ret     helper: mov eax, 1; ret
    code = bytes.fromhex("6a05e80400000083c404c3b801000000c3")
    emu, base = Emu.from_code(code)
    emu.stop_at(base + 11, "helper")
    with pytest.raises(StoppedAtError) as stopped:
        emu.call(base)
    assert stopped.value.name == "helper"
    assert stopped.value.return_address == base + 7


def test_st0_infinity_and_nan():
    emu, code = Emu.from_code(LOAD_FLOAT)
    emu.call(code, math.inf)
    assert emu.st0() == math.inf
    emu.call(code, -math.inf)
    assert emu.st0() == -math.inf
    emu.call(code, math.nan)
    assert math.isnan(emu.st0())


def test_windows_fpu_control_word():
    # fnstcw [esp+4]; movzx eax, word [esp+4]; ret
    emu, code = Emu.from_code(bytes.fromhex("d97c24040fb7442404c3"))
    assert emu.call(code, 0) == WINDOWS_FPU_CONTROL
