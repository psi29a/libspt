// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/treewind.hpp>

#include "treewind.hpp"

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// All of this is in single precision for both games: Oblivion's main thread runs the x87 at 24 bits.
namespace Spt
{
    namespace
    {
        constexpr std::array<Vector2, TreeWind::sMatrixCount> sFrequencies{ { { .mX = 0.15f, .mY = 0.17f },
            { .mX = 0.25f, .mY = 0.15f }, { .mX = 0.19f, .mY = 0.05f }, { .mX = 0.15f, .mY = 0.22f } } };

        constexpr std::size_t sSineTableSize = 512;

        SineCosine lookUpSineCosine(float angle)
        {
            static const auto table = [] {
                constexpr float step = 0.012271846644580364f;
                std::vector<SineCosine> entries;
                entries.reserve(sSineTableSize);
                for (float entryAngle = 0; entries.size() < sSineTableSize; entryAngle += step)
                    entries.emplace_back(static_cast<double>(entryAngle));
                return entries;
            }();
            constexpr float entriesPerRadian = 81.4873275756836f;
            const auto entry = static_cast<std::uint32_t>(truncated(angle * entriesPerRadian));
            return table[entry % sSineTableSize];
        }

        // Turns row vectors about y by the yaw after turning them about x by the pitch
        WindMatrix makeTurn(const WindAngles& angles)
        {
            const SineCosine yaw(static_cast<double>(angles.mYaw));
            const SineCosine pitch(static_cast<double>(angles.mPitch));
            return { yaw.mCosine, 0, -yaw.mSine, 0, pitch.mSine * yaw.mSine, pitch.mCosine, pitch.mSine * yaw.mCosine,
                0, pitch.mCosine * yaw.mSine, -pitch.mSine, pitch.mCosine * yaw.mCosine, 0, 0, 0, 0, 1 };
        }

        float influencedBySway(float sway, float influence)
        {
            return sway * influence * 0.5f + (1 - influence);
        }
    }

    WindAngles findWindAngles(std::size_t matrix, float phase, float speed, Game game)
    {
        const float frequencyScale = speed * 20;
        const float yaw = frequencyScale * sFrequencies.at(matrix).mX * phase;
        const float pitch = frequencyScale * sFrequencies.at(matrix).mY * phase;
        if (game == Game::Fallout3)
            return { .mYaw = lookUpSineCosine(yaw).mSine, .mPitch = lookUpSineCosine(pitch).mCosine };
        return { .mYaw = SineCosine(static_cast<double>(yaw)).mSine,
            .mPitch = SineCosine(static_cast<double>(pitch)).mCosine };
    }

    float getStrongestWindTurn(float speed)
    {
        return speed * 0.61f;
    }

    void advanceTreeWind(TreeWind& wind, float speed, float seconds, Game game, const LeafSwaySettings& settings)
    {
        constexpr std::size_t matrixThatSwaysLeaves = 2;
        const float previousSpeed = wind.mPreviousSpeed.value_or(speed);
        wind.mPreviousSpeed = speed;
        const float strongestTurn = getStrongestWindTurn(speed);
        float sway = 0;
        for (std::size_t i = 0; i < TreeWind::sMatrixCount; ++i)
        {
            float& phase = wind.mPhases[i];
            phase += seconds;
            if (speed != 0)
                phase = phase * previousSpeed / speed;
            const WindAngles angles = findWindAngles(i, phase, speed, game);
            wind.mMatrices[i]
                = makeTurn({ .mYaw = angles.mYaw * strongestTurn, .mPitch = angles.mPitch * strongestTurn });
            if (i == matrixThatSwaysLeaves)
                sway = std::abs(angles.mYaw) + std::abs(angles.mPitch);
        }

        wind.mRockAmount = influencedBySway(sway, settings.mRockAmountInfluence) * speed;
        wind.mRustleAmount = influencedBySway(sway, settings.mRustleAmountInfluence) * speed;
        wind.mRockTime += settings.mRockTimeScale * seconds * influencedBySway(sway, settings.mRockSpeedInfluence);
        wind.mRustleTime
            += settings.mRustleTimeScale * seconds * influencedBySway(sway, settings.mRustleSpeedInfluence);
    }
}
