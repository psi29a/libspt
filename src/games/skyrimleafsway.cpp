// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/skyrimleafsway.hpp>

#include "../arithmetic.hpp"

#include <spt/treefile.hpp>

#include <cmath>
#include <numbers>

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

        double getShareLeft(float distance, const SkyrimLeafDampening& dampening)
        {
            if (distance <= dampening.mStart)
                return 1;
            if (distance >= dampening.mEnd)
                return 0;
            return (static_cast<double>(dampening.mEnd) - distance)
                / (static_cast<double>(dampening.mEnd) - dampening.mStart);
        }
    }

    float getSkyrimLeafAmplitude(
        float recordLeafAmplitude, float seconds, float distance, const SkyrimLeafDampening& dampening)
    {
        // Fitted to films of the game
        constexpr double secondsPerRound = 66.7;
        const double angle = 2 * std::numbers::pi * (seconds / secondsPerRound);
        const double swell = (std::sin(angle) + std::sin(3 * angle) + std::sin(5 * angle) + std::sin(7 * angle)) / 4;
        const double amplitude = recordLeafAmplitude * swell;
        return rounded(amplitude > 0 ? amplitude * getShareLeft(distance, dampening) : amplitude);
    }

    float getSkyrimLeafRate(float recordLeafFrequency)
    {
        constexpr float measuredFactor = 18;
        return measuredFactor * recordLeafFrequency;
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
