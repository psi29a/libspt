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

    Vector3 swaySkyrimLeaf(const SkyrimLeafVertex& vertex, float amplitude, float rate, float time);
}

#endif
