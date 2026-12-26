// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/billboards.hpp>
#include <spt/game.hpp>
#include <spt/games/distantbillboards.hpp>
#include <spt/growtherror.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
    static_assert(!std::is_same_v<Spt::SpeedTreeBillboard, Spt::Billboard>);

    using Spt::Game;
    using SptTest::OracleCase;

    std::string bitsOf(float value)
    {
        return std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
    }

    std::string bitsOfCorners(const Spt::SpeedTreeBillboard& billboard)
    {
        std::string text;
        for (const Spt::Vector3& corner : billboard.mCorners)
            for (const float value : { corner.mX, corner.mY, corner.mZ })
                text += (text.empty() ? "" : " ") + bitsOf(value);
        return text;
    }

    Spt::Vector3 vectorOf(const OracleCase& oracle, const std::string& start, const std::string& end)
    {
        const auto component = [&](const char* axis) { return SptTest::floatFromBits(oracle.at(start + axis + end)); };
        return { .mX = component("x"), .mY = component("y"), .mZ = component("z") };
    }

    Spt::TreeFile fileOf(const OracleCase& oracle)
    {
        constexpr std::size_t quadsOfOracle = 16;
        Spt::TreeFile file;
        file.mLod.mLeafLodCount = std::stoi(oracle.at("9011"));
        file.mLod.mChoice = std::stoi(oracle.at("9002"));
        file.mLod.mLeafFadeWidth = SptTest::floatFromBits(oracle.at("9003"));
        file.mLod.mLeafFadeExponent = SptTest::floatFromBits(oracle.at("9004"));
        file.mLeafFadeOffset = SptTest::floatFromBits(oracle.at("16014"));
        file.mCompositeMap.mHasFlatBillboard = true;
        file.mCompositeMap.mBillboardQuads.resize(quadsOfOracle);
        return file;
    }

    class CameraBillboards : public testing::TestWithParam<Game>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, CameraBillboards, testing::Values(Game::Oblivion, Game::Fallout3),
        [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Fallout3 ? "Fallout3" : "Oblivion";
        });

    TEST_P(CameraBillboards, AreSpeedTreesBitForBit)
    {
        const std::vector<OracleCase> oracles
            = SptTest::readOracle(GetParam() == Game::Fallout3 ? "spt-fo3-camera-billboards" : "spt-camera-billboards");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("views") + " views, " + oracle.at("ask_for") + ", level " + oracle.at("lod_level")
                + ", direction " + oracle.at("direction_x") + " " + oracle.at("direction_y") + " "
                + oracle.at("direction_z"));
            const Spt::Bounds bounds{ .mMinimum = vectorOf(oracle, "min_", ""),
                .mMaximum = vectorOf(oracle, "max_", ""),
                .mRadius = SptTest::floatFromBits(oracle.at("diameter")) };
            const std::string& askFor = oracle.at("ask_for");
            const Spt::BillboardViews views{ .mCount = askFor == "one" ? 0 : std::stoi(oracle.at("views")),
                .mShowsNearestOnly = askFor == "nearest" };
            const Spt::BillboardChoice choice = Spt::chooseBillboards(fileOf(oracle), bounds,
                SptTest::floatFromBits(oracle.at("lod_level")), vectorOf(oracle, "direction_", ""), views, GetParam());

            std::size_t expectedCount = 0;
            for (const std::string prefix : { "", "second_" })
            {
                if (oracle.at(prefix + "corners").empty())
                    continue;
                ASSERT_GT(choice.mFacingCamera.size(), expectedCount);
                const Spt::SpeedTreeBillboard& billboard = choice.mFacingCamera[expectedCount++];
                EXPECT_EQ(std::to_string(billboard.mQuad), oracle.at(prefix + "view"));
                EXPECT_EQ(bitsOfCorners(billboard), oracle.at(prefix + "corners"));
                EXPECT_EQ(bitsOf(billboard.mAlphaTest), oracle.at(prefix + "alpha"));
            }
            EXPECT_EQ(choice.mFacingCamera.size(), expectedCount);

            ASSERT_EQ(choice.mFlat.has_value(), !oracle.at("flat_corners").empty());
            if (choice.mFlat.has_value())
            {
                EXPECT_EQ(choice.mFlat->mQuad, 15u);
                EXPECT_EQ(bitsOfCorners(*choice.mFlat), oracle.at("flat_corners"));
                EXPECT_EQ(bitsOf(choice.mFlat->mAlphaTest), oracle.at("flat_alpha"));
            }
        }
    }

    TEST_P(CameraBillboards, RefuseWhatIsNotANumber)
    {
        constexpr float notANumber = std::numeric_limits<float>::quiet_NaN();
        const auto choose = [](float lodLevel, float directionX) {
            return Spt::chooseBillboards({}, {}, lodLevel, { .mX = directionX, .mY = 0, .mZ = 0 },
                { .mCount = 4, .mShowsNearestOnly = false }, GetParam());
        };
        EXPECT_NO_THROW(choose(0, 1));
        EXPECT_THROW(choose(notANumber, 1), Spt::GrowthError);
        EXPECT_THROW(choose(0, notANumber), Spt::GrowthError);
    }
}
