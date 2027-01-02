# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Fade the highlights of Fallout 3's branches with distance, and drop pixels of its fading trees.

    uv run --project re spt-fo3-highlight-oracles

notes/tree-lighting.md says what each address is.
"""

from __future__ import annotations

import itertools
import random
import struct
from collections.abc import Sequence

from libspt_re.emu import Emu, StoppedAtError
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases
from libspt_re.tree_shaders import (
    CLAMPED_PACKAGES,
    FALLOUT3_PASSES,
    HIGH_RANGE_PACKAGES,
    Case,
    GameShaders,
    branch_case,
    draw_branch,
)

Rows = list[list[Value]]

START_SETTING, RANGE_SETTING = 0x01104CE8, 0x01104CF4
TAKE_SETTINGS, SETTINGS_TAKEN = 0x006BADD6, 0x006BAE1D
CHOOSE_PASSES, DISTANCE_KNOWN = 0x00B81D90, 0x00B853F0
FORGET_PASSES = 0x00B850D0
HIGHLIGHT_FADE = 0x00B835A0
SET_LIGHT = 0x00B7D920
ACCUMULATOR = 0x0131A564
BRANCH_PROPERTY_VTABLE = 0x01016C38
ADD_PASSES, ADD_PASS = 0x00BFFD90, 0x00B84F70
EVERY_KIND_OF_PASS = 0xFFFFFFFF
DRAWN_NOW, PASS_NUMBER = 0x0131A384, 0x0131A27C
LIGHT_COLOURS, SUN_DIRECTIONS = 0x0131AF80, 0x0131B0A0
ONE_PASS, SEPARATE_HIGHLIGHT_PASS = 0x9F, 0x15F
BRANCH_PROPERTY = 9
HIGHLIGHT_IN_ONE_PASS = (ONE_PASS, 0xB5)
HIGHLIGHT_PASSES = (SEPARATE_HIGHLIGHT_PASS, 0x16B, 0x171, 0x177)
HAS_HIGHLIGHTS = 1
UNMEASURED = -1e9

SHADER_CONSTANTS = 0x00BE6630
GENERAL_CONSTANTS, GENERAL_SHADER, HAS_FOG = 0x00B87430, 0x00B60400, 0x00B68390
BRANCH_SHADER_VTABLE = 0x0101888C
CURRENT_PASS = 0x01328B2C
TOGGLES = 0x0131B180
UPLOAD_SLOT, UPLOAD_ARGUMENTS = 0x78, 11


def _floats(*values: float) -> bytes:
    return struct.pack(f"<{len(values)}f", *values)


def _block(emu: Emu, size: int = 0x200) -> int:
    address = emu.alloc(size)
    emu.write(address, bytes(size))
    return address


class Highlights:
    """A branch, a camera, the sun and a point light, as far as the highlight's fade looks at them."""

    def __init__(self, exe: GameExe) -> None:
        self.emu = emu = Emu.from_exe(exe)
        self.branch, self.bound, self.shader_property = _block(emu), _block(emu), _block(emu)
        self.scene, self.accumulator, camera = _block(emu), _block(emu), _block(emu)
        emu.w32(self.branch + 0x20, self.bound)
        emu.w32(self.branch + 0xA8, self.shader_property)
        emu.w32(self.shader_property + 0x1C, BRANCH_PROPERTY)
        emu.w32(self.shader_property + 0x20, HAS_HIGHLIGHTS)
        emu.w32(self.accumulator + 0x194, self.scene)
        emu.w32(self.accumulator + 0x8, camera)
        emu.wf32(camera + 0x110, 1.0)
        emu.w32(ACCUMULATOR, self.accumulator)
        drawn = _block(emu)
        emu.w32(drawn, self.branch)
        emu.w32(DRAWN_NOW, drawn)
        self.sun, self.lamp = (self._light(is_point) for is_point in (False, True))
        emu.replace_function(SETTINGS_TAKEN, lambda _emu: (0, 0))
        emu.replace_function(FORGET_PASSES, lambda _emu: (0, 1))
        emu.stop_at(DISTANCE_KNOWN, "distance known")

    def _light(self, is_point: bool) -> int:
        emu = self.emu
        in_scene, light = _block(emu), _block(emu)
        emu.write(in_scene + 0xF4, bytes([is_point]))
        emu.w32(in_scene + 0xF8, light)
        emu.write(in_scene + 0xD0, _floats(1.0, 1.0))
        emu.wf32(light + 0xC4, 1.0)
        emu.write(light + 0xD4, _floats(1.0, 1.0, 1.0, 500.0))
        emu.write(light + 0xF0, _floats(0.0, 0.0, -1.0))
        return in_scene

    def fade(self, start: float, over: float, camera: Sequence[float], sphere: Sequence[float]) -> list[Value]:
        """(distance, fade, then what each light's highlight is multiplied by in one pass and apart)."""
        emu = self.emu
        emu.wf32(START_SETTING, start)
        emu.wf32(RANGE_SETTING, over)
        emu.call(TAKE_SETTINGS, *([0] * 16))
        emu.write(self.scene + 0x1F0, _floats(*camera))
        emu.write(self.bound, _floats(*sphere))
        self._measure()
        distance = emu.rf32(self.shader_property + 0x34)
        measured: Value = distance if distance != UNMEASURED else "not measured"
        emu.call(HIGHLIGHT_FADE, ecx=self.shader_property)
        fade = emu.st0()
        factors: list[Value] = []
        for light, pass_number in itertools.product((self.sun, self.lamp), (ONE_PASS, SEPARATE_HIGHLIGHT_PASS)):
            emu.write(SUN_DIRECTIONS, bytes(16))
            emu.w32(PASS_NUMBER, pass_number)
            emu.call(SET_LIGHT, 0, light, 1.0)
            colour = struct.unpack("<3f", emu.read(LIGHT_COLOURS, 12))
            if len(set(colour)) != 1:
                raise ValueError(f"a white light has the colour {colour}")
            in_one_pass = light == self.sun and pass_number == ONE_PASS
            factors.append(emu.rf32(SUN_DIRECTIONS + 12) if in_one_pass else colour[0])
        return [measured, fade, *factors]

    def _measure(self) -> None:
        """Run the choice of passes until it has the distance: what follows needs a whole scene."""
        emu = self.emu
        properties = _block(emu, 0x10)
        emu.w32(self.branch + 0x9C, properties)
        emu.wf32(self.shader_property + 0x34, UNMEASURED)
        try:
            emu.call(CHOOSE_PASSES, self.branch, 0, 0, 0, self.accumulator, 1, ecx=self.shader_property)
        except StoppedAtError:
            return
        raise ValueError("the choice of passes never took the distance")


SETTINGS = ((500.0, 300.0), (200.0, 300.0), (1000.0, 300.0), (2000.0, 300.0), (0.0, 300.0), (0.0, 0.0), (500.0, 0.0))
NEGATIVE_END = (-500.0, 300.0)
FADE_COLUMNS = [
    *("start", "range", "camera_x", "camera_y", "camera_z", "centre_x", "centre_y", "centre_z", "radius"),
    *("distance", "fade", "sun_in_one_pass", "sun_apart", "point_in_one_pass", "point_apart"),
]
RANDOM_PLACES = 60


def fade_rows(exe: GameExe) -> Rows:
    generator = random.Random(31)
    scene = Highlights(exe)
    rows: Rows = []
    for start, over in (*SETTINGS, NEGATIVE_END):
        end = start + over
        along = [0.0, 100.0, start - 1, start, start + 1, start + over / 4, start + over / 2, end - 1, end, end + 1]
        places = [((0.0, 0.0, 0.0), (away + 100, 0.0, 0.0, 100.0)) for away in along]
        for _ in range(RANDOM_PLACES):
            camera = [round(generator.uniform(-9000, 9000), 2) for _ in range(3)]
            reach = (end + 200) / 1.7
            centre = [round(axis + generator.uniform(-reach, reach), 2) for axis in camera]
            places.append((tuple(camera), (*centre, round(generator.uniform(0, 400), 2))))
        for camera, sphere in places:
            taken = [struct.unpack("<f", _floats(value))[0] for value in (*camera, *sphere)]
            rows.append([start, over, *taken, *scene.fade(start, over, camera, sphere)])
    return rows


class ChosenPasses(Highlights):
    """The passes Fallout 3 chooses for a branch at a distance."""

    def __init__(self, exe: GameExe) -> None:
        super().__init__(exe)
        emu, branch_property = self.emu, self.shader_property
        emu.w32(branch_property, BRANCH_PROPERTY_VTABLE)
        emu.write(branch_property + 0x28, _floats(1.0, 1.0))
        emu.w32(branch_property + 0xB4, _block(emu))
        passes, pointers, self.added_pass = _block(emu), _block(emu), _block(emu)
        emu.w32(branch_property + 0x3C, passes)
        emu.w32(passes + 0x4, pointers)
        emu.w32(pointers, self.added_pass)
        emu.w32(passes + 0x10, 1)
        for offset in (0x9C, 0xB8):
            emu.w32(self.branch + offset, _block(emu))
        emu.write(emu.r32(self.sun + 0xF8) + 0xE0, _floats(1.0, 1.0, 1.0))
        emu.w32(self.scene + 0xE0, self.sun)
        self.added: list[int] = []
        emu.replace_function(ADD_PASS, self._on_added)

    def _on_added(self, emu: Emu) -> tuple[int, int]:
        self.added.append(emu.stack_arg(1))
        return self.added_pass, 8

    def _light_with(self, points: int) -> None:
        emu, following = self.emu, 0
        for _ in range(points):
            node = _block(emu, 0x10)
            emu.w32(node, following)
            emu.w32(node + 0x8, self.lamp)
            following = node
        emu.w32(self.shader_property + 0x60, following)

    def at(self, distance: float, settings: tuple[float, float], points: int, has_highlights: bool) -> list[int]:
        emu = self.emu
        emu.wf32(START_SETTING, settings[0])
        emu.wf32(RANGE_SETTING, settings[1])
        emu.call(TAKE_SETTINGS, *([0] * 16))
        emu.w32(self.shader_property + 0x20, HAS_HIGHLIGHTS if has_highlights else 0)
        emu.wf32(self.shader_property + 0x34, distance)
        self._light_with(points)
        self.added = []
        count = _block(emu, 0x10)
        emu.call(ADD_PASSES, self.branch, EVERY_KIND_OF_PASS, count, 0, self.accumulator, 1, ecx=self.shader_property)
        return self.added


PASS_COLUMNS = ["start", "range", "distance", "points", "passes", "passes_without_highlights", "highlights_drawn"]
MOST_POINTS = 4


def pass_rows(exe: GameExe) -> Rows:
    scene = ChosenPasses(exe)
    rows: Rows = []
    for settings in (*SETTINGS, NEGATIVE_END):
        start, end = settings[0], sum(settings)
        around_end = [struct.unpack("<f", struct.pack("<I", bits))[0] for bits in _neighbours(end)]
        distances = sorted({-1000.0, -10.0, 0.0, start, (start + end) / 2, *around_end, end + 5000})
        for distance, points in itertools.product(distances, range(MOST_POINTS + 1)):
            plain = scene.at(distance, settings, points, has_highlights=False)
            chosen = scene.at(distance, settings, points, has_highlights=True)
            rows.append([*settings, distance, points, len(chosen), len(plain), int(chosen != plain)])
    return rows


SUN_COLUMNS = ["sun_colour", "sun_highlight_colour", "points", "highlight_passes", "has_highlight_in_one_pass"]


def sun_rows(exe: GameExe) -> Rows:
    """Which highlights are left when one of the sun's two colours is black."""
    scene = ChosenPasses(exe)
    light = scene.emu.r32(scene.sun + 0xF8)
    rows: Rows = []
    for colour, highlight_colour in ((1.0, 1.0), (1.0, 0.0), (1.0, 1 / 255), (0.0, 1.0)):
        scene.emu.write(light + 0xD4, _floats(*[colour] * 3, *[highlight_colour] * 3))
        for points in range(MOST_POINTS + 1):
            passes = scene.at(0.0, SETTINGS[0], points, has_highlights=True)
            apart = sum(number in HIGHLIGHT_PASSES for number in passes)
            rows.append([colour, highlight_colour, points, apart, int(passes[0] in HIGHLIGHT_IN_ONE_PASS)])
    return rows


def _neighbours(value: float) -> tuple[int, ...]:
    bits: int = struct.unpack("<I", _floats(value))[0]
    return (bits - 1, bits, bits + 1) if value else (bits, bits + 1)


class AlphaReference:
    """The alpha reference in force when a branch is drawn, whatever the code for all objects asked for."""

    def __init__(self, exe: GameExe) -> None:
        self.emu = emu = Emu.from_exe(exe)
        self.uploaded: list[float] = []
        self.asked_for = 0.0
        self.drawn, self.shader, geometry = _block(emu), _block(emu), _block(emu)
        effect, general = _block(emu), _block(emu)
        emu.w32(self.shader, BRANCH_SHADER_VTABLE)
        emu.w32(DRAWN_NOW, self.drawn)
        emu.w32(self.drawn, geometry)
        emu.w32(geometry + 0xB8, effect)
        emu.w32(CURRENT_PASS, _block(emu))
        upload = emu.alloc(16)
        emu.write(upload, b"\xc3")
        emu.replace_function(upload, self._on_upload)
        for owner, offset in itertools.product((self.shader, general), (0x30, 0x34)):
            constants, vtable = _block(emu), _block(emu)
            emu.w32(constants, vtable)
            emu.w32(vtable + UPLOAD_SLOT, upload)
            emu.w32(owner + offset, constants)
        for program in (0x44, 0x5C):
            emu.w32(emu.r32(CURRENT_PASS) + program, 1)
        emu.replace_function(GENERAL_CONSTANTS, self._on_general_constants)
        emu.replace_function(GENERAL_SHADER, lambda _emu: (general, 0))
        emu.replace_function(HAS_FOG, lambda _emu: (1, 0))

    def _on_general_constants(self, emu: Emu) -> tuple[int, int]:
        emu.write(TOGGLES, _floats(1.0, 0.0, 30.0, self.asked_for))
        return 0, 1

    def _on_upload(self, emu: Emu) -> tuple[int, int]:
        self.uploaded.append(emu.rf32(TOGGLES + 12))
        return 0, UPLOAD_ARGUMENTS

    def when(self, asked_for: float) -> float:
        self.asked_for = asked_for
        self.uploaded.clear()
        state = _block(self.emu)
        self.emu.wf32(state + 0x38, 4.0)
        parts = _block(self.emu)
        self.emu.w32(parts + 8, state)
        self.emu.call(SHADER_CONSTANTS, parts, ecx=self.shader)
        if len(set(self.uploaded)) != 1:
            raise ValueError(f"the constants were set to {self.uploaded}")
        return self.uploaded[0]


OPAQUE = 255
ASKED_FOR = (0.0, 1 / 256, 128 / OPAQUE, 1.0)
SHOWN_ALPHAS = (0, 1, 84, 127, 128, 200, 253, 254, OPAQUE)
FADES = (1.0, 0.999, 0.5, 0.004, 0.0)
DROP_COLUMNS = ["pass", "points", "shadow", "fade", "texture_alpha_byte", "alpha_reference", "dropped"]


def dropped_rows(exe: GameExe) -> Rows:
    references = {AlphaReference(exe).when(asked_for) for asked_for in ASKED_FOR}
    if len(references) != 1:
        raise ValueError(f"the reference depends on what was asked for: {references}")
    reference = references.pop()
    game = GameShaders("Fallout 3", "spt-fo3", exe, FALLOUT3_PASSES, True)
    all_builds = [game.builds(packages) for packages in (CLAMPED_PACKAGES, HIGH_RANGE_PACKAGES)]
    generator = random.Random(32)
    rows: Rows = []
    for drawn in FALLOUT3_PASSES:
        if not drawn.kind.startswith("lit"):
            continue
        for fade, alpha in itertools.product(FADES, SHOWN_ALPHAS):
            case: Case = branch_case(generator)
            case.update(fade=fade, texture_a=alpha / OPAQUE, alpha_reference=reference)
            dropped = {"discarded" in draw_branch(builds, drawn, case) for builds in all_builds}
            if len(dropped) != 1:
                raise ValueError("the packages disagree about dropping a pixel")
            rows.append([drawn.kind, drawn.points, drawn.shadow, fade, alpha, reference, dropped.pop()])
    return rows


def main() -> None:
    exe = locate_fallout3()
    for name, source, columns, rows in (
        ("spt-fo3-highlight-fade", "fade_rows", FADE_COLUMNS, fade_rows(exe)),
        ("spt-fo3-highlight-passes", "pass_rows", PASS_COLUMNS, pass_rows(exe)),
        ("spt-fo3-sun-highlight", "sun_rows", SUN_COLUMNS, sun_rows(exe)),
        ("spt-fo3-fading-branches", "dropped_rows", DROP_COLUMNS, dropped_rows(exe)),
    ):
        generator = f"re/libspt_re/fo3_highlights.py ({source})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
