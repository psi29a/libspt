# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Light an ordinary object: Oblivion's own choice of passes, what it takes from the material, and the sun's highlight.

    uv run --project re spt-object-light-oracles

notes/object-lighting.md says what each address is.
"""

from __future__ import annotations

import itertools

from libspt_re.billboard_states import (
    ADD_PASS,
    ADD_TO_LIST,
    BRANCH_METHODS,
    CHOOSE_CALLEES,
    CHOOSE_PASSES,
    EVERYTHING_LIT,
    FIRST_LIGHT,
    GET_PROPERTY_STATE,
    LIGHT_COUNT,
    MAKE_LIT_PROPERTY,
    NEXT_LIGHT,
    PROPERTY_FLAGS,
    SCENE,
    SCENE_SUN,
    SHADER_MODEL,
    Machine,
)
from libspt_re.directional_light import INDOORS, Sun
from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import Value, write_cases

IS_NOT_THIS_COLOUR = 0x008AA390
OBJECT_SIZE = 0x200
LIGHT_COLOURS, DIFFUSE, SPECULAR = 0x100, 0xEC, 0xF8  # the last two in the light's colours
FO3_DIFFUSE, FO3_SPECULAR = 0xD4, 0xE0
HIGHLIGHTS = 1
PROPERTY_ALPHA, PROPERTY_HIGHLIGHT_FADE = 0x20, 0x9C
GEOMETRY_DATA, DATA_COLOURS = 0xB4, 0x24

KINDS = {
    "lit": (0x76, 0x82),
    "lit by a lamp": (0x92, 0x9D),
    "lit with highlights": (0xAC, 0xB8),
    "lit by a lamp with highlights": (0xC6, 0xD2),
    "light of two lamps": (0x60, 0x6A),
    "more lamps": (0xE8, 0xEE),
    "texture": (0x104, 0x10B),
    "fog": (0x190, 0x194),
    "highlight of one light": (0x115, 0x11B),
}
KIND_OF = {number: kind for kind, numbers in KINDS.items() for number in numbers}
PLAIN, BRANCH = "ordinary object", "tree branch"

SET_AMBIENT, SET_GLOSSINESS = 0x00848C40, 0x0083ABE0
SHADER_CONSTANTS, AMBIENT_CONSTANT, TOGGLES_CONSTANT = 0x00B46498, 0, 0x1F
HIGH_RANGE, IN_A_ROOM = 0x00B43070, 0x00B43074
EMISSIVE_OUTDOORS, EMISSIVE_INDOORS = 0x00B43208, 0x00B4320C
MATERIAL_SIZE = 0x60
MATERIAL_EMISSIVE, MATERIAL_GLOSSINESS = 0x40, 0x4C

GIVE_LAMP, ADD_TO_LAMPS_OF_OBJECT, KEEP_OBJECT_OF_LAMP = 0x007D5790, 0x007EE330, 0x00749800
GAME_SHADER_CLASS, NAME_GAME_SHADER_CLASS = 0x00B4257C, 0x00A109F0
OBJECT_STATE, OBJECT_SHADER, STATE_PROPERTY = 0xAC, 0xBC, 0x18
GET_CLASS, GET_TYPE = 0x4, 0x54

USE_LIGHTS, NUMBER_OF_NEW_LIGHT = 0x007763A0, 0x00775FA0
REMEMBER_CARD_LIGHT, REMEMBER_LIGHT_IN_USE = 0x00452570, 0x006AA320
LIGHTS_ON, CARD, CARD_STATES = 0x31, 0x20, 0x24
SET_LIGHT, ENABLE_LIGHT, SET_STATE = 0xCC, 0xD4, 0x64
FIRST_OF_LIST, IS_ON, GET_KIND, DIMMER = 0xC, 0xAC, 0x84, 0xDC
AMBIENT_STATE = 0x8B
LIGHT_KINDS = {"ambient": 0, "sun": 1, "lamp": 2}
CARD_KINDS = {1: "lamp", 3: "sun"}  # Direct3D's numbers

LIGHTING_COLOURS = {"ambient": 0, "sun": 4, "fog": 8}


class ObjectPasses:
    """The passes Oblivion draws something with a normal map in."""

    def __init__(self, exe: GameExe) -> None:
        machine = Machine.from_exe(exe)
        emu, self.zeroed = machine.emu, machine.zeroed
        self.emu = emu
        compared = {address: pops for address, pops in CHOOSE_CALLEES.items() if address != IS_NOT_THIS_COLOUR}
        machine.answer({**compared, ADD_TO_LIST: 1})
        self.sun, self.lamp, self.sun_colours, self.lamp_colours = (self.zeroed(OBJECT_SIZE) for _ in range(4))
        emu.w32(self.sun + LIGHT_COLOURS, self.sun_colours)
        emu.w32(self.lamp + LIGHT_COLOURS, self.lamp_colours)
        self.lamps = self.lamps_to_come = 0
        self.added: list[int] = []

        def add_pass(e: Emu) -> tuple[int, int]:
            self.added.append(e.stack_arg(2) & 0xFFFF)
            return e.stack_arg(0), 0

        def first_light(_e: Emu) -> tuple[int, int]:
            self.lamps_to_come = self.lamps - 1
            return self.lamp * bool(self.lamps), 0

        def next_light(_e: Emu) -> tuple[int, int]:
            self.lamps_to_come -= 1
            return self.lamp * (self.lamps_to_come >= 0), 0

        def no_state(e: Emu) -> tuple[int, int]:
            e.w32(e.stack_arg(0), 0)
            return e.stack_arg(0), 1

        emu.replace_function(ADD_PASS, add_pass)
        emu.replace_function(LIGHT_COUNT, lambda _e: (self.lamps, 0))
        emu.replace_function(FIRST_LIGHT, first_light)
        emu.replace_function(NEXT_LIGHT, next_light)
        emu.replace_function(GET_PROPERTY_STATE, no_state)
        scene = self.zeroed(OBJECT_SIZE)
        emu.w32(scene + SCENE_SUN, self.sun)
        emu.replace_function(SCENE, lambda _e: (scene, 0))
        emu.w32(SHADER_MODEL, 5)

    def of(self, what: str, lamps: int, highlights: bool, fade: float, sun: tuple[float, float]) -> list[int]:
        """sun is how bright its colour and its highlight colour are."""
        emu, zeroed = self.emu, self.zeroed
        self.lamps, self.added = lamps, []
        for colours, diffuse, specular in ((self.sun_colours, *sun), (self.lamp_colours, 1.0, 1.0)):
            for channel in range(3):
                emu.wf32(colours + DIFFUSE + 4 * channel, diffuse)
                emu.wf32(colours + SPECULAR + 4 * channel, specular)
        lit = zeroed(OBJECT_SIZE)
        emu.call(MAKE_LIT_PROPERTY, ecx=lit)
        if what == BRANCH:
            emu.w32(lit, BRANCH_METHODS)
        emu.w32(lit + PROPERTY_FLAGS, emu.r32(lit + PROPERTY_FLAGS) | HIGHLIGHTS * highlights)
        emu.wf32(lit + PROPERTY_ALPHA, 1.0)
        emu.wf32(lit + PROPERTY_HIGHLIGHT_FADE, fade)
        geometry = zeroed(OBJECT_SIZE)
        emu.w32(geometry + GEOMETRY_DATA, zeroed(OBJECT_SIZE))
        emu.call(CHOOSE_PASSES, geometry, EVERYTHING_LIT, zeroed(0x40), 1, ecx=lit)
        return self.added


PASS_COLUMNS = ["what", "lamps", "highlights", "highlight_fade", "sun_colour", "sun_highlight_colour", "passes"]


def pass_rows(exe: GameExe) -> list[list[Value]]:
    chosen = ObjectPasses(exe)
    rows: list[list[Value]] = []
    for highlights, fade, sun in itertools.product(
        (False, True), (1.0, 0.5, 0.0), ((1.0, 1.0), (1.0, 0.0), (0.0, 1.0), (1.0, 0.004))
    ):
        for what, lamps in itertools.product((PLAIN, BRANCH), range(5)):
            kinds = [KIND_OF[number] for number in chosen.of(what, lamps, highlights, fade, sun)]
            rows.append([what, lamps, highlights, fade, *sun, "; ".join(kinds)])
    return rows


MATERIAL_COLUMNS = [
    *("high_range", "indoors", "ambient_light", "emissive", "emissive_factor_outdoors", "emissive_factor_indoors"),
    *("glossiness", "has_colours", "ambient_given", "glossiness_given", "colours_used"),
]
EMISSIVE_FACTORS = (2.0, 3.0)


def material_rows(exe: GameExe) -> list[list[Value]]:
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    rows: list[list[Value]] = []
    for setting, factor in zip((EMISSIVE_OUTDOORS, EMISSIVE_INDOORS), EMISSIVE_FACTORS, strict=True):
        emu.wf32(setting, factor)
    material, geometry, data = zeroed(MATERIAL_SIZE), zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE)
    emu.w32(geometry + GEOMETRY_DATA, data)
    for high_range, indoors in itertools.product((0, 1), repeat=2):
        emu.write(HIGH_RANGE, bytes([high_range]))
        emu.write(IN_A_ROOM, bytes([indoors]))
        for ambient, emissive, glossiness, colours in (
            *((0.25, 0.0, 10.0, 0), (0.25, 0.5, 0.0, 1), (0.75, 0.5, 1.0, 0)),
            *((1.5, 0.0, 0.5, 0), (1.5, 0.25, 100.0, 1), (0.0, 2.0, 4.0, 0)),
        ):
            for offset in range(0x1C, MATERIAL_EMISSIVE, 4):
                emu.wf32(material + offset, 0.125)  # the three colours that aren't read
            for channel in range(3):
                emu.wf32(material + MATERIAL_EMISSIVE + 4 * channel, emissive)
                emu.wf32(SHADER_CONSTANTS + 4 * channel, ambient)
            emu.wf32(material + MATERIAL_GLOSSINESS, glossiness)
            emu.w32(data + DATA_COLOURS, colours)
            emu.call(SET_AMBIENT, material)
            emu.call(SET_GLOSSINESS, geometry, 1, material)
            given = [emu.rf32(SHADER_CONSTANTS + 16 * AMBIENT_CONSTANT + 4 * channel) for channel in range(3)]
            if len(set(given)) != 1:
                raise ValueError("grey came out coloured")
            toggles = SHADER_CONSTANTS + 16 * TOGGLES_CONSTANT
            rows.append(
                [
                    *(high_range, indoors, ambient, emissive, *EMISSIVE_FACTORS, glossiness, colours),
                    *(given[0], emu.rf32(toggles + 8), int(emu.rf32(toggles))),
                ]
            )
    return rows


LAMP_COLUMNS = ["has_shader", "has_shader_property", "property_type", "gets_lamp"]


def lamp_rows(exe: GameExe) -> list[list[Value]]:
    """Hand one lamp to objects with and without a shader."""
    machine = Machine.from_exe(exe)
    emu, zeroed = machine.emu, machine.zeroed
    given: list[int] = []

    def on_given(e: Emu) -> tuple[int, int]:
        given.append(e.stack_arg(1))
        return 0, 2

    emu.replace_function(ADD_TO_LAMPS_OF_OBJECT, on_given)
    machine.answer({KEEP_OBJECT_OF_LAMP: 1})
    emu.call(NAME_GAME_SHADER_CLASS)
    shader = machine.instance(OBJECT_SIZE, {GET_CLASS: machine.method(GAME_SHADER_CLASS, 0)})
    rows: list[list[Value]] = []
    for has_shader, has_property in itertools.product((False, True), repeat=2):
        for kind in range(13) if has_property else (0,):
            given.clear()
            state, shape = zeroed(OBJECT_SIZE), zeroed(OBJECT_SIZE)
            shader_property = machine.instance(OBJECT_SIZE, {GET_TYPE: machine.method(kind, 0)})
            emu.w32(state + STATE_PROPERTY, shader_property * has_property)
            emu.w32(shape + OBJECT_STATE, state)
            emu.w32(shape + OBJECT_SHADER, shader * has_shader)
            emu.call(GIVE_LAMP, shape, ecx=zeroed(2 * OBJECT_SIZE))
            rows.append([has_shader, has_property, kind, len(given)])
    return rows


LIST_COLUMNS = ["list", "used_by_the_card", "ambient"]
LISTS = (
    *((), ("sun",), ("lamp",), ("ambient",), ("sun", "lamp"), ("ambient", "sun", "ambient", "lamp")),
    *(("lamp",) * 8, ("lamp",) * 9, ("ambient", *["lamp"] * 9, "sun"), ("ambient",) * 5),
)
AMBIENT_OF_ONE_LIGHT = 0.25


def list_rows(exe: GameExe) -> list[list[Value]]:
    """What the card is told when an object's list of lights holds these."""
    rows: list[list[Value]] = []
    for names in LISTS:
        machine = Machine.from_exe(exe)
        emu, zeroed = machine.emu, machine.zeroed
        made: dict[int, str] = {}
        used: list[str] = []
        ambient: list[int] = []

        def set_light(e: Emu, made: dict[int, str] = made) -> tuple[int, int]:
            made[e.stack_arg(1)] = CARD_KINDS[e.r32(e.stack_arg(2))]
            return 0, 3

        def enable(e: Emu, made: dict[int, str] = made, used: list[str] = used) -> tuple[int, int]:
            if e.stack_arg(2):
                used.append(made[e.stack_arg(1)])
            return 0, 3

        def set_state(e: Emu, ambient: list[int] = ambient) -> tuple[int, int]:
            if e.stack_arg(0) == AMBIENT_STATE:
                ambient.append(e.stack_arg(1) & 0xFF)
            return 0, 3

        set_light_method, enable_method, state_method = (machine.method(0, 3) for _ in range(3))
        for method, answer in ((set_light_method, set_light), (enable_method, enable), (state_method, set_state)):
            emu.replace_function(method, answer)
        numbers = itertools.count()
        emu.replace_function(NUMBER_OF_NEW_LIGHT, lambda _e, numbers=numbers: (next(numbers), 0))
        machine.answer({REMEMBER_CARD_LIGHT: 2, REMEMBER_LIGHT_IN_USE: 1})
        user = zeroed(OBJECT_SIZE)
        emu.write(user + LIGHTS_ON, b"\x01")
        emu.w32(user + CARD, machine.instance(OBJECT_SIZE, {SET_LIGHT: set_light_method, ENABLE_LIGHT: enable_method}))
        emu.w32(user + CARD_STATES, machine.instance(OBJECT_SIZE, {SET_STATE: state_method}))
        entry = 0
        for name in reversed(names):
            light = machine.instance(OBJECT_SIZE, {GET_KIND: machine.method(LIGHT_KINDS[name], 0)})
            emu.write(light + IS_ON, b"\x01")
            emu.wf32(light + DIMMER, 1.0)
            for channel in range(3):
                emu.wf32(light + DIMMER + 4 + 4 * channel, AMBIENT_OF_ONE_LIGHT)
            emu.w32(light + 0xB8, 1)
            following, entry = entry, zeroed(0x10)
            emu.w32(entry, following)
            emu.w32(entry + 4, light)
        lights = zeroed(0x20)
        emu.w32(lights + FIRST_OF_LIST, entry)
        emu.call(USE_LIGHTS, lights, ecx=user)
        rows.append([" ".join(names) or "nothing", " ".join(used) or "nothing", ambient[-1]])
    return rows


ROOM_COLOURS = (
    ((10, 20, 30), (200, 150, 100), (0, 0, 0)),
    ((0, 0, 0), (200, 200, 200), (0, 0, 1)),
    ((40, 40, 40), (0, 0, 0), (128, 128, 160)),
    ((255, 0, 0), (0, 255, 0), (0, 0, 255)),
)
ROOM_COLUMNS = [
    f"{of}_{channel}"
    for of in ("record_ambient", "record_sun", "record_fog", "light", "light_highlight")
    for channel in "rgb"
]


def room_rows(sun: Sun, of: tuple[int, int]) -> list[list[Value]]:
    rows: list[list[Value]] = []
    for colours in ROOM_COLOURS:
        given = sun.colours_in_room(dict(zip(LIGHTING_COLOURS.values(), colours, strict=True)), INDOORS, of)
        rows.append([*(channel for colour in colours for channel in colour), *given])
    return rows


def main() -> None:
    exe, fallout3 = GameExe.locate(), locate_fallout3()
    for name, made_from, columns, rows in (
        ("object-light-passes", exe, PASS_COLUMNS, pass_rows(exe)),
        ("object-light-material", exe, MATERIAL_COLUMNS, material_rows(exe)),
        ("object-light-lamps", exe, LAMP_COLUMNS, lamp_rows(exe)),
        ("object-light-fixed-lights", exe, LIST_COLUMNS, list_rows(exe)),
        ("object-light-room-highlight", exe, ROOM_COLUMNS, room_rows(Sun.oblivion(exe), (DIFFUSE, SPECULAR))),
        (
            "spt-fo3-room-highlight",
            fallout3,
            ROOM_COLUMNS,
            room_rows(Sun.fallout3(fallout3), (FO3_DIFFUSE, FO3_SPECULAR)),
        ),
    ):
        generator = f"re/libspt_re/object_light.py ({name})"
        print(write_cases(name, generator=generator, exe_sha256=made_from.sha256, columns=columns, rows=rows))


if __name__ == "__main__":
    main()
