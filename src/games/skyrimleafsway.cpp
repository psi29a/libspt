// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/skyrimleafsway.hpp>

#include "../arithmetic.hpp"

#include <spt/treefile.hpp>

#include <cmath>

namespace Spt
{
    namespace
    {
        double smoothWave(double phase)
        {
            const double shifted = phase + 0.5;
            const double share = std::abs(2 * (shifted - std::floor(shifted)) - 1);
            return share * share * (3 - 2 * share);
        }
    }

    Vector3 swaySkyrimLeaf(const SkyrimLeafVertex& vertex, float amplitude, float rate, float time)
    {
        const Vector3& position = vertex.mPosition;
        const double phase = static_cast<double>(position.mX) + position.mY + position.mZ;
        const double progress = static_cast<double>(rate) * time;
        const double wave = smoothWave(0.1 * progress + phase) + 0.1 * smoothWave(0.25 * progress + phase);
        return sum(position, scaled(vertex.mNormal, rounded(wave * amplitude * vertex.mColourAlpha)));
    }
}
