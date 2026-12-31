// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_SKYRIMLEAFSWAY_HPP
#define LIBSPT_GAMES_SKYRIMLEAFSWAY_HPP

#include <spt/treefile.hpp>

namespace Spt
{
    struct SkyrimLeafVertex
    {
        Vector3 mPosition;
        Vector3 mNormal;
        float mColourAlpha = 1;
    };

    // fLeafAnimDampenDistStart and fLeafAnimDampenDistEnd
    struct SkyrimLeafDampening
    {
        float mStart = 3600;
        float mEnd = 4600;
    };

    // Changes all the time and is below 0 for half of it. The distance is from the eye to the tree's origin, and only
    // weakens what is above 0
    float getSkyrimLeafAmplitude(
        float recordLeafAmplitude, float seconds, float distance, const SkyrimLeafDampening& dampening = {});

    // For a time in seconds
    float getSkyrimLeafRate(float recordLeafFrequency);

    Vector3 swaySkyrimLeaf(const SkyrimLeafVertex& vertex, float amplitude, float rate, float time);
}

#endif
