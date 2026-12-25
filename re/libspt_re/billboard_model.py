# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""What docs/spec/spt-format.md (*10003*) says about the library's own billboards, in Python."""

from __future__ import annotations

import math
from collections.abc import Sequence
from dataclasses import dataclass

from libspt_re.spt_models import ALPHA_TEST, OPAQUE, X87_NAN, _fade, rounded

DEGREES = rounded(180 / math.pi)
HALF_FADE_OFFSET = 0.5
FLAT_FADES_FROM, FLAT_FULL_AT = 30.0, 60.0

Corners = list[float]


@dataclass(frozen=True)
class Shape:
    """A tree as its billboards see it."""

    box: Sequence[float]  # min x, y, z, max x, y, z
    diameter: float
    lods: int  # 9011
    mode: int  # 9002
    fade_width: float  # 9003
    fade_exponent: float  # 9004
    fade_offset: float  # 16014


@dataclass(frozen=True)
class Shown:
    alpha: float
    view: int | None  # None: the first quad, chosen without views


def facing_corners(shape: Shape, direction: Sequence[float]) -> Corners:
    turn = rounded(rounded(rounded(math.atan2(direction[1], direction[0])) * DEGREES) / DEGREES)
    cosine, sine = rounded(math.cos(turn)), rounded(math.sin(turn))
    corners = []
    for along, up in ((0.5, 1.0), (-0.5, 1.0), (-0.5, 0.0), (0.5, 0.0)):
        x, y = -sine * along + 0.0, cosine * along + 0.0
        corners += [rounded(shape.diameter * x), rounded(shape.diameter * y), rounded(shape.box[5] * up)]
    return corners


def flat_corners(shape: Shape, *, single: bool) -> Corners:
    low_x, low_y, low_z, high_x, high_y, high_z = shape.box
    height = rounded((rounded(low_z + high_z) if single else low_z + high_z) * 0.5)
    return [
        value
        for x, y in ((high_x, high_y), (low_x, high_y), (low_x, low_y), (high_x, low_y))
        for value in (x, y, height)
    ]


def flat_alpha(direction: Sequence[float], *, single: bool) -> float:
    if abs(direction[2]) > 1:
        return X87_NAN
    r = rounded if single else float
    rise = rounded(rounded(math.asin(direction[2])) * DEGREES)
    fading = rounded(1.0 - r(r(rise - FLAT_FADES_FROM) / (FLAT_FULL_AT - FLAT_FADES_FROM)))
    return rounded(r(min(max(fading, 0.0), 1.0) * (OPAQUE - ALPHA_TEST)) + ALPHA_TEST)


def _faded(shape: Shape, level: float, count: int, width: float, *, single: bool) -> list[tuple[int, float]]:
    offset = HALF_FADE_OFFSET if shape.mode == 2 else shape.fade_offset
    return _fade({9003: width, 9004: shape.fade_exponent}, level, count, offset, single)


def tree_alpha(shape: Shape, level: float, *, single: bool) -> float | None:
    """The alpha of the billboard as the last LOD, or None when it isn't drawn."""
    choice = _faded(shape, level, shape.lods + 1, shape.fade_width, single=single)
    return dict(choice).get(shape.lods)


def views_shown(
    shape: Shape, direction: Sequence[float], views: int, alpha: float, *, nearest_only: bool, single: bool
) -> list[Shown]:
    r = rounded if single else float
    share = rounded(r(alpha - ALPHA_TEST) / (OPAQUE - ALPHA_TEST))
    around = rounded(rounded(math.atan2(-direction[1], -direction[0])) * DEGREES)
    if around < 0:
        around = rounded(around + 360.0)
    half_view = rounded(0.5 / views)
    span = r(rounded(1.0 - half_view) - half_view)
    place = rounded(r(span * rounded(around / 360.0)) + half_view)
    chosen = _faded(shape, place, views, half_view, single=single)
    if len(chosen) == 1:
        chosen.append((-1, OPAQUE))
    (first, first_alpha), (second, second_alpha) = (((views - 1 - index) % views, own) for index, own in chosen)
    if nearest_only:
        nearest = first if first_alpha < second_alpha else second
        return [Shown(rounded(r((OPAQUE - ALPHA_TEST) * share) + ALPHA_TEST), nearest)]
    return [
        Shown(rounded(r(share * r(OPAQUE - own)) + own), view)
        for view, own in ((first, first_alpha), (second, second_alpha))
    ]
