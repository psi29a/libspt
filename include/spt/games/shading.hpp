// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_SHADING_HPP
#define LIBSPT_GAMES_SHADING_HPP

#include <spt/treefile.hpp>

namespace Spt
{
    struct FogRange
    {
        float mStart = 0;
        float mEnd = 0;
    };

    struct Fog
    {
        FogRange mRange;
        float mPower = 1;
        Vector3 mColour;
    };

    struct ColourWithAlpha
    {
        Vector3 mColour;
        float mAlpha = 0;
    };
}

#endif
