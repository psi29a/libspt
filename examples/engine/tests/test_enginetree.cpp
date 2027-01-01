// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "enginetree.hpp"
#include "madeupfile.hpp"
#include "report.hpp"
#include "require.hpp"

#include <spt/game.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/vector.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using EngineExample::DrawCall;
    using EngineExample::Part;
    using EngineExample::TreeModel;
    using EngineExample::TreeRecord;
    using EngineExample::TreeReference;

    TreeRecord makeRecord()
    {
        return { .mModel = "\\Oak.spt",
            .mIcon = "OakLeaves.dds",
            .mSeeds = { 12 },
            .mValues = { .mCornerBend = 1, .mBranchDimming = 0.5f, .mLeafDimming = 0.7f },
            .mRockSpeed = 2,
            .mRustleSpeed = 3 };
    }

    TreeModel loadMadeUpTree(Spt::Game game = Spt::Game::Oblivion)
    {
        return EngineExample::loadTree(SptTest::madeUpFileWith(""), makeRecord(), {}, game);
    }

    float dot(const Spt::Vector3& left, const Spt::Vector3& right)
    {
        return left.mX * right.mX + left.mY * right.mY + left.mZ * right.mZ;
    }

    Spt::Vector3 cross(const Spt::Vector3& left, const Spt::Vector3& right)
    {
        return { .mX = left.mY * right.mZ - left.mZ * right.mY,
            .mY = left.mZ * right.mX - left.mX * right.mZ,
            .mZ = left.mX * right.mY - left.mY * right.mX };
    }

    void expectNear(const Spt::Vector3& actual, const Spt::Vector3& expected)
    {
        constexpr float tolerance = 0.01f;
        EXPECT_NEAR(actual.mX, expected.mX, tolerance);
        EXPECT_NEAR(actual.mY, expected.mY, tolerance);
        EXPECT_NEAR(actual.mZ, expected.mZ, tolerance);
    }

    std::vector<DrawCall> drawnFrom(const TreeModel& tree, float distance)
    {
        return EngineExample::chooseDrawCalls(tree, {}, { .mX = distance, .mY = 0, .mZ = 0 });
    }

    bool draws(const std::vector<DrawCall>& calls, Part part)
    {
        return std::ranges::find(calls, part, &DrawCall::mPart) != calls.end();
    }

    TEST(EngineTree, TakesTheRecordsSeedAndTextures)
    {
        const TreeModel tree = loadMadeUpTree();
        EXPECT_EQ(tree.mSeed, 12);
        EXPECT_NE(tree.mLeafTexture.find("OakLeaves.dds"), std::string::npos);
        EXPECT_NE(tree.mBillboardTexture.find("Oak"), std::string::npos);
    }

    TEST(EngineTree, GivesEachBranchLodItsOwnPartOfTheTriangles)
    {
        const EngineExample::Mesh branches = loadMadeUpTree().mBranches;
        ASSERT_FALSE(branches.mLods.empty());
        std::size_t next = 0;
        for (const EngineExample::IndexRange& lod : branches.mLods)
        {
            EXPECT_EQ(lod.mFirst, next);
            EXPECT_EQ(lod.mCount % 3, 0u);
            next += lod.mCount;
        }
        EXPECT_EQ(next, branches.mTriangles.size());
        EXPECT_GT(branches.mLods.front().mCount, 0u);
        EXPECT_LT(std::ranges::max(branches.mTriangles), branches.mVertices.size());
    }

    TEST(EngineTree, TurnsAllBranchTrianglesTheSameWay)
    {
        const EngineExample::Mesh branches = loadMadeUpTree().mBranches;
        std::size_t outward = 0;
        std::size_t inward = 0;
        for (std::size_t i = 0; i + 2 < branches.mTriangles.size(); i += 3)
        {
            const EngineExample::Vertex& first = branches.mVertices[branches.mTriangles[i]];
            const EngineExample::Vertex& second = branches.mVertices[branches.mTriangles[i + 1]];
            const EngineExample::Vertex& third = branches.mVertices[branches.mTriangles[i + 2]];
            const Spt::Vector3 face = cross(second.mPosition - first.mPosition, third.mPosition - first.mPosition);
            const float side = dot(face, first.mNormal + second.mNormal + third.mNormal);
            if (side > 0)
                ++outward;
            else if (side < 0)
                ++inward;
        }
        EXPECT_GT(outward + inward, 0u);
        EXPECT_GT(std::max(outward, inward), 20 * std::min(outward, inward));
    }

    TEST(EngineTree, DrawsLessFartherAway)
    {
        const TreeModel tree = loadMadeUpTree();
        const std::vector<DrawCall> upClose = drawnFrom(tree, 0);
        ASSERT_TRUE(draws(upClose, Part::Branches));
        EXPECT_TRUE(draws(upClose, Part::Leaves));
        EXPECT_FALSE(draws(upClose, Part::Billboard));
        EXPECT_FALSE(upClose.front().mAlphaTest.has_value());

        const std::vector<DrawCall> farAway = drawnFrom(tree, tree.mFile.mProperties.mFarLodDistance);
        EXPECT_FALSE(draws(farAway, Part::Branches));
        EXPECT_FALSE(draws(farAway, Part::Leaves));
        EXPECT_TRUE(draws(farAway, Part::Billboard));
    }

    TEST(EngineTree, PutsTheCapsuleWhereTheReferenceStands)
    {
        TreeModel tree = loadMadeUpTree();
        tree.mTrunk = { .mBareHeight = 100, .mThickness = 20 };
        const TreeReference lying{ .mPosition = { .mX = 1000, .mY = 2000, .mZ = 30 },
            .mAnglesInRadians = { .mX = std::numbers::pi_v<float> / 2, .mY = 0, .mZ = 0 },
            .mScale = 2 };
        const EngineExample::Collision collision = EngineExample::makeCollision(tree, lying, false);
        ASSERT_EQ(collision.mKind, Spt::TrunkCollision::Capsule);
        const Spt::PhysicsCapsule capsule = SptTest::require(collision.mCapsuleInWorld);
        EXPECT_EQ(capsule.mRadius, 20.f);
        // Clockwise about x takes up to +y
        expectNear(capsule.mBottomCentre, { .mX = 1000, .mY = 2020, .mZ = 30 });
        expectNear(capsule.mTopCentre, { .mX = 1000, .mY = 2180, .mZ = 30 });
    }

    TEST(EngineTree, LeavesALowTreeToItsNifOrWithoutCollision)
    {
        TreeModel tree = loadMadeUpTree();
        tree.mTrunk = { .mBareHeight = 10, .mThickness = 5 };
        const EngineExample::Collision withoutNif = EngineExample::makeCollision(tree, {}, false);
        EXPECT_EQ(withoutNif.mKind, Spt::TrunkCollision::None);
        EXPECT_FALSE(withoutNif.mCapsuleInWorld.has_value());
        EXPECT_EQ(EngineExample::makeCollision(tree, {}, true).mKind, Spt::TrunkCollision::UnscaledNif);
    }

    TEST(EngineTree, StandsStillWithoutWindAndMovesWithIt)
    {
        const TreeModel tree = loadMadeUpTree();
        const EngineExample::Vertex& tip
            = *std::ranges::max_element(tree.mBranches.mVertices, {}, &EngineExample::Vertex::mWindWeight);
        ASSERT_GT(tip.mWindWeight, 0.f);
        const TreeReference reference{
            .mPosition = { .mX = 5, .mY = 6, .mZ = 7 }, .mAnglesInRadians = {}, .mScale = 3
        };
        const Spt::Vector3 still = tip.mPosition * 3 + reference.mPosition;

        Spt::DrivenWind wind;
        Spt::advanceWind(wind, 0, 0.1f, {}, tree.mGame);
        expectNear(
            EngineExample::placeInWorld(tip, EngineExample::makeWindMatrices(wind), reference, tree.mGame), still);

        for (int frame = 0; frame < 10; ++frame)
            Spt::advanceWind(wind, 1, 0.1f, {}, tree.mGame);
        const Spt::Vector3 moved
            = EngineExample::placeInWorld(tip, EngineExample::makeWindMatrices(wind), reference, tree.mGame) - still;
        EXPECT_GT(dot(moved, moved), 0.f);
    }

    TEST(EngineTree, MovesLeavesByTheFilesScalesAndTheRecordsSpeeds)
    {
        TreeModel tree;
        tree.mFile.mLeafRockScale = 5;
        tree.mFile.mLeafRustleScale = 7;
        Spt::DrivenWind wind;
        wind.mRockAmount = 1;
        wind.mRustleAmount = 2;
        wind.mRockTime = 10;
        wind.mRustleTime = 20;
        const EngineExample::LeafMotion motion = EngineExample::makeLeafMotion(wind, tree, makeRecord());
        EXPECT_EQ(motion.mRockAmount, 5.f);
        EXPECT_EQ(motion.mRockTime, 20.f);
        EXPECT_EQ(motion.mRustleAmount, 14.f);
        EXPECT_EQ(motion.mRustleTime, 60.f);
    }

    TEST(EngineTree, ThrowsForABrokenFile)
    {
        std::vector<std::byte> bytes = SptTest::madeUpFileWith("");
        bytes.resize(bytes.size() / 2);
        EXPECT_THROW(EngineExample::loadTree(bytes, makeRecord(), {}, Spt::Game::Oblivion), std::runtime_error);
    }

    TEST(EngineReport, TellsTheWholeStoryForBothGames)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const std::string text = EngineExample::describe(loadMadeUpTree(game), makeRecord(), {});
            for (const std::string part : { "seed 12", "OakLeaves.dds", "branches 0 with", "billboard", "2.0 s:" })
                EXPECT_NE(text.find(part), std::string::npos) << part << " isn't in\n" << text;
        }
    }
}
