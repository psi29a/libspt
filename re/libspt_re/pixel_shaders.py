# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run shaders that shaders.run_shader can't: a texture per sampler, dropped pixels, and more instructions."""

from __future__ import annotations

import math
import struct
from collections.abc import Callable, Mapping, Sequence

from libspt_re.shaders import (
    COMMENT,
    DECLARE,
    DEFINE,
    END,
    MOVE,
    OPERATIONS,
    SAMPLE,
    SATURATED,
    VERTEX_SHADER,
    VERTEX_SHADER_1_1,
    Vector,
    _instruction_end,
    _register_name,
    _sources,
)

Texture = Callable[[Vector], Sequence[float]]  # texture coordinates to texel

DISCARD = 65
CONSTANT_TABLE = b"CTAB"


def _normalised(a: Sequence[float]) -> list[float]:
    length = math.hypot(*a[:3])
    return [x / length if length else math.inf for x in a]


LIGHTING_OPERATIONS: dict[int, Callable[..., Sequence[float]]] = {
    **OPERATIONS,
    13: lambda a, b: [float(x >= y) for x, y in zip(a, b, strict=True)],
    18: lambda a, b, c: [x * (y - z) + z for x, y, z in zip(a, b, c, strict=True)],
    32: lambda a, b: [abs(a[0]) ** b[0]] * 4,
    35: lambda a: [abs(x) for x in a],
    36: _normalised,
    37: lambda a, *_series: [math.cos(a[0]), math.sin(a[0]), 0.0, 0.0],
    78: lambda a: [2.0 ** math.floor(a[0]), a[0] - math.floor(a[0]), 2.0 ** a[0], 1.0],
}


def named_registers(bytecode: bytes) -> dict[str, tuple[int, int]]:
    """First register and register count of each constant and sampler, by the name in the shader's own table."""
    table = bytecode.index(CONSTANT_TABLE) + len(CONSTANT_TABLE)
    count, entries = struct.unpack_from("<2I", bytecode, table + 12)
    registers = {}
    for index in range(count):
        name_at, _kind, first, size = struct.unpack_from("<I3H", bytecode, table + entries + 20 * index)
        start = table + name_at
        registers[bytecode[start : bytecode.index(b"\0", start)].decode("ascii")] = (first, size)
    return registers


def _calculate(
    tokens: Sequence[int], operands: slice, registers: Mapping[str, Vector], textures: Mapping[int, Texture]
) -> Sequence[float]:
    opcode = tokens[operands.start - 2] & 0xFFFF
    sources = _sources(tokens[operands], registers, tokens[0])
    if opcode == SAMPLE:
        return textures[tokens[operands.start + 1] & 0x7FF](next(sources))
    result = LIGHTING_OPERATIONS[opcode](*sources)
    if opcode == MOVE and _register_name(tokens[operands.start - 1], tokens[0] >> 16 == VERTEX_SHADER) == "a0":
        return [float(math.floor(x)) for x in result]
    return result


def run_textured_shader(
    bytecode: bytes,
    constants: Mapping[int, Sequence[float]],
    inputs: Mapping[str, Sequence[float]],
    textures: Mapping[int, Texture],
) -> dict[str, Vector]:
    """Run a shader and return its registers; a pixel it drops has a register "discarded"."""
    tokens = struct.unpack(f"<{len(bytecode) // 4}I", bytecode)
    is_vertex_shader = tokens[0] >> 16 == VERTEX_SHADER
    if tokens[0] >> 8 & 0xFF != 2 and tokens[0] != VERTEX_SHADER_1_1:
        raise ValueError(f"shader version 0x{tokens[0]:08x} is neither model 2 nor vs_1_1")
    registers = {f"c{index}": list(value) for index, value in constants.items()}
    registers.update({name: list(value) for name, value in inputs.items()})
    position = 1
    while tokens[position] != END:
        opcode, destination = tokens[position] & 0xFFFF, tokens[position + 1]
        if opcode == COMMENT:
            position += 1 + (tokens[position] >> 16 & 0x7FFF)
            continue
        operands = slice(position + 2, _instruction_end(tokens, position))
        position = operands.stop
        if opcode == DECLARE:
            continue
        name = _register_name(destination, is_vertex_shader)
        if opcode == DEFINE:
            registers[name] = list(struct.unpack_from("<4f", bytecode, 4 * operands.start))
            continue
        if opcode == DISCARD:
            if min(registers[name][:3]) < 0:
                registers["discarded"] = [1.0] * 4
            continue
        result = _calculate(tokens, operands, registers, textures)
        if destination >> 20 & SATURATED:
            result = [min(max(x, 0.0), 1.0) for x in result]
        target = registers.setdefault(name, [0.0] * 4)
        for lane in range(4):
            if destination >> 16 + lane & 1:
                target[lane] = result[lane]
    return registers
