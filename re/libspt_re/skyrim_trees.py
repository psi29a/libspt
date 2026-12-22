# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Read Skyrim's distant tree files, and run its compiled tree shaders on chosen inputs.

    uv run --project re spt-skyrim-oracles <Skyrim's Data folder>

Data files only: Skyrim's executables are copy-protected and never opened. notes/skyrim-trees.md says how
the shaders were found.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import struct
import zlib
from collections.abc import Iterator
from dataclasses import dataclass, field
from pathlib import Path

from libspt_re.oracle import write_cases
from libspt_re.shaders import run_model_3_shader

COMPRESSED_FILES, NAMES_IN_FILES = 0x4, 0x100
FLIPS_COMPRESSION = 1 << 30
SPECIAL_EDITION_ARCHIVE = 105
LZ4_LONG = 15


def _lz4_length(block: bytes, position: int, length: int) -> tuple[int, int]:
    if length == LZ4_LONG:
        while True:
            more = block[position]
            position, length = position + 1, length + more
            if more != 0xFF:
                break
    return position, length


def _lz4_block(block: bytes, out: bytearray) -> None:
    position = 0
    while position < len(block):
        token = block[position]
        position, literals = _lz4_length(block, position + 1, token >> 4)
        out += block[position : position + literals]
        position += literals
        if position >= len(block):
            return
        (offset,) = struct.unpack_from("<H", block, position)
        position, length = _lz4_length(block, position + 2, token & 0xF)
        start = len(out) - offset
        for i in range(length + 4):
            out.append(out[start + i])


def lz4_frame(data: bytes) -> bytes:
    flags = data[4]
    position = 7 + 8 * (flags >> 3 & 1) + 4 * (flags & 1)
    out = bytearray()
    while size := struct.unpack_from("<I", data, position)[0]:
        position += 4
        stored, size = size >> 31, size & 0x7FFFFFFF
        block = data[position : position + size]
        if stored:
            out += block
        else:
            _lz4_block(block, out)
        position += size + 4 * (flags >> 4 & 1)
    return bytes(out)


class Archive:
    """A .bsa of either edition."""

    def __init__(self, path: Path) -> None:
        self.path = path
        with path.open("rb") as file:
            header = struct.unpack("<4s8I", file.read(36))
            _magic, self.version, _offset, self.flags, folders, _files, _folder_names, names_size, _kinds = header
            record_size = 24 if self.version == SPECIAL_EDITION_ARCHIVE else 16
            counts = [struct.unpack_from("<QI", file.read(record_size))[1] for _ in range(folders)]
            places = []
            for count in counts:
                folder = file.read(file.read(1)[0])[:-1].decode("cp1252")
                places += [(folder, *struct.unpack("<QII", file.read(16))[1:]) for _ in range(count)]
            names = file.read(names_size).split(b"\0")
        self.files = {
            f"{folder}\\{name.decode('cp1252')}".lower(): (size, offset)
            for (folder, size, offset), name in zip(places, names, strict=False)
        }

    def read(self, name: str) -> bytes:
        size, offset = self.files[name]
        with self.path.open("rb") as file:
            file.seek(offset)
            data = file.read(size & (FLIPS_COMPRESSION - 1))
        if self.flags & NAMES_IN_FILES:
            data = data[1 + data[0] :]
        if bool(self.flags & COMPRESSED_FILES) == bool(size & FLIPS_COMPRESSION):
            return data
        return lz4_frame(data[4:]) if self.version == SPECIAL_EDITION_ARCHIVE else zlib.decompress(data[4:])


@dataclass(frozen=True)
class TreeType:
    index: int
    width: float
    height: float
    u0: float
    v0: float
    u1: float
    v1: float
    zero: int


@dataclass(frozen=True)
class PlacedTree:
    x: float
    y: float
    z: float
    rotation: float
    scale: float
    form_id: int
    unused: tuple[int, int]


@dataclass
class TreeBlock:
    groups: list[tuple[int, list[PlacedTree]]] = field(default_factory=list)
    extra_bytes: int = 0


RECORD_SIZE = 32


def read_tree_types(data: bytes) -> list[TreeType]:
    (count,) = struct.unpack_from("<i", data)
    if len(data) != 4 + RECORD_SIZE * count:
        raise ValueError(f"{count} types in {len(data)} bytes")
    return [TreeType(*struct.unpack_from("<i6fi", data, 4 + RECORD_SIZE * i)) for i in range(count)]


def read_tree_block(data: bytes) -> TreeBlock:
    (groups,) = struct.unpack_from("<i", data)
    block, position = TreeBlock(), 4
    for _ in range(groups):
        tree_type, count = struct.unpack_from("<ii", data, position)
        position += 8
        trees = []
        for _ in range(count):
            *placement, form_id, unused, unused2 = struct.unpack_from("<5f3I", data, position)
            trees.append(PlacedTree(*placement, form_id, (unused, unused2)))
            position += RECORD_SIZE
        block.groups.append((tree_type, trees))
    block.extra_bytes = len(data) - position
    return block


SHADERS = "Skyrim - Shaders.bsa"
VERTEX_TAG, PIXEL_TAG = b"BSVS", b"BSPS"
SHADER_STARTS = {VERTEX_TAG: b"\0\3\xfe\xff", PIXEL_TAG: b"\0\3\xff\xff"}
DISTANT_TREE_EFFECT = 1  # the package's second; the first is blood splatter
CONSTANT_TABLE = b"CTAB"
CONSTANT_INFO = struct.Struct("<IHHHHII")


def read_effects(package: bytes) -> list[dict[bytes, list[bytes]]]:
    """The 2011 edition's package: per effect its vertex and its pixel shaders, each cut off at the next one."""
    places = sorted((at, tag) for tag in SHADER_STARTS for at in _all(package, tag))
    effects: list[dict[bytes, list[bytes]]] = []
    previous = PIXEL_TAG
    for (at, tag), (end, _) in itertools.pairwise([*places, (len(package), b"")]):
        if tag == VERTEX_TAG and previous == PIXEL_TAG:
            effects.append({VERTEX_TAG: [], PIXEL_TAG: []})
        code = package[package.index(SHADER_STARTS[tag], at) : end]
        effects[-1][tag].append(code[: len(code) // 4 * 4])
        previous = tag
    return effects


def _all(data: bytes, pattern: bytes) -> Iterator[int]:
    at = data.find(pattern)
    while at >= 0:
        yield at
        at = data.find(pattern, at + 1)


def constant_registers(shader: bytes) -> dict[str, int]:
    """Name and first register of each constant, from the table the compiler left in the shader."""
    table = shader.index(CONSTANT_TABLE) + 4
    count, first = struct.unpack_from("<2I", shader, table + 12)
    registers = {}
    for i in range(count):
        name, _set, register, *_ = CONSTANT_INFO.unpack_from(shader, table + first + CONSTANT_INFO.size * i)
        start = table + name
        registers[shader[start : shader.index(b"\0", start)].decode("ascii")] = register
    return registers


UNPROJECTED = {row: [float(row == column) for column in range(4)] for row in range(4)}
CORNERS = ((-150.0, 0.0, 700.0), (0.0, 150.0, 0.0), (33.5, -20.25, 512.0))
PLACEMENTS = (  # x, y, z, rotation's cosine and sine, scale
    (0.0, 0.0, 0.0, 1.0, 0.0, 1.0),
    (4096.5, -8000.25, 512.75, 0.6, 0.8, 1.5),
    (-1000.0, 2000.0, -300.0, -0.28, 0.96, 0.31),
    (10.0, 20.0, 30.0, 0.0, -1.0, 0.0),
)
FOGS = ((0.5, 0.0001, 1.0, 1.0), (0.0, 0.0002, 2.5, 0.8))  # start and scale of the distance, power, most
FOG_NEAR, FOG_FAR = (0.2, 0.3, 0.4, 0.0), (0.7, 0.6, 0.5, 0.0)
SUN_UP = (0.3, -0.4, 0.65, 0.0)
SUN_COLOUR, AMBIENT = (0.9, 0.8, 0.7, 0.0), (0.15, 0.2, 0.25, 1.25)
TEXEL = (0.4, 0.55, 0.3, 0.6)

DISTANT_COLUMNS = [
    *("corner_x", "corner_y", "corner_z", "x", "y", "z", "cosine", "sine", "scale"),
    *("fog_offset", "fog_scale", "fog_power", "fog_most"),
    *("placed_x", "placed_y", "placed_z", "fog_amount", "red", "green", "blue", "alpha"),
]


def distant_trees(effect: dict[bytes, list[bytes]]) -> list[list[object]]:
    vertex_shader, pixel_shader = effect[VERTEX_TAG][0], effect[PIXEL_TAG][0]
    names, pixel_names = constant_registers(vertex_shader), constant_registers(pixel_shader)
    rows: list[list[object]] = []
    for corner, placement, fog in itertools.product(CORNERS, PLACEMENTS, FOGS):
        x, y, z, cosine, sine, scale = placement
        constants = {
            **UNPROJECTED,
            names["DiffuseDir"]: SUN_UP,
            names["FogParam"]: fog,
            names["FogNearColor"]: FOG_NEAR,
            names["FogFarColor"]: FOG_FAR,
        }
        inputs = {"v0": [*corner, 1.0], "v1": [0.25, 0.5, 0, 0], "v2": [x, y, z, scale], "v3": [cosine, sine, 0, 0]}
        out = run_model_3_shader(vertex_shader, constants, inputs)
        light = {pixel_names["DiffuseColor"]: SUN_COLOUR, pixel_names["AmbientColor"]: AMBIENT}
        colour = run_model_3_shader(pixel_shader, light, {"v0": out["oT1"], "v1": out["oT2"]}, TEXEL)["oC0"]
        rows.append([*corner, *placement, *fog, *out["oT0"][:3], out["oT2"][3], *colour])
    return rows


SWAY_POSITIONS = ((0.0, 0.0, 0.0), (12.5, -3.25, 100.0), (-250.0, 40.0, 1200.75))
SWAY_NORMAL = (0.6, 0.0, 0.8)
SWAY_TIMES = (0.0, 0.7, 1.9, 5.0, 13.3)
SWAY_AMPLITUDES = (2.0, 9.0)
SWAY_WEIGHTS = (0.0, 0.5, 1.0)
SWAY_RATE = 1.5
SWAY_COLUMNS = [
    *("x", "y", "z", "normal_x", "normal_y", "normal_z", "vertex_alpha"),
    *("time", "rate", "amplitude", "moved_x", "moved_y", "moved_z"),
]
SWAY_CONSTANTS = {"TreeParams", "WorldViewProj"}


def leaf_sway(effects: list[dict[bytes, list[bytes]]]) -> list[list[object]]:
    shaders = [shader for effect in effects for shader in effect[VERTEX_TAG]]
    plainest = next(shader for shader in shaders if set(constant_registers(shader)) == SWAY_CONSTANTS)
    parameters = constant_registers(plainest)["TreeParams"]
    rows: list[list[object]] = []
    for position, weight, time, amplitude in itertools.product(
        SWAY_POSITIONS, SWAY_WEIGHTS, SWAY_TIMES, SWAY_AMPLITUDES
    ):
        constants = {**UNPROJECTED, parameters: (time, SWAY_RATE, amplitude, 1.0)}
        moved = run_model_3_shader(plainest, constants, _sway_inputs(plainest, position, weight))["oT0"]
        rows.append([*position, *SWAY_NORMAL, weight, time, SWAY_RATE, amplitude, *moved[:3]])
    return rows


DECLARATION, USAGE_POSITION, USAGE_NORMAL, USAGE_COLOUR = 31, 0, 3, 10


def _sway_inputs(shader: bytes, position: tuple[float, ...], weight: float) -> dict[str, list[float]]:
    values = {
        USAGE_POSITION: [*position, 1.0],
        USAGE_NORMAL: [*SWAY_NORMAL, 0.0],
        USAGE_COLOUR: [1.0, 1.0, 1.0, weight],
    }
    tokens = struct.unpack(f"<{len(shader) // 4}I", shader)
    inputs = {}
    for i, token in enumerate(tokens[:-2]):
        is_input = tokens[i + 2] >> 28 & 7 == 1
        if token == DECLARATION | 2 << 24 and is_input and tokens[i + 1] & 0x1F in values:
            inputs[f"v{tokens[i + 2] & 0x7FF}"] = values[tokens[i + 1] & 0x1F]
    return inputs


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("data", type=Path, help="the 2011 edition's Data folder")
    archive = Archive(parser.parse_args().data / SHADERS)
    package = archive.read(next(name for name in archive.files if name.endswith("shaders001.fxp")))
    effects = read_effects(package)
    source = f"none: compiled shaders only, package sha256 {hashlib.sha256(package).hexdigest()}"
    for name, columns, rows in (
        ("skyrim-distant-trees", DISTANT_COLUMNS, distant_trees(effects[DISTANT_TREE_EFFECT])),
        ("skyrim-leaf-sway", SWAY_COLUMNS, leaf_sway(effects)),
    ):
        generator = f"re/libspt_re/skyrim_trees.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=source, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
