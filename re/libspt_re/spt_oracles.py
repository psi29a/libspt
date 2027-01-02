# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run the game's own .spt readers on game files and keep what they read as oracle cases.

    uv run --project re spt-oracles <directory with .spt files> [...]

Addresses are in the Steam build of Oblivion.exe (notes/targets.md); notes/spt-reader.md
says what each function is.
"""

import argparse
import hashlib
import math
import struct
from collections.abc import Callable
from fractions import Fraction
from pathlib import Path

from unicorn import UC_HOOK_CODE, Uc
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ECX, UC_X86_REG_ESP, UC_X86_REG_FP0, UC_X86_REG_FPSW

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.oracle import write_cases
from libspt_re.spt_models import (
    FIELD_TYPES,
    PROCESSORS_PI,
    Stream,
    float_bits,
    nearest_remainder,
    read_spt,
    rounded,
)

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
OUT_OF_RANGE = 0x00984D5E  # C++ library: invalid index or iterator; the game would stop
DECODE_POINTER = 0x0098BEEB  # C runtime: undo pointer encoding; none is set up, so it returns its argument

SEED_RANDOM = 0x0078EA30  # seed the generator; -1 seeds it from the clock
NEXT_RANDOM = 0x007A6FD0  # next number from the shuffle table, in [0, 1)
TREE_CONSTRUCTOR = 0x0078D6A0
TREE_OBJECT_SIZE = 0xA0
LOAD_TREE = 0x0078DF90  # thiscall (buffer, size)
COMPUTE = 0x0078CCA0  # thiscall (transform or 0, seed rule as 2005, composite flag)
GET_GEOMETRY = 0x0078C6F0  # thiscall (out, parts, branch LOD, frond LOD, leaf LOD)
GEOMETRY_BRANCHES, GEOMETRY_FRONDS, GEOMETRY_LEAVES = 1, 2, 4
GEOMETRY_OUT_SIZE = 0x200
# 1 January 2019, as a Windows FILETIME: the constructor seeds the C library's rand() from the clock.
FIXED_CLOCK = 132_000_000_000_000_000
SEEDED_FROM_CLOCK = 0x00B42994  # set once the generator has been seeded from the clock; never again after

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

SSE2_FLAGS = (0x00BAABDC, 0x00BAABE0)  # C runtime: set at start-up, for its sines and its float to int
# The C runtime's cosine and sine, for an angle of 2^63 or more: where it takes a remainder, and where the sine of that.
LARGE_ANGLE_REMAINDERS, SINES_OF_REMAINDERS = (0x0098609A, 0x0098639A), (0x009860A4, 0x009863A4)

STREAM_SIZE = 16
TREE_SIZE = 0x400
LOADER_SIZE = 0x200
LIGHTING_SIZE = 0x200
FRONDS_SIZE = 0x200


def x87_register(uc: Uc, index: int) -> Fraction:
    top = uc.reg_read(UC_X86_REG_FPSW) >> 11
    mantissa, exponent = uc.reg_read(UC_X86_REG_FP0 + ((top + index) & 7))
    value = Fraction(mantissa) * Fraction(2) ** ((exponent & 0x7FFF) - 0x3FFF - 63)
    return -value if exponent & 0x8000 else value


def set_x87_top(uc: Uc, value: float) -> None:
    fraction, power = math.frexp(abs(value))
    exponent = power - 1 + 0x3FFF if value else 0
    top = (uc.reg_read(UC_X86_REG_FPSW) >> 11) & 7
    uc.reg_write(UC_X86_REG_FP0 + top, (int(fraction * 2**64), exponent | (0x8000 if value < 0 else 0)))


class GameReaders:
    """The game's readers, with its allocator replaced by the emulator's heap."""

    processor_has_sse2 = False  # in the running game it has; only matters for numbers that don't fit an integer

    def __init__(self, exe: GameExe) -> None:
        self.exe = exe
        self.large_angle_remainder: Fraction | None = None
        self.emu = Emu.from_exe(exe)
        if self.processor_has_sse2:
            for flag in SSE2_FLAGS:
                self.emu.w32(flag, 1)
        self.emu.replace_function(ALLOCATE, self._allocate)
        self.emu.replace_function(FREE, lambda _emu: (0, 0))
        self.emu.replace_function(REGISTER_AT_EXIT, lambda _emu: (0, 0))
        self._stub_windows()
        for remainder, sine in zip(LARGE_ANGLE_REMAINDERS, SINES_OF_REMAINDERS, strict=True):
            self.emu.uc.hook_add(UC_HOOK_CODE, self._keep_remainder, begin=remainder, end=remainder)
            self.emu.uc.hook_add(UC_HOOK_CODE, self._reduce_like_a_processor, begin=sine, end=sine)
        self.emu.stop_at(OUT_OF_RANGE, "out of range")
        self.emu.call(INIT_CURVE_CACHE)
        thread_data = self.zeroed(THREAD_DATA_SIZE)
        self.emu.call(INIT_THREAD_DATA, thread_data, 0)
        self.emu.replace_function(GET_THREAD_DATA, lambda _emu: (thread_data, 0))

    def _keep_remainder(self, uc: Uc, _address: int, _size: int, _data: object) -> None:
        """The emulator's remainder is of two doubles; a processor's is exact. The loop runs more than once."""
        if self.large_angle_remainder is None:
            self.large_angle_remainder = nearest_remainder(x87_register(uc, 0), x87_register(uc, 1))

    def _reduce_like_a_processor(self, uc: Uc, _address: int, _size: int, _data: object) -> None:
        """The emulator takes sines with an exact pi; a processor first takes the remainder with its own."""
        remainder, self.large_angle_remainder = self.large_angle_remainder, None
        set_x87_top(uc, float(nearest_remainder(remainder, 2 * PROCESSORS_PI)))

    def _stub_windows(self) -> None:
        """The C runtime's locks and the few Windows calls it makes on this path: one thread, nothing to look up."""

        def interlocked_increment(emu: Emu) -> tuple[int, int]:
            address = emu.stack_arg(0)
            value = (emu.r32(address) + 1) & 0xFFFFFFFF
            emu.w32(address, value)
            return value, 1

        self.emu.replace_function(RUNTIME_LOCK, lambda _emu: (0, 0))
        self.emu.replace_function(RUNTIME_UNLOCK, lambda _emu: (0, 0))
        self.emu.replace_function(DECODE_POINTER, lambda emu: (emu.stack_arg(0), 0))
        self.emu.hook_import("KERNEL32.dll!GetModuleHandleA", lambda _emu: (0, 1))
        self.emu.hook_import("KERNEL32.dll!InterlockedIncrement", interlocked_increment)
        self.emu.hook_import("KERNEL32.dll!EnterCriticalSection", lambda _emu: (0, 1))
        self.emu.hook_import("KERNEL32.dll!LeaveCriticalSection", lambda _emu: (0, 1))

        def fixed_clock(emu: Emu) -> tuple[int, int]:
            emu.write(emu.stack_arg(0), struct.pack("<Q", FIXED_CLOCK))
            return 0, 1

        self.emu.hook_import("KERNEL32.dll!GetSystemTimeAsFileTime", fixed_clock)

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


MAKE_CURVE = 0x00786D60  # thiscall (std::string text): parse, build the 500-entry table, cache it
EVALUATE_CURVE = 0x00784210  # thiscall (float x): table value scaled to [min, max], plus random variance
SPREAD_CURVE = 0x00784370  # thiscall (float x): uniform draw within +- variance * nearest table y
CURVE_OBJECT_SIZE = 0x60
CURVE_TABLE = 0x3C  # vector of 500 entries of 0x18 bytes, x and y first
CURVE_EVALUATION_SEED = 12345
CURVE_EVALUATION_POINTS = (0.0, 0.1, 0.25, 0.333, 0.5, 0.77, 0.999, 1.0)


def _std_string(readers: GameReaders, text: bytes) -> int:
    """An MSVC 2005 std::string: 4 bytes, a 16-byte buffer or a pointer, size, capacity."""
    emu = readers.emu
    string = readers.zeroed(0x1C)
    if len(text) < 16:
        emu.write(string + 4, text + b"\0")
        capacity = 15
    else:
        characters = readers.zeroed(len(text) + 1)
        emu.write(characters, text)
        emu.w32(string + 4, characters)
        capacity = len(text)
    emu.w32(string + 0x14, len(text))
    emu.w32(string + 0x18, capacity)
    return string


def curve_row(readers: GameReaders, text: bytes) -> list[object]:
    emu = readers.emu
    curve = readers.zeroed(CURVE_OBJECT_SIZE)
    try:
        emu.call(MAKE_CURVE, _std_string(readers, text), ecx=curve)
    except StoppedAtError as error:
        return [hashlib.sha256(text).hexdigest()[:16], f"error: {error.name}", "", "", "", "", "", "", ""]
    begin, end = emu.r32(curve + CURVE_TABLE + 4), emu.r32(curve + CURVE_TABLE + 8)
    table = emu.read(begin, end - begin)
    pairs = b"".join(table[i : i + 8] for i in range(0, len(table), 0x18))
    emu.call(SEED_RANDOM, CURVE_EVALUATION_SEED)
    values = []
    for x in CURVE_EVALUATION_POINTS:
        emu.call(EVALUATE_CURVE, x, ecx=curve)
        values.append(struct.pack(">f", emu.st0()).hex())
    spreads = []
    for x in CURVE_EVALUATION_POINTS:
        emu.call(SPREAD_CURVE, x, ecx=curve)
        spreads.append(struct.pack(">f", emu.st0()).hex())
    head = struct.unpack("<3f", emu.read(curve, 12))
    return [
        hashlib.sha256(text).hexdigest()[:16],
        (end - begin) // 0x18,
        *(struct.pack(">f", value).hex() for value in head),
        _digest(pairs),
        ",".join(struct.pack(">f", v).hex() for v in struct.unpack(f"<{len(pairs) // 4}f", pairs)[1::2][::50]),
        ",".join(values),
        ",".join(spreads),
    ]


def synthetic_curves() -> list[bytes]:
    """Curves of our own making, so the oracle can carry their text: edge cases first."""
    texts = [
        "BezierSpline 0 1 0 { 2 0 0 1 1 0.3 1 1 1 1 0.3 }",
        "BezierSpline 0 1 0 { 2 0 0.5 1 0 0.2 1 0.5 1 0 0.2 }",
        "BezierSpline -3 7 0.25 { 3 0 1 1 0 0.1 0.4 0.2 1 -1 0.3 1 0.9 1 0 0.1 }",
        "BezierSpline 10 20 2 { 4 0 0 0 1 0.25 0.3 1 1 0 0.1 0.6 0.2 1 0 0.1 1 1 0 1 0.25 }",
        "BezierSpline 0 1 0 { 1 0.5 0.5 1 0 0.1 }",
        "BezierSpline 0 1 0 { 0 }",
        "BezierSpline 0 1 0",
        "NotASpline 0 1 0 { 2 0 0 1 1 0.3 1 1 1 1 0.3 }",
        "BezierSpline\t0.5\n2.5 0 {\r\n2 0 0 1 0 0 1 1 1 0 0 }",
        "BezierSpline 0 1 0 { 2 0 0 0 0 0.3 1 1 0 0 0.3 }",
        "BezierSpline 0 1 0 { 3 0 0 1 0 0.2 0.5 1 1 0 0.2 1 0 1 0 0.2 } trailing",
        "BezierSpline 0 1 0 { 2.9 0 0 1 1 0.3 1 1 1 1 0.3 }",
        "BezierSpline 0 1 0 { 2 0 0 1 1 2.0 1 1 1 1 2.0 }",
    ]
    return [text.encode() for text in texts]


def curves(readers: GameReaders, _name: str, _data: bytes) -> list[list[object]]:
    """Our own curves, text included, through the game's curve code."""
    return [[text.decode().encode("unicode_escape").decode(), *curve_row(readers, text)] for text in synthetic_curves()]


_seen_curve_texts: set[bytes] = set()


def file_curves(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Each distinct curve in the game files, where it first appears: the text itself stays in the file."""
    rows = []
    offset = data.find(b"BezierSpline")
    while offset >= 4:
        length = struct.unpack_from("<i", data, offset - 4)[0]
        text = data[offset : offset + length]
        if text not in _seen_curve_texts:
            _seen_curve_texts.add(text)
            rows.append([name, offset - 4, *curve_row(readers, text)])
        offset = data.find(b"BezierSpline", offset + length)
    return rows


UNIFORM_RANDOM = 0x0078EA00  # (float low, float high)
CURVE_CODE = (0x00784210, 0x00784490)  # the two curve readers: draws made inside them are part of a reading
LEVELS = 0x00B429E0  # growth's list of level objects: begin, end
LEVEL_CURVES = {0x50 + 4 * index: 6000 + index for index in range(8)} | {0x70: 6017}
TRACED_FILES = ("obl/shrubms14boxwood.spt", "fo3/pine01.spt")
TRACE_LIMIT = 3000  # the start of the sequence: enough to follow the order, small enough for git


def growth_trace(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Every curve reading during growth, in order, for a few small trees."""
    if name not in TRACED_FILES:
        return []
    emu = readers.emu
    events: list[tuple[str, int, float, float | str]] = []

    def as_float(word: int) -> float:
        return struct.unpack("<f", struct.pack("<I", word))[0]

    def on_curve(kind: str) -> Callable[..., None]:
        def hook(_uc: object, _address: int, _size: int, _data: object) -> None:
            events.append((kind, emu.uc.reg_read(UC_X86_REG_ECX), as_float(emu.stack_arg(0)), ""))

        return hook

    def on_uniform(_uc: object, _address: int, _size: int, _data: object) -> None:
        caller = emu.r32(emu.uc.reg_read(UC_X86_REG_ESP))
        if not CURVE_CODE[0] <= caller < CURVE_CODE[1]:
            events.append(("uniform", 0, as_float(emu.stack_arg(0)), as_float(emu.stack_arg(1))))

    emu.uc.hook_add(UC_HOOK_CODE, on_curve("reading"), begin=EVALUATE_CURVE, end=EVALUATE_CURVE)
    emu.uc.hook_add(UC_HOOK_CODE, on_curve("spread"), begin=SPREAD_CURVE, end=SPREAD_CURVE)
    emu.uc.hook_add(UC_HOOK_CODE, on_uniform, begin=UNIFORM_RANDOM, end=UNIFORM_RANDOM)
    grow(readers, data)
    begin, end = emu.r32(LEVELS), emu.r32(LEVELS + 4)
    curves = {}
    for level in range((end - begin) // 4):
        level_object = emu.r32(begin + 4 * level)
        for offset, tag in LEVEL_CURVES.items():
            curves.setdefault(emu.r32(level_object + offset), (level, tag))
    rows: list[list[object]] = []
    for index, (kind, curve, x, high) in enumerate(events[:TRACE_LIMIT]):
        level, tag = curves.get(curve, ("", "other")) if kind != "uniform" else ("", "")
        high_bits = struct.pack(">f", high).hex() if isinstance(high, float) else ""
        rows.append([name, index, kind, level, tag, struct.pack(">f", x).hex(), high_bits])
    return rows


BRANCH_GENERATOR = 0x007925B0
BRANCH_GENERATED = 0x007939D2  # ebp = the branch, its cross-sections complete
CROSS_SECTION_SIZE = 0x48


def _bits(emu: Emu, address: int, count: int) -> str:
    return ",".join(emu.read(address + 4 * i, 4)[::-1].hex() for i in range(count))


def cross_sections(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Each branch's inputs and the cross-sections the branch generator makes, for the traced trees."""
    if name not in TRACED_FILES:
        return []
    emu = readers.emu
    inputs: dict[int, list[object]] = {}
    order: list[int] = []
    outputs: dict[int, str] = {}

    def on_entry(_uc: object, _address: int, _size: int, _data: object) -> None:
        branch = emu.uc.reg_read(UC_X86_REG_ECX)
        argument = emu.stack_arg
        order.append(branch)
        inputs[branch] = [
            argument(2),  # level
            argument(0),  # seed
            _bits_of(argument(4)),  # x
            _bits_of(argument(1)),  # size
            _bits_of(argument(5)),  # position factor
            _bits_of(argument(10)),  # wind weight
            _bits_of(argument(12)),  # parent radius
            _bits(emu, argument(3), 3),  # start point
            _bits(emu, argument(6), 9),  # parent frame
            _bits(emu, argument(7), 3),  # rotation axis, in the parent frame
        ]

    def on_done(_uc: object, _address: int, _size: int, _data: object) -> None:
        branch = emu.uc.reg_read(UC_X86_REG_EBP)
        array, count = emu.r32(branch + 0x18), emu.r32(branch + 0x1C)
        outputs[branch] = ";".join(_bits(emu, array + CROSS_SECTION_SIZE * i, 18) for i in range(count))

    emu.uc.hook_add(UC_HOOK_CODE, on_entry, begin=BRANCH_GENERATOR, end=BRANCH_GENERATOR)
    emu.uc.hook_add(UC_HOOK_CODE, on_done, begin=BRANCH_GENERATED, end=BRANCH_GENERATED)
    grow(readers, data)
    return [[name, index, *inputs[branch], outputs.get(branch, "")] for index, branch in enumerate(order)]


def _bits_of(word: int) -> str:
    return f"{word:08x}"


RANDOM_SEEDS = (2, 3, 7, 1000, 12345, 999_999, 2_147_483_646)
RANDOM_COUNT = 40
RANDOM_STATE = 0x00B42C90  # the generator's x, a double, right after its 128-entry table
MODULUS = 2**31 - 1
# States whose next step gives x >= 2147483520, which rounds to 1.0: the draw index becomes 128.
EDGE_STEPS = (2_147_483_520, 2_147_483_646)


def random_numbers(readers: GameReaders, _name: str, _data: bytes) -> list[list[object]]:
    """The first numbers the tree generator's random source gives for a few seeds."""
    rows: list[list[object]] = []
    for seed in RANDOM_SEEDS:
        readers.emu.call(SEED_RANDOM, seed)
        for index in range(RANDOM_COUNT):
            readers.emu.call(NEXT_RANDOM)
            value = struct.unpack("<f", struct.pack("<f", readers.emu.st0()))[0]
            rows.append([seed, index, struct.pack(">f", value).hex(), repr(value)])
    for step_result in EDGE_STEPS:
        readers.emu.call(SEED_RANDOM, 12345)
        state = step_result * pow(16807, -1, MODULUS) % MODULUS
        readers.emu.write(RANDOM_STATE, struct.pack("<d", float(state)))
        for index in range(8):
            readers.emu.call(NEXT_RANDOM)
            value = struct.unpack("<f", struct.pack("<f", readers.emu.st0()))[0]
            rows.append([f"12345, then x={state}", index, struct.pack(">f", value).hex(), repr(value)])
    return rows


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16]


def grow(readers: GameReaders, data: bytes, seed: int = 1, *, branch_wind: bool = False) -> int:
    """Load and grow the tree, by default with the file's own seed, as the game does; return the tree object."""
    emu = readers.emu
    # As in a game that has grown a tree before: LOD draws continue from growth instead of the clock.
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    if branch_wind:
        mesh = emu.r32(tree + BRANCH_MESH)
        settings = emu.r32(mesh + BRANCH_WIND_SETTINGS)
        emu.write(mesh + BRANCH_WIND_ON, b"\x01")
        emu.write(settings + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
        emu.write(settings + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
    if not emu.call(COMPUTE, 0, seed & 0xFFFFFFFF, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    return tree


def _vectors(emu: Emu, address: int, count: int) -> bytes:
    return emu.read(address, 12 * count) if address and count else b""


def branches(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The highest-detail branch geometry: sizes, bounds, and a digest of each array's exact bytes."""
    emu = readers.emu
    tree = grow(readers, data)
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = struct.unpack("<H", emu.read(out + 0x10, 2))[0]
    strips = struct.unpack("<H", emu.read(out + 4, 2))[0]
    lengths = struct.unpack(f"<{strips}H", emu.read(words[2], 2 * strips)) if strips else ()
    indices = b"".join(emu.read(emu.r32(words[3] + 4 * i), 2 * length) for i, length in enumerate(lengths))
    positions = _vectors(emu, words[9], vertices)
    coordinates = struct.unpack(f"<{3 * vertices}f", positions)
    bounds = [min(coordinates[axis::3], default=0.0) for axis in range(3)]
    bounds += [max(coordinates[axis::3], default=0.0) for axis in range(3)]
    return [
        [
            name,
            vertices,
            strips,
            len(indices) // 2,
            *(f"{value:.6g}" for value in bounds),
            _digest(indices),
            _digest(positions),
            _digest(_vectors(emu, words[6], vertices)),
            _digest(_vectors(emu, words[7], vertices)),
            _digest(_vectors(emu, words[8], vertices)),
            _digest(emu.read(words[10], 8 * vertices) if vertices else b""),
        ]
    ]


def branch_nans(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """How many of the highest-detail branch vertices have a vector that isn't a number."""
    emu = readers.emu
    tree = grow(readers, data)
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = words[4] & 0xFFFF
    vectors = [struct.iter_unpack("<3f", _vectors(emu, words[word], vertices)) for word in (6, 8, 7)]
    return [[name, vertices, *(sum(any(map(math.isnan, vector)) for vector in array) for array in vectors)]]


BRANCH_LOD_COUNT = 0x70  # field 9007, in the object the tree points to first


def branch_lods(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """For every branch LOD: how many strips and indices, and a digest of the indices."""
    emu = readers.emu
    tree = grow(readers, data)
    rows: list[list[object]] = []
    for lod in range(emu.r32(emu.r32(tree) + BRANCH_LOD_COUNT)):
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, lod, -1, -1, ecx=tree)
        words = struct.unpack("<16I", emu.read(out, 64))
        strips = struct.unpack("<H", emu.read(out + 4, 2))[0]
        lengths = struct.unpack(f"<{strips}H", emu.read(words[2], 2 * strips)) if strips else ()
        indices = b"".join(emu.read(emu.r32(words[3] + 4 * i), 2 * length) for i, length in enumerate(lengths))
        rows.append([name, lod, strips, len(indices) // 2, _digest(indices)])
    return rows


SET_TREE_SIZE = 0x0078B0E0  # thiscall (float size, float variance): what growth draws the size from
GET_TREE_SIZE = 0x00787060  # thiscall (float *size, float *variance)
TREE_SIZE_CONVERSION = 10.0  # the game setting fTreeSizeConversion: the games' setup multiplies 2006 and 2007 by it


def in_play(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Growth with the size the games' setup gives a placed tree: 2006 and 2007 times fTreeSizeConversion."""
    emu = readers.emu
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    sizes = readers.zeroed(8)
    emu.call(GET_TREE_SIZE, sizes, sizes + 4, ecx=tree)
    size, variance = (rounded(TREE_SIZE_CONVERSION * value) for value in struct.unpack("<2f", emu.read(sizes, 8)))
    emu.call(SET_TREE_SIZE, size, variance, ecx=tree)
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = words[4] & 0xFFFF
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
    count = table[3] if table[0] & 0xFF else 0
    positions, centres = _vectors(emu, words[9], vertices), _vectors(emu, table[6], count)
    return [[name, float_bits(size), float_bits(variance), vertices, count, _digest(positions), _digest(centres)]]


# A seed no shipped file uses; one whose children's seeds pass 2^31 - 1 and wrap; the one the step keeps.
SEED_CASES = (7, 2_147_483_600, 2_147_483_647)


def seeds(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Growth with seeds other than the file's own: branch positions and leaf centres."""
    emu = readers.emu
    rows: list[list[object]] = []
    for seed in SEED_CASES:
        tree = grow(readers, data, seed)
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
        words = struct.unpack("<16I", emu.read(out, 64))
        vertices = words[4] & 0xFFFF
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        count = table[3] if table[0] & 0xFF else 0
        positions, centres = _vectors(emu, words[9], vertices), _vectors(emu, table[6], count)
        rows.append([name, seed, vertices, count, _digest(positions), _digest(centres)])
    return rows


# Branch and leaf dimming as the games take them from the tree record (or INI overrides) before growth.
RECORD_DIMMING_CASES = ((0.5, 0.3), (0.15, 0.85))
BRANCH_DIMMING, LEAF_DIMMING = 0x8C, 0x88  # in the object the tree points to first; 0x88 is field 3010


def record_dimming(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Branch colours and LOD-0 leaf colours with the record's branch and leaf dimming written before growth."""
    rows: list[list[object]] = []
    for branch_dimming, leaf_dimming in RECORD_DIMMING_CASES:
        readers = GameReaders(readers.exe)
        emu = readers.emu
        emu.write(SEEDED_FROM_CLOCK, b"\x01")
        tree = readers.zeroed(TREE_OBJECT_SIZE)
        emu.call(TREE_CONSTRUCTOR, ecx=tree)
        buffer = emu.alloc(len(data))
        emu.write(buffer, data)
        if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
            raise ValueError("the game's reader refused the file")
        inner = emu.r32(tree)
        emu.write(inner + BRANCH_DIMMING, struct.pack("<f", branch_dimming))
        emu.write(inner + LEAF_DIMMING, struct.pack("<f", leaf_dimming))
        if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
            raise ValueError("the game's growth failed")
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
        words = struct.unpack("<16I", emu.read(out, 64))
        vertices = words[4] & 0xFFFF
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        count = table[3] if table[0] & 0xFF else 0
        rows.append(
            [
                name,
                branch_dimming,
                leaf_dimming,
                vertices,
                count,
                _digest(emu.read(words[5], 4 * vertices) if vertices else b""),
                _digest(emu.read(table[9], 4 * count) if count else b""),
            ]
        )
    return rows


# The rest of the games' setup before growth (spt-growth.md, What the games set before growth), all thiscall.
SET_NUM_WIND_MATRICES = 0x0078BD80  # static (int); the games set 4 once at start
SET_LEAF_GROUPS = 0x0078B700  # (int)
SET_LOCAL_MATRICES = 0x0078BE70  # (int first, int count)
SET_LIGHTING_METHODS = (0x0078B320, 0x0078B440, 0x0078B560)  # branch, leaf, frond (int)
SET_WIND_METHODS = (0x0078B950, 0x0078B820, 0x0078BAA0)  # branch, leaf, frond (int)
SET_BRANCH_DIMMING, SET_LEAF_DIMMING = 0x007870E0, 0x00787100  # (float)
IN_PLAY_DIMMING = (0.5, 0.7)  # branch and leaf dimming of most Oblivion tree records


def in_play_arrays(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The whole setup the games make before growth, then branch colours and LOD-0 leaf arrays."""
    emu = readers.emu
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    emu.call(SET_NUM_WIND_MATRICES, 4)
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    maps = len(read_spt(data).leaf_maps)
    emu.call(SET_LEAF_GROUPS, 2 if maps <= 3 else 1, ecx=tree)
    sizes = readers.zeroed(8)
    emu.call(GET_TREE_SIZE, sizes, sizes + 4, ecx=tree)
    size, variance = (rounded(TREE_SIZE_CONVERSION * value) for value in struct.unpack("<2f", emu.read(sizes, 8)))
    emu.call(SET_TREE_SIZE, size, variance, ecx=tree)
    emu.call(SET_LOCAL_MATRICES, 0, 4, ecx=tree)
    for setter in (*SET_WIND_METHODS, *SET_LIGHTING_METHODS):
        emu.call(setter, 0, ecx=tree)
    branch_dimming, leaf_dimming = IN_PLAY_DIMMING
    emu.call(SET_BRANCH_DIMMING, branch_dimming, ecx=tree)
    emu.call(SET_LEAF_DIMMING, leaf_dimming, ecx=tree)
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = words[4] & 0xFFFF
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
    count = table[3] if table[0] & 0xFF else 0
    return [
        [
            name,
            vertices,
            count,
            _digest(_vectors(emu, words[9], vertices)),
            _digest(emu.read(words[5], 4 * vertices) if vertices else b""),
            _digest(_vectors(emu, table[6], count)),
            _digest(emu.read(table[5], count) if count else b""),
            _digest(emu.read(table[9], 4 * count) if count else b""),
            _digest(_vectors(emu, table[10], count)),
        ]
    ]


def leaves(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The highest-detail leaves: how many, where their centres are, and digests of the tables."""
    emu = readers.emu
    tree = grow(readers, data)
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, 0, ecx=tree)
    table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
    count = table[3] if table[0] & 0xFF else 0
    centres = _vectors(emu, table[6], count)
    coordinates = struct.unpack(f"<{3 * count}f", centres)
    bounds = [min(coordinates[axis::3], default=0.0) for axis in range(3)]
    bounds += [max(coordinates[axis::3], default=0.0) for axis in range(3)]
    return [[name, count, *(f"{value:.6g}" for value in bounds), _digest(centres)]]


LEAF_LOD_COUNT = 0xC0  # field 9011, in the object the tree points to first
CARD_CORNERS = 16  # floats behind each leaf's corner pointer: 4 corners of (x, y, z, w)
CARD_TEXCOORDS = 8  # floats behind each leaf's texture pointer: 4 corners of (u, v)


def _behind(emu: Emu, pointers: int, count: int, floats: int) -> bytes:
    return b"".join(emu.read(emu.r32(pointers + 4 * i), 4 * floats) for i in range(count)) if count else b""


def leaf_lods(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """For every leaf LOD: the leaves' count and a digest of each per-leaf array the games hand out."""
    emu = readers.emu
    tree = grow(readers, data)
    rows: list[list[object]] = []
    for lod in range(emu.r32(emu.r32(tree) + LEAF_LOD_COUNT) & 0xFFFF):
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        count = table[3] if table[0] & 0xFF else 0
        rows.append(
            [
                name,
                lod,
                count,
                _bits_of(table[1]),
                _digest(emu.read(table[4], count) if count else b""),
                _digest(emu.read(table[5], count) if count else b""),
                _digest(_vectors(emu, table[6], count)),
                _digest(_behind(emu, table[7], count, CARD_TEXCOORDS)),
                _digest(_behind(emu, table[8], count, CARD_CORNERS)),
                _digest(emu.read(table[9], 4 * count) if count else b""),
                _digest(_vectors(emu, table[10], count)),
                _digest(_vectors(emu, table[11], count)),
                _digest(_vectors(emu, table[12], count)),
            ]
        )
    return rows


LEAF_MESH = 8  # the tree's leaf geometry object
LEAF_WIND_ON = 1  # byte in the leaf geometry object: build the wind arrays
LEAF_WIND_SETTINGS = 4  # pointer in the leaf geometry object to the wind settings
WIND_MATRIX_START, WIND_MATRIX_COUNT = 0x28, 0x2C  # bytes in the wind settings
CHOSEN_MATRIX_START, CHOSEN_MATRIX_COUNT = 2, 5  # engine settings, picked for the oracle


def leaf_wind(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """With the leaf wind arrays switched on: each leaf LOD's wind weights and wind matrix indices."""
    emu = readers.emu
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    mesh = emu.r32(tree + LEAF_MESH)
    settings = emu.r32(mesh + LEAF_WIND_SETTINGS)
    emu.write(mesh + LEAF_WIND_ON, b"\x01")
    emu.write(settings + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
    emu.write(settings + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    rows: list[list[object]] = []
    for lod in range(emu.r32(emu.r32(tree) + LEAF_LOD_COUNT) & 0xFFFF):
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        count = table[3] if table[0] & 0xFF else 0
        weights = emu.read(table[13], 4 * count) if count else b""
        matrices = emu.read(table[14], count) if count else b""
        rows.append([name, lod, count, _digest(weights), _digest(matrices)])
    return rows


LIGHTS = 0x00B2B7D0  # the engine's 8 lights, 16 floats each
LIGHT_ON = 0x00B42A18  # a byte per light
# Picked for the oracle: a directional light and a positional one with attenuation.
# Position or direction, diffuse, specular, (unused), positional flag, attenuation.
CHOSEN_LIGHTS = {
    0: (0.3, 0.5, 0.8, 0.9, 0.8, 0.7, 0.2, 0.3, 0.4, 1.0, 1.0, 1.0, 0.0, 1.0, 0.0, 0.0),
    3: (10.0, -5.0, 20.0, 0.5, 0.6, 0.7, 0.1, 0.1, 0.1, 1.0, 1.0, 1.0, 1.0, 1.0, 0.01, 0.001),
}


def leaf_lighting(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """With two lights on: each leaf LOD's colours, which static leaf lighting (8004 not 0) changes."""
    emu = readers.emu
    for index, values in CHOSEN_LIGHTS.items():
        emu.write(LIGHT_ON + index, b"\x01")
        emu.write(LIGHTS + 0x40 * index, struct.pack("<16f", *values))
    tree = grow(readers, data)
    rows: list[list[object]] = []
    for lod in range(emu.r32(emu.r32(tree) + LEAF_LOD_COUNT) & 0xFFFF):
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        count = table[3] if table[0] & 0xFF else 0
        rows.append([name, lod, count, _digest(emu.read(table[9], 4 * count) if count else b"")])
    return rows


FROND_ENGINE = 0x5C  # in the tree object
FROND_LODS = 0x1C  # begin and end of the frond engine's list of LODs, 16 bytes each
# The tree's wind settings (tree +0x10): the 1011 values as Compute applies them, then the API's
# SetWindStrength(strength, previous strength, previous phase), -1 meaning the settings' own value.
APPLY_GENERAL_WIND = 0x00793C00  # thiscall on the settings (the 1011 values: inner tree +0xf4)
SET_WIND_STRENGTH = 0x0078BBF0  # thiscall on the tree
WIND_TIME = 0x00B42A0C
INNER_GENERAL_WIND = 0xF4
WIND_STRENGTH_CALLS = (
    # time, strength, previous strength, previous phase
    (0.0, 0.0, -1.0, -1.0),
    (1.5, 0.3, -1.0, -1.0),
    (2.75, 1.0, -1.0, -1.0),
    (1000.25, 2.5, -1.0, -1.0),
    (33.3, 0.7, 0.2, -1.0),
    (33.3, 0.7, -1.0, 3.0),
    (123456.79, 0.05, 1.25, -2.5),
)


def _wind_settings(emu: Emu, settings: int) -> list[str]:
    """Phase, strength, 5004 x and y, and the two rates, as float bits."""
    return [emu.read(settings + offset, 4)[::-1].hex() for offset in (0, 4, 0x18, 0x1C, 0x20, 0x24)]


def wind_strength(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The wind settings after the 1011 values are applied, and after each SetWindStrength call."""
    emu = readers.emu
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    settings = emu.r32(tree + 0x10)
    emu.call(APPLY_GENERAL_WIND, emu.r32(tree) + INNER_GENERAL_WIND, ecx=settings)
    rows: list[list[object]] = [[name, "", "", "", "", "", *_wind_settings(emu, settings)]]
    for index, (time, strength, previous_strength, previous_phase) in enumerate(WIND_STRENGTH_CALLS):
        emu.write(WIND_TIME, struct.pack("<f", time))
        emu.call(SET_WIND_STRENGTH, strength, previous_strength, previous_phase, ecx=tree)
        rows.append([name, index, time, strength, previous_strength, previous_phase, *_wind_settings(emu, settings)])
    return rows


# A tree file without one of these blocks: what the game's tree uses instead.
MISSING_BLOCK_FILES = ("obl/treeblacklocust.spt",)
CRT_SRAND = 0x009859D0
WIND_LEVEL = 0x00B2B708
FLAG_22000 = 0x00B429C8
TREE_FADE_OFFSET = 0x28


def without_block(data: bytes, tag: int) -> bytes:
    """The file with its first block of this tag cut out."""
    _, start, end = next(block for block in read_spt(data).blocks if block[0] == tag)
    return data[:start] + data[end:]


def with_flag_22000(data: bytes, value: int) -> bytes:
    _, start, _ = next(block for block in read_spt(data).blocks if block[0] == 22000)
    return data[: start + 4] + bytes([value]) + data[start + 5 :]


def missing_blocks(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Flare seed, wind level, fade offset and flag 22000 when growing the file without 16013, 11000,
    16014 or 22000,
    in a fresh process and after growing the same file with 22000 set."""
    if name not in MISSING_BLOCK_FILES:
        return []
    rows: list[list[object]] = []
    for removed in (16013, 11000, 16014, 22000):
        for previous_flag in ("", 1):
            readers = GameReaders(readers.exe)
            emu = readers.emu
            if previous_flag:
                grow(readers, with_flag_22000(data, previous_flag))
            seeds: list[int] = []
            emu.uc.hook_add(
                UC_HOOK_CODE,
                lambda *_, seeds=seeds, emu=emu: seeds.append(emu.stack_arg(0)),
                begin=CRT_SRAND,
                end=CRT_SRAND,
            )
            tree = grow(readers, without_block(data, removed))
            fade_offset = struct.unpack("<f", emu.read(tree + TREE_FADE_OFFSET, 4))[0]
            rows.append(
                [name, removed, previous_flag, seeds[0], emu.r32(WIND_LEVEL), fade_offset, emu.read(FLAG_22000, 1)[0]]
            )
    return rows


# No shipped tree grows fronds (only one sets 13007, at its leaf level), so the frond oracle grows
# shipped trees with frond fields changed: (file, {tag: value}).
FROND_VARIANTS = (
    ("fo3/euonymusbush01.spt", {13007: 1}),
    ("fo3/euonymusbush01.spt", {13007: 1, 13003: 0}),
    ("fo3/euonymusbush01.spt", {13007: 1, 13003: 0, 13004: 3}),
    ("fo3/euonymusbush01.spt", {13007: 1, 13006: 4}),
    ("fo3/euonymusbush01.spt", {13007: 1, 13002: 1}),
    ("obl/shrubms14boxwood.spt", {13007: 1, 13002: 1}),
    ("obl/shrubms14boxwood.spt", {13007: 1, 13002: 1, 13003: 0, 13004: 2}),
    ("obl/treeenglishoakforest01fa.spt", {13007: 1}),
    ("obl/treeenglishoakforest01fa.spt", {13007: 1, 13003: 0}),
    ("obl/treeenglishoakforest01fa.spt", {13007: 1, 13012: 0.5, 13013: 0.3, 13009: 3, 13011: 0.2}),
)
GUIDE_SIZE, GUIDE_LENGTH = 0x30, 0x10  # a guide: points, then length, size, texture, offset, weight


def patch_fronds(data: bytes, values: dict[int, float]) -> bytes:
    """The file with some of its 13000 fields' values replaced, sizes unchanged."""
    start = next(block[1] for block in read_spt(data).blocks if block[0] == 13000)
    out = bytearray(data)
    stream = Stream(data)
    stream.position = start + 4
    tag = stream.int()
    while tag != 13001:
        if tag == 13008:
            for _ in range(stream.int()):
                stream.take(4)
                stream.fields(14001, range(14002, 14007))
        else:
            kind = FIELD_TYPES[tag]
            position = stream.position
            stream.value(kind)
            if tag in values:
                struct.pack_into({"int": "<i", "byte": "<B", "float": "<f"}[kind], out, position, values[tag])
        tag = stream.int()
    return bytes(out)


def fronds(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Frond geometry of every frond LOD, and the branch geometry left, for the frond variants of this file."""
    rows: list[list[object]] = []
    for file, values in FROND_VARIANTS:
        if file != name:
            continue
        readers = GameReaders(readers.exe)
        emu = readers.emu
        tree = grow(readers, patch_fronds(data, values))
        variant = ",".join(f"{tag}={value}" for tag, value in values.items())
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
        branch_vertices = struct.unpack("<H", emu.read(out + 0x10, 2))[0]
        branch_positions = _digest(_vectors(emu, emu.r32(out + 0x24), branch_vertices))
        engine = emu.r32(tree + FROND_ENGINE)
        for lod in range((emu.r32(engine + FROND_LODS + 4) - emu.r32(engine + FROND_LODS)) // 16):
            out = readers.zeroed(GEOMETRY_OUT_SIZE)
            emu.call(GET_GEOMETRY, out, GEOMETRY_FRONDS, -1, lod, -1, ecx=tree)
            words = struct.unpack("<16I", emu.read(out + 0x3C, 64))
            strips = words[1] & 0xFFFF
            vertices = words[4] & 0xFFFF
            lengths = struct.unpack(f"<{strips}H", emu.read(words[2], 2 * strips)) if strips else ()
            indices = b"".join(emu.read(emu.r32(words[3] + 4 * i), 2 * n) for i, n in enumerate(lengths))
            guides = emu.r32(engine + FROND_LODS) + 16 * lod
            first, last = emu.r32(guides + 4), emu.r32(guides + 8)
            guide_values = b"".join(emu.read(g + GUIDE_LENGTH, 20) for g in range(first, last, GUIDE_SIZE))
            rows.append(
                [
                    name,
                    variant,
                    lod,
                    (last - first) // GUIDE_SIZE,
                    _digest(guide_values),
                    branch_vertices,
                    branch_positions,
                    vertices,
                    strips,
                    len(indices) // 2,
                    _digest(indices),
                    _digest(emu.read(words[9], 12 * vertices) if vertices and words[9] else b""),
                    _digest(emu.read(words[6], 12 * vertices) if vertices and words[6] else b""),
                    _digest(emu.read(words[7], 12 * vertices) if vertices and words[7] else b""),
                    _digest(emu.read(words[8], 12 * vertices) if vertices and words[8] else b""),
                    _digest(emu.read(words[10], 8 * vertices) if vertices and words[10] else b""),
                    _digest(emu.read(words[5], 4 * vertices) if vertices and words[5] else b""),
                    _digest(emu.read(words[11], 4 * vertices) if vertices and words[11] else b""),
                ]
            )
    return rows


TREE_BOUNDS = 0x40  # pointer in the tree object: min x, y, z, max x, y, z, then a radius


def bounds(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The tree's bounding box and radius after growth, as float bits."""
    emu = readers.emu
    tree = grow(readers, data)
    values = struct.unpack("<7I", emu.read(emu.r32(tree + TREE_BOUNDS), 28))
    return [[name, *(_bits_of(value) for value in values)]]


def self_shadow(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Branch self-shadow texture coordinates, for the trees whose 18000 block gives axes."""
    tree_data = read_spt(data)
    start = next((block[1] for block in tree_data.blocks if block[0] == 18000), None)
    if start is None:
        return []
    stream = Stream(data)
    stream.position = start + 4
    if stream.fields(18001, range(18002, 18006)).get(18002, (0.0, 0.0, 0.0)) == (0.0, 0.0, 0.0):
        return []
    emu = readers.emu
    tree = grow(readers, data)
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    vertices = struct.unpack("<H", emu.read(out + 0x10, 2))[0]
    coordinates = emu.read(emu.r32(out + 0x2C), 8 * vertices)
    return [[name, vertices, _digest(coordinates)]]


BRANCH_MESH = 4  # the tree's branch geometry object
BRANCH_WIND_ON = 8  # byte in it: build the wind arrays
BRANCH_WIND_SETTINGS = 4  # pointer in it to the wind settings, shared with the leaves


def branch_wind(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """With branch wind arrays switched on: each vertex's wind weight and wind matrix index."""
    emu = readers.emu
    tree = grow(readers, data, branch_wind=True)
    out = readers.zeroed(GEOMETRY_OUT_SIZE)
    emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES, 0, -1, -1, ecx=tree)
    words = struct.unpack("<16I", emu.read(out, 64))
    vertices = struct.unpack("<H", emu.read(out + 0x10, 2))[0]
    weights = emu.read(words[12], 4 * vertices) if vertices else b""
    matrices = emu.read(words[13], vertices) if vertices else b""
    return [[name, vertices, _digest(weights), _digest(matrices)]]


WIND_MATRICES = 0x00B42A14  # pointer to the engine's wind matrices, 4 x 4 floats each
WIND_METHOD = 0x10  # in the wind settings: 1 moves leaves on the CPU
# Picked for the oracle: matrix i turns a little about z, scales a little and moves by i.
CHOSEN_WIND_MATRICES = [
    (0.99, 0.05 * i, 0.0, 0.0, -0.05 * i, 0.99, 0.0, 0.0, 0.0, 0.0, 1.01, 0.0, 0.1 * i, -0.2, 0.3 * i, 1.0)
    for i in range(CHOSEN_MATRIX_START + CHOSEN_MATRIX_COUNT)
]


def leaf_cpu_wind(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """Leaf centres of each leaf LOD with the engine's wind matrices applied on the CPU."""
    emu = readers.emu
    emu.write(SEEDED_FROM_CLOCK, b"\x01")
    matrices = emu.alloc(64 * len(CHOSEN_WIND_MATRICES))
    for i, matrix in enumerate(CHOSEN_WIND_MATRICES):
        emu.write(matrices + 64 * i, struct.pack("<16f", *matrix))
    emu.w32(WIND_MATRICES, matrices)
    tree = readers.zeroed(TREE_OBJECT_SIZE)
    emu.call(TREE_CONSTRUCTOR, ecx=tree)
    buffer = emu.alloc(len(data))
    emu.write(buffer, data)
    if not emu.call(LOAD_TREE, buffer, len(data), ecx=tree) & 0xFF:
        raise ValueError("the game's reader refused the file")
    mesh = emu.r32(tree + LEAF_MESH)
    settings = emu.r32(mesh + LEAF_WIND_SETTINGS)
    emu.write(mesh + LEAF_WIND_ON, b"\x01")
    emu.w32(settings + WIND_METHOD, 1)
    emu.write(settings + WIND_MATRIX_START, bytes([CHOSEN_MATRIX_START]))
    emu.write(settings + WIND_MATRIX_COUNT, bytes([CHOSEN_MATRIX_COUNT]))
    if not emu.call(COMPUTE, 0, 1, 1, ecx=tree, instruction_limit=4_000_000_000) & 0xFF:
        raise ValueError("the game's growth failed")
    rows: list[list[object]] = []
    for lod in range(emu.r32(emu.r32(tree) + LEAF_LOD_COUNT) & 0xFFFF):
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_LEAVES, -1, -1, lod, ecx=tree)
        table = struct.unpack("<17I", emu.read(out + 0x78, 0x44))
        count = table[3] if table[0] & 0xFF else 0
        rows.append([name, lod, count, _digest(_vectors(emu, table[6], count))])
    return rows


LOD_LEVEL = 0x14  # in the object the tree points to first: 1 near, 0 far
GEOMETRY_BILLBOARD, BILLBOARD, BILLBOARD_SIZE = 8, 0xF0, 16  # in GetGeometry's request and output
LEAF_CHOICE_FILES = (
    "fo3/euonymusbush01.spt",
    "fo3/pine01.spt",
    "fo3/wastelandshrub01.spt",
    "fo3/whiteoak01.spt",
    "obl/shrubdeadbush.spt",
    "obl/shrubgenericbuckthornfa.spt",
    "obl/shrubvinemaplesnow.spt",
    "obl/treecpsnowgum.spt",
    "obl/treeeasthemlock.spt",
    "obl/treeenglishoakforest01fa.spt",
    "obl/treeenglishoakforest01su.spt",
    "obl/treems14canvasfreesu.spt",
    "obl/treems14willowoakyoungsu.spt",
    "obl/treewhitepineyoungfa.spt",
    "si/dtree01leaves.spt",
    "si/dtree10leaves.spt",
    "si/maniatree01.spt",
)  # one per combination of 9002, 9003, 9004 and 9011 among the shipped trees
LEAF_CHOICE_LEVELS = 64


BILLBOARD_IS_A_LOD = 0x00B4297C  # byte: the engine draws a billboard as the last LOD


def lod_choice(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The branch, frond and leaf LODs and alphas the games pick at LOD levels from 0 to 1, for a few trees,
    without and with the billboard counted as a LOD."""
    if name not in LEAF_CHOICE_FILES:
        return []
    rows: list[list[object]] = []
    for billboard in (0, 1):
        readers = GameReaders(readers.exe)
        emu = readers.emu
        tree = grow(readers, data)
        emu.write(BILLBOARD_IS_A_LOD, bytes([billboard]))
        for step in range(LEAF_CHOICE_LEVELS + 1):
            level = struct.unpack("<f", struct.pack("<f", step / LEAF_CHOICE_LEVELS))[0]
            emu.write(emu.r32(tree) + LOD_LEVEL, struct.pack("<f", level))
            out = readers.zeroed(GEOMETRY_OUT_SIZE)
            emu.call(GET_GEOMETRY, out, GEOMETRY_BRANCHES | GEOMETRY_FRONDS | GEOMETRY_LEAVES, -1, -1, -1, ecx=tree)
            branch_lod, branch_alpha = struct.unpack("<iI", emu.read(out, 4) + emu.read(out + 0x38, 4))
            frond_lod, frond_alpha = struct.unpack("<iI", emu.read(out + 0x3C, 4) + emu.read(out + 0x74, 4))
            first = struct.unpack("<B3xII", emu.read(out + 0x78, 12))
            second = struct.unpack("<B3xII", emu.read(out + 0xB4, 12))
            row: list[object] = [name, billboard, _bits_of(struct.unpack("<I", struct.pack("<f", level))[0])]
            row += [branch_lod, _bits_of(branch_alpha), frond_lod, _bits_of(frond_alpha)]
            for valid, alpha, lod in (first, second):
                row += [lod & 0xFFFF, _bits_of(alpha)] if valid else ["", ""]
            rows.append(row)
    return rows


def billboard_choice(readers: GameReaders, name: str, data: bytes) -> list[list[object]]:
    """The alpha of the billboard as the last LOD at the same LOD levels, or nothing where it isn't drawn."""
    if name not in LEAF_CHOICE_FILES:
        return []
    readers = GameReaders(readers.exe)
    emu, tree = readers.emu, grow(readers, data)
    emu.write(BILLBOARD_IS_A_LOD, b"\x01")
    rows: list[list[object]] = []
    for step in range(LEAF_CHOICE_LEVELS + 1):
        level = struct.pack("<f", step / LEAF_CHOICE_LEVELS)
        emu.write(emu.r32(tree) + LOD_LEVEL, level)
        out = readers.zeroed(GEOMETRY_OUT_SIZE)
        emu.call(GET_GEOMETRY, out, GEOMETRY_BILLBOARD, -1, -1, -1, ecx=tree)
        rows.append([name, level[::-1].hex(), billboard_alpha(emu.read(out + BILLBOARD, BILLBOARD_SIZE))])
    return rows


def billboard_alpha(handed_out: bytes) -> str:
    drawn, alpha = struct.unpack("<B3x8x4s", handed_out)
    return alpha[::-1].hex() if drawn else ""


ORACLES: dict[str, tuple[list[str], Callable[[GameReaders, str, bytes], list[list[object]]]]] = {
    "spt-tree-properties": (
        ["file", "end_position", "far_lod", "near_lod", "seed", "size", "size_variance"],
        lambda readers, name, data: [tree_properties(readers, name, data)],
    ),
    "spt-blocks": (["file", "tag", "start", "end"], blocks),
    "spt-branch-nans": (["file", "vertices", "nan_normals", "nan_tangents", "nan_binormals"], branch_nans),
    "spt-branch-lods": (["file", "lod", "strips", "indices", "indices_sha256"], branch_lods),
    "spt-cross-sections": (
        [
            "file",
            "branch",
            "level",
            "seed",
            "x",
            "size",
            "position_factor",
            "wind_weight",
            "parent_radius",
            "start",
            "parent_frame",
            "axis",
            "sections",
        ],
        cross_sections,
    ),
    "spt-file-curves": (
        [
            "file",
            "offset",
            "text_sha256",
            "table_size",
            "min",
            "max",
            "variance",
            "table_sha256",
            "every_50th_y",
            "evaluations",
            "spreads",
        ],
        file_curves,
    ),
    "spt-growth-trace": (["file", "index", "kind", "level", "tag", "x_or_low", "high"], growth_trace),
    "spt-branches": (
        [
            "file",
            "vertices",
            "strips",
            "indices",
            "min_x",
            "min_y",
            "min_z",
            "max_x",
            "max_y",
            "max_z",
            "indices_sha256",
            "positions_sha256",
            "normals_sha256",
            "binormals_sha256",
            "tangents_sha256",
            "texcoords_sha256",
        ],
        branches,
    ),
    "spt-lod-choice": (
        [
            "file",
            "billboard",
            "lod_level",
            "branch_lod",
            "branch_alpha",
            "frond_lod",
            "frond_alpha",
            "first_leaf_lod",
            "first_leaf_alpha",
            "second_leaf_lod",
            "second_leaf_alpha",
        ],
        lod_choice,
    ),
    "spt-billboard-choice": (["file", "lod_level", "billboard_alpha"], billboard_choice),
    "spt-leaf-cpu-wind": (["file", "lod", "leaves", "centres_sha256"], leaf_cpu_wind),
    "spt-leaf-wind": (["file", "lod", "leaves", "weights_sha256", "matrices_sha256"], leaf_wind),
    "spt-wind-strength": (
        [
            "file",
            "call",
            "time",
            "strength",
            "previous_strength",
            "previous_phase",
            "phase",
            "strength_after",
            "x",
            "y",
            "rate_y",
            "rate_x",
        ],
        wind_strength,
    ),
    "spt-missing-blocks": (
        ["file", "removed_block", "previous_flag_22000", "flare_seed", "wind_level", "fade_offset", "flag_22000"],
        missing_blocks,
    ),
    "spt-fronds": (
        [
            "file",
            "variant",
            "lod",
            "guides",
            "guides_sha256",
            "branch_vertices",
            "branch_positions_sha256",
            "vertices",
            "strips",
            "indices",
            "indices_sha256",
            "positions_sha256",
            "normals_sha256",
            "binormals_sha256",
            "tangents_sha256",
            "texcoords_sha256",
            "colours_sha256",
            "extra_sha256",
        ],
        fronds,
    ),
    "spt-self-shadow": (["file", "vertices", "coordinates_sha256"], self_shadow),
    "spt-branch-wind": (["file", "vertices", "weights_sha256", "matrices_sha256"], branch_wind),
    "spt-bounds": (["file", "min_x", "min_y", "min_z", "max_x", "max_y", "max_z", "radius"], bounds),
    "spt-leaf-lighting": (["file", "lod", "leaves", "colours_sha256"], leaf_lighting),
    "spt-leaf-lods": (
        [
            "file",
            "lod",
            "leaves",
            "alpha_test",
            "entries_sha256",
            "cards_sha256",
            "centres_sha256",
            "texcoords_sha256",
            "corners_sha256",
            "colours_sha256",
            "normals_sha256",
            "binormals_sha256",
            "tangents_sha256",
        ],
        leaf_lods,
    ),
    "spt-in-play": (
        ["file", "size", "size_variance", "vertices", "leaves", "positions_sha256", "centres_sha256"],
        in_play,
    ),
    "spt-seeds": (["file", "seed", "vertices", "leaves", "positions_sha256", "centres_sha256"], seeds),
    "spt-in-play-arrays": (
        [
            "file",
            "vertices",
            "leaves",
            "positions_sha256",
            "branch_colours_sha256",
            "centres_sha256",
            "cards_sha256",
            "leaf_colours_sha256",
            "leaf_normals_sha256",
        ],
        in_play_arrays,
    ),
    "spt-record-dimming": (
        [
            "file",
            "branch_dimming",
            "leaf_dimming",
            "vertices",
            "leaves",
            "branch_colours_sha256",
            "leaf_colours_sha256",
        ],
        record_dimming,
    ),
    "spt-leaves": (
        ["file", "leaves", "min_x", "min_y", "min_z", "max_x", "max_y", "max_z", "centres_sha256"],
        leaves,
    ),
}
# Not per file: run once.
SINGLE_ORACLES = {
    "spt-random": (["seed", "index", "bits", "value"], random_numbers),
    "spt-curves": (
        [
            "text",
            "text_sha256",
            "table_size",
            "min",
            "max",
            "variance",
            "table_sha256",
            "every_50th_y",
            "evaluations",
            "spreads",
        ],
        curves,
    ),
}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("directories", nargs="+", type=Path)
    parser.add_argument(
        "--only", action="append", choices=[*SINGLE_ORACLES, *ORACLES], help="write only this oracle (repeatable)"
    )
    arguments = parser.parse_args()
    wanted = set(arguments.only or [*SINGLE_ORACLES, *ORACLES])
    exe = GameExe.locate()
    files = sorted(
        (path for directory in arguments.directories for path in directory.rglob("*") if path.suffix.lower() == ".spt"),
        key=lambda path: (path.parent.parent.name, path.name),
    )
    for oracle_name, (columns, run) in SINGLE_ORACLES.items():
        if oracle_name not in wanted:
            continue
        rows = run(GameReaders(exe), "", b"")
        written = write_cases(
            oracle_name,
            generator=f"re/libspt_re/spt_oracles.py ({oracle_name})",
            exe_sha256=exe.sha256,
            columns=columns,
            rows=rows,
        )
        print(f"{written}: {len(rows)} cases")
    for oracle_name, (columns, run) in ORACLES.items():
        if oracle_name not in wanted:
            continue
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
