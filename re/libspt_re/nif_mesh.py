# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""A small NIF mesh from made-up data, which Oblivion draws as a static object.

The layout is that of nif.xml (https://github.com/niftools/nifxml).
"""

from __future__ import annotations

import math
import struct
from dataclasses import dataclass, field

from libspt_re.oracle import write_cases

Vector = tuple[float, ...]

VERSION = 0x14000004
NO_BLOCK = -1
TANGENT_SPACE = "Tangent space (binormal & tangent vectors)"
ALPHA_TEST_GREATER = 4844
BOTH_SIDES = 3
UPRIGHT_AND_PARALLEL_TO_THE_SCREEN = 2


@dataclass
class Mesh:
    name: str
    texture: str
    positions: list[Vector]
    normals: list[Vector]
    along_u: list[Vector]
    along_v: list[Vector]
    texture_coordinates: list[Vector]
    strips: list[list[int]]
    colours: list[Vector] | None = None
    alpha_reference: int | None = None
    both_sides: bool = False
    tangent_space: bool = True
    material: bool = True
    material_name: str = "Material"
    colour_property: bool = False
    billboard_mode: int | None = None
    centre: Vector = (0, 0, 0)


@dataclass
class Block:
    kind: str
    fields: list[tuple[str, str, tuple[float | bytes, ...]]] = field(default_factory=list)

    def add(self, name: str, layout: str, *values: float | bytes) -> None:
        self.fields.append((name, layout, values))

    def text(self, name: str, value: str) -> None:
        self.add(f"{name} length", "I", len(value))
        if value:
            self.add(name, f"{len(value)}s", value.encode("ascii"))

    def references(self, name: str, blocks: list[int]) -> None:
        self.add(f"{name} count", "I", len(blocks))
        for block in blocks:
            self.add(name, "i", block)

    def vectors(self, name: str, vectors: list[Vector]) -> None:
        for vector in vectors:
            self.add(name, f"{len(vector)}f", *vector)


def _named(block: Block, name: str, extra: list[int]) -> None:
    block.text("name", name)
    block.references("extra data", extra)
    block.add("controller", "i", NO_BLOCK)


def _placed(block: Block, name: str, extra: list[int], properties: list[int], centre: Vector = (0, 0, 0)) -> None:
    _named(block, name, extra)
    block.add("flags", "H", 16)
    block.add("translation", "3f", *centre)
    block.add("rotation", "9f", 1, 0, 0, 0, 1, 0, 0, 0, 1)
    block.add("scale", "f", 1)
    block.references("properties", properties)
    block.add("collision", "i", NO_BLOCK)


def _bounding_sphere(positions: list[Vector]) -> Vector:
    axes = list(zip(*positions, strict=True))
    centre = [(min(axis) + max(axis)) / 2 for axis in axes]
    return (*centre, max(math.dist(centre, position) for position in positions))


def _geometry_data(block: Block, mesh: Mesh) -> None:
    block.add("group", "i", 0)
    block.add("vertex count", "H", len(mesh.positions))
    block.add("keep flags", "B", 0)
    block.add("compress flags", "B", 0)
    block.add("has positions", "B", 1)
    block.vectors("position", mesh.positions)
    block.add("texture coordinate sets", "H", 1)
    block.add("has normals", "B", 1)
    block.vectors("normal", mesh.normals)
    block.add("bounding sphere", "4f", *_bounding_sphere(mesh.positions))
    block.add("has colours", "B", mesh.colours is not None)
    block.vectors("colour", mesh.colours or [])
    block.vectors("texture coordinate", mesh.texture_coordinates)
    block.add("consistency", "H", 0)
    block.add("additional data", "i", NO_BLOCK)
    block.add("triangle count", "H", sum(len(strip) - 2 for strip in mesh.strips))
    block.add("strip count", "H", len(mesh.strips))
    for strip in mesh.strips:
        block.add("strip length", "H", len(strip))
    block.add("has strips", "B", 1)
    for strip in mesh.strips:
        block.add("strip", f"{len(strip)}H", *strip)


def _tangents(mesh: Mesh) -> Block:
    block = Block("NiBinaryExtraData")
    block.text("name", TANGENT_SPACE)
    block.add("size", "I", 24 * len(mesh.positions))
    block.vectors("along v", mesh.along_v)
    block.vectors("along u", mesh.along_u)
    return block


def _material(name: str) -> Block:
    block = Block("NiMaterialProperty")
    _named(block, name, [])
    for colour, value in (("ambient", 1), ("diffuse", 1), ("specular", 0), ("emissive", 0)):
        block.add(colour, "3f", value, value, value)
    block.add("glossiness", "f", 10)
    block.add("alpha", "f", 1)
    return block


def _texturing(source: int) -> Block:
    block = Block("NiTexturingProperty")
    _named(block, "", [])
    block.add("apply mode", "I", 2)
    block.add("texture count", "I", 7)
    block.add("has base texture", "B", 1)
    block.add("base texture", "i", source)
    block.add("clamp mode", "I", 3)
    block.add("filter mode", "I", 2)
    block.add("texture coordinate set", "I", 0)
    block.add("has transform", "B", 0)
    for name in ("dark", "detail", "gloss", "glow", "bump", "decal"):
        block.add(f"has {name} texture", "B", 0)
    block.add("shader texture count", "I", 0)
    return block


def _texture_source(file: str) -> Block:
    block = Block("NiSourceTexture")
    _named(block, "", [])
    block.add("external", "B", 1)
    block.text("file", file)
    block.add("pixel data", "i", NO_BLOCK)
    block.add("format preferences", "3I", 6, 1, 3)
    block.add("static", "B", 1)
    block.add("direct render", "B", 1)
    return block


def _alpha_test(reference: int) -> Block:
    block = Block("NiAlphaProperty")
    _named(block, "", [])
    block.add("flags", "H", ALPHA_TEST_GREATER)
    block.add("reference", "B", reference)
    return block


def _shown_from_both_sides() -> Block:
    block = Block("NiStencilProperty")
    _named(block, "", [])
    block.add("enabled", "B", 0)
    for name, value in (("function", 4), ("reference", 0), ("mask", 0xFFFFFFFF), ("fail", 0), ("depth fail", 0)):
        block.add(name, "I", value)
    block.add("pass", "I", 3)
    block.add("sides", "I", BOTH_SIDES)
    return block


def _colour_property() -> Block:
    block = Block("NiVertexColorProperty")
    _named(block, "", [])
    block.add("flags", "H", 0)
    block.add("vertex mode", "I", 2)
    block.add("lighting mode", "I", 1)
    return block


def _mesh_blocks(mesh: Mesh, first: int) -> list[Block]:
    shape = Block("NiTriStrips")
    blocks = [shape]

    def append(block: Block) -> int:
        blocks.append(block)
        return first + len(blocks) - 1

    extra = [append(_tangents(mesh))] if mesh.tangent_space else []
    properties = [append(_material(mesh.material_name))] if mesh.material else []
    properties.append(append(_texturing(first + len(blocks) + 1)))
    append(_texture_source(mesh.texture))
    if mesh.alpha_reference is not None:
        properties.append(append(_alpha_test(mesh.alpha_reference)))
    if mesh.both_sides:
        properties.append(append(_shown_from_both_sides()))
    if mesh.colour_property:
        properties.append(append(_colour_property()))
    data = Block("NiTriStripsData")
    _geometry_data(data, mesh)
    _placed(shape, mesh.name, extra, properties)
    shape.add("data", "i", append(data))
    shape.add("skin", "i", NO_BLOCK)
    shape.add("has shader", "B", 0)
    return blocks


def _node(kind: str, name: str, children: list[int], centre: Vector = (0, 0, 0)) -> Block:
    node = Block(kind)
    _placed(node, name, [], [], centre)
    node.references("children", children)
    node.references("effects", [])
    return node


def blocks_of(meshes: list[Mesh]) -> list[Block]:
    blocks: list[Block] = []
    children = []
    for mesh in meshes:
        children.append(1 + len(blocks))
        if mesh.billboard_mode is not None:
            billboard = _node("NiBillboardNode", f"{mesh.name} billboard", [2 + len(blocks)], mesh.centre)
            billboard.add("mode", "H", mesh.billboard_mode)
            blocks.append(billboard)
        blocks += _mesh_blocks(mesh, 1 + len(blocks))
    return [_node("NiNode", "Scene Root", children), *blocks]


def file_of(blocks: list[Block], version: int = VERSION) -> list[Block]:
    digits = ".".join(str(byte) for byte in version.to_bytes(4, "big"))
    line = f"Gamebryo File Format, Version {digits}\n".encode("ascii")
    kinds = list(dict.fromkeys(block.kind for block in blocks))
    header = Block("header")
    header.add("line", f"{len(line)}s", line)
    header.add("version", "I", version)
    header.add("little-endian", "B", 1)
    header.add("user version", "I", 11)
    header.add("block count", "I", len(blocks))
    header.add("second user version", "I", 11)
    for name in ("author", "process script", "export script"):
        header.add(f"{name} length", "B", 1)
        header.add(name, "1s", b"\0")
    header.add("kind count", "H", len(kinds))
    for kind in kinds:
        header.text("kind", kind)
    for block in blocks:
        header.add("kind of block", "H", kinds.index(block.kind))
    header.add("group count", "I", 0)
    footer = Block("footer")
    footer.references("roots", [0])
    return [header, *blocks, footer]


def packed(layout: str, values: tuple[float | bytes, ...]) -> bytes:
    return struct.pack(f"<{layout}", *values)


def file_bytes(parts: list[Block]) -> bytes:
    return b"".join(packed(layout, values) for part in parts for _, layout, values in part.fields)


def _trunk() -> Mesh:
    directions = [(0, -1, 0), (1, 0, 0), (0, 1, 0), (-1, 0, 0), (0, -1, 0)]
    rings = [(200, 10, 0), (100, 15, 1), (0, 20, 2)]
    corners = len(directions)
    return Mesh(
        name="Branches",
        texture="textures\\libspt\\bark.dds",
        positions=[(x * radius, y * radius, height) for height, radius, _ in rings for x, y, _ in directions],
        normals=directions * len(rings),
        along_u=[(-y, x, 0) for x, y, _ in directions] * len(rings),
        along_v=[(0, 0, -1)] * corners * len(rings),
        texture_coordinates=[(corner / 4, v) for _, _, v in rings for corner in range(corners)],
        strips=[
            [corner + corners * (ring + lower) for corner in range(corners) for lower in (0, 1)]
            for ring in range(len(rings) - 1)
        ],
        colours=[(shade, shade, shade, 1) for shade in (1, 0.75, 0.5) for _ in directions],
    )


def _leaf_card(
    name: str, to_right: Vector, to_top: Vector, facing: Vector, middle: Vector, **other: int | Vector
) -> Mesh:
    half = 40
    corners = [(-1, 1), (-1, -1), (1, 1), (1, -1)]
    return Mesh(
        name=name,
        texture="textures\\libspt\\leaf.dds",
        positions=[
            tuple(c + half * (x * r + y * t) for c, r, t in zip(middle, to_right, to_top, strict=True))
            for x, y in corners
        ],
        normals=[facing] * 4,
        along_u=[to_right] * 4,
        along_v=[tuple(-t for t in to_top)] * 4,
        texture_coordinates=[((1 + x) / 2, (1 - y) / 2) for x, y in corners],
        strips=[[0, 1, 2, 3]],
        alpha_reference=84,
        both_sides=True,
        **other,
    )


def made_up_tree() -> list[Mesh]:
    return [
        _trunk(),
        _leaf_card("Leaf from one side", (1, 0, 0), (0, 0, 1), (0, -1, 0), (-60, 0, 180)),
        _leaf_card(
            "Turning leaf",
            (1, 0, 0),
            (0, 1, 0),
            (0, 0, 1),
            (0, 0, 0),
            billboard_mode=UPRIGHT_AND_PARALLEL_TO_THE_SCREEN,
            centre=(60, 0, 180),
        ),
    ]


def _shown(value: float | bytes) -> str:
    return value.decode("ascii").rstrip("\0\n") if isinstance(value, bytes) else f"{value:.9g}"


def main() -> None:
    rows = [
        [number, part.kind, name, layout, packed(layout, values).hex(), " ".join(map(_shown, values))]
        for number, part in enumerate(file_of(blocks_of(made_up_tree())), -1)
        for name, layout, values in part.fields
    ]
    path = write_cases(
        "nif-made-up-tree",
        generator="libspt_re.nif_mesh (made-up data, no game involved)",
        exe_sha256="none",
        columns=["block", "kind", "field", "layout", "bytes", "value"],
        rows=rows,
    )
    print(f"{path}: {len(rows)} fields")
