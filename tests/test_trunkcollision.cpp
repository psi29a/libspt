// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/tree.hpp>

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Trunk;
    using Spt::TrunkCollision;

    std::vector<float> floatsFromBits(const std::string& commaSeparated)
    {
        std::vector<float> numbers;
        std::istringstream stream(commaSeparated);
        for (std::string bits; std::getline(stream, bits, ',');)
            numbers.push_back(SptTest::floatFromBits(bits));
        return numbers;
    }

    void compareCapsules(std::string_view oracleName, Game game)
    {
        for (const SptTest::OracleCase& oracle : SptTest::readOracle(oracleName))
        {
            SCOPED_TRACE(oracle.at("height") + " high, radius " + oracle.at("radius"));
            const Trunk alreadyScaled{ .mBareHeight = SptTest::floatFromBits(oracle.at("height")),
                .mThickness = 2 * SptTest::floatFromBits(oracle.at("radius")) };
            const auto [bottom, top, radius]
                = Spt::makeTrunkCapsule(alreadyScaled, 1, game, Spt::sHavokUnitsPerGameUnit);
            EXPECT_EQ((std::vector{ bottom.mX, bottom.mY, bottom.mZ, top.mX, top.mY, top.mZ, radius }),
                floatsFromBits(oracle.at("capsule")));
        }
    }

    TEST(TrunkCapsule, IsTheGames)
    {
        compareCapsules("spt-trunk-capsules", Game::Oblivion);
        compareCapsules("spt-fo3-trunk-capsules", Game::Fallout3);
    }

    TEST(TrunkCapsule, StandsOnTheGroundAndGrowsWithTheReference)
    {
        const auto [bottom, top, radius]
            = Spt::makeTrunkCapsule({ .mBareHeight = 200, .mThickness = 40 }, 2, Game::Oblivion);
        EXPECT_EQ(radius, 40);
        EXPECT_EQ(bottom.mZ, 40);
        EXPECT_EQ(top.mZ, 360);
    }

    TEST(TrunkCollision, NeedsATrunkHigherThan64BeforeScaling)
    {
        constexpr bool hasNif = true;
        const Trunk low{ .mBareHeight = 64, .mThickness = 10 };
        const Trunk high{ .mBareHeight = 64.25f, .mThickness = 10 };
        for (const float scale : { 0.5f, 1.f, 2.f })
        {
            SCOPED_TRACE(scale);
            EXPECT_EQ(Spt::chooseTrunkCollision(low, scale, !hasNif), TrunkCollision::None);
            EXPECT_EQ(Spt::chooseTrunkCollision(high, scale, !hasNif), TrunkCollision::Capsule);
        }
    }

    TEST(TrunkCollision, TakesTheNifOfAHighTreeAtScale1Only)
    {
        constexpr bool hasNif = true;
        const Trunk low{ .mBareHeight = 10, .mThickness = 10 };
        const Trunk high{ .mBareHeight = 100, .mThickness = 10 };
        EXPECT_EQ(Spt::chooseTrunkCollision(low, 1, hasNif), TrunkCollision::UnscaledNif);
        EXPECT_EQ(Spt::chooseTrunkCollision(low, 2, hasNif), TrunkCollision::UnscaledNif);
        EXPECT_EQ(Spt::chooseTrunkCollision(high, 1, hasNif), TrunkCollision::UnscaledNif);
        EXPECT_EQ(Spt::chooseTrunkCollision(high, 2, hasNif), TrunkCollision::Capsule);
    }

    TEST(TrunkCollision, NifHasTheTreesName)
    {
        EXPECT_EQ(Spt::getCollisionNif("TreeCottonwoodSU.spt"), R"(Meshes\Trees\TreeCottonwoodSU.nif)");
        EXPECT_EQ(Spt::getCollisionNif(R"(\TreeCottonwoodSU.spt)"), R"(Meshes\Trees\TreeCottonwoodSU.nif)");
    }
}
