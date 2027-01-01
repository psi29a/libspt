# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Light the billboard a grown tree becomes far away: each game's own choice of pass, then that pass's own shader.

    uv run --project re spt-last-lod-light-oracles

notes/distant-billboards.md says what each address, pass and shader is.
"""

from __future__ import annotations

import itertools
import math
from collections.abc import Sequence
from dataclasses import dataclass

from libspt_re import billboard_states
from libspt_re.exe import GameExe
from libspt_re.fo3_highlights import ADD_PASSES, EVERY_KIND_OF_PASS, _block
from libspt_re.fo3_highlights import ChosenPasses as Fallout3Passes
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases
from libspt_re.tree_shaders import (
    CLAMPED_PACKAGES,
    FALLOUT3_PASSES,
    HIGH_RANGE_PACKAGES,
    OBLIVION_PASSES,
    Bindings,
    GameShaders,
    _attenuation,
    _constant_texture,
    _same,
)

BILLBOARD_FLAGS = 0x402000  # set on the quad by both games' code that makes the billboard
METHOD_TABLE, GET_TYPE = 0x200, 0x8

# Which pixel shader the set-up code gives each pass.
OBLIVION_SHADERS = {0x76: 2000, 0x17B: 2006, 0x92: 2009}
FALLOUT3_SHADERS = {0xFB: 2000, 0x235: 2008, 0x116: 2011}

WHITE, FLAT_NORMAL_MAP = (1.0, 1.0, 1.0, 1.0), (128 / 255, 128 / 255, 1.0, 1.0)
PLAIN, BILLBOARD = "plain object", "billboard"
LAMPS = (0, 1)
HEIGHTS = (-90, -30, 0, 10, 30, 45, 60, 90)
STRENGTHS = ((0.0, 1.0), (0.1, 0.8), (0.4, 0.2), (0.5, 1.0))
COLUMNS = ["what", "black_lamps", "height", "ambient", "sun", "light_clamped", "light_high_range"]


class Fallout3ObjectPasses(Fallout3Passes):
    """Fallout 3's passes for something that isn't a tree's branch."""

    def __init__(self, exe: GameExe) -> None:
        super().__init__(exe)
        emu, methods, no_type = self.emu, _block(self.emu, METHOD_TABLE), _block(self.emu, 0x10)
        emu.write(methods, bytes(emu.read(emu.r32(self.shader_property), METHOD_TABLE)))
        get_type = emu.alloc(16)
        emu.write(get_type, b"\xc3")
        emu.replace_function(get_type, lambda _emu: (no_type, 0))
        emu.w32(methods + GET_TYPE, get_type)
        emu.w32(self.shader_property, methods)

    def of(self, what: str, lamps: int) -> list[int]:
        emu = self.emu
        emu.w32(self.shader_property + 0x20, BILLBOARD_FLAGS if what == BILLBOARD else 0)
        self._light_with(lamps)
        self.added = []
        count = _block(emu, 0x10)
        emu.call(ADD_PASSES, self.branch, EVERY_KIND_OF_PASS, count, 0, self.accumulator, 1, ecx=self.shader_property)
        return self.added


class OblivionObjectPasses(billboard_states.ChosenPasses):
    def of(self, what: str, lamps: int) -> list[int]:
        return super().of("stand-in billboard" if what == BILLBOARD else what, lamps)


@dataclass(frozen=True)
class Scene:
    height: float
    ambient: float
    sun: float

    def lit_by(self, builds: Sequence[bytes]) -> float:
        height = math.radians(self.height)
        to_sun = [math.cos(height), 0.0, math.sin(height), 0.0]
        black = [0.0, 0.0, 0.0, 1.0]
        bindings = Bindings(
            {
                "AmbientColor": [[*[self.ambient] * 3, 1.0]],
                "PSLightColor": [[*[self.sun] * 3, 1.0], black, black],
                "Toggles": [[0.0, 0.0, 0.0, 0.0]],
            },
            {
                "BaseMap": _constant_texture(WHITE),
                "NormalMap": _constant_texture(FLAT_NORMAL_MAP),
                "AttenuationMap": _attenuation,
            },
        )
        middle_of_lamp = [0.5, 0.5, 0.5, 0.5]
        inputs = {
            "t0": [0.5, 0.5, 0.0, 0.0],
            "t1": to_sun,
            "t2": [0.0, 0.0, 1.0, 0.0],
            "t4": middle_of_lamp,
            "v0": list(WHITE),
            "v1": [0.0] * 4,
        }
        red, green, blue, _alpha = _same([bindings.run(build, inputs) for build in builds], ["oC0"])["oC0"]
        if not red == green == blue:
            raise ValueError("white light came out coloured")
        return red


def rows(
    passes: OblivionObjectPasses | Fallout3ObjectPasses, shaders: dict[int, int], game: GameShaders
) -> list[list[Value]]:
    clamped, high_range = (game.builds(packages) for packages in (CLAMPED_PACKAGES, HIGH_RANGE_PACKAGES))
    table: list[list[Value]] = []
    for what, lamps in itertools.product((PLAIN, BILLBOARD), LAMPS):
        (drawn,) = passes.of(what, lamps)
        name = f"SLS{shaders[drawn]}.pso"
        for height, (ambient, sun) in itertools.product(HEIGHTS, STRENGTHS):
            scene = Scene(height, ambient, sun)
            lights = [scene.lit_by(builds[name]) for builds in (clamped, high_range)]
            table.append([what, lamps, height, ambient, sun, *lights])
    return table


def main() -> None:
    oblivion, fallout3 = GameExe.locate(), locate_fallout3()
    for name, exe, table in (
        (
            "spt-last-lod-light",
            oblivion,
            rows(
                OblivionObjectPasses(oblivion),
                OBLIVION_SHADERS,
                GameShaders("Oblivion", "spt", oblivion, OBLIVION_PASSES, False),
            ),
        ),
        (
            "spt-fo3-last-lod-light",
            fallout3,
            rows(
                Fallout3ObjectPasses(fallout3),
                FALLOUT3_SHADERS,
                GameShaders("Fallout 3", "spt-fo3", fallout3, FALLOUT3_PASSES, True),
            ),
        ),
    ):
        generator = f"re/libspt_re/last_lod_light.py ({name})"
        print(write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=COLUMNS, rows=table))


if __name__ == "__main__":
    main()
