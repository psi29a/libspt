// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"
#include "require.hpp"
#include "sampletree.hpp"

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/lodchoice.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Geometry;
    using Spt::GrowthError;
    using Spt::GrowthSettings;
    using Spt::growTree;
    using Spt::Leaf;
    using Spt::Tree;
    using Spt::TreeFile;
    using SptTest::edit;
    using SptTest::makeSampleTree;

    constexpr std::int32_t sHuge = std::numeric_limits<std::int32_t>::max();

    std::string digestOfPositions(const Tree& tree)
    {
        SptTest::Digest digest;
        for (const Spt::Vector3& position : tree.mBranches.mPositions)
            digest.add(position.mX).add(position.mY).add(position.mZ);
        for (const Spt::LeafLod& lod : tree.mLeafLods)
            for (const Leaf& leaf : lod.mLeaves)
                digest.add(leaf.mCentre.mX).add(leaf.mCentre.mY).add(leaf.mCentre.mZ);
        return digest.get();
    }

    void expectWholeGeometry(const Geometry& geometry)
    {
        const std::size_t count = geometry.mPositions.size();
        ASSERT_GT(count, 0u);
        EXPECT_EQ(geometry.mNormals.size(), count);
        EXPECT_EQ(geometry.mBinormals.size(), count);
        EXPECT_EQ(geometry.mTangents.size(), count);
        EXPECT_EQ(geometry.mTextureCoordinates.size(), count);
        EXPECT_EQ(geometry.mSelfShadowCoordinates.size(), count);
        EXPECT_EQ(geometry.mColours.size(), count);
        EXPECT_EQ(geometry.mWindWeights.size(), count);
        EXPECT_EQ(geometry.mWindMatrixInputs.size(), count);
        for (const Spt::TriangleStrip& strip : geometry.mLodStrips)
            EXPECT_TRUE(std::ranges::all_of(strip, [&](std::uint32_t index) { return index < count; }));
    }

    void expectRefused(const std::function<void(TreeFile&, GrowthSettings&)>& change)
    {
        TreeFile file = makeSampleTree();
        GrowthSettings settings;
        change(file, settings);
        EXPECT_THROW(growTree(file, settings), GrowthError);
    }

    class Growth : public testing::TestWithParam<Game>
    {
    protected:
        static Tree grow(const TreeFile& file)
        {
            GrowthSettings settings;
            settings.mGame = GetParam();
            return growTree(file, settings);
        }
    };

    INSTANTIATE_TEST_SUITE_P(
        , Growth, testing::Values(Game::Oblivion, Game::Fallout3), [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Oblivion ? "Oblivion" : "Fallout3";
        });

    TEST_P(Growth, GivesWholeBranchesAndLeaves)
    {
        const Tree tree = grow(makeSampleTree());
        expectWholeGeometry(tree.mBranches);
        EXPECT_TRUE(tree.mFronds.mPositions.empty());
        ASSERT_EQ(tree.mBranches.mLodStrips.size(), 3u);
        EXPECT_GT(tree.mBranches.mLodStrips.front().size(), tree.mBranches.mLodStrips.back().size());
        ASSERT_EQ(tree.mLeafLods.size(), 3u);
        EXPECT_GT(tree.mLeafLods.front().mLeaves.size(), tree.mLeafLods.back().mLeaves.size());
        EXPECT_FALSE(tree.mLeafLods.back().mLeaves.empty());
        EXPECT_EQ(tree.mSeed, 4321);
        EXPECT_EQ(tree.mLeafGroupWindPhases.size(), 3u);
        for (const Spt::LeafLod& lod : tree.mLeafLods)
            EXPECT_EQ(lod.mCornersByMapEntry.size(), 4u);
        EXPECT_EQ(tree.mLeafTextureCoordinatesByMapEntry.size(), 4u);
    }

    // Not an oracle: this is what the code gave when every oracle of the shipped trees agreed with it. It
    // guards the arithmetic where the games' files aren't at hand.
    TEST_P(Growth, SampleTreeStaysTheSame)
    {
        EXPECT_EQ(digestOfPositions(grow(makeSampleTree())),
            GetParam() == Game::Oblivion ? "000581aba535c4a7" : "2f691bd60c768687");
    }

    TEST_P(Growth, TheSameSeedGivesTheSameTree)
    {
        TreeFile file = makeSampleTree();
        const std::string first = digestOfPositions(grow(file));
        EXPECT_EQ(digestOfPositions(grow(file)), first);
        file.mProperties.mSeed = 4322;
        EXPECT_NE(digestOfPositions(grow(file)), first);
    }

    TEST_P(Growth, FrondsReplaceBranches)
    {
        TreeFile file = makeSampleTree();
        const Tree plain = grow(file);
        file.mFronds.mEnabled = true;
        for (const std::int32_t type : { 0, 1 })
        {
            file.mFronds.mType = type;
            const Tree tree = grow(file);
            expectWholeGeometry(tree.mFronds);
            EXPECT_LT(tree.mBranches.mPositions.size(), plain.mBranches.mPositions.size());
            ASSERT_EQ(tree.mFronds.mLodStrips.size(), 2u);
            EXPECT_GT(tree.mFronds.mLodStrips.front().size(), tree.mFronds.mLodStrips.back().size());
        }
    }

    TEST_P(Growth, BoundsHoldTheTree)
    {
        const Tree tree = grow(makeSampleTree());
        const Spt::Bounds& bounds = tree.mBounds;
        for (const Spt::Vector3& position : tree.mBranches.mPositions)
        {
            EXPECT_TRUE(position.mX >= bounds.mMinimum.mX && position.mX <= bounds.mMaximum.mX);
            EXPECT_TRUE(position.mY >= bounds.mMinimum.mY && position.mY <= bounds.mMaximum.mY);
            EXPECT_TRUE(position.mZ >= bounds.mMinimum.mZ && position.mZ <= bounds.mMaximum.mZ);
        }
        EXPECT_GT(bounds.mRadius, 0.f);
    }

    TEST_P(Growth, NansAreNegativeAsInTheGames)
    {
        constexpr float infinity = std::numeric_limits<float>::infinity();
        constexpr std::uint32_t gamesNan = 0xffc00000;
        TreeFile file = makeSampleTree();
        file.mProperties.mSize = infinity;
        file.mLod.mLeafGrowthPerLod = infinity;
        file.mWind.mStrength = infinity;
        file.mWind.mSettings = {};
        const Tree tree = grow(file);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(tree.mSize), gamesNan);
        ASSERT_FALSE(tree.mLeafLods.empty());
        EXPECT_EQ(std::bit_cast<std::uint32_t>(tree.mLeafLods.front().mSizeFactor), gamesNan);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(tree.mWind.mRates.mX), gamesNan);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(tree.mWind.mRates.mY), gamesNan);
    }

    TEST_P(Growth, WithoutACollisionTestMoreLeavesStay)
    {
        TreeFile file = makeSampleTree();
        const std::size_t tested = grow(file).mLeafLods.front().mLeaves.size();
        file.mLeaves.mCollisionTest = 0;
        EXPECT_GT(grow(file).mLeafLods.front().mLeaves.size(), tested);
    }

    TEST_P(Growth, NoLeafMapsNoLeaves)
    {
        TreeFile file = makeSampleTree();
        file.mLeaves.mMaps.clear();
        const Tree tree = grow(file);
        EXPECT_TRUE(tree.mLeafLods.front().mLeaves.empty());
        EXPECT_FALSE(tree.mBranches.mPositions.empty());
    }

    TEST_P(Growth, ChildrenAllAtTheEndWhenTheirRangeIsEmpty)
    {
        TreeFile file = makeSampleTree();
        Spt::Level& trunk = file.mProperties.mLevels.front();
        trunk.mFirstChildPosition = trunk.mLastChildPosition = 0.7f;
        EXPECT_FALSE(grow(file).mLeafLods.front().mLeaves.empty());
    }

    TEST_P(Growth, TheFilesOwnLeafLodsReplaceGrownLeaves)
    {
        TreeFile file = makeSampleTree();
        Spt::LeafCard card;
        card.mColour = Spt::Colour{ 1, 2, 3, 4 };
        card.mGroup = 1;
        card.mShade = 255;
        card.mNormal = Spt::Vector3{ .mX = 0, .mY = 0, .mZ = 1 };
        card.mMapEntry = 3;
        card.mWindWeight = 0.25f;
        card.mWindMatrixInput = 9;
        card.mCentre = Spt::Vector3{ .mX = 1, .mY = 2, .mZ = 3 };
        file.mLeafLods = { { card } };
        file.mLod.mLeafLodCount = 2;
        const Tree tree = grow(file);
        ASSERT_EQ(tree.mLeafLods.size(), 2u);
        ASSERT_EQ(tree.mLeafLods.front().mLeaves.size(), 1u);
        const Leaf& leaf = tree.mLeafLods.front().mLeaves.front();
        EXPECT_EQ(leaf.mCentre.mY, 2.f);
        EXPECT_EQ(leaf.mWindWeight, 0.75f);
        EXPECT_EQ(Spt::getLeafCard(leaf, tree.mLeafGroupCount), 10);
        EXPECT_TRUE(tree.mLeafLods.back().mLeaves.empty());

        edit(file.mLeafLods).front().front().mMapEntry = 4;
        EXPECT_THROW(grow(file), GrowthError);
    }

    TEST_P(Growth, StaticLighting)
    {
        TreeFile file = makeSampleTree();
        file.mLeafLighting.mMethod = 1;
        const Tree dark = grow(file);
        EXPECT_TRUE(dark.mLeavesAreStaticallyLit);
        EXPECT_EQ(dark.mLeafLods.front().mLeaves.front().mColour, (Spt::Colour{ 0, 0, 0, 255 }));

        GrowthSettings settings;
        settings.mGame = GetParam();
        const Spt::Vector3 white{ .mX = 1, .mY = 1, .mZ = 1 };
        settings.mStaticLights = { { .mPositionOrDirection = { .mX = 0, .mY = 0, .mZ = 1 }, .mDiffuse = white },
            { .mPositionOrDirection = { .mX = 0, .mY = 0, .mZ = 500 },
                .mIsPositional = true,
                .mDiffuse = white,
                .mQuadraticAttenuation = 0.001f } };
        for (const std::int32_t methods : { 1, 2, 3 })
        {
            file.mLeafLighting.mStaticMethods = methods;
            const Tree lit = growTree(file, settings);
            EXPECT_GT(lit.mLeafLods.front().mLeaves.front().mColour.front(), 0) << methods;
        }
    }

    TEST_P(Growth, StaticLightsScaleTheLeafColours)
    {
        TreeFile file = makeSampleTree();
        const std::vector<Leaf> unlit = grow(file).mLeafLods.front().mLeaves;
        file.mLeafLighting.mMethod = 1;
        file.mLeafLighting.mDarkestLevel = 1;
        const Spt::Vector3 half{ .mX = 0.5f, .mY = 0.5f, .mZ = 0.5f };
        const Spt::Vector3 white{ .mX = 1, .mY = 1, .mZ = 1 };
        const Spt::Light dim{ .mPositionOrDirection = { .mX = 0, .mY = 0, .mZ = 1 }, .mDiffuse = half };
        const Spt::Light attenuated{ .mPositionOrDirection = { .mX = 0, .mY = 0, .mZ = 500 },
            .mIsPositional = true,
            .mDiffuse = white,
            .mConstantAttenuation = 2 };
        for (const Spt::Light& light : { dim, attenuated })
        {
            GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mStaticLights = { light };
            const std::vector<Leaf> lit = growTree(file, settings).mLeafLods.front().mLeaves;
            ASSERT_EQ(lit.size(), unlit.size());
            for (std::size_t i = 0; i < lit.size(); ++i)
                for (std::size_t channel = 0; channel < 3; ++channel)
                    EXPECT_NEAR(lit[i].mColour.at(channel), unlit[i].mColour.at(channel) / 2.0, 1);
        }
    }

    TEST_P(Growth, BranchDimmingDarkensBranches)
    {
        GrowthSettings settings;
        settings.mGame = GetParam();
        const auto isWhite = [](const Spt::Colour& colour) { return colour == Spt::Colour{ 255, 255, 255, 255 }; };
        EXPECT_TRUE(std::ranges::all_of(growTree(makeSampleTree(), settings).mBranches.mColours, isWhite));
        settings.mBranchDimming = 0.5f;
        EXPECT_FALSE(std::ranges::all_of(growTree(makeSampleTree(), settings).mBranches.mColours, isWhite));
    }

    TEST(GrowthSeed, SettingsOverrideTheFile)
    {
        TreeFile file = makeSampleTree();
        GrowthSettings settings;
        settings.mSeed = 99;
        EXPECT_EQ(growTree(file, settings).mSeed, 99);
        file.mProperties.mSeed = 1;
        EXPECT_EQ(growTree(file, settings).mSeed, 99);
        EXPECT_EQ(growTree(file).mSeed, 1200);
        settings.mSeed = Spt::sPickSeed;
        const std::int32_t picked = growTree(file, settings).mSeed;
        EXPECT_GE(picked, 2);
        EXPECT_LE(picked, 1000000);
    }

    TEST(GrowthErrors, MissingValues)
    {
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties = {}; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels.resize(1); });
        expectRefused(
            [](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels.front().mDisturbanceCurve.reset(); });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels.front().mSegmentsAround = -1; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties.mSeed = -1; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mLod.mBranchLodCount = 0; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mLod.mLeafLodCount = -1; });
        expectRefused([](TreeFile&, GrowthSettings& settings) { settings.mLeafGroupCount = 0; });
    }

    TEST(GrowthErrors, Limits)
    {
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels.front().mSegmentsAlong = sHuge; });
        expectRefused(
            [](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels.front().mSegmentsAround = sHuge; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels[1].mChildrenPerLength = 1e8f; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mProperties.mLevels[0].mChildrenPerLength = 1e8f; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mFlares.front().mCount = sHuge; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mLod.mBranchLodCount = sHuge; });
        expectRefused([](TreeFile&, GrowthSettings& settings) { settings.mLimits.mLeaves = 5; });
        expectRefused([](TreeFile& file, GrowthSettings&) { file.mLeafLods.emplace(1).front().resize(100'000); });
        expectRefused([](TreeFile&, GrowthSettings& settings) { settings.mLimits.mVertices = 100; });
    }

    TEST(GrowthErrors, LeavesWithoutRoomCountTowardTheLimit)
    {
        TreeFile file = makeSampleTree();
        file.mLeaves.mCollisionReach = 1000;
        ASSERT_EQ(growTree(file).mLeafLods.front().mLeaves.size(), 1u);
        GrowthSettings settings;
        settings.mLimits.mTriedLeaves = 10;
        EXPECT_THROW(growTree(file, settings), GrowthError);
    }

    TEST(GrowthErrors, FrondStripsAreLimited)
    {
        expectRefused([](TreeFile& file, GrowthSettings&) {
            file.mFronds.mEnabled = true;
            file.mFronds.mFewestRows = 9999;
            file.mFronds.mFewestColumns = 4999;
        });
    }

    TEST(GrowthErrors, FrondSectionsCountTowardTheLimit)
    {
        expectRefused([](TreeFile& file, GrowthSettings& settings) {
            file.mFronds.mEnabled = true;
            file.mFronds.mLevel = 0;
            file.mFronds.mFirstLodShare = 0;
            file.mFronds.mLastLodShare = 0;
            settings.mLimits.mVertices = 45;
        });
    }

    TEST(GameSetup, ChangesWhatTheGamesChange)
    {
        TreeFile file = makeSampleTree();
        file.mLeafLighting.mMethod = 1;
        GrowthSettings settings;
        Spt::applyGameSetup({ .mLodMultiplier = 0.5f, .mBranchDimming = 0.25f, .mLeafDimming = 0.75f }, file, settings);
        EXPECT_EQ(file.mProperties.mSize, 500.f);
        EXPECT_EQ(file.mProperties.mSizeVariance, 50.f);
        EXPECT_EQ(file.mProperties.mNearLodDistance, 256.f);
        EXPECT_EQ(file.mProperties.mFarLodDistance, 4096.f);
        EXPECT_EQ(file.mLeafLighting.mMethod, 0);
        EXPECT_EQ(file.mLeaves.mShadingAmount, 0.75f);
        EXPECT_EQ(settings.mBranchDimming, 0.25f);
        EXPECT_EQ(settings.mLeafGroupCount, 2);
    }

    TEST(GameSetup, LodDistancesAreThoseOfTheGameInPlay)
    {
        const auto setUp = [](Spt::Game game, const Spt::GameSetup& setup) {
            TreeFile file = makeSampleTree();
            GrowthSettings settings;
            settings.mGame = game;
            Spt::applyGameSetup(setup, file, settings);
            return file.mProperties;
        };
        const Spt::TreeProperties oblivion = setUp(Spt::Game::Oblivion, {});
        EXPECT_FLOAT_EQ(oblivion.mNearLodDistance, 614.4f);
        EXPECT_FLOAT_EQ(oblivion.mFarLodDistance, 9830.4f);
        const Spt::TreeProperties fallout3 = setUp(Spt::Game::Fallout3, {});
        EXPECT_EQ(fallout3.mNearLodDistance, 1024.f);
        EXPECT_EQ(fallout3.mFarLodDistance, 8192.f);
        const Spt::TreeProperties chosen = setUp(
            Spt::Game::Fallout3, { .mLodMultiplier = 2.f, .mNearDistanceBase = 100.f, .mFarDistanceBase = 300.f });
        EXPECT_EQ(chosen.mNearLodDistance, 200.f);
        EXPECT_EQ(chosen.mFarLodDistance, 600.f);
    }

    TEST(GameSetup, IgnoresDimmingOutsideItsRange)
    {
        for (const float dimming : { -1.f, 1.5f })
        {
            TreeFile file = makeSampleTree();
            file.mLeaves.mMaps.resize(4);
            GrowthSettings settings;
            Spt::applyGameSetup({ .mBranchDimming = dimming, .mLeafDimming = dimming }, file, settings);
            EXPECT_EQ(file.mLeaves.mShadingAmount, 0.6f);
            EXPECT_EQ(settings.mBranchDimming, 0.f);
            EXPECT_EQ(settings.mLeafGroupCount, 1);
        }
    }

    TEST(LodChoice, LevelFallsWithDistance)
    {
        const TreeFile file = makeSampleTree();
        const auto levelAt = [&](float x) { return Spt::getLodLevel(file, {}, { .mX = x, .mY = 0, .mZ = 0 }); };
        EXPECT_EQ(levelAt(0), 1.f);
        EXPECT_EQ(levelAt(50), 1.f);
        EXPECT_GT(levelAt(300), levelAt(700));
        EXPECT_EQ(levelAt(5000), 0.f);
    }

    TEST(LodChoice, AlwaysTheHighest)
    {
        TreeFile file = makeSampleTree();
        file.mLod.mChoice = 3;
        const Spt::LodChoice choice = Spt::chooseLods(file, 0, false, Game::Oblivion);
        ASSERT_EQ(choice.mLeaves.size(), 1u);
        EXPECT_EQ(choice.mLeaves.front().mLod, 0u);
        EXPECT_EQ(choice.mLeaves.front().mAlphaTest, 84.f);
    }

    TEST(LodChoice, TheFarthestWithABillboardDrawsNothingElse)
    {
        const Spt::LodChoice choice = Spt::chooseLods(makeSampleTree(), 0, true, Game::Oblivion);
        EXPECT_FALSE(choice.mBranches.has_value());
        EXPECT_FALSE(choice.mFronds.has_value());
        EXPECT_TRUE(choice.mLeaves.empty());
        EXPECT_THROW(Spt::chooseLods(makeSampleTree(), 1.5f, true, Game::Oblivion), GrowthError);
        EXPECT_THROW(Spt::chooseLods(makeSampleTree(), std::nanf(""), true, Game::Oblivion), GrowthError);
    }

    TEST(LodChoice, WithoutFadingLeavesShowTheNearestLod)
    {
        Spt::TreeFile file = makeSampleTree();
        file.mLod.mChoice = 0;
        file.mLod.mLeafLodCount = 4;
        struct NearestLod
        {
            float mLevel;
            std::size_t mLod;
        };
        for (const auto& [level, lod] :
            { NearestLod{ .mLevel = 1, .mLod = 0 }, NearestLod{ .mLevel = 0.875f, .mLod = 0 },
                NearestLod{ .mLevel = 0.75f, .mLod = 1 }, NearestLod{ .mLevel = 0.625f, .mLod = 2 },
                NearestLod{ .mLevel = 0.375f, .mLod = 2 }, NearestLod{ .mLevel = 0, .mLod = 3 } })
        {
            SCOPED_TRACE(level);
            const Spt::DrawnLods leaves = Spt::chooseLods(file, level, false, Game::Oblivion).mLeaves;
            ASSERT_EQ(leaves.size(), 1u);
            EXPECT_EQ(leaves.front().mLod, lod);
            EXPECT_EQ(leaves.front().mAlphaTest, 84.f);
        }
        EXPECT_TRUE(Spt::chooseLods(file, 0, true, Game::Oblivion).mLeaves.empty());
    }

    TEST(Wind, NegativeStrengthChangesNothing)
    {
        Spt::WindState wind = Spt::makeWindState(makeSampleTree(), Game::Oblivion);
        Spt::setWindStrength(wind, -1, 5, Game::Oblivion);
        EXPECT_EQ(wind.mStrength, 0.3f);
        EXPECT_EQ(wind.mPhase, 0.f);
    }

    TEST(Wind, MatricesWrapAroundTheirCount)
    {
        EXPECT_EQ(Spt::getWindMatrix(9, 0, 4), 1);
        EXPECT_THROW(Spt::getWindMatrix(9, 0, 0), GrowthError);
    }

    TEST(Wind, MovesByTheMatrixAndTheWeight)
    {
        const Spt::WindMatrix shift{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1 };
        for (const Game game : { Game::Oblivion, Game::Fallout3 })
        {
            const Spt::Vector3 position{ .mX = 1, .mY = 2, .mZ = 3 };
            const Spt::Vector3 half = Spt::moveByWind(position, 0.5f, shift, game);
            EXPECT_EQ(half.mX, 6.f);
            EXPECT_EQ(half.mY, 12.f);
            EXPECT_EQ(half.mZ, 18.f);
            EXPECT_EQ(Spt::moveByWind(position, 0, shift, game).mX, 1.f);
        }
    }
}
