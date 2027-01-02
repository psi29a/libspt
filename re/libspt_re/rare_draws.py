# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Oblivion's tree for seeds whose growth draws "entry 128" of the random numbers' table, one draw in 35 million.

    uv run --project re spt-rare-draw-oracles

The step that leads there has 62 possible results, and the generator can be run backwards from each of them. So
there's a seed for every draw of the made-up file's tree.
"""

from __future__ import annotations

from collections.abc import Iterator
from concurrent.futures import ProcessPoolExecutor

from libspt_re.exe import GameExe
from libspt_re.made_up import edited, made_up_file, valued
from libspt_re.malformed import COLUMNS, JUNK, PROCESSES, DirtyOblivion, outcome
from libspt_re.oracle import write_cases
from libspt_re.spt_models import MODULUS, MULTIPLIER, TABLE_SIZE

RARE_STATES = range(2147483585, MODULUS)
STATES = (2147483585, 2147483601, 2147483616, 2147483627, 2147483640, 2147483646)  # angles finite, then infinite
TRUNK_DRAWS, CHILD_DRAWS = 60, 150
CHILD_SEED_STEP = 3
GIVEN = ["grows", "draw", "state", "seed"]


def seed_before(state: int, draw: int) -> int:
    """The seed after which the first step of draw number `draw`, counted from 1, gives `state`."""
    steps = TABLE_SIZE + 2 * draw - 1
    return state * pow(MULTIPLIER, -steps, MODULUS) % MODULUS


def chosen() -> Iterator[tuple[str, int, int, int]]:
    for branch, draws, step in (("trunk", TRUNK_DRAWS, 0), ("second child", CHILD_DRAWS, 2 * CHILD_SEED_STEP)):
        for draw in range(1, draws + 1):
            for state in (STATES[draw % 4], STATES[4 + draw % 2]):
                seed = seed_before(state, draw) - step
                if seed > 1:
                    yield branch, draw, state, seed


def file_with_seed(seed: int) -> bytes:
    made = made_up_file()
    return edited(made.data, (made.replaced("1002/2005", valued(2005, seed)),))


def _run(given: tuple[str, int, int, int]) -> list[object]:
    DirtyOblivion.processor_has_sse2 = True
    data = file_with_seed(given[-1])
    first, second = (outcome("oblivion", data, junk) for junk in JUNK)
    results = COLUMNS[2:4] + COLUMNS[5:]
    undefined = [column for column, a, b in zip(results, first, second, strict=True) if a != b]
    kept = ["" if a != b else a for a, b in zip(first, second, strict=True)]
    return [*given, *kept[:2], " ".join(undefined), *kept[2:]]


def main() -> None:
    with ProcessPoolExecutor(PROCESSES) as pool:
        rows = list(pool.map(_run, chosen(), chunksize=4))
    written = write_cases(
        "spt-rare-draws",
        generator="re/libspt_re/rare_draws.py",
        exe_sha256=GameExe.locate().sha256,
        columns=[*GIVEN, *COLUMNS[2:]],
        rows=rows,
    )
    print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
