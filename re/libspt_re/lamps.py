# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Fade lamps with distance, and sort the lamps of an object, with both games' code.

    uv run --project re spt-lamp-oracles

notes/tree-lighting.md says what each address is.
"""

from __future__ import annotations

import random
import struct
from abc import ABC, abstractmethod
from collections.abc import Sequence

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases

Rows = list[list[Value]]
Vector = tuple[float, float, float]
Sphere = tuple[float, float, float, float]

OFF = 0xFF
FIRST_PLANE, PLANES_IN_USE = 0x2C, 0x8C
CAMERA_OF_VIEW = 0xC
SOME_OTHER_CLASS = 0x10

FADE_COLUMNS = ("start", "end", "camera_x", "camera_y", "camera_z", "x", "y", "z", "radius", "lit", "fade")
VIEW_COLUMNS = ("plane_x", "plane_y", "plane_z", "plane_distance", "x", "y", "z", "radius", "lit")
ORDER_COLUMNS = (
    *("object", "object_x", "object_y", "object_z", "object_radius"),
    *("added", "x", "y", "z", "radius", "brightness", "reaches", "place"),
)


def _floats(*values: float) -> bytes:
    return struct.pack(f"<{len(values)}f", *values)


def _block(emu: Emu, size: int = 0x240) -> int:
    address = emu.alloc(size)
    emu.write(address, bytes(size))
    return address


class Lamps(ABC):
    """A game's code for lamps, with lamps, an object and a camera that exist only in the emulator."""

    light, position, radius, colour = 0x0, 0x0, 0x0, 0x0
    fade_now, parts_on_screen = 0x0, 0x0
    update_lamp = 0x0
    fade_start, fade_end = 0x0, 0x0
    class_slot = 0x0

    def __init__(self, exe: GameExe) -> None:
        self.emu = emu = Emu.from_exe(exe)
        self.view, self.camera = _block(emu), _block(emu)
        emu.w32(self.view + CAMERA_OF_VIEW, self.camera)
        self.light_class = _block(emu)
        which_class = _block(emu, 0x10)
        emu.w32(self.light_class + self.class_slot, which_class)
        emu.replace_function(which_class, lambda _emu: (SOME_OTHER_CLASS, 0))

    def lamp(self, sphere: Sphere, brightness: float = 1.0) -> int:
        emu = self.emu
        in_scene, light = _block(emu), _block(emu)
        emu.w32(in_scene + self.light, light)
        emu.w32(light, self.light_class)
        emu.w32(light + 4, 1000)
        emu.write(light + self.position, _floats(*sphere[:3]))
        emu.wf32(light + self.radius, sphere[3])
        emu.write(light + self.colour, _floats(brightness, brightness, brightness))
        return in_scene

    def _look(self, lamp: int) -> tuple[int, float]:
        emu = self.emu
        emu.call(self.update_lamp, self.view, ecx=lamp)
        parts = struct.unpack("<H", emu.read(lamp + self.parts_on_screen, 2))[0]
        return int(parts != OFF), emu.rf32(lamp + self.fade_now)

    def fade(self, start: float, end: float, camera: Vector, sphere: Sphere) -> tuple[int, float]:
        emu = self.emu
        emu.wf32(self.fade_start, start)
        emu.wf32(self.fade_end, end)
        emu.write(self.camera + self.position, _floats(*camera))
        emu.w32(self.view + PLANES_IN_USE, 0)
        return self._look(self.lamp(sphere))

    def on_screen(self, plane: Sphere, sphere: Sphere) -> int:
        """With only one side of the view in use, whose inside is where the plane's normal points."""
        emu = self.emu
        emu.wf32(self.fade_end, 0.0)
        emu.write(self.view + FIRST_PLANE, _floats(*plane))
        emu.w32(self.view + PLANES_IN_USE, 1)
        return self._look(self.lamp(sphere))[0]

    @abstractmethod
    def reaches(self, lamp: int, bound: Sphere) -> bool: ...

    @abstractmethod
    def sort(self, lamps: Sequence[int], bound: Sphere) -> list[int]: ...

    def _sphere(self, sphere: Sphere) -> int:
        address = _block(self.emu, 16)
        self.emu.write(address, _floats(*sphere))
        return address

    def _walk(self, node: int) -> list[int]:
        found = []
        while node:
            found.append(self.emu.r32(node + 8))
            node = self.emu.r32(node)
        return found


class OblivionLamps(Lamps):
    light, position, radius, colour = 0x100, 0x88, 0xF8, 0xEC
    fade_now, parts_on_screen = 0xD4, 0x118
    update_lamp = 0x007D6390
    fade_start, fade_end = 0x00B4307C, 0x00B43080
    class_slot = 4
    REACHES, ADD_TO_OBJECT, PREPARE_RENDERER = 0x007D2EA0, 0x007EE330, 0x007B7650
    OBJECT_BOUND, OBJECT_LAMPS = 0x20, 0x6C

    def __init__(self, exe: GameExe) -> None:
        super().__init__(exe)
        emu = self.emu
        emu.replace_function(self.PREPARE_RENDERER, lambda _emu: (0, 0))
        emu.hook_import("KERNEL32.dll!InterlockedIncrement", lambda _emu: (1000, 1))
        emu.hook_import("KERNEL32.dll!InterlockedDecrement", lambda _emu: (1000, 1))
        self.list_class, new_node = _block(emu), _block(emu, 0x10)
        emu.w32(self.list_class + 4, new_node)
        emu.replace_function(new_node, lambda emu: (_block(emu, 0x10), 0))

    def reaches(self, lamp: int, bound: Sphere) -> bool:
        emu = self.emu
        placed = _block(emu)
        emu.write(placed + self.OBJECT_BOUND, _floats(*bound))
        return bool(emu.call(self.REACHES, placed, emu.r32(lamp + self.light), ecx=lamp) & 0xFF)

    def sort(self, lamps: Sequence[int], bound: Sphere) -> list[int]:
        emu = self.emu
        shader_property = _block(emu)
        emu.w32(shader_property + self.OBJECT_LAMPS, self.list_class)
        for lamp in lamps:
            emu.call(self.ADD_TO_OBJECT, lamp, self._sphere(bound), ecx=shader_property)
        return self._walk(emu.r32(shader_property + self.OBJECT_LAMPS + 4))


class Fallout3Lamps(Lamps):
    light, position, radius, colour = 0xF8, 0x8C, 0xE0, 0xD4
    fade_now, parts_on_screen = 0xD0, 0x110
    update_lamp = 0x00BC6490
    fade_start, fade_end = 0x0131A3F0, 0x0131A3F4
    class_slot = 8
    REACHES, SORT, ACCUMULATOR = 0x00BC70D0, 0x00B7D200, 0x00B68BA0
    SCENE, OBJECT_LAMPS = 0x0131A390, 0x60

    def __init__(self, exe: GameExe) -> None:
        super().__init__(exe)
        emu = self.emu
        without_camera = _block(emu)
        emu.replace_function(self.ACCUMULATOR, lambda _emu: (without_camera, 0))
        emu.w32(self.SCENE, _block(emu))

    def reaches(self, lamp: int, bound: Sphere) -> bool:
        emu = self.emu
        return bool(emu.call(self.REACHES, self._sphere(bound), emu.r32(lamp + self.light), 1.0, ecx=lamp) & 0xFF)

    def sort(self, lamps: Sequence[int], bound: Sphere) -> list[int]:
        emu = self.emu
        shader_property = _block(emu)
        nodes = [_block(emu, 0x10) for _ in lamps]
        for node, lamp, before, after in zip(nodes, lamps, [0, *nodes], [*nodes[1:], 0], strict=False):
            emu.write(node, struct.pack("<3I", after, before, lamp))
        emu.write(shader_property + self.OBJECT_LAMPS, struct.pack("<2I", nodes[0], nodes[-1]))
        emu.call(self.SORT, self._sphere(bound), ecx=shader_property)
        return self._walk(emu.r32(shader_property + self.OBJECT_LAMPS))


def fade_rows(game: Lamps) -> Rows:
    rng = random.Random(20270102)
    chosen: list[tuple[float, float, Vector, Sphere]] = [
        (1000.0, 1500.0, (0.0, 0.0, 0.0), (distance, 0.0, 0.0, 512.0))
        for distance in (0.0, 512.0, 1511.0, 1512.0, 1512.5, 1762.0, 2011.0, 2012.0, 2012.5, 9000.0)
    ]
    chosen += [(0.0, 0.0, (0.0, 0.0, 0.0), (distance, 0.0, 0.0, 100.0)) for distance in (0.0, 5000.0, 90000.0)]
    for _ in range(60):
        start = float(rng.randrange(100, 3500))
        camera = (float(rng.randrange(-4000, 4000)), float(rng.randrange(-4000, 4000)), float(rng.randrange(0, 900)))
        place = (float(rng.randrange(-4000, 4000)), float(rng.randrange(-4000, 4000)), float(rng.randrange(0, 900)))
        chosen.append((start, start + rng.randrange(1, 3000), camera, (*place, float(rng.randrange(50, 3000)))))
    return [[start, end, *camera, *lamp, *game.fade(start, end, camera, lamp)] for start, end, camera, lamp in chosen]


def view_rows(game: Lamps) -> Rows:
    rows: Rows = []
    for plane in ((1.0, 0.0, 0.0, 100.0), (0.0, -1.0, 0.0, 0.0), (0.0, 0.6000000238418579, 0.800000011920929, -50.0)):
        for inside in (-501.0, -500.0, -499.0, 0.0, 499.0, 2000.0):
            centre = [axis * (plane[3] + inside) for axis in plane[:3]]
            x, y, z = struct.unpack("<3f", _floats(*centre))
            rows.append([*plane, x, y, z, 500.0, game.on_screen(plane, (x, y, z, 500.0))])
    return rows


def order_rows(game: Lamps) -> Rows:
    rng = random.Random(20270103)
    rows: Rows = []
    for number in range(40):
        bound = (*(float(rng.randrange(-500, 500)) for _ in range(3)), float(rng.randrange(40, 1500)))
        spheres = [
            (*(float(rng.randrange(-2500, 2500)) for _ in range(3)), float(rng.randrange(100, 2500)))
            for _ in range(rng.randrange(2, 7))
        ]
        if number < 5:
            spheres[1] = spheres[0]
        brightness = [float(rng.randrange(1, 9)) / 8 for _ in spheres]
        lamps = [game.lamp(sphere, light) for sphere, light in zip(spheres, brightness, strict=True)]
        order = game.sort(lamps, bound)
        rows += [
            [number, *bound, added, *sphere, light, int(game.reaches(lamp, bound)), order.index(lamp)]
            for added, (lamp, sphere, light) in enumerate(zip(lamps, spheres, brightness, strict=True))
        ]
    return rows


def main() -> None:
    for prefix, exe, game_lamps in (
        ("spt", GameExe.locate(), OblivionLamps),
        ("spt-fo3", locate_fallout3(), Fallout3Lamps),
    ):
        for subject, source, columns in (
            ("lamp-fade", fade_rows, FADE_COLUMNS),
            ("lamp-view", view_rows, VIEW_COLUMNS),
            ("lamp-order", order_rows, ORDER_COLUMNS),
        ):
            rows = source(game_lamps(exe))
            generator = f"re/libspt_re/lamps.py ({source.__name__})"
            written = write_cases(
                f"{prefix}-{subject}", generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows
            )
            print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
