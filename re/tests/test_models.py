# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""The models in spt_models agree with the game, through the oracle cases."""

import hashlib
import math
import os
import struct
from pathlib import Path

import pytest

from libspt_re.oracle import read_cases
from libspt_re.spt_models import (
    FALLOUT3_PAST_TABLE,
    MODULUS,
    CurveError,
    Generator,
    GrowthOrder,
    Light,
    Tree,
    branch_and_frond_choice,
    branch_colours,
    branch_lod_keys,
    branch_strip,
    branch_weight,
    branch_wind_arrays,
    flare_seed,
    float_bits,
    frond_geometry,
    frond_lods,
    general_wind_settings,
    leaf_arrays,
    leaf_centre_in_wind,
    leaf_lod_choice,
    leaf_lods,
    leaf_wind_matrix,
    leaf_wind_phases,
    lod_branches,
    lod_mode,
    parse_curve,
    read_spt,
    rounded,
    self_shadow_coordinates,
    set_wind_strength,
    tree_bounds,
    tree_wind_level,
    x87,
)
from libspt_re.spt_oracles import (
    CHOSEN_WIND_MATRICES,
    IN_PLAY_DIMMING,
    TREE_SIZE_CONVERSION,
    patch_fronds,
    without_block,
)

ORACLES = Path(__file__).resolve().parents[2] / "tests" / "oracles"
PARTS = 6  # of the slowest tests, to run side by side
CURVE_READ_POINTS = tuple(rounded(x) for x in (0.0, 0.1, 0.25, 0.333, 0.5, 0.77, 0.999, 1.0))


def _rows(name: str) -> list[dict[str, str]]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _part_of(name: str, part: int) -> list[dict[str, str]]:
    """The rows of every PARTS-th file, a file's rows together."""
    rows = _rows(name)
    files = set(sorted({row["file"] for row in rows})[part::PARTS])
    return [row for row in rows if row["file"] in files]


def test_random_numbers():
    sequences: dict[str, list[str]] = {}
    for row in _rows("spt-random"):
        sequences.setdefault(row["seed"], []).append(row["bits"])
    for label, expected in sequences.items():
        if label.isdigit():
            generator = Generator(int(label))
        else:
            seed, state = label.split(", then x=")
            generator = Generator(int(seed))
            generator.state = float(int(state))
        assert [float_bits(generator.draw()) for _ in expected] == expected, label


def test_fallout3_random_numbers():
    """Fallout 3's generator: as Oblivion's, but entry 128 is the float after the table, not the state."""
    sequences: dict[str, list[str]] = {}
    for row in _rows("spt-fo3-random"):
        sequences.setdefault(row["seed"], []).append(row["bits"])
    for label, expected in sequences.items():
        if label.isdigit():
            generator = Generator(int(label), [FALLOUT3_PAST_TABLE])
        else:
            seed, rest = label.split(", then x=")
            state, after_table = rest.split(", after table ")
            generator = Generator(int(seed), [float(after_table)])
            generator.state = float(int(state))
        assert [float_bits(generator.draw()) for _ in expected] == expected, label


def test_seed_past_the_modulus_is_kept():
    """Seeded with 2^31 - 1, the games' integer step keeps x there: every step gives 1."""
    generator = Generator(MODULUS)
    assert generator.state == MODULUS
    assert all(entry == 1.0 for entry in generator.table)
    assert math.isnan(generator.draw())
    assert Generator(MODULUS, [FALLOUT3_PAST_TABLE]).draw() == FALLOUT3_PAST_TABLE


def test_largest_state_steps_without_overflow():
    generator = Generator(MODULUS - 1)
    assert 0 < generator.state < MODULUS


def _nan_as_one(bits: str) -> str:
    """NaN signs and payloads don't survive a trip through a Python float; any NaN is just NaN."""
    return ",".join(
        "nan" if int(word, 16) & 0x7F800000 == 0x7F800000 and int(word, 16) & 0x7FFFFF else word
        for word in bits.split(",")
    )


def _table_digest(table: list[tuple[float, float]]) -> str:
    return hashlib.sha256(b"".join(struct.pack("<ff", x, y) for x, y in table)).hexdigest()[:16]


@pytest.mark.parametrize("row", _rows("spt-curves"), ids=lambda row: row["text_sha256"])
def test_curves(row: dict[str, str]):
    text = row["text"].encode().decode("unicode_escape")
    if row["table_size"].startswith("error"):
        with pytest.raises(CurveError):
            parse_curve(text)
        return
    curve = parse_curve(text)
    assert _table_digest(curve.table) == row["table_sha256"]
    generator = Generator(12345)
    readings = [float_bits(curve.read(x, generator)) for x in CURVE_READ_POINTS]
    assert _nan_as_one(",".join(readings)) == _nan_as_one(row["evaluations"])
    spreads = [float_bits(curve.spread(x, generator)) for x in CURVE_READ_POINTS]
    assert _nan_as_one(",".join(spreads)) == _nan_as_one(row["spreads"])


SPT_DIR = os.environ.get("LIBSPT_SPT_DIR")


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_every_shipped_curve():
    """Needs the game files, so it runs only on a research machine."""
    mismatches = []
    for row in _rows("spt-file-curves"):
        game, name = row["file"].split("/")
        data = (Path(SPT_DIR) / game / "trees" / name).read_bytes()
        offset = int(row["offset"])
        length = struct.unpack_from("<i", data, offset)[0]
        curve = parse_curve(data[offset + 4 : offset + 4 + length].decode())
        generator = Generator(12345)
        readings = ",".join(float_bits(curve.read(x, generator)) for x in CURVE_READ_POINTS)
        spreads = ",".join(float_bits(curve.spread(x, generator)) for x in CURVE_READ_POINTS)
        expected = (row["table_sha256"], row["evaluations"], row["spreads"])
        if (_table_digest(curve.table), readings, spreads) != expected:
            mismatches.append((row["file"], offset))
    assert not mismatches


def _shipped(file: str) -> bytes:
    game, name = file.split("/")
    return (Path(SPT_DIR) / game / "trees" / name).read_bytes()


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_every_shipped_file_reads():
    expected: dict[str, list[tuple[int, int, int]]] = {}
    for row in _rows("spt-blocks"):
        expected.setdefault(row["file"], []).append((int(row["tag"]), int(row["start"]), int(row["end"])))
    properties = {row["file"]: row for row in _rows("spt-tree-properties")}
    mismatches = []
    for file, blocks in expected.items():
        tree = read_spt(_shipped(file))
        row = properties[file]
        values = (tree.properties[2001], tree.properties[2003], tree.properties[2005], tree.properties[2006])
        wanted = (
            rounded(float(row["far_lod"])),
            rounded(float(row["near_lod"])),
            int(row["seed"]),
            rounded(float(row["size"])),
        )
        if tree.blocks != blocks or values != wanted or tree.properties[2007] != rounded(float(row["size_variance"])):
            mismatches.append(file)
    assert not mismatches


def _trace_value(bits: str) -> float:
    return struct.unpack(">f", bytes.fromhex(bits))[0]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("file", ["obl/shrubms14boxwood.spt", "fo3/pine01.spt"])
def test_trunk_children_positions(file: str):
    tree = read_spt(_shipped(file))
    trunk = tree.levels[0]
    first, last = trunk[6010], trunk[6011]
    seed = tree.properties[2005]
    traced = [
        row["x_or_low"]
        for row in _rows("spt-growth-trace")
        if row["file"] == file and row["kind"] == "reading" and row["level"] == "1" and row["tag"] == "6004"
    ]
    modelled = []
    for child in range(len(traced)):
        generator = Generator(seed + 3 * (child + 1))
        low, high = first, last
        if child == 0:
            low = rounded((last - first) * rounded(0.85) + first)
            high = rounded((last - first) * rounded(0.95) + first)
        position = generator.uniform(low, high)
        x = 1.0 if first == last else rounded((position - first) / (last - first))
        modelled.append(float_bits(x).lower())
    assert modelled == [bits.lower() for bits in traced]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("file", ["obl/shrubms14boxwood.spt", "fo3/pine01.spt"])
@pytest.mark.parametrize(("table", "single"), [("spt-growth-trace", False), ("spt-fo3-growth-trace", True)])
def test_growth_order(file: str, table: str, single: bool):
    """Every draw, leaf placement's included, from the seed alone."""
    traced = [
        (row["kind"], row["level"], row["tag"], row["x_or_low"].lower(), row["high"].lower())
        for row in _rows(table)
        if row["file"] == file
    ]
    tree = read_spt(_shipped(file))
    rows = GrowthOrder(tree, single_precision=single).grow(tree.properties[2005])[: len(traced)]
    first_difference = next((i for i, (a, b) in enumerate(zip(rows, traced, strict=False)) if a != b), None)
    assert first_difference is None, (first_difference, rows[first_difference], traced[first_difference])


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_leaf_centres(part: int):
    mismatches = []
    for row in _part_of("spt-leaves", part):
        tree = read_spt(_shipped(row["file"]))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        centres = b"".join(struct.pack("<3f", *leaf.centre) for leaf in order.leaves)
        if (len(order.leaves), hashlib.sha256(centres).hexdigest()[:16]) != (int(row["leaves"]), row["centres_sha256"]):
            mismatches.append(row["file"])
    assert not mismatches


def _floats(bits: str) -> tuple[float, ...]:
    return tuple(_trace_value(word) for word in bits.split(","))


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("file", ["obl/shrubms14boxwood.spt", "fo3/pine01.spt"])
@pytest.mark.parametrize(("table", "single"), [("spt-cross-sections", False), ("spt-fo3-cross-sections", True)])
def test_cross_sections(file: str, table: str, single: bool):
    tree = read_spt(_shipped(file))
    order = GrowthOrder(tree, single_precision=single)
    order.grow(tree.properties[2005])
    expected = [row for row in _rows(table) if row["file"] == file]
    assert len(order.sections) == len(expected)
    for row, start, sections in zip(expected, order.starts, order.sections, strict=True):
        inputs = (
            float_bits(start.position_factor),
            float_bits(start.wind_weight),
            float_bits(start.parent_radius),
            ",".join(map(float_bits, start.position)),
            ",".join(map(float_bits, start.frame)),
            ",".join(map(float_bits, start.axis)),
        )
        wanted = tuple(
            row[name] for name in ("position_factor", "wind_weight", "parent_radius", "start", "parent_frame", "axis")
        )
        assert inputs == wanted, row["branch"]
        got = ";".join(",".join(float_bits(value) for value in section.values()) for section in sections)
        assert got == row["sections"], row["branch"]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_branch_vertices_of_every_shipped_tree(part: int):
    """Positions, normals, tangents, binormals and texture coordinates."""
    arrays = {
        "positions_sha256": "position",
        "tangents_sha256": "tangent",
        "binormals_sha256": "binormal",
        "texcoords_sha256": "texture",
    }
    mismatches = []
    for row in _part_of("spt-branches", part):
        tree = read_spt(_shipped(row["file"]))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        for column, field in arrays.items():
            values = [getattr(vertex, field) for vertex in order.vertices]
            data = b"".join(struct.pack(f"<{len(value)}f", *value) for value in values)
            if hashlib.sha256(data).hexdigest()[:16] != row[column]:
                mismatches.append((row["file"], field))
        normals = b"".join(struct.pack("<3f", *normal) for normal in order.normals)
        if hashlib.sha256(normals).hexdigest()[:16] != row["normals_sha256"]:
            mismatches.append((row["file"], "normal"))
    assert not mismatches


def _floats16(values) -> str:
    return _digest16(b"".join(struct.pack(f"<{len(value)}f", *value) for value in values))


def _fallout3_order(data: bytes) -> tuple[GrowthOrder, list]:
    """A single-precision growth, its branch LOD keys drawn, and its leaf LODs."""
    tree = read_spt(data)
    order = GrowthOrder(tree, single_precision=True)
    order.grow(tree.properties[2005])
    branches = [s for s, frond in zip(order.sections, order.fronds_grown, strict=True) if not frond]
    weights = [branch_weight(sections, single=True) for sections in branches]
    keys = branch_lod_keys(order, weights)
    return order, [weights, keys, leaf_lods(order)]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_fallout3_growth_of_every_shipped_tree(part: int):
    """Fallout 3's single-precision growth: every branch vertex array, leaf centres and bounds, bit for bit."""
    arrays = {
        "positions_sha256": "position",
        "tangents_sha256": "tangent",
        "binormals_sha256": "binormal",
        "texcoords_sha256": "texture",
    }
    bounds = ["min_x", "min_y", "min_z", "max_x", "max_y", "max_z", "radius"]
    mismatches = []
    for row in _part_of("spt-fo3-growth", part):
        order, (_, _, levels) = _fallout3_order(_shipped(row["file"]))
        got = {column: _floats16(getattr(v, field) for v in order.vertices) for column, field in arrays.items()}
        got["normals_sha256"] = _vectors16(order.normals)
        got["centres_sha256"] = _vectors16(leaf.centre for leaf in order.leaves)
        got["vertices"], got["leaves"] = str(len(order.vertices)), str(len(order.leaves))
        got |= dict(zip(bounds, (float_bits(v).lower() for v in tree_bounds(order, levels)), strict=True))
        if any(row[column].lower() != value for column, value in got.items()):
            mismatches.append(row["file"])
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
@pytest.mark.parametrize(("table", "single"), [("spt-seeds", False), ("spt-fo3-seeds", True)])
def test_growth_with_other_seeds(table: str, single: bool, part: int):
    """Seeds no shipped file uses, including ones whose children's seeds wrap past 2^31 - 1."""
    mismatches = []
    for row in _part_of(table, part):
        order = GrowthOrder(read_spt(_shipped(row["file"])), single_precision=single)
        order.grow(int(row["seed"]))
        got = {
            "vertices": str(len(order.vertices)),
            "leaves": str(len(order.leaves)),
            "positions_sha256": _floats16(vertex.position for vertex in order.vertices),
            "centres_sha256": _vectors16(leaf.centre for leaf in order.leaves),
        }
        if any(row[column] != value for column, value in got.items()):
            mismatches.append((row["file"], row["seed"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_growth_in_play(part: int):
    """The games' setup multiplies 2006 and 2007 by fTreeSizeConversion (10) before growth."""
    mismatches = []
    for row in _part_of("spt-in-play", part):
        tree = read_spt(_shipped(row["file"]))
        for tag in (2006, 2007):
            tree.properties[tag] = rounded(TREE_SIZE_CONVERSION * tree.properties[tag])
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        got = {
            "size": float_bits(tree.properties[2006]),
            "size_variance": float_bits(tree.properties[2007]),
            "vertices": str(len(order.vertices)),
            "leaves": str(len(order.leaves)),
            "positions_sha256": _floats16(vertex.position for vertex in order.vertices),
            "centres_sha256": _vectors16(leaf.centre for leaf in order.leaves),
        }
        if any(row[column] != value for column, value in got.items()):
            mismatches.append(row["file"])
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
@pytest.mark.parametrize(("table", "single"), [("spt-in-play-arrays", False), ("spt-fo3-in-play-arrays", True)])
def test_in_play_arrays(table: str, single: bool, part: int):
    """Everything the games set before growth: size, dynamic lighting, leaf groups and the record's dimming."""
    branch_dimming, leaf_dimming = (rounded(value) for value in IN_PLAY_DIMMING)
    mismatches = []
    for row in _rows(table)[part::PARTS]:
        tree = read_spt(_shipped(row["file"]))
        for tag in (2006, 2007):
            tree.properties[tag] = rounded(TREE_SIZE_CONVERSION * tree.properties[tag])
        tree.lighting[8004] = 0
        tree.leaf[3010] = leaf_dimming
        order = GrowthOrder(tree, single_precision=single)
        order.leaf_groups = 2 if len(tree.leaf_maps) <= 3 else 1
        order.grow(tree.properties[2005])
        colours = branch_colours(order, branch_dimming)
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        leaves = leaf_lods(order)[0] if order.leaves else []
        arrays = leaf_arrays(order, leaves, 0) if leaves else {}
        got = {
            "vertices": str(len(order.vertices)),
            "leaves": str(len(leaves)),
            "positions_sha256": _floats16(vertex.position for vertex in order.vertices),
            "branch_colours_sha256": _digest16(struct.pack(f"<{len(colours)}I", *colours)),
            "centres_sha256": _digest16(arrays.get("centres", b"")),
            "cards_sha256": _digest16(arrays.get("cards", b"")),
            "leaf_colours_sha256": _digest16(arrays.get("colours", b"")),
            "leaf_normals_sha256": _digest16(arrays.get("normals", b"")),
        }
        if any(row[column] != value for column, value in got.items()):
            mismatches.append((row["file"], [column for column, value in got.items() if row[column] != value]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
@pytest.mark.parametrize(("table", "single"), [("spt-record-dimming", False), ("spt-fo3-record-dimming", True)])
def test_record_dimming(table: str, single: bool, part: int):
    """The tree record's leaf dimming replaces 3010; its branch dimming shades the branch colours."""
    mismatches = []
    for row in _rows(table)[part::PARTS]:
        tree = read_spt(_shipped(row["file"]))
        tree.leaf[3010] = rounded(float(row["leaf_dimming"]))
        order = GrowthOrder(tree, single_precision=single)
        order.grow(tree.properties[2005])
        colours = branch_colours(order, rounded(float(row["branch_dimming"])))
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        leaves = leaf_lods(order)[0] if order.leaves else []
        got = {
            "vertices": str(len(order.vertices)),
            "leaves": str(len(leaves)),
            "branch_colours_sha256": _digest16(struct.pack(f"<{len(colours)}I", *colours)),
            "leaf_colours_sha256": _digest16(leaf_arrays(order, leaves, 0)["colours"] if leaves else b""),
        }
        if any(row[column] != value for column, value in got.items()):
            mismatches.append((row["file"], row["branch_dimming"], [c for c, v in got.items() if row[c] != v]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_fallout3_lods_of_every_shipped_tree(part: int):
    """Fallout 3's branch LOD strips and every leaf LOD array."""
    branch_rows, leaf_rows = _part_of("spt-fo3-branch-lods", part), _part_of("spt-fo3-leaf-lods", part)
    mismatches = []
    for file in sorted({row["file"] for row in branch_rows}):
        order, (weights, keys, levels) = _fallout3_order(_shipped(file))
        tree = order.tree
        first_vertices, count = [], 0
        for level, sections in zip(order.branch_levels, order.sections, strict=True):
            first_vertices.append(count)
            count += len(sections) * (tree.levels[level][6008] + 1)
        chosen = lod_branches(weights, tree.lod, keys)
        for row in (row for row in branch_rows if row["file"] == file):
            joined: list[int] = []
            for i in chosen[int(row["lod"])]:
                segments = tree.levels[order.branch_levels[i]][6008]
                strip = branch_strip(first_vertices[i], segments, len(order.sections[i]))
                joined += [joined[-1], strip[0]] if joined else []
                joined += strip
            if _digest16(struct.pack(f"<{len(joined)}H", *joined)) != row["indices_sha256"]:
                mismatches.append((file, "branch", row["lod"]))
        for row in (row for row in leaf_rows if row["file"] == file):
            level = int(row["lod"])
            leaves = levels[level] if level < len(levels) else []
            got = {f"{name}_sha256": _digest16(data) for name, data in leaf_arrays(order, leaves, level).items()}
            got["leaves"] = str(len(leaves))
            if any(row[key] != got[key] for key in row if key not in ("file", "lod")):
                mismatches.append((file, "leaf", level))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_fallout3_wind_and_self_shadow(part: int):
    """Branch and leaf wind arrays of every shipped tree, and fo3/whiteoak01's self-shadow coordinates."""
    rows = _part_of("spt-fo3-wind", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        tree = read_spt(_shipped(file))
        order = GrowthOrder(tree, single_precision=True)
        order.grow(tree.properties[2005])
        weights, matrices = branch_wind_arrays(order, 2, 5)
        got = {-1: (len(weights), _digest16(struct.pack(f"<{len(weights)}f", *weights)), _digest16(matrices))}
        branch_lod_keys(order, [branch_weight(sections, single=True) for sections in order.sections])
        for level, leaves in enumerate(leaf_lods(order)):
            wind = leaf_arrays(order, leaves, level)["wind_weights"]
            indices = bytes(leaf_wind_matrix(leaf, 2, 5) for leaf in leaves)
            got[level] = (len(leaves), _digest16(wind), _digest16(indices))
        for row in (row for row in rows if row["file"] == file):
            want = (int(row["count"]), row["weights_sha256"], row["matrices_sha256"])
            if got.get(int(row["lod"]), (0, _digest16(b""), _digest16(b""))) != want:
                mismatches.append((file, row["lod"]))
    for row in _part_of("spt-fo3-self-shadow", part):
        order, (_, _, levels) = _fallout3_order(_shipped(row["file"]))
        bounds = tree_bounds(order, levels)
        points = [vertex.position for vertex in order.vertices]
        coordinates = self_shadow_coordinates(points, bounds, order.tree.shadow, single=True)
        if _digest16(struct.pack(f"<{len(coordinates)}f", *coordinates)) != row["coordinates_sha256"]:
            mismatches.append((row["file"], "self-shadow"))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_fallout3_leaf_cpu_wind(part: int):
    matrices = [tuple(rounded(value) for value in matrix) for matrix in CHOSEN_WIND_MATRICES]
    rows = _part_of("spt-fo3-leaf-cpu-wind", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        _, (_, _, levels) = _fallout3_order(_shipped(file))
        for row in (row for row in rows if row["file"] == file):
            leaves = levels[int(row["lod"])] if int(row["lod"]) < len(levels) else []
            centres = b"".join(
                struct.pack("<3f", *leaf_centre_in_wind(leaf, matrices, 2, 5, single=True)) for leaf in leaves
            )
            if (str(len(leaves)), _digest16(centres)) != (row["leaves"], row["centres_sha256"]):
                mismatches.append((file, row["lod"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_fallout3_leaf_lighting(part: int):
    lights = [_as_floats(light) for light in ORACLE_LIGHTS]
    rows = _part_of("spt-fo3-leaf-lighting", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        order, (_, _, levels) = _fallout3_order(_shipped(file))
        for row in (row for row in rows if row["file"] == file):
            level = int(row["lod"])
            leaves = levels[level] if level < len(levels) else []
            colours = leaf_arrays(order, leaves, level, lights)["colours"]
            if (str(len(leaves)), _digest16(colours)) != (row["leaves"], row["colours_sha256"]):
                mismatches.append((file, level))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_fallout3_frond_geometry():
    rows = _rows("spt-fo3-fronds")
    grown: dict[tuple[str, str], tuple] = {}
    mismatches = []
    for row in rows:
        key = (row["file"], row["variant"])
        if key not in grown:
            order, _ = _fallout3_order(patch_fronds(_shipped(row["file"]), _frond_variant(row["variant"])))
            grown[key] = frond_geometry(order, frond_lods(order))
        vertices, strips = grown[key]
        indices = strips[int(row["lod"])]
        got = {
            "vertices": str(len(vertices)),
            "indices": str(len(indices)),
            "indices_sha256": _digest16(struct.pack(f"<{len(indices)}H", *indices)),
            "positions_sha256": _vectors16(v.position for v in vertices),
            "normals_sha256": _vectors16(v.normal for v in vertices),
            "binormals_sha256": _vectors16(v.across for v in vertices),
            "tangents_sha256": _vectors16(v.along for v in vertices),
            "texcoords_sha256": _digest16(b"".join(struct.pack("<2f", *v.texcoord) for v in vertices)),
        }
        if any(row[k] != value for k, value in got.items()):
            mismatches.append((*key, row["lod"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_branch_lods_of_every_shipped_tree(part: int):
    rows = _part_of("spt-branch-lods", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        tree = read_spt(_shipped(file))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        weights = [branch_weight(sections) for sections in order.sections]
        first_vertices, count = [], 0
        for level, sections in zip(order.branch_levels, order.sections, strict=True):
            first_vertices.append(count)
            count += len(sections) * (tree.levels[level][6008] + 1)
        chosen = lod_branches(weights, tree.lod, branch_lod_keys(order, weights))
        for row in (row for row in rows if row["file"] == file):
            joined: list[int] = []
            for i in chosen[int(row["lod"])]:
                strip = branch_strip(
                    first_vertices[i], tree.levels[order.branch_levels[i]][6008], len(order.sections[i])
                )
                joined += [joined[-1], strip[0]] if joined else []
                joined += strip
            digest = hashlib.sha256(struct.pack(f"<{len(joined)}H", *joined)).hexdigest()[:16]
            if digest != row["indices_sha256"]:
                mismatches.append((file, row["lod"]))
    assert not mismatches


def _digest16(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:16]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_leaf_lods(part: int):
    """Merging, lighting and every per-leaf array, after the branch LOD key draws."""
    rows = _part_of("spt-leaf-lods", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        tree = read_spt(_shipped(file))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        levels = leaf_lods(order)
        for row in (row for row in rows if row["file"] == file):
            level = int(row["lod"])
            leaves = levels[level] if level < len(levels) else []
            arrays = leaf_arrays(order, leaves, level)
            got = {f"{name}_sha256": _digest16(data) for name, data in arrays.items() if name != "wind_weights"}
            got["leaves"] = str(len(leaves))
            if any(row[key] != value for key, value in got.items()):
                mismatches.append((file, level))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_leaf_wind(part: int):
    rows = _part_of("spt-leaf-wind", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        tree = read_spt(_shipped(file))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        levels = leaf_lods(order)
        for row in (row for row in rows if row["file"] == file):
            leaves = levels[int(row["lod"])] if int(row["lod"]) < len(levels) else []
            weights = leaf_arrays(order, leaves, int(row["lod"]))["wind_weights"]
            matrices = bytes(leaf_wind_matrix(leaf, 2, 5) for leaf in leaves)
            if (_digest16(weights), _digest16(matrices)) != (
                row["weights_sha256"],
                row["matrices_sha256"],
            ):
                mismatches.append((file, row["lod"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize(("table", "single"), [("spt-growth-trace", False), ("spt-fo3-growth-trace", True)])
def test_draws_after_growth(table: str, single: bool):
    """The boxwood's whole trace: growth, branch LOD keys, leaf merges, then one draw per leaf group."""
    file = "obl/shrubms14boxwood.spt"
    traced = [
        (row["kind"], row["level"], row["tag"], row["x_or_low"].lower(), row["high"].lower())
        for row in _rows(table)
        if row["file"] == file
    ]
    tree = read_spt(_shipped(file))
    order = GrowthOrder(tree, single_precision=single)
    order.grow(tree.properties[2005])
    branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
    leaf_lods(order)
    leaf_wind_phases(order)
    assert order.rows == traced


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_lod_choice():
    rows = _rows("spt-lod-choice")
    trees: dict[str, Tree] = {}
    mismatches = []
    for row in rows:
        tree = trees.get(row["file"]) or trees.setdefault(row["file"], read_spt(_shipped(row["file"])))
        level, billboard = _trace_value(row["lod_level"]), row["billboard"] == "1"
        branch, frond = branch_and_frond_choice(tree, level, tree.fronds.get(13009, 1), billboard=billboard)
        leaves = leaf_lod_choice(tree, level, billboard=billboard)
        got = [(str(lod), float_bits(alpha).lower()) for lod, alpha in (branch, frond, *leaves)]
        want = [(row["branch_lod"], row["branch_alpha"]), (row["frond_lod"], row["frond_alpha"])]
        want += [
            (row[f"{k}_leaf_lod"], row[f"{k}_leaf_alpha"]) for k in ("first", "second") if row[f"{k}_leaf_lod"] != ""
        ]
        if got != want:
            mismatches.append((row["file"], row["billboard"], row["lod_level"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_fallout3_lod_choice():
    trees: dict[str, Tree] = {}
    mismatches = []
    for row in _rows("spt-fo3-lod-choice"):
        tree = trees.get(row["file"]) or trees.setdefault(row["file"], read_spt(_shipped(row["file"])))
        level, billboard = _trace_value(row["lod_level"]), row["billboard"] == "1"
        frond_count = tree.fronds.get(13009, 1)
        branch, frond = branch_and_frond_choice(tree, level, frond_count, billboard=billboard, single=True)
        leaves = leaf_lod_choice(tree, level, billboard=billboard, single=True)
        got = [(str(lod), float_bits(alpha).lower()) for lod, alpha in (branch, frond, *leaves)]
        want = [(row["branch_lod"], row["branch_alpha"]), (row["frond_lod"], row["frond_alpha"])]
        want += [
            (row[f"{k}_leaf_lod"], row[f"{k}_leaf_alpha"]) for k in ("first", "second") if row[f"{k}_leaf_lod"] != ""
        ]
        if got != want:
            mismatches.append((row["file"], row["billboard"], row["lod_level"]))
    assert not mismatches


# The oracle's lights (re/libspt_re/spt_oracles.py, CHOSEN_LIGHTS), as floats.
ORACLE_LIGHTS = [
    Light((0.3, 0.5, 0.8), (0.9, 0.8, 0.7), (0.2, 0.3, 0.4), positional=0.0),
    Light((10.0, -5.0, 20.0), (0.5, 0.6, 0.7), (0.1, 0.1, 0.1), attenuation=(1.0, 0.01, 0.001)),
]


def _as_floats(light: Light) -> Light:
    def vector(values: tuple[float, ...]) -> tuple[float, ...]:
        return tuple(rounded(value) for value in values)

    return Light(
        vector(light.position),
        vector(light.diffuse),
        vector(light.specular),
        light.unused,
        light.positional,
        vector(light.attenuation),
    )


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_leaf_lighting(part: int):
    lights = [_as_floats(light) for light in ORACLE_LIGHTS]
    rows = _part_of("spt-leaf-lighting", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        tree = read_spt(_shipped(file))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        levels = leaf_lods(order)
        for row in (row for row in rows if row["file"] == file):
            level = int(row["lod"])
            leaves = levels[level] if level < len(levels) else []
            colours = leaf_arrays(order, leaves, level, lights)["colours"]
            if (str(len(leaves)), _digest16(colours)) != (row["leaves"], row["colours_sha256"]):
                mismatches.append((file, level))
    assert not mismatches


def _frond_variant(text: str) -> dict[int, float]:
    pairs = (item.split("=") for item in text.split(","))
    return {int(tag): float(value) if "." in value else int(value) for tag, value in pairs}


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_wind_strength():
    """The 1011 values in the wind settings, then a run of SetWindStrength calls, for every shipped tree."""
    mismatches = []
    settings = None
    for row in _rows("spt-wind-strength"):
        if row["call"] == "":
            settings = general_wind_settings(read_spt(_shipped(row["file"])))
        else:
            time, strength, previous_strength, previous_phase = (
                rounded(float(row[column])) for column in ("time", "strength", "previous_strength", "previous_phase")
            )
            settings = set_wind_strength(settings, time, strength, previous_strength, previous_phase)
        values = (settings.phase, settings.strength, settings.x, settings.y, settings.rate_y, settings.rate_x)
        expected = tuple(row[column] for column in ("phase", "strength_after", "x", "y", "rate_y", "rate_x"))
        if tuple(float_bits(value) for value in values) != expected:
            mismatches.append((row["file"], row["call"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_fallout3_wind_strength():
    """Fallout 3's SetWindStrength rounds every step."""
    mismatches = []
    settings = None
    for row in _rows("spt-fo3-wind-strength"):
        if row["call"] == "":
            settings = general_wind_settings(read_spt(_shipped(row["file"])), single=True)
        else:
            time, strength, previous_strength, previous_phase = (
                rounded(float(row[column])) for column in ("time", "strength", "previous_strength", "previous_phase")
            )
            settings = set_wind_strength(settings, time, strength, previous_strength, previous_phase, single=True)
        values = (settings.phase, settings.strength, settings.x, settings.y, settings.rate_y, settings.rate_x)
        expected = tuple(row[column] for column in ("phase", "strength_after", "x", "y", "rate_y", "rate_x"))
        if tuple(float_bits(value) for value in values) != expected:
            mismatches.append((row["file"], row["call"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_missing_blocks():
    """A file without 16013, 11000 or 16014 gets the game tree's own defaults; without 22000, the flag
    the last tree left, which in a fresh process is off."""
    rows = _rows("spt-missing-blocks")
    assert rows
    for row in rows:
        tree = read_spt(without_block(_shipped(row["file"]), int(row["removed_block"])))
        assert flare_seed(tree) == int(row["flare_seed"])
        assert tree_wind_level(tree) == int(row["wind_level"])
        assert lod_mode(tree)[1] == rounded(float(row["fade_offset"]))
        if row["removed_block"] == "22000":
            assert int(row["flag_22000"]) == int(row["previous_flag_22000"] or 0)
        else:
            assert int(row["flag_22000"]) == tree.properties[22000]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_fallout3_missing_blocks():
    rows = _rows("spt-fo3-missing-blocks")
    assert rows
    for row in rows:
        data = _shipped(row["file"])
        tree = read_spt(without_block(data, int(row["removed_block"])) if row["removed_block"] else data)
        if row["removed_block"] == "22000":
            tree.properties[22000] = int(row["previous_flag_22000"] or 0)
        assert flare_seed(tree) == int(row["flare_seed"])
        assert lod_mode(tree)[1] == rounded(float(row["fade_offset"]))
        order = GrowthOrder(tree, single_precision=True)
        order.grow(tree.properties[2005])
        assert _floats16(vertex.position for vertex in order.vertices) == row["positions_sha256"]
        weights, _ = branch_wind_arrays(order, 2, 5)
        assert _digest16(struct.pack(f"<{len(weights)}f", *weights)) == row["wind_weights_sha256"], row


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_frond_guides_and_lods():
    """Shipped trees with fronds switched on: each frond LOD's guides, and the branch geometry left."""
    rows = _rows("spt-fronds")
    grown: dict[tuple[str, str], tuple[list, list]] = {}
    mismatches = []
    for row in rows:
        key = (row["file"], row["variant"])
        if key not in grown:
            tree = read_spt(patch_fronds(_shipped(row["file"]), _frond_variant(row["variant"])))
            order = GrowthOrder(tree)
            order.grow(tree.properties[2005])
            branches = [s for s, frond in zip(order.sections, order.fronds_grown, strict=True) if not frond]
            branch_lod_keys(order, [branch_weight(sections) for sections in branches])
            leaf_lods(order)
            grown[key] = (frond_lods(order), order.vertices)
        levels, vertices = grown[key]
        guides = levels[int(row["lod"])]
        values = b"".join(struct.pack("<ffBxxxff", g.length, g.size, g.texture, g.offset, g.weight) for g in guides)
        positions = b"".join(struct.pack("<3f", *vertex.position) for vertex in vertices)
        got = (str(len(guides)), _digest16(values), str(len(vertices)), _digest16(positions))
        want = (row["guides"], row["guides_sha256"], row["branch_vertices"], row["branch_positions_sha256"])
        if got != want:
            mismatches.append((*key, row["lod"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_bounds(part: int):
    rows = _part_of("spt-bounds", part)
    columns = ["min_x", "min_y", "min_z", "max_x", "max_y", "max_z", "radius"]
    mismatches = []
    for row in rows:
        tree = read_spt(_shipped(row["file"]))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        got = [float_bits(value).lower() for value in tree_bounds(order, leaf_lods(order))]
        if got != [row[column].lower() for column in columns]:
            mismatches.append(row["file"])
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_self_shadow_coordinates():
    for row in _rows("spt-self-shadow"):
        tree = read_spt(_shipped(row["file"]))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        bounds = tree_bounds(order, leaf_lods(order))
        points = [vertex.position for vertex in order.vertices]
        coordinates = self_shadow_coordinates(points, bounds, tree.shadow)
        assert len(points) == int(row["vertices"])
        assert _digest16(struct.pack(f"<{len(coordinates)}f", *coordinates)) == row["coordinates_sha256"]


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_branch_wind(part: int):
    mismatches = []
    for row in _part_of("spt-branch-wind", part):
        tree = read_spt(_shipped(row["file"]))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        weights, matrices = branch_wind_arrays(order, 2, 5)
        got = (str(len(weights)), _digest16(struct.pack(f"<{len(weights)}f", *weights)), _digest16(matrices))
        if got != (row["vertices"], row["weights_sha256"], row["matrices_sha256"]):
            mismatches.append(row["file"])
    assert not mismatches


def _vectors16(vectors) -> str:
    return _digest16(b"".join(struct.pack("<3f", *(x87(c) for c in v)) for v in vectors))


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
def test_frond_geometry():
    """Blades and extrusions: vertex arrays and each frond LOD's strip."""
    rows = _rows("spt-fronds")
    grown: dict[tuple[str, str], tuple] = {}
    mismatches = []
    for row in rows:
        key = (row["file"], row["variant"])
        if key not in grown:
            tree = read_spt(patch_fronds(_shipped(row["file"]), _frond_variant(row["variant"])))
            order = GrowthOrder(tree)
            order.grow(tree.properties[2005])
            branches = [s for s, frond in zip(order.sections, order.fronds_grown, strict=True) if not frond]
            branch_lod_keys(order, [branch_weight(sections) for sections in branches])
            leaf_lods(order)
            grown[key] = frond_geometry(order, frond_lods(order))
        vertices, strips = grown[key]
        indices = strips[int(row["lod"])]
        got = {
            "vertices": str(len(vertices)),
            "indices": str(len(indices)),
            "indices_sha256": _digest16(struct.pack(f"<{len(indices)}H", *indices)),
            "positions_sha256": _vectors16(v.position for v in vertices),
            "normals_sha256": _vectors16(v.normal for v in vertices),
            "binormals_sha256": _vectors16(v.across for v in vertices),
            "tangents_sha256": _vectors16(v.along for v in vertices),
            "texcoords_sha256": _digest16(b"".join(struct.pack("<2f", *v.texcoord) for v in vertices)),
            "colours_sha256": _digest16(b"\xff" * 4 * len(vertices)),
        }
        if any(row[k] != value for k, value in got.items()):
            mismatches.append((*key, row["lod"]))
    assert not mismatches


@pytest.mark.skipif(not SPT_DIR, reason="set LIBSPT_SPT_DIR to a folder with <game>/trees/*.spt from your games")
@pytest.mark.parametrize("part", range(PARTS))
def test_every_shipped_tree_leaf_cpu_wind(part: int):
    matrices = [tuple(rounded(value) for value in matrix) for matrix in CHOSEN_WIND_MATRICES]
    rows = _part_of("spt-leaf-cpu-wind", part)
    mismatches = []
    for file in sorted({row["file"] for row in rows}):
        tree = read_spt(_shipped(file))
        order = GrowthOrder(tree)
        order.grow(tree.properties[2005])
        branch_lod_keys(order, [branch_weight(sections) for sections in order.sections])
        levels = leaf_lods(order)
        for row in (row for row in rows if row["file"] == file):
            leaves = levels[int(row["lod"])] if int(row["lod"]) < len(levels) else []
            centres = b"".join(struct.pack("<3f", *leaf_centre_in_wind(leaf, matrices, 2, 5)) for leaf in leaves)
            if (str(len(leaves)), _digest16(centres)) != (row["leaves"], row["centres_sha256"]):
                mismatches.append((file, row["lod"]))
    assert not mismatches
