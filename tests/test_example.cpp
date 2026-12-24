// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "require.hpp"
#include "sampletree.hpp"
#include "sptwriter.hpp"

#include <spt/game.hpp>
#include <spt/games/distantbillboards.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/lodchoice.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace
{
    // The example in docs/library/reading.md
    std::optional<Spt::TreeFile> readOrLog(std::span<const std::byte> bytes, std::string& log)
    {
        try
        {
            return Spt::readTree(bytes);
        }
        catch (const Spt::ReadError& error)
        {
            log = error.what();
            return std::nullopt;
        }
    }

    TEST(ReadingExample, LoadsATree)
    {
        std::string log;
        const std::optional<Spt::TreeFile> tree = readOrLog(SptTest::headerWithLevels(2).data(), log);
        EXPECT_TRUE(tree.has_value());
        EXPECT_TRUE(log.empty());
    }

    TEST(ReadingExample, LogsWhatIsWrong)
    {
        std::string log;
        EXPECT_FALSE(readOrLog(SptTest::SptWriter().number(5).data(), log).has_value());
        EXPECT_EQ(log, "Can't read tree data: expected tag 1000, found 5 (byte 0)");
    }

    // The examples in docs/library/README.md
    Spt::Tree growAsInFile(std::span<const std::byte> bytes)
    {
        return Spt::growTree(Spt::readTree(bytes));
    }

    struct LoadedTree
    {
        Spt::TreeFile mFile;
        Spt::Tree mTree;
    };

    LoadedTree growForPlay(Spt::TreeFile file, std::int32_t seed, const Spt::GameSetup& setup)
    {
        LoadedTree loaded;
        loaded.mFile = std::move(file);

        Spt::GrowthSettings settings;
        settings.mGame = Spt::Game::Oblivion;
        settings.mSeed = seed;
        Spt::applyGameSetup(setup, loaded.mFile, settings);
        loaded.mTree = Spt::growTree(loaded.mFile, settings);
        return loaded;
    }

    LoadedTree loadTree(std::span<const std::byte> bytes, std::int32_t seed, const Spt::GameSetup& setup)
    {
        return growForPlay(Spt::readTree(bytes), seed, setup);
    }

    Spt::LodChoice chooseForCamera(const LoadedTree& tree, const Spt::Vector3& position, const Spt::Vector3& camera)
    {
        constexpr bool countsBillboard = true;
        const float level = Spt::getLodLevel(tree.mFile, position, camera);
        return Spt::chooseLods(tree.mFile, level, countsBillboard, Spt::Game::Oblivion);
    }

    TEST(EngineExample, GrowsATreeAndChoosesItsLods)
    {
        const Spt::GameSetup setup{ .mBranchDimming = 0.5f, .mLeafDimming = 0.7f };
        const LoadedTree tree = growForPlay(SptTest::makeSampleTree(), 12, setup);
        EXPECT_EQ(tree.mTree.mSeed, 12);

        const Spt::LodChoice near = chooseForCamera(tree, {}, { .mX = 100, .mY = 0, .mZ = 0 });
        ASSERT_TRUE(near.mBranches.has_value());
        EXPECT_EQ(SptTest::require(near.mBranches).mLod, 0u);
        ASSERT_FALSE(near.mLeaves.empty());
        EXPECT_FALSE(tree.mTree.mLeafLods.at(near.mLeaves.front().mLod).mLeaves.empty());

        const Spt::LodChoice far = chooseForCamera(tree, {}, { .mX = 100000, .mY = 0, .mZ = 0 });
        EXPECT_FALSE(far.mBranches.has_value());
        EXPECT_TRUE(far.mLeaves.empty());
    }

    TEST(EngineExample, RefusesATreeWithoutWhatGrowthNeeds)
    {
        EXPECT_THROW(growAsInFile(SptTest::headerWithLevels(2).data()), Spt::GrowthError);
        EXPECT_THROW(loadTree(SptTest::headerWithLevels(2).data(), 12, {}), Spt::GrowthError);
    }

    // The example in docs/library/distant-trees.md
    struct DrawnBillboard
    {
        std::array<Spt::Vector3, 4> mPositions;
        Spt::Quad mTextureCoordinates;
        Spt::Vector3 mLight;
        float mFade = 0;
    };

    std::optional<DrawnBillboard> makeBillboard(const Spt::Vector2& treeRecordSize, const Spt::BillboardTree& tree,
        const Spt::Vector3& camera, const Spt::Vector2& viewDirection, const Spt::SunLight& sun)
    {
        const std::optional<Spt::Billboard> billboard = Spt::makeBillboard(treeRecordSize);
        if (!billboard.has_value())
            return std::nullopt;

        const Spt::FadeRange fade = Spt::getBillboardFadeRange();
        DrawnBillboard drawn;
        for (std::size_t i = 0; i < drawn.mPositions.size(); ++i)
            drawn.mPositions[i] = Spt::placeBillboardCorner(billboard->mCorners[i], tree, viewDirection);
        drawn.mTextureCoordinates = billboard->mTextureCoordinates;
        drawn.mLight = Spt::lightBillboard(tree, sun);
        drawn.mFade = Spt::getBillboardFade(tree.mPosition, camera, fade.mStart, fade.mLength);
        return drawn;
    }

    TEST(BillboardExample, StandsAcrossTheViewDirection)
    {
        const Spt::BillboardTree tree{
            .mPosition = { .mX = 1000, .mY = 2000, .mZ = 30 }, .mRotation = {}, .mScalePercent = 200
        };
        const Spt::SunLight sun{
            .mTravelDirection = { .mX = 0, .mY = 0, .mZ = -1 }, .mColour = {}, .mAmbientColour = {}
        };
        const DrawnBillboard drawn
            = SptTest::require(makeBillboard({ .mX = 0, .mY = 400 }, tree, {}, { .mX = 0, .mY = 5 }, sun));
        const Spt::Vector3& topLeft = drawn.mPositions[1];
        EXPECT_EQ(topLeft.mX, 600.f);
        EXPECT_EQ(topLeft.mY, 2000.f);
        EXPECT_EQ(topLeft.mZ, 830.f);
        EXPECT_EQ(drawn.mTextureCoordinates[1].mX, 1.f);
        EXPECT_EQ(drawn.mFade, 1.f);
    }

    // The example in docs/library/lighting.md
    Spt::ColourWithAlpha shadeLeafCorner(const Spt::Leaf& leaf, const Spt::Vector2& cardCorner,
        const Spt::Vector3& cornerPosition, float cornerBend, const Spt::ColourWithAlpha& texel,
        const Spt::TreeLights& lights, const Spt::Vector3& camera, const Spt::Fog& fog)
    {
        const Spt::LeafPoint point{ .mPosition = cornerPosition,
            .mNormal = Spt::bendLeafNormal(leaf.mNormal, cardCorner, cornerBend),
            .mShade = leaf.mColour[1] == 255 ? 0.99f : static_cast<float>(leaf.mColour[1]) / 255 };
        const Spt::Vector3 light = Spt::lightLeaf(point, lights, Spt::sTreeSunDimmer);
        const float fogAmount = Spt::getFogAmount(cornerPosition, camera, fog);
        return Spt::shadeLeafOrFrond(texel, light, fog.mColour, fogAmount);
    }

    TEST(LightingExample, ShadesALeafsCorner)
    {
        Spt::Leaf leaf;
        leaf.mNormal = { .mX = 0, .mY = 0, .mZ = 1 };
        leaf.mColour = { 255, 255, 255, 255 };
        const Spt::ColourWithAlpha texel{ .mColour = { .mX = 0.5f, .mY = 1, .mZ = 0 }, .mAlpha = 0.75f };
        const Spt::TreeLights lights{ .mAmbientColour = { .mX = 0.25f, .mY = 0.25f, .mZ = 0.25f },
            .mUnitVectorToSun = { .mX = 0, .mY = 0, .mZ = 1 },
            .mSunColour = { .mX = 1, .mY = 1, .mZ = 1 },
            .mNearby = {} };
        const Spt::Fog fog{
            .mRange = { .mStart = 1000, .mEnd = 2000 }, .mPower = 1, .mColour = { .mX = 0, .mY = 0, .mZ = 1 }
        };
        const auto shadeSeenFrom = [&](float distance) {
            return shadeLeafCorner(
                leaf, { .mX = 0, .mY = 2 }, {}, 0.5f, texel, lights, { .mX = distance, .mY = 0, .mZ = 0 }, fog);
        };
        const Spt::ColourWithAlpha near = shadeSeenFrom(10);
        EXPECT_NEAR(near.mColour.mX, 0.5f * 1.45f * 0.99f, 1e-6f);
        EXPECT_EQ(near.mColour.mZ, 0.f);
        EXPECT_EQ(near.mAlpha, 0.75f);
        EXPECT_EQ(shadeSeenFrom(3000).mColour.mZ, 1.f);
    }

    TEST(BillboardExample, SkipsATreeWithoutABillboard)
    {
        EXPECT_FALSE(makeBillboard({ .mX = 270, .mY = 270 }, {}, {}, { .mX = 0, .mY = 1 }, {}).has_value());
    }
}
