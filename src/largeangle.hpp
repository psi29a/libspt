// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LARGEANGLE_HPP
#define LIBSPT_LARGEANGLE_HPP

namespace Spt
{
    inline constexpr float sFirstLargeAngle = 0x1p63f;

    // Within about half a turn of 0, as Oblivion reduces a large angle before it takes the sine or cosine
    // (docs/spec/spt-growth.md, "Vectors, matrices and rotations"). It isn't the same angle: the game's two
    // approximations of pi are too coarse for that. An infinite angle stays as it is
    double reduceLargeAngle(double radians);
}

#endif
