# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Turn a camera around made-up trees, and record the billboards the library itself would draw (10003).

    uv run --project re spt-library-billboard-oracles [--sweep <cameras per tree>]

The sweep writes nothing: it compares billboard_model with both games on random cameras. notes/unread-fields.md
says what each address is.
"""

from __future__ import annotations

import argparse
import math
import random
import struct
from collections.abc import Iterator, Sequence
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass

from libspt_re.billboard_model import Shape, facing_corners, flat_alpha, flat_corners, tree_alpha, views_shown
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.made_up import edited, made_up_file, valued
from libspt_re.made_up_extras import GAMES, _bits, _global_map
from libspt_re.malformed import JUNK, Tree
from libspt_re.oracle import write_cases
from libspt_re.unread_fields import (
    BILLBOARD,
    FLAT_BILLBOARD,
    GEOMETRY_BILLBOARD,
    PROCESSES,
    SECOND_BILLBOARD,
    VIEW_COUNT,
    numbered_quads,
)

SET_CAMERA = {"oblivion": 0x0078D140, "fallout3": 0x00C66180}  # cdecl (position, direction)
MOST_VIEWS = 16
ASK_FOR = {"blend": 0, "nearest": 0x20, "one": 0x10}
TINY = 2.0**-20
JUST_OVER_1 = 1 + 2.0**-23

Vector = tuple[float, ...]
Row = list[object]


@dataclass(frozen=True)
class TreeSettings:
    size: float  # 2006
    seed: int
    mode: int = 1
    fade_width: float = 0.08
    fade_exponent: float = 1.5
    fade_offset: float = 0.0
    lods: int = 3


TREES = (
    TreeSettings(20.0, 1),
    TreeSettings(7.5, 11, fade_exponent=0.7, fade_width=0.07, lods=4),
    TreeSettings(83.0, 12, fade_exponent=1.0, lods=1),
    TreeSettings(41.25, 13, mode=2, fade_exponent=2.5, lods=2),
    TreeSettings(20.0, 14, mode=0, fade_offset=0.25),
    TreeSettings(333.0, 15, mode=3, fade_offset=-0.5, fade_exponent=0.5),
    TreeSettings(3.0, 16, fade_offset=0.75, fade_width=0.3, lods=1),
    TreeSettings(20.0, 17, fade_exponent=0.0),
)


@dataclass(frozen=True)
class Camera:
    direction: Vector
    level: float = 0.0
    views: int = 0
    ask_for: str = "blend"


@dataclass(frozen=True)
class Handed:
    corners: str
    alpha: str
    view: str


class TurnedTree:
    """A tree in the running game, with as many quads as there can be views."""

    def __init__(self, game: str, settings: TreeSettings) -> None:
        made = made_up_file()
        data = edited(
            made.data,
            (
                made.replaced("1002/2006", valued(2006, settings.size)),
                made.replaced("9000/9002", valued(9002, settings.mode)),
                made.replaced("9000/9003", valued(9003, settings.fade_width)),
                made.replaced("9000/9004", valued(9004, settings.fade_exponent)),
                made.replaced("9005/9011", valued(9011, settings.lods)),
                made.replaced("16014", valued(16014, settings.fade_offset)),
                made.replaced("10000/10003", valued(10003, numbered_quads(MOST_VIEWS))),
                made.after("10000", _global_map(valued(20003, 1) + valued(20004, 1))),
            ),
        )
        self.game, self.tree = game, Tree(game, JUNK[0])
        self.emu = self.tree.emu
        if (self.tree.load(data), self.tree.grow(settings.seed)) != ("ok", "ok"):
            raise ValueError(f"{settings}: the tree doesn't grow")
        self.given, self.out = self.emu.alloc(32), self.emu.alloc(self.tree.code.GEOMETRY_OUT_SIZE)
        self.moves = 0
        self.emu.write(self.tree.code.BILLBOARD_IS_A_LOD, b"\x01")
        bounds = struct.unpack("<7f", self.emu.read(self.emu.r32(self.tree.tree + self.tree.code.TREE_BOUNDS), 28))
        self.shape = Shape(
            bounds[:6],
            bounds[6],
            settings.lods,
            settings.mode,
            _single(settings.fade_width),
            _single(settings.fade_exponent),
            _single(settings.fade_offset),
        )

    def look(self, camera: Camera) -> list[Handed | None]:
        """What the library hands out: the billboard, the second view and the flat one."""
        emu, code = self.emu, self.tree.code
        self.moves += 1  # the same camera again would be ignored, and -0 is the same as 0
        emu.write(self.given, struct.pack("<6f", self.moves, 0.0, 0.0, *camera.direction))
        emu.call(SET_CAMERA[self.game], self.given, self.given + 12)
        emu.write(self.tree.tree + VIEW_COUNT, struct.pack("<H", camera.views))
        emu.write(emu.r32(self.tree.tree) + code.LOD_LEVEL, struct.pack("<f", camera.level))
        emu.write(self.out, bytes(code.GEOMETRY_OUT_SIZE))
        parts = GEOMETRY_BILLBOARD | ASK_FOR[camera.ask_for]
        emu.call(code.GET_GEOMETRY, self.out, parts, -1, -1, -1, ecx=self.tree.tree)
        return [self._handed(at) for at in (BILLBOARD, SECOND_BILLBOARD, FLAT_BILLBOARD)]

    def _handed(self, at: int) -> Handed | None:
        drawn, quad, corners, alpha = struct.unpack("<B3xII4s", self.emu.read(self.out + at, 16))
        if not drawn:
            return None
        values = struct.unpack("<12f", self.emu.read(corners, 48))
        first_number = struct.unpack("<f", self.emu.read(quad, 4))[0]
        return Handed(" ".join(map(_bits, values)), alpha[::-1].hex(), str(int(first_number) - 1))


def _single(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def expected(shape: Shape, camera: Camera, *, single: bool) -> list[Handed | None]:
    alpha = tree_alpha(shape, camera.level, single=single)
    if alpha is None:
        return [None, None, None]
    corners = " ".join(map(_bits, facing_corners(shape, camera.direction)))
    flat = Handed(
        " ".join(map(_bits, flat_corners(shape, single=single))),
        _bits(flat_alpha(camera.direction, single=single)),
        str(MOST_VIEWS - 1),
    )
    if camera.views == 0 or camera.ask_for == "one":
        return [Handed(corners, _bits(alpha), "0"), None, flat]
    shown = views_shown(
        shape, camera.direction, camera.views, alpha, nearest_only=camera.ask_for == "nearest", single=single
    )
    found: list[Handed | None] = [Handed(corners, _bits(view.alpha), str(view.view)) for view in shown]
    return [*found, *[None] * (2 - len(found)), flat]


def _direction(around: float, rise: float) -> Vector:
    """A unit vector, in degrees."""
    turn, up = math.radians(around), math.radians(rise)
    return tuple(_single(x) for x in (math.cos(turn) * math.cos(up), math.sin(turn) * math.cos(up), math.sin(up)))


STRAIGHT = tuple((x, y, z) for z in (1.0, -1.0) for x in (0.0, -0.0) for y in (0.0, -0.0))
AXES = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (-1.0, 0.0, 0.0), (0.0, -1.0, 0.0), (1.0, -0.0, 0.0), (-1.0, -0.0, 0.0))
RISES = (-90.0, -45.0, 0.0, 29.0, 30.0, 31.0, 45.0, 59.0, 60.0, 61.0, 89.0)


def _chosen_cameras(settings: TreeSettings) -> Iterator[Camera]:
    for direction in (*STRAIGHT, *AXES):
        yield Camera(direction)
        for views, ask_for in ((1, "blend"), (4, "blend"), (4, "nearest"), (5, "blend")):
            yield Camera(direction, views=views, ask_for=ask_for)
    yield from (Camera(_direction(200.0, rise)) for rise in RISES)
    yield Camera(_direction(70.0, 10.0), views=4, ask_for="one")
    yield Camera((3.0, 4.0, 0.5), views=4)
    yield Camera((TINY, -TINY, 1.0), views=4)
    yield from (Camera((0.6, 0.0, z), views=4) for z in (JUST_OVER_1, -JUST_OVER_1))
    yield Camera((0.0, 0.0, 0.0), views=4)
    fading_to_last = 1 - settings.lods / (settings.lods + 1)
    for step in (-1.0, -0.6, -0.2, 0.0, 0.2, 0.6, 1.0):
        level = min(max(fading_to_last + step * settings.fade_width, 0.0), 1.0)
        yield Camera(_direction(125.0, 20.0), _single(level))
        yield Camera(_direction(125.0, 20.0), _single(level), 4)
        yield Camera(_direction(125.0, 20.0), _single(level), 4, "nearest")


def _random_cameras(settings: TreeSettings, count: int, seed: int) -> Iterator[Camera]:
    generator = random.Random(seed * 1000 + settings.seed)
    fading_to_last = 1 - settings.lods / (settings.lods + 1)
    for _ in range(count):
        views = generator.choice((0, 1, 2, 3, 4, 5, 6, 7, 8, 12, MOST_VIEWS))
        around = generator.uniform(-180, 180)
        if views > 1 and generator.random() < 0.3:  # a view's own direction, or halfway between two
            around = 180 + 360 * generator.randrange(2 * views) / (2 * (views - 1))
        level = generator.choice(
            (0.0, generator.uniform(0, 1), fading_to_last + generator.uniform(-1.2, 1.2) * settings.fade_width)
        )
        yield Camera(
            _direction(around, math.degrees(math.asin(generator.uniform(-1, 1)))),
            _single(min(max(level, 0.0), 1.0)),
            views,
            generator.choice(("blend", "blend", "nearest", "one")),
        )


BOX = [f"{end}_{axis}" for end in ("min", "max") for axis in "xyz"]
COLUMNS = [*BOX, "diameter", "9011", "9002", "9003", "9004", "16014", "lod_level"]
COLUMNS += ["direction_x", "direction_y", "direction_z", "views", "ask_for"]
COLUMNS += [f"{which}{part}" for which in ("", "second_") for part in ("view", "corners", "alpha")]
COLUMNS += ["flat_corners", "flat_alpha"]
RANDOM_ROWS = 40


def _inputs(shape: Shape, camera: Camera) -> Row:
    fields = [*map(_bits, (*shape.box, shape.diameter)), shape.lods, shape.mode]
    fields += map(_bits, (shape.fade_width, shape.fade_exponent, shape.fade_offset, camera.level, *camera.direction))
    return [*fields, camera.views, camera.ask_for]


def _outputs(handed: Sequence[Handed | None]) -> Row:
    facing, second, flat = handed
    found: Row = []
    for one in (facing, second):
        found += [one.view, one.corners, one.alpha] if one else ["", "", ""]
    return [*found, flat.corners, flat.alpha] if flat else [*found, "", ""]


def _rows(job: tuple[str, TreeSettings]) -> list[Row]:
    game, settings = job
    turned = TurnedTree(game, settings)
    cameras = [*_random_cameras(settings, RANDOM_ROWS, 1)]
    if settings in (TREES[0], TREES[3]):
        cameras = [*_chosen_cameras(settings), *cameras]
    return [[*_inputs(turned.shape, camera), *_outputs(turned.look(camera))] for camera in cameras]


def _sweep(job: tuple[str, TreeSettings, int]) -> list[str]:
    game, settings, count = job
    turned = TurnedTree(game, settings)
    different = []
    for camera in (*_chosen_cameras(settings), *_random_cameras(settings, count, 2)):
        got, want = turned.look(camera), expected(turned.shape, camera, single=game == "fallout3")
        if got != want:
            different.append(f"{game} {settings} {camera}\n  game  {got}\n  model {want}")
    return different


def _sweep_trees(count: int) -> list[TreeSettings]:
    generator = random.Random(41)
    return [
        TreeSettings(
            round(10 ** generator.uniform(0, 3), 3),
            generator.randrange(2, 10**6),
            generator.choice((0, 1, 2, 3)),
            round(generator.uniform(0.01, 0.4), 3),
            round(generator.uniform(0.2, 4), 3),
            generator.choice((0.0, round(generator.uniform(-1, 0.9), 3))),
            generator.randrange(1, 6),
        )
        for _ in range(count)
    ]


SWEPT_TREES = 60


def sweep(cameras: int, trees: Sequence[TreeSettings]) -> list[str]:
    jobs = [(game, settings, cameras) for game in GAMES for settings in trees]
    with ProcessPoolExecutor(PROCESSES) as pool:
        return [line for lines in pool.map(_sweep, jobs) for line in lines]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sweep", type=int, help="compare the model with this many random cameras per tree")
    arguments = parser.parse_args()
    if arguments.sweep is not None:
        trees = [*TREES, *_sweep_trees(SWEPT_TREES)]
        different = sweep(arguments.sweep, trees)
        chosen = sum(len([*_chosen_cameras(settings)]) for settings in trees)
        print("\n".join(different[:20]))
        print(f"{len(GAMES) * (chosen + arguments.sweep * len(trees))} cameras, {len(different)} different")
        return
    with ProcessPoolExecutor(PROCESSES) as pool:
        for game, prefix in GAMES.items():
            rows = [row for found in pool.map(_rows, [(game, settings) for settings in TREES]) for row in found]
            sha256 = (GameExe.locate() if game == "oblivion" else locate_fallout3()).sha256
            name = f"{prefix}-camera-billboards"
            source = f"re/libspt_re/library_billboards.py ({name})"
            written = write_cases(name, generator=source, exe_sha256=sha256, columns=COLUMNS, rows=rows)
            print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
