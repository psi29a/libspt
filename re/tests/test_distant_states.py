# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""How distant trees are drawn, shown and hidden, and what a tree record sets, as the specification says."""

import pytest

from libspt_re.oracle import ORACLES, read_cases

Case = dict[str, str]
GAMES = ("spt", "spt-fo3")


def _rows(name: str) -> list[Case]:
    _, columns, rows = read_cases(ORACLES / f"{name}.tsv")
    return [dict(zip(columns, row, strict=True)) for row in rows]


def _numbers(case: Case) -> dict[str, float]:
    return {column: float(value) for column, value in case.items() if value}


def test_billboard_blending():
    for case in _rows("spt-billboard-blending"):
        assert case["blending"] == str(int(int(case["shader_model"]) >= 2))
        assert (case["alpha_test"], case["comparison"], case["reference"]) == ("1", "greater", "0")


def test_mipmap_bias():
    for case in _rows("spt-billboard-mipmap-bias"):
        setting = "lod_tree_bias" if case["what"] == "distant billboards" else "local_tree_bias"
        assert case["bias_while_drawn"] == case[setting]
        assert float(case["bias_after"]) == 0


def test_which_passes_have_a_mipmap_bias():
    for case in _rows("spt-billboard-passes"):
        biased = case["what"] != "tree branch" and case["extra_lights"] == "0"
        assert case["passes_with_mipmap_bias"] == str(int(biased)), case


def test_stand_in():
    for case in _rows("spt-billboard-stand-in"):
        distant, model, stand_in, screen = (
            case[column] == "1"
            for column in ("visible_when_distant", "has_model", "model_is_stand_in", "loading_screen")
        )
        assert case["tree_load_asked"] == "1"
        assert case["stand_in_made"] == str(int(distant and not model and not screen)), case
        assert case["stand_in_removed"] == str(int(distant and stand_in)), case


def test_city_settings():
    for case in _rows("spt-billboard-city"):
        value = _numbers(case)
        city = "_city" if case["worldspace_has_parent"] == "1" else ""
        inside = 5 // 2
        edge = inside + int(value["distant_count"])
        farthest = min(inside + int(value[f"tree_range{city}"]), edge) if value[f"distant_count{city}"] else inside
        assert value["cells_shown"] == (2 * farthest + 1) ** 2 - (2 * inside + 1) ** 2, case
        assert value.get("farthest_cell", inside) == farthest
        assert value["fade_end"] == 4096 * (value["distant_count"] + 2.5)


def test_hidden_distant_trees():
    for case in _rows("spt-fo3-distant-tree-hiding"):
        if case["step"] == "0":
            made = read = hidden = False
            world = file = 0
        event = case["event"]
        if event == "make":
            made = True
        elif event == "hide":
            if read:
                hidden = True
            elif made:
                file += 1
            else:
                world += 1
        elif event == "unhide" and read:
            hidden = False
        elif event == "read":
            read, hidden, file = True, hidden or file > 0, 0
        elif event == "update" and made:
            hidden = hidden or (read and world > 0)
            file += world * (not read)
            world = 0
        expected = [str(world), str(file) if made else "", "", ""]
        if read:
            expected[2:] = ["0" if hidden else "1.25", "0.75"]
        columns = ("waiting_for_block", "waiting_for_file", "drawn_scale", "other_drawn_scale")
        assert [case[column] for column in columns] == expected, case


def test_distant_tree_switches():
    for case in _rows("spt-fo3-distant-tree-switches"):
        switches = (case["distant_land"], case["land_manager"], case["use_distant_trees"])
        assert case["looks_for_trees"] == str(int(set(switches) == {"1"}))


def test_distant_tree_form_ids():
    for case in _rows("spt-fo3-distant-tree-form-ids"):
        low = int(case["reference_form_id"], 16) & 0xFFFFFF
        assert int(case["looked_up_form_id"], 16) == low + (case["file_has_masters"] == "1") * 0x1000000


def test_distant_tree_atlas():
    for case in _rows("spt-fo3-distant-tree-atlas"):
        atlas = "TreeSwampLOD.dds" if case["worldspace"].startswith("DLC4") else "TreeDeadLOD.dds"
        assert case["atlas"] == f"Textures\\Landscape\\Trees\\{atlas}"


def test_distant_tree_passes():
    special = {"7": "none", "15": "silhouette"}
    for case in _rows("spt-fo3-distant-tree-passes"):
        assert case["pass"] == special.get(case["drawing_mode"], "colour")


def _in(value: float, low: float, high: float) -> bool:
    return low <= value <= high


@pytest.mark.parametrize("game", GAMES)
def test_record_values(game: str):
    for case in _rows(f"{game}-record-values"):
        value = _numbers(case)
        for name, high in (("branch_dimming", 1.0), ("leaf_dimming", 1.0), ("corner_bend", float("inf"))):
            chosen = value[f"ini_{name}"] if _in(value[f"ini_{name}"], 0, high) else value[f"record_{name}"]
            assert value.get(f"used_{name}") == (chosen if _in(chosen, 0, high) else None), case
        pairs = [tuple(value[f"{of}_{end}_bud_angle"] for end in ("least", "greatest")) for of in ("ini", "record")]
        valid = [pair for pair in pairs if 0 <= pair[0] <= pair[1] <= 90]
        used = tuple(value.get(f"used_{end}_bud_angle") for end in ("least", "greatest"))
        assert used == (valid[0] if valid else (None, None)), case


@pytest.mark.parametrize("game", GAMES)
def test_texture_paths(game: str):
    for case in _rows(f"{game}-texture-paths"):
        branch = f"Textures\\Trees\\Branches\\{case['branch_texture']}"[:-3] + "dds"
        assert case["branch_path"] == branch
        folder, _, file = branch.rpartition("\\")
        stem, dot, extension = file.rpartition(".")
        normal_map = f"Data\\{folder}\\{stem.rpartition('_')[0] or stem}_n.{extension}" if dot else ""
        assert case["normal_map_path"] == normal_map
        assert case["leaf_path"] == f"Textures\\Trees\\Leaves\\{case['icon']}"
        model, dot, _ = case["model"].partition(".")
        assert case["billboard_path"] == f"Textures\\Trees\\Billboards{model}" + (".dds" if dot else "")


@pytest.mark.parametrize("game", GAMES)
def test_one_tree_per_record(game: str):
    first_seed: dict[str, str] = {}
    for case in _rows(f"{game}-tree-sharing"):
        assert case["seed_of_shown_tree"] == first_seed.setdefault(case["record"], case["seed"])
        assert int(case["trees_grown"]) == len(first_seed)
