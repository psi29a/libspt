// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_SUNLIGHT_HPP
#define LIBSPT_GAMES_SUNLIGHT_HPP

#include <spt/treefile.hpp>

namespace Spt
{
    struct SunLight
    {
        Vector3 mTravelDirection;
        Vector3 mColour;
        Vector3 mAmbientColour;
    };
}

#endif
