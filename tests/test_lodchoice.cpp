// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "madeupfile.hpp"
#include "oraclefile.hpp"
#include "require.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/lodchoice.hpp>
#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::Game;
    using SptTest::floatFromBits;
    using SptTest::number;
    using SptTest::OracleCase;

    void expectSame(float actual, float expected)
    {
        if (std::isnan(expected))
            EXPECT_TRUE(std::isnan(actual));
        else
            EXPECT_EQ(actual, expected);
    }

    TEST(DrawnLod, IsHiddenWhereTheGamesHideAPart)
    {
        for (const std::string_view name : { "spt-part-alpha-test", "spt-fo3-part-alpha-test" })
        {
            const std::vector<OracleCase> oracles = SptTest::readOracle(name);
            EXPECT_FALSE(oracles.empty());
            for (const OracleCase& oracle : oracles)
                EXPECT_EQ(
                    Spt::isVisible({ .mLod = 0, .mAlphaTest = number(oracle, "lod_alpha") }), oracle.at("drawn") == "1")
                    << name << " " << oracle.at("part") << " " << oracle.at("lod_alpha");
        }
    }

    TEST(LodLevel, IsTheGames)
    {
        for (const std::string_view name : { "spt-lod-level", "spt-fo3-lod-level" })
        {
            for (const OracleCase& oracle : SptTest::readOracle(name))
            {
                // The main thread, which does this in play, is at 24 bits
                if (oracle.contains("x87_bits") && oracle.at("x87_bits") != "24")
                    continue;
                const auto point = [&](const std::string& prefix) {
                    return Spt::Vector3{ .mX = number(oracle, prefix + "_x"),
                        .mY = number(oracle, prefix + "_y"),
                        .mZ = number(oracle, prefix + "_z") };
                };
                Spt::TreeFile file;
                Spt::TreeProperties& properties = file.mProperties;
                properties.mNearLodDistance = number(oracle, "near");
                properties.mFarLodDistance = number(oracle, "far");
                expectSame(
                    Spt::getLodLevel(file, point("tree"), point("camera")), floatFromBits(oracle.at("level_bits")));
            }
        }
    }

    void compareDrawn(const std::optional<Spt::DrawnLod>& drawn, const OracleCase& oracle, const std::string& part)
    {
        const std::string& lod = oracle.at(part + "_lod");
        const bool isDrawn = !lod.empty() && lod != "-1";
        ASSERT_EQ(drawn.has_value(), isDrawn) << part;
        if (!drawn.has_value())
            return;
        EXPECT_EQ(std::to_string(drawn->mLod), lod) << part;
        expectSame(drawn->mAlphaTest, floatFromBits(oracle.at(part + "_alpha")));
    }

    std::optional<Spt::DrawnLod> leafLodAt(const Spt::LodChoice& choice, std::size_t index)
    {
        if (index < choice.mLeaves.size())
            return choice.mLeaves[index];
        return std::nullopt;
    }

    void compareFades(std::string_view name, Game game)
    {
        Spt::TreeFile file = Spt::readTree(SptTest::madeUpFileWith(""));
        for (const OracleCase& oracle : SptTest::readOracle(name))
        {
            const float level = floatFromBits(oracle.at("lod_level"));
            // These can't occur in play, and the library refuses them
            if (level < 0 || level > 1)
                continue;
            SCOPED_TRACE(oracle.at("9003") + " " + oracle.at("9004") + " " + oracle.at("16014") + " "
                + oracle.at("9011") + " billboard " + oracle.at("billboard") + " level " + oracle.at("lod_level"));
            file.mLod.mLeafFadeWidth = floatFromBits(oracle.at("9003"));
            file.mLod.mLeafFadeExponent = floatFromBits(oracle.at("9004"));
            file.mLeafFadeOffset = floatFromBits(oracle.at("16014"));
            file.mLod.mLeafLodCount = std::stoi(oracle.at("9011"));
            const Spt::LodChoice choice = Spt::chooseLods(file, level, oracle.at("billboard") == "1", game);
            compareDrawn(choice.mBranches, oracle, "branch");
            compareDrawn(choice.mFronds, oracle, "frond");
            compareDrawn(leafLodAt(choice, 0), oracle, "first_leaf");
            compareDrawn(leafLodAt(choice, 1), oracle, "second_leaf");
        }
    }

    TEST(LodFades, AreOblivions)
    {
        compareFades("spt-lod-fades", Game::Oblivion);
    }

    TEST(LodFades, AreFallout3s)
    {
        compareFades("spt-fo3-lod-fades", Game::Fallout3);
    }

    TEST(LodChoice, FadesTheBillboardInWhileTheLastLeafLodFadesOut)
    {
        Spt::TreeFile file = Spt::readTree(SptTest::madeUpFileWith(""));
        file.mLod.mChoice = 1;
        file.mLod.mLeafLodCount = 3;
        file.mLod.mLeafFadeWidth = 0.05f;
        file.mLod.mLeafFadeExponent = 1.5f;
        file.mLeafFadeOffset = 0;
        for (const Game game : { Game::Oblivion, Game::Fallout3 })
        {
            const auto chooseAt = [&](float level) { return Spt::chooseLods(file, level, true, game); };
            EXPECT_FALSE(chooseAt(0.5f).mBillboard.has_value());
            const Spt::LodChoice fading = chooseAt(0.26f);
            EXPECT_TRUE(fading.mBranches.has_value());
            ASSERT_EQ(fading.mLeaves.size(), 1u);
            EXPECT_EQ(fading.mLeaves[0].mLod, 2u);
            const Spt::DrawnLod arriving = SptTest::require(fading.mBillboard);
            EXPECT_EQ(arriving.mLod, 3u);
            EXPECT_GT(arriving.mAlphaTest, fading.mLeaves[0].mAlphaTest);
            EXPECT_LT(arriving.mAlphaTest, 255);
            const Spt::LodChoice alone = chooseAt(0.1f);
            EXPECT_FALSE(alone.mBranches.has_value());
            EXPECT_TRUE(alone.mLeaves.empty());
            EXPECT_EQ(SptTest::require(alone.mBillboard).mAlphaTest, 84);
            EXPECT_FALSE(Spt::chooseLods(file, 0.1f, false, game).mBillboard.has_value());
        }
    }

    TEST(LodFades, RefuseLevelsOutsideTheRange)
    {
        const Spt::TreeFile file = Spt::readTree(SptTest::madeUpFileWith(""));
        for (const float level : { -0.25f, 1.25f, std::nanf("") })
            EXPECT_THROW(Spt::chooseLods(file, level, true, Game::Oblivion), Spt::GrowthError);
    }

    TEST(DrawnLod, IsHiddenAtTheHighestAlphaTest)
    {
        for (const std::string_view name : { "spt-lod-alpha-test", "spt-fo3-lod-alpha-test" })
            for (const OracleCase& oracle : SptTest::readOracle(name))
            {
                const Spt::DrawnLod drawn{ .mLod = 0, .mAlphaTest = number(oracle, "lod_alpha") };
                EXPECT_EQ(Spt::isVisible(drawn), oracle.at("drawn") == "1");
                EXPECT_EQ(oracle.at("comparison"), "greater");
            }
    }
}
