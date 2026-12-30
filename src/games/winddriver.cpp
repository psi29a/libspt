// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/winddriver.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/wind.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Spt
{
    namespace
    {
        struct SwayFrequencies
        {
            float mYaw;
            float mPitch;
        };

        constexpr std::array<SwayFrequencies, sDrivenWindMatrixCount> sFrequencies{ {
            { .mYaw = 0.15f, .mPitch = 0.17f },
            { .mYaw = 0.25f, .mPitch = 0.15f },
            { .mYaw = 0.19f, .mPitch = 0.05f },
            { .mYaw = 0.15f, .mPitch = 0.22f },
        } };
        constexpr std::size_t sMatrixThatMovesLeaves = 2;

        class SineTables
        {
        public:
            SineTables()
            {
                constexpr float step = 0.012271846644580364f;
                float angle = 0;
                for (std::size_t i = 0; i < sSize; ++i)
                {
                    const SineCosine values(angle);
                    mSines.at(i) = values.mSine;
                    mCosines.at(i) = values.mCosine;
                    angle += step;
                }
            }

            float getSine(float angle) const { return mSines.at(indexOf(angle)); }
            float getCosine(float angle) const { return mCosines.at(indexOf(angle)); }

        private:
            static constexpr std::size_t sSize = 512;

            static std::size_t indexOf(float angle)
            {
                constexpr float entriesPerRadian = 81.4873275756836f;
                return static_cast<std::uint32_t>(truncated(angle * entriesPerRadian)) % sSize;
            }

            std::array<float, sSize> mSines{};
            std::array<float, sSize> mCosines{};
        };

        SwayAngles findUnitAngles(float yaw, float pitch, Game game)
        {
            if (game == Game::Oblivion)
                return { .mYaw = SineCosine(yaw).mSine, .mPitch = SineCosine(pitch).mCosine };
            static const SineTables tables;
            return { .mYaw = tables.getSine(yaw), .mPitch = tables.getCosine(pitch) };
        }

        struct LeafSettings
        {
            float mTimeScale;
            float mAmountSwayInfluence;
            float mSpeedSwayInfluence;
        };

        struct LeafSettingsInPlay
        {
            LeafSettings mRock;
            LeafSettings mRustle;
        };

        // Oblivion.esm overrides all six of the executable's, which are Fallout 3's
        constexpr LeafSettingsInPlay sOblivionInPlay{
            .mRock = { .mTimeScale = 1, .mAmountSwayInfluence = 0.01f, .mSpeedSwayInfluence = 0.85f },
            .mRustle = { .mTimeScale = 0.75f, .mAmountSwayInfluence = 0.01f, .mSpeedSwayInfluence = 1.5f },
        };
        constexpr LeafSettingsInPlay sFallout3InPlay{
            .mRock = { .mTimeScale = 2, .mAmountSwayInfluence = 1, .mSpeedSwayInfluence = 1 },
            .mRustle = { .mTimeScale = 0.5f, .mAmountSwayInfluence = 1, .mSpeedSwayInfluence = 1 },
        };

        float influencedBy(float sway, float influence)
        {
            return sway * influence * 0.5f + (1.f - influence);
        }
    }

    // Oblivion runs its wind on the main thread, where the x87 rounds each step to single precision too
    void advanceWind(DrivenWind& wind, float speed, float seconds, const WindDriverSettings& settings, Game game)
    {
        const float lastSpeed = wind.mLastSpeed.value_or(speed);
        const float pace = speed * 20.f;
        const float greatestAngle = speed * 0.61f;
        float sway = 0;
        for (std::size_t i = 0; i < sDrivenWindMatrixCount; ++i)
        {
            float& phase = wind.mPhases.at(i);
            phase += seconds;
            if (speed != 0)
                phase = phase * lastSpeed / speed;
            const SwayFrequencies& frequencies = sFrequencies.at(i);
            const SwayAngles unit
                = findUnitAngles(pace * frequencies.mYaw * phase, pace * frequencies.mPitch * phase, game);
            wind.mAngles.at(i) = { .mYaw = unit.mYaw * greatestAngle, .mPitch = unit.mPitch * greatestAngle };
            if (i == sMatrixThatMovesLeaves)
                sway = std::abs(unit.mYaw) + std::abs(unit.mPitch);
        }
        wind.mLastSpeed = speed;

        const LeafSettingsInPlay& inPlay = game == Game::Fallout3 ? sFallout3InPlay : sOblivionInPlay;
        const LeafSettings rock{ .mTimeScale = settings.mRockTimeScale.value_or(inPlay.mRock.mTimeScale),
            .mAmountSwayInfluence = settings.mRockAmountSwayInfluence.value_or(inPlay.mRock.mAmountSwayInfluence),
            .mSpeedSwayInfluence = settings.mRockSpeedSwayInfluence.value_or(inPlay.mRock.mSpeedSwayInfluence) };
        const LeafSettings rustle{ .mTimeScale = settings.mRustleTimeScale.value_or(inPlay.mRustle.mTimeScale),
            .mAmountSwayInfluence = settings.mRustleAmountSwayInfluence.value_or(inPlay.mRustle.mAmountSwayInfluence),
            .mSpeedSwayInfluence = settings.mRustleSpeedSwayInfluence.value_or(inPlay.mRustle.mSpeedSwayInfluence) };
        wind.mRockAmount = influencedBy(sway, rock.mAmountSwayInfluence) * speed;
        wind.mRustleAmount = influencedBy(sway, rustle.mAmountSwayInfluence) * speed;
        wind.mRockTime += rock.mTimeScale * seconds * influencedBy(sway, rock.mSpeedSwayInfluence);
        wind.mRustleTime += rustle.mTimeScale * seconds * influencedBy(sway, rustle.mSpeedSwayInfluence);
    }

    WindMatrix makeWindMatrix(const SwayAngles& angles)
    {
        const SineCosine yaw(angles.mYaw);
        const SineCosine pitch(angles.mPitch);
        return { yaw.mCosine, 0, -yaw.mSine, 0, //
            pitch.mSine * yaw.mSine, pitch.mCosine, pitch.mSine * yaw.mCosine, 0, //
            pitch.mCosine * yaw.mSine, -pitch.mSine, pitch.mCosine * yaw.mCosine, 0, //
            0, 0, 0, 1 };
    }
}
