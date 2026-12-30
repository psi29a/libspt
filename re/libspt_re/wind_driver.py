# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run both games' per-frame wind code over chosen frames and keep what it computes as oracle cases.

    uv run --project re spt-wind-driver-oracles

Every run starts like a game that has just started. The rotation matrix itself comes from Direct3D's
helper library, so the cases hold the two angles the games give it. notes/wind-driver.md says what
each address is.
"""

from __future__ import annotations

import struct
from collections.abc import Callable, Iterable
from concurrent.futures import ProcessPoolExecutor
from itertools import chain
from typing import ClassVar, Protocol

from libspt_re.emu import Emu
from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import Fallout3
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.oracle import write_cases
from libspt_re.spt_oracles import GameReaders

MATRICES = 4
Frame = tuple[float, float]  # wind speed, seconds since the last frame
Angles = list[tuple[float, float]]

X87_CONTROL = {24: 0x007F, 53: 0x027F}
PROCESSES = 6

DEFAULTS = {
    "rock_time_scale": 2.0,
    "rustle_time_scale": 0.5,
    "rock_speed": 1.0,
    "rustle_speed": 1.0,
    "rock_amount": 1.0,
    "rustle_amount": 1.0,
}
OTHER_SETTINGS = {
    "rock_time_scale": 3.0,
    "rustle_time_scale": 0.7,
    "rock_speed": 0.25,
    "rustle_speed": 0.6,
    "rock_amount": 0.0,
    "rustle_amount": 0.8,
}
OBLIVION_ESM = {
    "rock_time_scale": 1.0,
    "rustle_time_scale": 0.75,
    "rock_speed": 0.85,
    "rustle_speed": 1.5,
    "rock_amount": 0.01,
    "rustle_amount": 0.01,
}
FRAME, SLOW_FRAME = 0.016666668, 0.1

CHANGING: tuple[Frame, ...] = tuple(
    zip(
        (0.3, 0.3, 0.31, 0.35, 0.5, 0.8, 1.0, 0.6, 0.2, 0.05, 0.05, 0.3),
        (FRAME, 0.033, FRAME, 0.02, SLOW_FRAME, FRAME, FRAME, 0.05, FRAME, FRAME, 0.25, FRAME),
        strict=True,
    )
)
RUNS: dict[str, tuple[dict[str, float], tuple[Frame, ...]]] = {
    "constant": (DEFAULTS, ((0.4, FRAME),) * 12),
    "changing": (DEFAULTS, CHANGING),
    "calm": (DEFAULTS, ((0.0, FRAME),) * 6),
    "calm first": (DEFAULTS, ((0.0, FRAME),) * 3 + ((0.4, FRAME),) * 5),
    "stops and starts": (
        DEFAULTS,
        ((0.4, SLOW_FRAME),) * 4 + ((0.0, SLOW_FRAME),) * 3 + ((0.7, SLOW_FRAME),) * 5,
    ),
    "one calm frame": (DEFAULTS, ((0.4, SLOW_FRAME),) * 3 + ((0.0, SLOW_FRAME),) + ((0.4, SLOW_FRAME),) * 3),
    "long": (DEFAULTS, ((0.5, 30.0),) * 8 + ((1.0, 30.0),) * 4),
    "other settings": (OTHER_SETTINGS, CHANGING),
    "settings of Oblivion.esm": (OBLIVION_ESM, CHANGING),
}

COLUMNS = [
    *("run", "frame", "speed", "seconds"),
    *DEFAULTS,
    *(f"phase{i}" for i in range(MATRICES)),
    *(f"{angle}{i}" for i in range(MATRICES) for angle in ("yaw", "pitch")),
    *("rock_amount_now", "rustle_amount_now", "rock_time", "rustle_time"),
]


class Driver(Protocol):
    def frame(self, speed: float, seconds: float) -> list[float]: ...


def _angle_recorder(angles: Angles) -> Callable[[Emu], tuple[int, int]]:
    def record(emu: Emu) -> tuple[int, int]:
        if emu.stack_arg(0) != len(angles):
            raise ValueError("the matrices aren't made in order")
        yaw, pitch = struct.unpack("<2f", struct.pack("<2I", emu.stack_arg(1), emu.stack_arg(2)))
        angles.append((yaw, pitch))
        return 1, 0

    return record


def _floats(emu: Emu, addresses: Iterable[int]) -> list[float]:
    return [emu.rf32(address) for address in addresses]


class OblivionDriver:
    DRIVE = 0x0055E060  # thiscall on the tree manager
    MAKE_MATRIX = 0x007F1760
    MANAGER_SPEED = 0x1C
    SECONDS = 0x00B33E9C
    PHASES = 0x00B39F00
    RESULTS = (0x00B46778, 0x00B46788, 0x00B4672C, 0x00B46730)
    SSE2_MATHS = 0x00BAABDC  # C runtime: sin and cos use SSE2, as on any processor since 2001
    SETTINGS: ClassVar = {
        "rock_time_scale": 0x00B39E28,
        "rustle_time_scale": 0x00B39E30,
        "rock_speed": 0x00B39E38,
        "rustle_speed": 0x00B39E40,
        "rock_amount": 0x00B39E48,
        "rustle_amount": 0x00B39E50,
    }

    def __init__(self, exe: GameExe, settings: dict[str, float], fpu_control: int) -> None:
        readers = GameReaders(exe)
        self.emu = readers.emu
        self.emu.fpu_control = fpu_control
        self.emu.w32(self.SSE2_MATHS, 1)
        self.angles: Angles = []
        self.emu.replace_function(self.MAKE_MATRIX, _angle_recorder(self.angles))
        self.manager = readers.zeroed(0x40)
        for name, value in settings.items():
            self.emu.wf32(self.SETTINGS[name], value)

    def frame(self, speed: float, seconds: float) -> list[float]:
        self.angles.clear()
        self.emu.wf32(self.manager + self.MANAGER_SPEED, speed)
        self.emu.wf32(self.SECONDS, seconds)
        self.emu.call(self.DRIVE, ecx=self.manager)
        phases = _floats(self.emu, (self.PHASES + 4 * i for i in range(MATRICES)))
        return [*phases, *(angle for pair in self.angles for angle in pair), *_floats(self.emu, self.RESULTS)]


class Fallout3Driver:
    FILL_SINE_TABLES = 0x00CACC80
    DRIVE = 0x006CB220  # (camera or 0, paused)
    GET_MANAGER = 0x006CADA0
    MANAGER_SPEED = 0x14
    MAKE_MATRIX = 0x00BAC180
    FIRST_CALL_BEGIN, FIRST_CALL_END, FIRST_CALL_DONE = 0x00D7988F, 0x00D79845, 0x01224178
    SECONDS = 0x0123DB7C
    PHASES = 0x0122417C
    RESULTS = (0x013203B0, 0x013203C0, 0x01320360, 0x01320364)
    SETTINGS: ClassVar = {
        "rock_time_scale": 0x01105090,
        "rustle_time_scale": 0x0110509C,
        "rock_speed": 0x011050A8,
        "rustle_speed": 0x011050B4,
        "rock_amount": 0x011050C0,
        "rustle_amount": 0x011050CC,
    }

    def __init__(self, exe: GameExe, settings: dict[str, float]) -> None:
        fallout3 = Fallout3(exe)
        self.emu = fallout3.emu
        self.angles: Angles = []
        self.manager = fallout3.zeroed(0x40)
        self.emu.replace_function(self.MAKE_MATRIX, _angle_recorder(self.angles))
        self.emu.replace_function(self.GET_MANAGER, lambda _emu: (self.manager, 0))
        self.emu.replace_function(self.FIRST_CALL_BEGIN, self._first_call_begins)
        self.emu.replace_function(self.FIRST_CALL_END, self._first_call_ends)
        self.emu.call(self.FILL_SINE_TABLES)
        for name, value in settings.items():
            self.emu.wf32(self.SETTINGS[name], value)

    def _first_call_begins(self, emu: Emu) -> tuple[int, int]:
        if emu.r32(self.FIRST_CALL_DONE) == 0:
            emu.w32(self.FIRST_CALL_DONE, 0xFFFFFFFF)
        return 0, 0

    def _first_call_ends(self, emu: Emu) -> tuple[int, int]:
        emu.w32(self.FIRST_CALL_DONE, 0x80000001)
        return 0, 0

    def frame(self, speed: float, seconds: float) -> list[float]:
        self.angles.clear()
        self.emu.wf32(self.manager + self.MANAGER_SPEED, speed)
        self.emu.wf32(self.SECONDS, seconds)
        self.emu.call(self.DRIVE, 0, 0)
        phases = _floats(self.emu, (self.PHASES + 4 * i for i in range(MATRICES)))
        return [*phases, *(angle for pair in self.angles for angle in pair), *_floats(self.emu, self.RESULTS)]


def _single(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def _drive_run(run: str, driver: Driver) -> list[list[object]]:
    settings, frames = RUNS[run]
    rows: list[list[object]] = []
    for index, (speed, seconds) in enumerate(frames):
        inputs = [_single(value) for value in (speed, seconds, *settings.values())]
        rows.append([run, index, *inputs, *driver.frame(speed, seconds)])
    return rows


def _oblivion_run(job: tuple[int, str]) -> list[list[object]]:
    bits, run = job
    driver = OblivionDriver(GameExe.locate(), RUNS[run][0], X87_CONTROL[bits])
    return [[bits, *row] for row in _drive_run(run, driver)]


def _fallout3_run(run: str) -> list[list[object]]:
    return _drive_run(run, Fallout3Driver(locate_fallout3(), RUNS[run][0]))


def _write(name: str, exe: GameExe, columns: list[str], rows: list[list[object]]) -> None:
    generator = f"re/libspt_re/wind_driver.py ({name})"
    written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
    print(f"{written}: {len(rows)} cases")


def main() -> None:
    with ProcessPoolExecutor(PROCESSES) as pool:
        oblivion = pool.map(_oblivion_run, [(bits, run) for bits in X87_CONTROL for run in RUNS])
        fallout3 = pool.map(_fallout3_run, RUNS)
        _write("spt-wind-driver", GameExe.locate(), ["x87_bits", *COLUMNS], list(chain.from_iterable(oblivion)))
        _write("spt-fo3-wind-driver", locate_fallout3(), COLUMNS, list(chain.from_iterable(fallout3)))


if __name__ == "__main__":
    main()
