# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Which thread of Fallout 3 updates the scene, and with it chooses the trees' LODs.

    uv run --project re spt-fo3-lod-thread-oracles

Addresses are in notes/fo3-tree-shadows.md.
"""

import itertools

from libspt_re.exe import GameExe
from libspt_re.fo3_oracles import locate as locate_fallout3
from libspt_re.fo3_tree_shadows import _run_to
from libspt_re.oracle import write_cases
from libspt_re.tree_parts import Game
from libspt_re.tree_shaders import Rows

THREADS = 0x01105224
COUNT_THREADS, THREADS_COUNTED = 0x009B32A6, 0x009B32C6  # a part of the start
FRAME_UPDATE, FRAME_UPDATED = 0x009B1192, 0x009B11F2  # a part of the main thread's frame
START_HELPERS, START_HELPER = 0x007FF9C0, 0x007FF850
UPDATE_SCENE = 0x006E3A80
JOBS_DONE, ALL_JOBS = 0x01226B44, 7
SCENE_NOT_LOADED = 0x0123C5C8

# What the frame and the helpers call besides, with the number of stack arguments each takes.
OTHER_WORK = {
    **{0x008DC170: 1, 0x008DBDF0: 1, 0x006E3D30: 0, 0x009B15E0: 0, 0x009CC080: 0, 0x0081BC70: 1, 0x008D8B90: 0},
    **{0x008D6280: 0, 0x006E1EF0: 0, 0x008D8C10: 0, 0x0081BD80: 0, 0x008DA3D0: 2, 0x008D8D90: 0, 0x008DA0D0: 3},
    **{0x004B7B10: 2, 0x008D8D40: 0, 0x008D8C50: 0, 0x0059B7C0: 0, 0x00665930: 0, 0x006697E0: 0, 0x009CC0C0: 0},
    **{0x00785430: 0, 0x00785470: 0},
}


def scene_updates(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, helpers = game.emu, game.zeroed(64)
    for i in range(2):
        emu.w32(helpers + 4 * i, game.zeroed(64))
    updates: list[int] = []
    for function, arguments in OTHER_WORK.items():
        emu.replace_function(function, lambda _e, pops=arguments: (0, pops))
    jobs: list[int] = []
    emu.replace_function(START_HELPER, lambda e: (jobs.append(e.stack_arg(2)) or 0, 5))
    emu.replace_function(UPDATE_SCENE, lambda _e: (updates.append(1) or 0, 1))
    emu.hook_import("KERNEL32.dll!WaitForSingleObject", lambda _e: (0, 2))
    emu.stop_at(THREADS_COUNTED, "the start")
    emu.stop_at(FRAME_UPDATED, "the frame")
    emu.write(SCENE_NOT_LOADED, b"\0")
    rows: Rows = []
    for processors in (1, 2, 3, 4, 8, 32):
        emu.w32(THREADS, processors)
        _run_to(emu, COUNT_THREADS, "the start")
        threads = emu.r32(THREADS)
        updates.clear()
        _run_to(emu, FRAME_UPDATE, "the frame")
        by_main = len(updates)
        updates.clear()
        emu.w32(JOBS_DONE, ALL_JOBS)
        jobs.clear()
        emu.call(START_HELPERS, ecx=helpers)
        for job in jobs:
            emu.call(job)
        rows.append([processors, threads, by_main, len(jobs), len(updates)])
    return rows


COLUMNS = ["processors", "threads", "updates_by_main_thread", "helpers", "updates_by_helpers"]

UPDATES_OF_TREE = {"all": 0x006D11C0, "moved": 0x006D12C0}
UPDATE_NODE = {0x00C8F490: 2, 0x00C8F890: 2}
TREES_ON, TREE_MANAGER, MANAGER_ON = 0x011050E4, 0x006CADA0, 0x18
IS_IN_VIEW, CHOOSE_LOD_SLOT = 0x00606D90, 0x144


def tree_updates(exe: GameExe) -> Rows:
    game = Game.fallout3(exe)
    emu, zeroed = game.emu, game.zeroed
    manager, time, table, tree, choose = zeroed(64), zeroed(64), zeroed(CHOOSE_LOD_SLOT + 4), zeroed(64), zeroed(16)
    chosen: list[int] = []
    in_view = 0
    emu.w32(tree, table)
    emu.w32(table + CHOOSE_LOD_SLOT, choose)
    emu.write(TREES_ON, b"\1")
    emu.write(manager + MANAGER_ON, b"\1")
    for function, arguments in UPDATE_NODE.items():
        emu.replace_function(function, lambda _e, pops=arguments: (0, pops))
    emu.replace_function(TREE_MANAGER, lambda _e: (manager, 0))
    emu.replace_function(IS_IN_VIEW, lambda _e: (in_view, 0))
    emu.replace_function(choose, lambda _e: (chosen.append(1) or 0, 1))
    rows: Rows = []
    for (update, function), seconds, in_view in itertools.product(UPDATES_OF_TREE.items(), (0.0, 0.5, 100.0), (0, 1)):
        emu.wf32(time, seconds)
        chosen.clear()
        emu.call(function, time, 0, ecx=tree)
        rows.append([update, seconds, in_view, len(chosen)])
    return rows


TREE_COLUMNS = ["update", "time", "in_view", "lod_chosen"]


def main() -> None:
    exe = locate_fallout3()
    for name, columns, rows in (
        ("spt-fo3-scene-update-thread", COLUMNS, scene_updates(exe)),
        ("spt-fo3-tree-update", TREE_COLUMNS, tree_updates(exe)),
    ):
        generator = f"re/libspt_re/fo3_lod_thread.py ({name})"
        written = write_cases(name, generator=generator, exe_sha256=exe.sha256, columns=columns, rows=rows)
        print(f"{written}: {len(rows)} cases")


if __name__ == "__main__":
    main()
