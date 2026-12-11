# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Work out the .spt tag layout from the files alone.

Assumes only that a file is a sequence of (32-bit tag, value) pairs. For every
file it finds which value sizes account for every byte, then keeps, for each
tag, the one size that works in all files. Prints a survey of every tag.

    uv run --project re spt-layout <directory with .spt files> [...]
"""

import argparse
import json
import math
import struct
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass, field
from pathlib import Path

TAG_RANGE = range(1000, 30000)
MAX_STRING = 4096
PRINTABLE = set(range(0x20, 0x7F)) | {0x09, 0x0A, 0x0D}

# Value shapes tried for a tag, by name. A fixed shape is its size in bytes; a
# counted shape is a u32 count followed by count items of the given size.
FIXED = {
    "none": 0,
    "byte": 1,
    "word": 4,
    "vec2": 8,
    "vec3": 12,
    "vec4": 16,
    "floats5": 20,
    "floats6": 24,
    "floats8": 32,
    "floats13": 52,
}
COUNTED = {"string": 1, "list4": 4, "list8": 8, "list12": 12, "list32": 32}


def value_size(data: bytes, offset: int, shape: str) -> int | None:
    if shape in FIXED:
        return FIXED[shape]
    if offset + 4 > len(data):
        return None
    count = struct.unpack_from("<I", data, offset)[0]
    item = COUNTED[shape]
    if shape == "string":
        if count > MAX_STRING or not set(data[offset + 4 : offset + 4 + count]) <= PRINTABLE:
            return None
    elif count > len(data) // item:
        return None
    return 4 + count * item


def tag_at(data: bytes, offset: int) -> int | None:
    if offset + 4 > len(data):
        return None
    tag = struct.unpack_from("<i", data, offset)[0]
    return tag if tag in TAG_RANGE else None


@dataclass
class Parse:
    """The one reading of a file: (offset, tag, shape) per field."""

    fields: list[tuple[int, int, str]]


ALL_SHAPES = frozenset(FIXED) | frozenset(COUNTED)


def readings(
    data: bytes, allowed: dict[int, set[str]], *, closed: bool = False
) -> tuple[list[int], list[dict[str, int]]]:
    """Count the complete readings from each offset to the end, and the choices that lead to one."""
    end = len(data)
    count = [0] * (end + 1)
    count[end] = 1
    choices: list[dict[str, int]] = [{} for _ in range(end + 1)]
    for offset in range(end - 4, -1, -1):
        tag = tag_at(data, offset)
        if tag is None:
            continue
        for shape in allowed.get(tag, frozenset() if closed else ALL_SHAPES):
            size = value_size(data, offset + 4, shape)
            if size is None or offset + 4 + size > end or count[offset + 4 + size] == 0:
                continue
            choices[offset][shape] = offset + 4 + size
            count[offset] += count[offset + 4 + size]
    return count, choices


def shapes_on_paths(data: bytes, allowed: dict[int, set[str]], *, closed: bool = False) -> dict[int, set[str]] | None:
    """Every shape each tag takes on some complete reading of the file, or None if there is none."""
    count, choices = readings(data, allowed, closed=closed)
    if count[0] == 0:
        return None
    used: dict[int, set[str]] = defaultdict(set)
    frontier, seen = [0], {0}
    while frontier:
        offset = frontier.pop()
        if offset == len(data):
            continue
        tag = tag_at(data, offset)
        for shape, following in choices[offset].items():
            used[tag].add(shape)
            if following not in seen:
                seen.add(following)
                frontier.append(following)
    return used


def unique_parse(data: bytes, allowed: dict[int, set[str]]) -> Parse | None:
    count, choices = readings(data, allowed, closed=True)
    if count[0] != 1:
        return None
    fields, offset = [], 0
    while offset < len(data):
        (shape, following), *_ = choices[offset].items()
        fields.append((offset, tag_at(data, offset), shape))
        offset = following
    return Parse(fields)


def workable_shapes(files: dict[Path, bytes], allowed: dict[int, set[str]], tag: int) -> set[str]:
    """Shapes the files allow for one tag while every other tag keeps its shape."""
    freed = {other: shapes for other, shapes in allowed.items() if other != tag} | {tag: set(ALL_SHAPES)}
    common: set[str] | None = None
    for data in files.values():
        used = shapes_on_paths(data, freed, closed=True)
        if used is None:
            return set()
        if tag in used:
            common = used[tag] if common is None else common & used[tag]
    return common or set()


def check_each_tag(files: dict[Path, bytes], allowed: dict[int, set[str]]) -> dict[int, set[str]]:
    return {tag: workable_shapes(files, allowed, tag) for tag in sorted(allowed)}


@dataclass
class TagStats:
    shape: str
    files: int = 0
    per_file: Counter = field(default_factory=Counter)
    values: list = field(default_factory=list)


def word_kind(values: list[bytes]) -> str:
    floats = [struct.unpack("<f", value)[0] for value in values]
    ints = [struct.unpack("<i", value)[0] for value in values]
    plausible_float = all(math.isfinite(x) and (x == 0 or 1e-6 < abs(x) < 1e7) for x in floats)
    small_int = all(-(2**20) < x < 2**20 for x in ints)
    if small_int and not all(x == 0 for x in ints):
        return "int32"
    return "float32" if plausible_float else "int32"


def summarize(stats: TagStats) -> str:
    values = stats.values
    if stats.shape == "none":
        return ""
    if stats.shape == "byte":
        return "values " + ", ".join(str(v) for v in sorted(set(values)))
    if stats.shape == "word":
        kind = word_kind(values)
        fmt = "<f" if kind == "float32" else "<i"
        numbers = [struct.unpack(fmt, value)[0] for value in values]
        return f"{kind}, {min(numbers):.6g} to {max(numbers):.6g}, {len(set(numbers))} distinct"
    if stats.shape in {"vec2", "vec3", "vec4"} or stats.shape.startswith("floats"):
        n = FIXED[stats.shape] // 4
        vectors = [struct.unpack(f"<{n}f", value) for value in values]
        lows = [min(v[i] for v in vectors) for i in range(n)]
        highs = [max(v[i] for v in vectors) for i in range(n)]
        return "floats, " + ", ".join(f"[{lo:.3g}, {hi:.3g}]" for lo, hi in zip(lows, highs, strict=True))
    if stats.shape == "string":
        texts = [value.decode("latin-1") for value in values]
        heads = Counter(text.split(" ", 1)[0] if " " in text else text[:24] for text in texts)
        lengths = [len(text) for text in texts]
        return f"lengths {min(lengths)} to {max(lengths)}; starts {dict(heads.most_common(3))}"
    counts = [struct.unpack_from("<I", value)[0] for value in values]
    return f"counts {min(counts)} to {max(counts)}"


def survey(files: dict[Path, bytes], allowed: dict[int, set[str]]) -> tuple[dict[int, TagStats], list[str]]:
    stats: dict[int, TagStats] = {}
    problems = []
    for path, data in sorted(files.items()):
        parse = unique_parse(data, allowed)
        if parse is None:
            problems.append(f"{path}: no unique reading")
            continue
        seen_here: Counter = Counter()
        for offset, tag, shape in parse.fields:
            entry = stats.setdefault(tag, TagStats(shape))
            seen_here[tag] += 1
            size = value_size(data, offset + 4, shape)
            entry.values.append(
                data[offset + 4 : offset + 4 + size][4:] if shape == "string" else data[offset + 4 : offset + 4 + size]
            )
        for tag, n in seen_here.items():
            stats[tag].files += 1
            stats[tag].per_file[n] += 1
    return stats, problems


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--shapes", type=Path, required=True, help="JSON: tag -> shape, the layout to check")
    parser.add_argument("directories", nargs="+", type=Path)
    arguments = parser.parse_args()
    files = {
        path: path.read_bytes()
        for directory in arguments.directories
        for path in sorted(directory.rglob("*"))
        if path.suffix.lower() == ".spt"
    }
    allowed = {int(tag): {shape} for tag, shape in json.loads(arguments.shapes.read_text()).items()}
    failures = 0
    for path, data in files.items():
        count, _ = readings(data, allowed, closed=True)
        if count[0] != 1:
            failures += 1
            print(f"READINGS {count[0]} {path}")
    print(f"{len(files) - failures} of {len(files)} files have exactly one reading under the layout")
    stats, problems = survey(files, allowed)
    for problem in problems:
        print(f"PROBLEM {problem}")
    print("| Tag | Shape | Files | Per file | Forced by the files | Values |")
    print("|---|---|---|---|---|---|")
    for tag in sorted(stats):
        entry = stats[tag]
        workable = workable_shapes(files, allowed, tag)
        forced = "yes" if workable == allowed[tag] else "no: also " + ", ".join(sorted(workable - allowed[tag]))
        per_file = ", ".join(str(n) for n in sorted(entry.per_file))
        print(f"| {tag} | {entry.shape} | {entry.files} | {per_file} | {forced} | {summarize(entry)} |")
    unused = sorted(set(allowed) - set(stats))
    print(f"tags in the layout that no file uses: {unused}")
    sys.exit(1 if failures or problems else 0)
