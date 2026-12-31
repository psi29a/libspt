// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/games/skyrimleafsway.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

namespace
{
    using SptTest::number;
    using SptTest::OracleCase;

    TEST(SkyrimLeafSway, IsTheShaders)
    {
        for (const OracleCase& oracle : SptTest::readOracle("skyrim-leaf-sway"))
        {
            const auto vector = [&](const std::string& prefix) {
                return Spt::Vector3{ .mX = number(oracle, prefix + "x"),
                    .mY = number(oracle, prefix + "y"),
                    .mZ = number(oracle, prefix + "z") };
            };
            const Spt::Vector3 moved = Spt::swaySkyrimLeaf({ .mPosition = vector(""),
                                                               .mNormal = vector("normal_"),
                                                               .mColourAlpha = number(oracle, "vertex_alpha") },
                number(oracle, "amplitude"), number(oracle, "rate"), number(oracle, "time"));
            const Spt::Vector3 expected = vector("moved_");
            SCOPED_TRACE(oracle.at("x") + " " + oracle.at("time") + " " + oracle.at("vertex_alpha"));
            constexpr float tolerance = 2e-4f;
            EXPECT_NEAR(moved.mX, expected.mX, tolerance);
            EXPECT_NEAR(moved.mY, expected.mY, tolerance);
            EXPECT_NEAR(moved.mZ, expected.mZ, tolerance);
        }
    }

    struct Reach
    {
        float mOutwards = 0;
        float mInwards = 0;
    };

    Reach findReach(float distance, const Spt::SkyrimLeafDampening& dampening)
    {
        Reach reach;
        constexpr int stepsPerSecond = 20;
        constexpr int longerThanARound = 67 * stepsPerSecond;
        for (int step = 0; step < longerThanARound; ++step)
        {
            const float amplitude = Spt::getSkyrimLeafAmplitude(
                100, static_cast<float>(step) / static_cast<float>(stepsPerSecond), distance, dampening);
            reach.mOutwards = std::max(reach.mOutwards, amplitude);
            reach.mInwards = std::max(reach.mInwards, -amplitude);
        }
        return reach;
    }

    TEST(SkyrimLeafAmplitude, IsWeakenedByDistanceOnlyOutwards)
    {
        // The test cases of the specification
        constexpr float distance = 4033;
        constexpr float tolerance = 0.1f;
        const Reach shipped = findReach(distance, {});
        EXPECT_NEAR(shipped.mOutwards, 41.7f, tolerance);
        EXPECT_NEAR(shipped.mInwards, 73.5f, tolerance);
        const Reach nearer = findReach(distance, { .mStart = 3000, .mEnd = 4400 });
        EXPECT_NEAR(nearer.mOutwards, 19.3f, tolerance);
        EXPECT_NEAR(nearer.mInwards, 73.5f, tolerance);
        EXPECT_NEAR(findReach(0, {}).mOutwards, 73.5f, tolerance);
        const Reach beyond = findReach(5000, {});
        EXPECT_EQ(beyond.mOutwards, 0);
        EXPECT_NEAR(beyond.mInwards, 73.5f, tolerance);
    }

    TEST(SkyrimLeafAmplitude, StopsAtOnceWithoutARangeToFadeOver)
    {
        const Spt::SkyrimLeafDampening sudden{ .mStart = 1000, .mEnd = 1000 };
        constexpr float outwards = 5;
        EXPECT_GT(Spt::getSkyrimLeafAmplitude(1, outwards, 1000, sudden), 0);
        EXPECT_EQ(Spt::getSkyrimLeafAmplitude(1, outwards, 1001, sudden), 0);
    }

    TEST(SkyrimLeafRate, GivesTheWavesOfTheGame)
    {
        // The main wave of the formula turns once for each 10 of rate and time
        constexpr float wavesPerRate = 0.1f;
        EXPECT_FLOAT_EQ(wavesPerRate * Spt::getSkyrimLeafRate(2), 3.6f);
        EXPECT_FLOAT_EQ(wavesPerRate * Spt::getSkyrimLeafRate(0.5f), 0.9f);
    }

    TEST(SkyrimLeafSway, LeavesVerticesWithoutAlphaStill)
    {
        const Spt::Vector3 position{ .mX = 1, .mY = 2, .mZ = 3.25f };
        const Spt::Vector3 moved = Spt::swaySkyrimLeaf(
            { .mPosition = position, .mNormal = { .mX = 0, .mY = 0, .mZ = 1 }, .mColourAlpha = 0 }, 5, 1, 2);
        EXPECT_EQ(moved.mZ, position.mZ);
    }
}
