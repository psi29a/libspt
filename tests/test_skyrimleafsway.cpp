// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/games/skyrimleafsway.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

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

    TEST(SkyrimLeafSway, LeavesVerticesWithoutAlphaStill)
    {
        const Spt::Vector3 position{ .mX = 1, .mY = 2, .mZ = 3.25f };
        const Spt::Vector3 moved = Spt::swaySkyrimLeaf(
            { .mPosition = position, .mNormal = { .mX = 0, .mY = 0, .mZ = 1 }, .mColourAlpha = 0 }, 5, 1, 2);
        EXPECT_EQ(moved.mZ, position.mZ);
    }
}
