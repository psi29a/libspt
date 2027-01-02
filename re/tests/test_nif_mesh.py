# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The made-up tree in tests/oracles/nif-made-up-tree.tsv is a file that holds together."""

from __future__ import annotations

from collections import defaultdict

from libspt_re.nif_mesh import blocks_of, file_bytes, file_of, made_up_tree
from libspt_re.oracle import ORACLES, read_cases


def _blocks() -> dict[int, tuple[str, dict[str, list[list[str]]]]]:
    blocks: dict[int, tuple[str, dict[str, list[list[str]]]]] = {}
    _, _, rows = read_cases(ORACLES / "nif-made-up-tree.tsv")
    for number, kind, name, _, _, value in rows:
        blocks.setdefault(int(number), (kind, defaultdict(list)))[1][name].append(value.split(" "))
    return blocks


Vector = list[float]


def _floats(values: list[list[str]]) -> list[Vector]:
    return [[float(value) for value in row] for row in values]


def _less(a: Vector, b: Vector) -> Vector:
    return [x - y for x, y in zip(a, b, strict=True)]


def _dot(a: Vector, b: Vector) -> float:
    return sum(x * y for x, y in zip(a, b, strict=True))


def _cross(a: Vector, b: Vector) -> Vector:
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def test_the_bytes_are_the_file() -> None:
    _, _, rows = read_cases(ORACLES / "nif-made-up-tree.tsv")
    assert bytes.fromhex("".join(row[4] for row in rows)) == file_bytes(file_of(blocks_of(made_up_tree())))


def test_the_header_lists_the_blocks() -> None:
    blocks = _blocks()
    header = blocks[-1][1]
    kinds = [kind for (kind,) in header["kind"]]
    count = int(header["block count"][0][0])
    assert [kinds[int(index)] for (index,) in header["kind of block"]] == [blocks[number][0] for number in range(count)]
    assert blocks[count][0] == "footer"


def test_references_name_blocks_of_the_right_kind() -> None:
    blocks = _blocks()
    expected = {
        "children": {"NiTriStrips", "NiBillboardNode"},
        "data": {"NiTriStripsData"},
        "extra data": {"NiBinaryExtraData"},
        "base texture": {"NiSourceTexture"},
        "properties": {"NiMaterialProperty", "NiTexturingProperty", "NiAlphaProperty", "NiStencilProperty"},
    }
    for name, kinds in expected.items():
        found = {blocks[int(value)][0] for _, fields in blocks.values() for (value,) in fields.get(name, [])}
        assert found == kinds


def test_every_material_has_a_name() -> None:
    materials = [fields for kind, fields in _blocks().values() if kind == "NiMaterialProperty"]
    assert len(materials) == 3
    assert all(fields["name"] for fields in materials)


def test_tangents_follow_the_texture_and_faces_follow_the_normals() -> None:
    blocks = _blocks()
    for kind, shape in blocks.values():
        if kind != "NiTriStrips":
            continue
        data = blocks[int(shape["data"][0][0])][1]
        tangents = blocks[int(shape["extra data"][0][0])][1]
        positions, normals = _floats(data["position"]), _floats(data["normal"])
        texture = _floats(data["texture coordinate"])
        along = {"u": _floats(tangents["along u"]), "v": _floats(tangents["along v"])}
        for strip in data["strip"]:
            for start in range(len(strip) - 2):
                corners = [int(index) for index in strip[start : start + 3]]
                first, second = (_less(positions[corner], positions[corners[0]]) for corner in corners[1:])
                (u1, v1), (u2, v2) = (_less(texture[corner], texture[corners[0]]) for corner in corners[1:])
                assert _dot(_cross(first, second), normals[corners[0]]) * (-1) ** start > 0
                area = u1 * v2 - u2 * v1
                by_u = [(a * v2 - b * v1) / area for a, b in zip(first, second, strict=True)]
                by_v = [(b * u1 - a * u2) / area for a, b in zip(first, second, strict=True)]
                assert _dot(by_u, along["u"][corners[0]]) > 0
                assert _dot(by_v, along["v"][corners[0]]) > 0
