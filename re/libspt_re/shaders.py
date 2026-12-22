# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Read the games' shader packages and run a shader's own bytecode on inputs we choose.

Only Direct3D 9 shader models 2 and 3, vertex shader model 1.1, and the instructions the tree shaders use. The
arithmetic is in doubles, so a result is close to a graphics card's, not
bit-exact with it.
"""

from __future__ import annotations

import math
import struct
from collections.abc import Callable, Iterator, Mapping, Sequence
from pathlib import Path

Vector = list[float]

COMMENT, END, DECLARE, DEFINE, SAMPLE = 0xFFFE, 0xFFFF, 31, 81, 66
MOVE_TO_ADDRESS = 46
REGISTER_FILES = {0: "r", 1: "v", 2: "c", 3: "t", 4: "oPos", 5: "oD", 6: "oT", 8: "oC", 10: "s"}
ADDRESS_FILE = 3  # in a vertex shader; the same number is a texture coordinate in a pixel shader
NEGATED, ABSOLUTE, NEGATED_ABSOLUTE = 1, 11, 12
SATURATED = 1
MOVE = 1
RELATIVE = 0x2000
VERTEX_SHADER, VERTEX_SHADER_1_1 = 0xFFFE, 0xFFFE0101
PARAMETER = 1 << 31  # set in an instruction's operands, not in the instruction itself
FLOATS_IN_DEFINE = 4

OPERATIONS: dict[int, Callable[..., Sequence[float]]] = {
    1: lambda a: a,
    2: lambda a, b: [x + y for x, y in zip(a, b, strict=True)],
    4: lambda a, b, c: [x * y + z for x, y, z in zip(a, b, c, strict=True)],
    5: lambda a, b: [x * y for x, y in zip(a, b, strict=True)],
    6: lambda a: [1 / a[0] if a[0] else math.inf] * 4,
    7: lambda a: [1 / math.sqrt(abs(a[0])) if a[0] else math.inf] * 4,
    8: lambda a, b: [math.fsum(a[i] * b[i] for i in range(3))] * 4,
    9: lambda a, b: [math.fsum(a[i] * b[i] for i in range(4))] * 4,
    10: lambda a, b: [min(x, y) for x, y in zip(a, b, strict=True)],
    11: lambda a, b: [max(x, y) for x, y in zip(a, b, strict=True)],
    12: lambda a, b: [float(x < y) for x, y in zip(a, b, strict=True)],
    14: lambda a: [2.0 ** a[0]] * 4,
    15: lambda a: [math.log2(abs(a[0])) if a[0] else -math.inf] * 4,
    19: lambda a: [x - math.floor(x) for x in a],
    32: lambda a, b: [abs(a[0]) ** b[0]] * 4,
    MOVE_TO_ADDRESS: lambda a: [float(round(x)) for x in a],
    88: lambda a, b, c: [y if x >= 0 else z for x, y, z in zip(a, b, c, strict=True)],
}


def read_package(path: Path) -> Iterator[tuple[str, bytes]]:
    """Name and bytecode of each shader in a shaderpackage*.sdp."""
    data = path.read_bytes()
    _version, count, _size = struct.unpack_from("<3I", data)
    position = 12
    for _ in range(count):
        name = data[position : position + 256].split(b"\0")[0].decode("ascii")
        (size,) = struct.unpack_from("<I", data, position + 256)
        position += 260
        yield name, data[position : position + size]
        position += size


def _register_name(token: int, is_vertex_shader: bool, offset: int = 0) -> str:
    file = (token >> 28 & 7) | (token >> 8 & 0x18)
    if file == ADDRESS_FILE and is_vertex_shader:
        return "a0"
    return f"{REGISTER_FILES[file]}{(token & 0x7FF) + offset}"


def _sources(tokens: Sequence[int], registers: Mapping[str, Vector], version: int) -> Iterator[Vector]:
    is_vertex_shader = version >> 16 == VERTEX_SHADER
    remaining = iter(tokens)
    for token in remaining:
        offset = 0
        if token & RELATIVE:
            offset = int(registers["a0"][0 if version == VERTEX_SHADER_1_1 else next(remaining) >> 16 & 3])
        value = registers.get(_register_name(token, is_vertex_shader, offset), [0.0] * 4)
        swizzled = [value[token >> 16 + 2 * lane & 3] for lane in range(4)]
        modifier = token >> 24 & 0xF
        if modifier in (ABSOLUTE, NEGATED_ABSOLUTE):
            swizzled = [abs(x) for x in swizzled]
        elif modifier > NEGATED:
            raise ValueError(f"source modifier {modifier}")
        yield [-x for x in swizzled] if modifier in (NEGATED, NEGATED_ABSOLUTE) else swizzled


def _instruction_end(tokens: Sequence[int], position: int) -> int:
    if tokens[0] != VERTEX_SHADER_1_1:
        return position + 1 + (tokens[position] >> 24 & 0xF)
    if tokens[position] & 0xFFFF == DEFINE:
        return position + 2 + FLOATS_IN_DEFINE
    end = position + 1
    while tokens[end] & PARAMETER:
        end += 1
    return end


def run_shader(
    bytecode: bytes,
    constants: Mapping[int, Sequence[float]],
    inputs: Mapping[str, Sequence[float]],
    texel: Sequence[float] = (0.0, 0.0, 0.0, 0.0),
) -> dict[str, Vector]:
    """Run a shader and return its registers; every texture read gives `texel`."""
    tokens = struct.unpack(f"<{len(bytecode) // 4}I", bytecode)
    if tokens[0] >> 8 & 0xFF != 2 and tokens[0] != VERTEX_SHADER_1_1:
        raise ValueError(f"shader version 0x{tokens[0]:08x} is neither model 2 nor vs_1_1")
    return _execute(bytecode, tokens, constants, inputs, texel)


def run_model_3_shader(
    bytecode: bytes,
    constants: Mapping[int, Sequence[float]],
    inputs: Mapping[str, Sequence[float]],
    texel: Sequence[float] = (0.0, 0.0, 0.0, 0.0),
) -> dict[str, Vector]:
    """Like run_shader; a vertex shader's outputs are named oT0 and up, whatever they mean."""
    tokens = struct.unpack(f"<{len(bytecode) // 4}I", bytecode)
    if tokens[0] >> 8 & 0xFF != 3:
        raise ValueError(f"shader version 0x{tokens[0]:08x} is not model 3")
    return _execute(bytecode, tokens, constants, inputs, texel)


def _execute(
    bytecode: bytes,
    tokens: Sequence[int],
    constants: Mapping[int, Sequence[float]],
    inputs: Mapping[str, Sequence[float]],
    texel: Sequence[float],
) -> dict[str, Vector]:
    is_vertex_shader = tokens[0] >> 16 == VERTEX_SHADER
    registers = {f"c{index}": list(value) for index, value in constants.items()}
    registers.update({name: list(value) for name, value in inputs.items()})
    position = 1

    while tokens[position] != END:
        opcode = tokens[position] & 0xFFFF
        if opcode == COMMENT:
            position += 1 + (tokens[position] >> 16 & 0x7FFF)
            continue
        end = _instruction_end(tokens, position)
        position += 1
        if opcode == DECLARE:
            position = end
            continue
        destination = tokens[position]
        position += 1
        if opcode == DEFINE:
            registers[_register_name(destination, is_vertex_shader)] = list(
                struct.unpack_from("<4f", bytecode, 4 * position)
            )
            position = end
            continue
        if opcode == SAMPLE:
            result: Sequence[float] = texel
        else:
            result = OPERATIONS[opcode](*_sources(tokens[position:end], registers, tokens[0]))
            if opcode == MOVE and _register_name(destination, is_vertex_shader) == "a0":
                result = [float(math.floor(x)) for x in result]
        position = end
        if destination >> 20 & SATURATED:
            result = [min(max(x, 0.0), 1.0) for x in result]
        target = registers.setdefault(_register_name(destination, is_vertex_shader), [0.0] * 4)
        for lane in range(4):
            if destination >> 16 + lane & 1:
                target[lane] = result[lane]
    return registers
