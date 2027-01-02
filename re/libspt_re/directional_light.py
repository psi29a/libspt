# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run both games' code that turns the sun's light (by a room's two angles, or by the hour) and sets the fog.

    uv run --project re spt-directional-light-oracles

notes/directional-light.md says what each address is.
"""

from __future__ import annotations

import itertools
import struct
from collections.abc import Callable
from dataclasses import dataclass

from libspt_re.billboard_states import Machine
from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases
from libspt_re.wind_driver import X87_CONTROL

Rows = list[list[Value]]
Path = tuple[float, float, float, float]
Colours = tuple[tuple[int, int, int], ...]  # sunrise, day, sunset and night

OBJECT_SIZE = 0x400
INDOORS, OUTDOORS = 1, 3
SUN_NODES, SUN_LIGHT, SUN_GLARE_FADE = (0x04, 0x08, 0x0C), 0x1C, 0x20
SKY_CLIMATE = 0x0C
CLIMATE_TIMES = 0x50
WORLD_ROOM = 0x34
CELL_FLAGS, CELL_INDOORS = 0x24, 1
LIGHTING_ANGLES = 0x14
LIGHTING_FOG = 0x0C  # start, end
MAIN_THREAD_BITS = 24
SKY_WEATHER, SKY_LAST_WEATHER, SKY_SUNLIGHT = 0x10, 0x14, 0x6C
SUNLIGHT, TIMES_OF_DAY = 4, 4  # which of a weather's colours; each has one for sunrise, day, sunset and night
ALL_TIMES_CHANGED = 0x3F00


@dataclass(frozen=True)
class SunCode:
    turn_light: int  # thiscall on the sun (sky, seconds)
    callees: dict[int, int]
    world: int
    sky_hour: int
    sky_mode: int
    sky_flags: int
    climate_changed: int
    cell_lighting: int
    light_first_column: tuple[int, int, int]
    path_settings: tuple[int, int, int, int]  # extreme x, y, z, the sun's fading time
    set_fog: int  # thiscall on the sky
    sky_fog: tuple[int, int]  # start, end
    place_in_sky: int  # on the sun's nodes
    mix_colours: int  # thiscall on the sky
    colour_extension: int  # a setting
    weather_colours: int
    whole_weather: int  # on the sky: how much of a new weather has come


OBLIVION = SunCode(
    turn_light=0x00545830,
    callees={0x0060CF60: 2, 0x00707530: 1},
    world=0x00B333A0,
    sky_hour=0xD0,
    sky_mode=0xDC,
    sky_flags=0xFC,
    climate_changed=0x900,
    cell_lighting=0x3C,
    light_first_column=(0x30, 0x3C, 0x48),
    path_settings=(0x00B366C8, 0x00B366D0, 0x00B366D8, 0x00B366C0),
    set_fog=0x00541DD0,
    sky_fog=(0xC8, 0xCC),
    place_in_sky=0x54,
    mix_colours=0x005418F0,
    colour_extension=0x00B36668,
    weather_colours=0x68,
    whole_weather=0xD8,
)
FALLOUT3 = SunCode(
    turn_light=0x006C92D0,
    callees={0x00C87690: 1},
    world=0x0123C678,
    sky_hour=0xEC,
    sky_mode=0xF8,
    sky_flags=0x118,
    climate_changed=0xF00,
    cell_lighting=0x44,
    light_first_column=(0x34, 0x40, 0x4C),
    path_settings=(0x01105038, 0x01105044, 0x01105050, 0x0110502C),
    set_fog=0x006C6230,
    sky_fog=(0xD4, 0xD8),
    place_in_sky=0x58,
    mix_colours=0x006C5CE0,
    colour_extension=0x01104EC4,
    weather_colours=0xE0,
    whole_weather=0xF4,
)
FO3_CELL_TEMPLATE, FO3_CELL_FROM_TEMPLATE, FO3_ROTATION_FROM_TEMPLATE = 0xD8, 0xDC, 0x20
FO3_TEMPLATE_LIGHTING = 0x18
HAS_DISTANT_LAND, FO3_HAS_DISTANT_LAND = 0x004E9F40, 0x010FD82C  # without it the fog ends at the view distance
VIEW_DISTANCE_SETTINGS = (0x00B0311C, 0x00B03124, 0x00B0312C)  # fNoLODFarDistanceMin, -Max and -Pct
SCENE = 0x00B333CC
WEATHER_DAY_FOG = 0x58  # start, end


@dataclass
class Sun:
    code: SunCode
    emu: Emu
    zeroed: Callable[[int], int]

    def __post_init__(self) -> None:
        for address, arguments in self.code.callees.items():
            self.emu.replace_function(address, lambda _e, pops=arguments: (0, pops))
        self.sun, self.sky, self.light = (self.zeroed(OBJECT_SIZE) for _ in range(3))
        for node in SUN_NODES:
            self.emu.w32(self.sun + node, self.zeroed(OBJECT_SIZE))
        self.emu.w32(self.sun + SUN_LIGHT, self.light)

    @classmethod
    def oblivion(cls, exe: GameExe, *, distant_land: bool = True) -> Sun:
        machine = Machine.from_exe(exe)
        machine.emu.fpu_control = X87_CONTROL[MAIN_THREAD_BITS]
        machine.emu.replace_function(HAS_DISTANT_LAND, lambda _e: (int(distant_land), 0))
        return cls(OBLIVION, machine.emu, machine.zeroed)

    @classmethod
    def fallout3(cls, exe: GameExe) -> Sun:
        game = Fallout3(exe)
        game.emu.write(FO3_HAS_DISTANT_LAND, b"\x01")
        return cls(FALLOUT3, game.emu, game.zeroed)

    def _direction(self, mode: int) -> list[Value]:
        self.emu.w32(self.sky + self.code.sky_mode, mode)
        self.emu.call(self.code.turn_light, self.sky, 0, ecx=self.sun)
        return [self.emu.rf32(self.light + offset) for offset in self.code.light_first_column]

    def in_room(self, angles: tuple[int, int], template: tuple[int, int] | None = None) -> list[Value]:
        cell = self._enter_room(self._lighting(angles, 0))
        if template is not None:
            self.emu.w32(cell + FO3_CELL_TEMPLATE, self._lighting(template, FO3_TEMPLATE_LIGHTING))
            self.emu.w32(cell + FO3_CELL_FROM_TEMPLATE, FO3_ROTATION_FROM_TEMPLATE)
        return self._direction(INDOORS)

    def colours_in_room(self, colours: dict[int, tuple[int, int, int]], mode: int, of: tuple[int, ...]) -> list[Value]:
        """What the light gets from a room whose record has these colours, at the given places in the light."""
        lighting = self.zeroed(OBJECT_SIZE)
        for offset, colour in colours.items():
            self.emu.write(lighting + offset, bytes(colour))
        self._enter_room(lighting)
        self.emu.w32(self.sky + self.code.sky_mode, mode)
        self.emu.call(self.code.mix_colours, ecx=self.sky)
        self.emu.call(self.code.turn_light, self.sky, 0, ecx=self.sun)
        return [self.emu.rf32(self.light + place + 4 * channel) for place in of for channel in range(3)]

    def fog_in_room(self, start: float, end: float) -> list[Value]:
        lighting = self.zeroed(OBJECT_SIZE)
        for i, distance in enumerate((start, end)):
            self.emu.wf32(lighting + LIGHTING_FOG + 4 * i, distance)
        self._enter_room(lighting)
        self.emu.w32(self.sky + self.code.sky_mode, INDOORS)
        self.emu.call(self.code.set_fog, ecx=self.sky)
        return [self.emu.rf32(self.sky + offset) for offset in self.code.sky_fog]

    def fog_at_noon(self, view: tuple[float, float, float], start: float, end: float) -> list[Value]:
        emu, climate, weather = self.emu, self.zeroed(OBJECT_SIZE), self.zeroed(OBJECT_SIZE)
        for setting, value in zip(VIEW_DISTANCE_SETTINGS, view, strict=True):
            emu.wf32(setting, value)
        emu.w32(SCENE, self.zeroed(OBJECT_SIZE))
        emu.w32(self.code.world, 0)
        for i, distance in enumerate((start, end)):
            emu.wf32(weather + WEATHER_DAY_FOG + 4 * i, distance)
        emu.write(climate + CLIMATE_TIMES, bytes(CLIMATES[0]))
        emu.w32(self.sky + SKY_CLIMATE, climate)
        emu.w32(self.sky + SKY_WEATHER, weather)
        emu.w32(self.sky + self.code.sky_mode, OUTDOORS)
        emu.w32(self.sky + self.code.sky_flags, ALL_TIMES_CHANGED)
        emu.wf32(self.sky + self.code.sky_hour, 12.0)
        emu.call(self.code.set_fog, ecx=self.sky)
        return [emu.rf32(self.sky + offset) for offset in self.code.sky_fog]

    def _enter_room(self, lighting: int) -> int:
        world, cell = self.zeroed(OBJECT_SIZE), self.zeroed(OBJECT_SIZE)
        self.emu.w32(self.code.world, world)
        self.emu.w32(world + WORLD_ROOM, cell)
        self.emu.w32(cell + CELL_FLAGS, CELL_INDOORS)
        self.emu.w32(cell + self.code.cell_lighting, lighting)
        return cell

    def _lighting(self, angles: tuple[int, int], offset: int) -> int:
        lighting = self.zeroed(OBJECT_SIZE)
        for i, angle in enumerate(angles):
            self.emu.w32(lighting + offset + LIGHTING_ANGLES + 4 * i, angle & 0xFFFFFFFF)
        return lighting

    def outdoors(self, path: Path, times: tuple[int, int, int, int], hour: float) -> list[Value]:
        emu, climate = self.emu, self.zeroed(OBJECT_SIZE)
        for setting, value in zip(self.code.path_settings, path, strict=True):
            emu.wf32(setting, value)
        emu.w32(self.code.world, 0)
        emu.w32(self.sky + SKY_CLIMATE, climate)
        emu.w32(self.sky + self.code.sky_flags, self.code.climate_changed)
        emu.write(climate + CLIMATE_TIMES, bytes(times))
        emu.wf32(self.sky + self.code.sky_hour, hour)
        return [emu.rf32(self.sky + self.code.sky_hour), *self._direction(OUTDOORS)]

    def in_sky(self, path: Path, times: tuple[int, int, int, int], hour: float) -> list[Value]:
        (at_hour, *_) = self.outdoors(path, times, hour)
        places = {self.emu.read(self.emu.r32(self.sun + SUN_NODES[i]) + self.code.place_in_sky, 12) for i in (0, 2)}
        if len(places) != 1:
            raise ValueError("the sun and its glare are in different places")
        return [at_hour, *struct.unpack("<3f", places.pop())]

    def colour_shares(self, extension: float, times: tuple[int, int, int, int], hour: float) -> list[Value]:
        """How much of the weather's sunlight at sunrise, by day, at sunset and at night is in the light."""
        emu, climate, weather = self.emu, self.zeroed(OBJECT_SIZE), self.zeroed(OBJECT_SIZE)
        emu.w32(self.code.world, 0)
        emu.wf32(self.code.colour_extension, extension)
        emu.w32(self.sky + SKY_CLIMATE, climate)
        emu.w32(self.sky + SKY_WEATHER, weather)
        emu.w32(self.sky + self.code.sky_mode, OUTDOORS)
        emu.wf32(self.sky + self.code.whole_weather, 1.0)
        emu.wf32(self.sky + self.code.sky_hour, hour)
        emu.write(climate + CLIMATE_TIMES, bytes(times))
        shares = []
        for part in range(TIMES_OF_DAY):
            for time in range(TIMES_OF_DAY):
                colour = b"\xff\xff\xff\0" if time == part else bytes(4)
                emu.write(weather + self.code.weather_colours + 4 * (TIMES_OF_DAY * SUNLIGHT + time), colour)
            emu.w32(self.sky + self.code.sky_flags, ALL_TIMES_CHANGED)
            emu.call(self.code.mix_colours, ecx=self.sky)
            shares.append(emu.rf32(self.sky + SKY_SUNLIGHT))
        return [emu.rf32(self.sky + self.code.sky_hour), *shares]

    def mixed_colour(self, weathers: tuple[Colours, Colours], arrived: float, hour: float) -> list[Value]:
        """The sunlight while the first weather replaces the second."""
        emu, climate = self.emu, self.zeroed(OBJECT_SIZE)
        emu.w32(self.code.world, 0)
        emu.wf32(self.code.colour_extension, EXTENSIONS[0])
        emu.w32(self.sky + SKY_CLIMATE, climate)
        for place, colours in zip((SKY_WEATHER, SKY_LAST_WEATHER), weathers, strict=True):
            weather = self.zeroed(OBJECT_SIZE)
            emu.w32(self.sky + place, weather)
            for time, colour in enumerate(colours):
                emu.write(weather + self.code.weather_colours + 4 * (TIMES_OF_DAY * SUNLIGHT + time), bytes(colour))
        emu.w32(self.sky + self.code.sky_mode, OUTDOORS)
        emu.wf32(self.sky + self.code.whole_weather, arrived)
        emu.wf32(self.sky + self.code.sky_hour, hour)
        emu.write(climate + CLIMATE_TIMES, bytes(CLIMATES[0]))
        emu.w32(self.sky + self.code.sky_flags, ALL_TIMES_CHANGED)
        emu.call(self.code.mix_colours, ecx=self.sky)
        return [emu.rf32(self.sky + SKY_SUNLIGHT + 4 * i) for i in range(3)]


ANGLES = (
    *itertools.product((0, 30, 90, 165, 180, 300), (0, 30, 45, 90, 200, 270)),
    *((3, 0), (32, 78), (180, 360), (360, 360), (725, -1), (-1, 0), (30, -40), (0, -90)),
)
ROOM_COLUMNS = ["angle_around", "angle_up", *(f"travel_{a}" for a in "xyz")]
FOG_DISTANCES = tuple(
    itertools.product((-100.0, -0.0, 0.0, 1.0, 500.0, 4000.0), (-1.0, 0.0, 1.0, 500.0, 3999.0, 163840.0, 163841.0, 1e6))
)
FOG_COLUMNS = ["record_start", "record_end", "start", "end"]
VIEW_DISTANCES = ((1700.0, 10240.0, 1.0), (1700.0, 10240.0, 0.25), (3000.0, 8000.0, 0.0))
WEATHER_FOGS = tuple(itertools.product((-5000.0, 0.0, 10.0, 1000.0, 6000.0), (7000.0, 10240.0, 30000.0, 163840.0)))
VIEW_FOG_COLUMNS = [
    "distant_land",
    "view_min",
    "view_max",
    "view_share",
    "weather_start",
    "weather_end",
    "start",
    "end",
]
TEMPLATE_COLUMNS = ["template_around", "template_up", "taken_from_template", *ROOM_COLUMNS]
CLIMATES = ((36, 60, 96, 120), (30, 48, 108, 132), (48, 50, 90, 91))  # ten minutes each
HOURS = (*(i / 2 for i in range(48)), 6.01, 9.99, 23.99)
OBLIVION_PATHS: tuple[Path, ...] = ((-400.0, 25.0, -100.0, 0.5), (300.0, -70.0, -20.0, 3.0))
FO3_PATHS: tuple[Path, ...] = ((800.0, -100.0, -100.0, 2.0), (-400.0, 25.0, -100.0, 0.5))
OUTDOOR_COLUMNS = [
    *("extreme_x", "extreme_y", "extreme_z", "fading_time"),
    *("sunrise_begin", "sunrise_end", "sunset_begin", "sunset_end", "hour"),
    *(f"travel_{a}" for a in "xyz"),
]
SKY_COLUMNS = [*OUTDOOR_COLUMNS[:9], *(f"sky_{a}" for a in "xyz")]
EXTENSIONS = (0.5, 1.0)
COLOUR_COLUMNS = [
    *("extension", "sunrise_begin", "sunrise_end", "sunset_begin", "sunset_end", "hour"),
    *("sunrise", "day", "sunset", "night"),
]

WEATHERS: tuple[tuple[Colours, Colours], ...] = (
    (
        ((250, 120, 40), (240, 235, 200), (200, 60, 90), (10, 20, 70)),
        ((90, 100, 110), (128, 130, 125), (70, 50, 30), (0, 5, 15)),
    ),
    (
        ((1, 2, 3), (255, 0, 128), (0, 255, 1), (64, 32, 16)),
        ((255, 255, 255), (0, 0, 0), (17, 34, 51), (200, 150, 100)),
    ),
)
ARRIVED = (0.0, 0.25, 0.7, 1.0)
MIX_HOURS = (3.0, 6.0, 7.25, 8.0, 9.5, 12.0, 16.5, 18.0, 19.75, 22.0)
MIX_COLUMNS = [f"{which}_{time}" for which in ("new", "old") for time in ("sunrise", "day", "sunset", "night")]
MIX_COLUMNS += ["arrived", "hour", "red", "green", "blue"]


def rooms(sun: Sun) -> Rows:
    return [[*angles, *sun.in_room(angles)] for angles in ANGLES]


def room_fogs(sun: Sun) -> Rows:
    return [[*distances, *sun.fog_in_room(*distances)] for distances in FOG_DISTANCES]


def fogs_at_noon(suns: dict[bool, Sun]) -> Rows:
    return [
        [int(distant_land), *view, *fog, *sun.fog_at_noon(view, *fog)]
        for (distant_land, sun), view, fog in itertools.product(suns.items(), VIEW_DISTANCES, WEATHER_FOGS)
    ]


def templates(sun: Sun) -> Rows:
    own, others = (110, 220), ((0, 0), (65, 220), (320, 45))
    taken: Rows = [[*other, 1, *own, *sun.in_room(own, other)] for other in others]
    return [*taken, ["", "", 0, *own, *sun.in_room(own)]]


def hours(sun: Sun, paths: tuple[Path, ...]) -> Rows:
    cases = itertools.product(paths, CLIMATES, HOURS)
    return [[*path, *times, *sun.outdoors(path, times, hour)] for path, times, hour in cases]


def places_in_sky(sun: Sun, paths: tuple[Path, ...]) -> Rows:
    cases = itertools.product(paths, CLIMATES, HOURS)
    return [[*path, *times, *sun.in_sky(path, times, hour)] for path, times, hour in cases]


def colours(sun: Sun) -> Rows:
    cases = itertools.product(EXTENSIONS, CLIMATES, HOURS)
    return [[extension, *times, *sun.colour_shares(extension, times, hour)] for extension, times, hour in cases]


def mixed_colours(sun: Sun) -> Rows:
    return [
        [
            *(" ".join(map(str, colour)) for weather in weathers for colour in weather),
            *(arrived, hour),
            *sun.mixed_colour(weathers, arrived, hour),
        ]
        for weathers, arrived, hour in itertools.product(WEATHERS, ARRIVED, MIX_HOURS)
    ]


def main() -> None:
    oblivion, fallout3 = GameExe.locate(), locate_fallout3()
    for name, exe, make_sun, columns, make in (
        ("spt-room-light", oblivion, Sun.oblivion, ROOM_COLUMNS, rooms),
        ("spt-fo3-room-light", fallout3, Sun.fallout3, ROOM_COLUMNS, rooms),
        ("spt-room-fog", oblivion, Sun.oblivion, FOG_COLUMNS, room_fogs),
        ("spt-fo3-room-fog", fallout3, Sun.fallout3, FOG_COLUMNS, room_fogs),
        ("spt-fo3-room-light-template", fallout3, Sun.fallout3, TEMPLATE_COLUMNS, templates),
        ("spt-sunlight", oblivion, Sun.oblivion, OUTDOOR_COLUMNS, lambda sun: hours(sun, OBLIVION_PATHS)),
        ("spt-fo3-sunlight", fallout3, Sun.fallout3, OUTDOOR_COLUMNS, lambda sun: hours(sun, FO3_PATHS)),
        ("spt-sun-in-sky", oblivion, Sun.oblivion, SKY_COLUMNS, lambda sun: places_in_sky(sun, OBLIVION_PATHS)),
        ("spt-fo3-sun-in-sky", fallout3, Sun.fallout3, SKY_COLUMNS, lambda sun: places_in_sky(sun, FO3_PATHS)),
        ("spt-sunlight-colour", oblivion, Sun.oblivion, COLOUR_COLUMNS, colours),
        ("spt-fo3-sunlight-colour", fallout3, Sun.fallout3, COLOUR_COLUMNS, colours),
        ("spt-sunlight-mix", oblivion, Sun.oblivion, MIX_COLUMNS, mixed_colours),
        ("spt-fo3-sunlight-mix", fallout3, Sun.fallout3, MIX_COLUMNS, mixed_colours),
    ):
        _write(name, exe, columns, make(make_sun(exe)))
    suns = {land: Sun.oblivion(oblivion, distant_land=land) for land in (True, False)}
    _write("spt-fog-without-distant-land", oblivion, VIEW_FOG_COLUMNS, fogs_at_noon(suns))


def _write(name: str, exe: GameExe, columns: list[str], rows: Rows) -> None:
    generator = f"re/libspt_re/directional_light.py ({name})"
    written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
    print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
