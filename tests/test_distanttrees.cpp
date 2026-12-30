// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "sptwriter.hpp"

#include <spt/games/distanttrees.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/skyrimdistanttrees.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace
{
    using Spt::ReadError;
    using SptTest::number;
    using SptTest::OracleCase;
    using SptTest::readOracle;
    using SptTest::SptWriter;

    SptWriter twoTypes()
    {
        SptWriter data;
        data.number(2);
        for (const std::int32_t number : { 0, 1 })
            data.number(number).real(100).real(200).real(0.1f).real(0.2f).real(0.3f).real(0.4f).number(0);
        return data;
    }

    SptWriter twoGroups()
    {
        SptWriter data;
        data.number(2).number(5).number(1);
        data.vector(1, 2, 3).real(0.5f).real(1.5f).number(0x1234).number(7).number(0);
        return data.number(6).number(0);
    }

    TEST(DistantTrees, Types)
    {
        const std::vector<Spt::DistantTreeType> types = Spt::readDistantTreeTypes(twoTypes().number(99).data());
        ASSERT_EQ(types.size(), 2u);
        EXPECT_EQ(types.back().mNumber, 1);
        EXPECT_EQ(types.back().mWidth, 100.f);
        EXPECT_EQ(types.back().mHeight, 200.f);
        EXPECT_EQ(types.back().mTopLeft.mX, 0.1f);
        EXPECT_EQ(types.back().mTopLeft.mY, 0.2f);
        EXPECT_EQ(types.back().mBottomRight.mX, 0.3f);
        EXPECT_EQ(types.back().mBottomRight.mY, 0.4f);
    }

    TEST(DistantTrees, Block)
    {
        const std::vector<Spt::DistantTreeGroup> groups = Spt::readDistantTreeBlock(twoGroups().number(99).data());
        ASSERT_EQ(groups.size(), 2u);
        EXPECT_EQ(groups.front().mType, 5);
        ASSERT_EQ(groups.front().mTrees.size(), 1u);
        const Spt::DistantTree& tree = groups.front().mTrees.front();
        EXPECT_EQ(tree.mPosition.mZ, 3.f);
        EXPECT_EQ(tree.mRotation, 0.5f);
        EXPECT_EQ(tree.mScale, 1.5f);
        EXPECT_EQ(tree.mReference, 0x1234u);
        EXPECT_TRUE(groups.back().mTrees.empty());
    }

    TEST(DistantTrees, AlphaTest)
    {
        const std::vector<SptTest::OracleCase> oracles = readOracle("spt-fo3-billboard-alpha-test");
        ASSERT_EQ(oracles.size(), 1u);
        EXPECT_EQ(oracles.front().at("comparison"), "greater");
        EXPECT_EQ(std::stoi(oracles.front().at("reference")), Spt::sCrossedQuadsKeepAlphaAbove);
    }

    TEST(DistantTrees, BrokenDataIsRefused)
    {
        const SptWriter types = twoTypes();
        for (std::size_t size = 0; size < types.size(); ++size)
            EXPECT_THROW(Spt::readDistantTreeTypes(types.data().first(size)), ReadError);
        const SptWriter groups = twoGroups();
        for (std::size_t size = 0; size < groups.size(); ++size)
            EXPECT_THROW(Spt::readDistantTreeBlock(groups.data().first(size)), ReadError);
        for (const std::int32_t count : { -1, 0x7fffffff })
        {
            EXPECT_THROW(Spt::readDistantTreeTypes(SptWriter().number(count).data()), ReadError);
            EXPECT_THROW(Spt::readDistantTreeBlock(SptWriter().number(count).data()), ReadError);
        }
    }

    TEST(DistantTrees, AreLitAsInTheGame)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-distant-tree-light"))
        {
            const auto vector = [&](const std::string& name, const std::array<std::string, 3>& parts) {
                return Spt::Vector3{ .mX = number(oracle, name + parts[0]),
                    .mY = number(oracle, name + parts[1]),
                    .mZ = number(oracle, name + parts[2]) };
            };
            const Spt::Vector3 light
                = Spt::lightCrossedQuads({ .mTravelDirection = vector("travel_", { "x", "y", "z" }),
                    .mColour = vector("diffuse_", { "r", "g", "b" }),
                    .mAmbientColour = vector("ambient_", { "r", "g", "b" }) });
            // The oracle's light is from before Direct3D limits it
            const Spt::Vector3 unlimited = vector("light_", { "r", "g", "b" });
            EXPECT_NEAR(light.mX, std::clamp(unlimited.mX, 0.f, 1.f), 1e-6f);
            EXPECT_NEAR(light.mY, std::clamp(unlimited.mY, 0.f, 1.f), 1e-6f);
            EXPECT_NEAR(light.mZ, std::clamp(unlimited.mZ, 0.f, 1.f), 1e-6f);
        }
    }

    TEST(DistantTrees, Atlas)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-distant-tree-atlas"))
            EXPECT_EQ(Spt::getDistantTreeAtlas(oracle.at("worldspace")), oracle.at("atlas"));
    }

    TEST(DistantTrees, References)
    {
        const auto formId
            = [](const std::string& text) { return static_cast<std::uint32_t>(std::stoul(text, nullptr, 16)); };
        for (const OracleCase& oracle : readOracle("spt-fo3-distant-tree-form-ids"))
            EXPECT_EQ(Spt::getDistantTreeReference(
                          formId(oracle.at("reference_form_id")), oracle.at("file_has_masters") == "1"),
                formId(oracle.at("looked_up_form_id")));
    }

    TEST(DistantTrees, LoadedBlocks)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-distant-tree-loading"))
        {
            // The other squares only pass the question on, or were given trees that the game never gives them
            if (oracle.at("trees_of_level") != "8" || oracle.at("square_level") != "8")
                continue;
            const Spt::DistantTreeBlock block{ .mLevel = std::stoi(oracle.at("square_level")),
                .mCellX = std::stoi(oracle.at("corner_cell_x")),
                .mCellY = std::stoi(oracle.at("corner_cell_y")) };
            EXPECT_EQ(Spt::isDistantTreeBlockLoaded(block,
                          { .mX = number(oracle, "viewer_x"), .mY = number(oracle, "viewer_y") },
                          number(oracle, "load_distance")),
                oracle.at("loaded_after") == "1");
        }
        EXPECT_FALSE(Spt::isDistantTreeBlockLoaded({ .mLevel = 4 }, {}, 40000));
    }

    TEST(DistantTrees, AnEmptyListOfTypes)
    {
        EXPECT_TRUE(Spt::readDistantTreeTypes(SptWriter().number(0).data()).empty());
    }

    TEST(DistantTrees, FogStartsAndEndsWhereItSays)
    {
        EXPECT_EQ(Spt::getDistantTreeFogAmount(50, 100, 300, 2), 0.f);
        EXPECT_EQ(Spt::getDistantTreeFogAmount(200, 100, 300, 2), 0.25f);
        EXPECT_EQ(Spt::getDistantTreeFogAmount(500, 100, 300, 2), 1.f);
    }

    TEST(DistantTrees, ASilhouetteHasTheTexturesAlphaOnly)
    {
        const Spt::Vector3 light{ .mX = 1, .mY = 0.5f, .mZ = 0.25f };
        const Spt::Vector3 fogColour{ .mX = 0, .mY = 1, .mZ = 0 };
        const Spt::ColourWithAlpha texel{ .mColour = { .mX = 0.5f, .mY = 0.5f, .mZ = 0.5f }, .mAlpha = 0.75f };
        const Spt::ColourWithAlpha tree = Spt::shadeDistantTree(texel, light, fogColour, 0.5f);
        EXPECT_EQ(tree.mColour.mX, 0.25f);
        EXPECT_EQ(tree.mColour.mY, 0.625f);
        EXPECT_EQ(tree.mAlpha, 0.75f);
        const Spt::ColourWithAlpha silhouette = Spt::shadeDistantTreeSilhouette(texel.mAlpha, light, fogColour, 0.5f);
        EXPECT_EQ(silhouette.mColour.mX, 0.5f);
        EXPECT_EQ(silhouette.mColour.mY, 0.75f);
        EXPECT_EQ(silhouette.mAlpha, 0.75f);
    }

    TEST(SkyrimDistantTrees, Atlas)
    {
        EXPECT_EQ(Spt::getSkyrimDistantTreeAtlas("Tamriel"), R"(Textures\Terrain\Tamriel\Trees\TamrielTreeLOD.dds)");
    }

    TEST(SkyrimDistantTrees, LoadedBlocks)
    {
        const Spt::DistantTreeBlock block{ .mLevel = 4, .mCellX = 12, .mCellY = 0 };
        constexpr float loadDistance = 20000;
        const auto isLoadedFrom = [&](float x, float y) {
            return Spt::isSkyrimDistantTreeBlockLoaded(block, { .mX = x, .mY = y }, loadDistance);
        };
        EXPECT_FALSE(isLoadedFrom(29140, 8192));
        EXPECT_TRUE(isLoadedFrom(29165, 8192));
        EXPECT_FALSE(isLoadedFrom(33130, -12000));
        EXPECT_TRUE(isLoadedFrom(33170, -12000));
        EXPECT_FALSE(Spt::isSkyrimDistantTreeBlockLoaded({ .mLevel = 8 }, {}, loadDistance));
    }

    TEST(SkyrimDistantTrees, AreDrawnAsInTheOracle)
    {
        constexpr float tolerance = 1e-6f;
        const Spt::Vector3 light = Spt::lightSkyrimDistantTrees(
            0.65f, { .mX = 0.9f, .mY = 0.8f, .mZ = 0.7f }, { .mX = 0.15f, .mY = 0.2f, .mZ = 0.25f });
        for (const OracleCase& oracle : readOracle("skyrim-distant-trees"))
        {
            SCOPED_TRACE(oracle.at("placed_x") + " " + oracle.at("fog_power"));
            Spt::CrossedQuads quads{};
            quads.mPositions[0] = {
                .mX = number(oracle, "corner_x"), .mY = number(oracle, "corner_y"), .mZ = number(oracle, "corner_z")
            };
            const Spt::DistantTree tree{
                .mPosition = { .mX = number(oracle, "x"), .mY = number(oracle, "y"), .mZ = number(oracle, "z") },
                .mRotation = std::atan2(number(oracle, "sine"), number(oracle, "cosine")),
                .mScale = number(oracle, "scale"),
            };
            const Spt::Vector3 placed = Spt::placeDistantTree(quads, tree).mPositions[0];
            constexpr float positionTolerance = 2e-3f;
            EXPECT_NEAR(placed.mX, number(oracle, "placed_x"), positionTolerance);
            EXPECT_NEAR(placed.mY, number(oracle, "placed_y"), positionTolerance);
            EXPECT_NEAR(placed.mZ, number(oracle, "placed_z"), positionTolerance);

            const Spt::SkyrimFog fog{ .mScale = number(oracle, "fog_scale"),
                .mOffset = number(oracle, "fog_offset"),
                .mPower = number(oracle, "fog_power"),
                .mMostAmount = number(oracle, "fog_most"),
                .mNearColour = { .mX = 0.2f, .mY = 0.3f, .mZ = 0.4f },
                .mFarColour = { .mX = 0.7f, .mY = 0.6f, .mZ = 0.5f } };
            const float amount = Spt::getSkyrimFogAmount(std::hypot(placed.mX, placed.mY, placed.mZ), fog);
            EXPECT_NEAR(amount, number(oracle, "fog_amount"), tolerance);
            const Spt::Vector3 colour
                = Spt::shadeSkyrimDistantTree({ .mX = 0.4f, .mY = 0.55f, .mZ = 0.3f }, light, fog, amount, 1.25f);
            EXPECT_NEAR(colour.mX, number(oracle, "red"), tolerance);
            EXPECT_NEAR(colour.mY, number(oracle, "green"), tolerance);
            EXPECT_NEAR(colour.mZ, number(oracle, "blue"), tolerance);
        }
    }
}
