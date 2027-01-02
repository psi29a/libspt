# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import math
from fractions import Fraction

import pytest
from test_malformed import PARTS, _rows, grown

from libspt_re.rare_draws import RARE_STATES, TRUNK_DRAWS, file_with_seed, seed_before
from libspt_re.spt_models import (
    DEFAULT_LEAF_GROUPS,
    Generator,
    GrowthOrder,
    SptError,
    _reduced,
    read_spt,
    with_starting_values,
)

ROWS = _rows("spt-rare-draws")
SAME_WITH_POSITIONS_THAT_ARE_NOT_NUMBERS = {"vertices", "colours_sha256", "texcoords_sha256", "wind_weights_sha256"}


def _order(data: bytes) -> GrowthOrder:
    tree = with_starting_values(read_spt(data))
    order = GrowthOrder(tree)
    order.grow(tree.properties[2005])
    return order


def _every_position_is_a_number(order: GrowthOrder) -> bool:
    points = [vertex.position for vertex in order.vertices] + [leaf.centre for leaf in order.leaves]
    return all(math.isfinite(value) for point in points for value in point)


def test_the_seed_gives_the_state_at_the_draw():
    for draw in (1, 2, TRUNK_DRAWS):
        generator = Generator(seed_before(RARE_STATES[0], draw))
        for _ in range(draw - 1):
            generator.draw()
        generator.step()
        assert generator.state == RARE_STATES[0]


@pytest.mark.parametrize("part", range(PARTS))
def test_trees_with_a_rare_draw(part: int):
    wrong, whole = [], 0
    for row in ROWS[part::PARTS]:
        data = file_with_seed(int(row["seed"]))
        if row["growth"] == "out of range":
            with pytest.raises(SptError):
                _order(data)
            continue
        order, got = _order(data), grown(data, single=False)
        if not _every_position_is_a_number(order):
            got = {name: got[name] for name in SAME_WITH_POSITIONS_THAT_ARE_NOT_NUMBERS}
        else:
            whole += 1
        if any(not 0 <= leaf.group < DEFAULT_LEAF_GROUPS for leaf in order.leaves):
            del got["leaf_corners_sha256"]
        different = [name for name, value in got.items() if row[name] != value]
        if different:
            wrong.append((row["grows"], row["draw"], row["state"], different))
    assert not wrong, wrong
    assert whole > len(ROWS) / PARTS / 2


def test_a_large_angle_is_reduced_with_both_rounded_pis():
    angle = -6.524832352806145e34
    exact = float(Fraction(angle) % (2 * Fraction(math.pi)))
    assert abs(_reduced(angle)) <= math.pi * 1.0000001
    assert abs(math.cos(_reduced(angle)) - math.cos(exact)) > 0.01
    assert _reduced(2.0**62) == 2.0**62
