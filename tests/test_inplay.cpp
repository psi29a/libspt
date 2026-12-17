// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "require.hpp"

#include <spt/distanttrees.hpp>
#include <spt/game.hpp>
#include <spt/gamesetup.hpp>
#include <spt/growtree.hpp>
#include <spt/physicsshapes.hpp>
#include <spt/textures.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <variant>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Vector2;
    using Spt::Vector3;
    using SptTest::require;

    void expectNear(const Vector3& actual, const Vector3& expected)
    {
        EXPECT_NEAR(actual.mX, expected.mX, 1e-4);
        EXPECT_NEAR(actual.mY, expected.mY, 1e-4);
        EXPECT_NEAR(actual.mZ, expected.mZ, 1e-4);
    }

    void expectEqual(const Vector2& actual, const Vector2& expected)
    {
        EXPECT_EQ(actual.mX, expected.mX);
        EXPECT_EQ(actual.mY, expected.mY);
    }

    Spt::TreeFile withBranchTexture(const std::string& name)
    {
        Spt::TreeFile file;
        file.mProperties.emplace().mBranchTexture = name;
        return file;
    }

    TEST(RecordSeed, TheReferencesByteWrapsAroundTheList)
    {
        constexpr std::array<std::int32_t, 3> seeds{ 10, 20, 30 };
        EXPECT_EQ(Spt::getRecordSeed(seeds, 7), 20);
        EXPECT_EQ(Spt::getRecordSeed(seeds, 2), 30);
    }

    TEST(RecordSeed, AnEmptyListLeavesTheChoiceToGrowth)
    {
        EXPECT_EQ(Spt::getRecordSeed({}, 7), Spt::sPickSeed);
    }

    TEST(Textures, BranchesUseTheNameWithoutItsFolders)
    {
        for (const Game game : { Game::Oblivion, Game::Fallout3 })
        {
            const Spt::BranchTextures textures
                = require(Spt::getBranchTextures(withBranchTexture(R"(C:\Trees\Oak\OakBark.tga)"), game));
            EXPECT_EQ(textures.mColour, R"(Textures\Trees\Branches\OakBark.dds)");
            EXPECT_EQ(textures.mNormal, R"(Textures\Trees\Branches\OakBark_n.dds)");
        }
    }

    TEST(Textures, OnlyOblivionCutsTheNormalMapsNameAtAnUnderscore)
    {
        const Spt::TreeFile file = withBranchTexture("Oak_Bark_d.tga");
        EXPECT_EQ(
            require(Spt::getBranchTextures(file, Game::Oblivion)).mNormal, R"(Textures\Trees\Branches\Oak_Bark_n.dds)");
        EXPECT_EQ(require(Spt::getBranchTextures(file, Game::Fallout3)).mNormal,
            R"(Textures\Trees\Branches\Oak_Bark_d_n.dds)");
    }

    TEST(Textures, ATreeWithoutABranchTextureNameHasNone)
    {
        EXPECT_FALSE(Spt::getBranchTextures({}, Game::Oblivion).has_value());
        for (const std::string name : { "", "ab", R"(C:\Trees\)" })
            EXPECT_FALSE(Spt::getBranchTextures(withBranchTexture(name), Game::Oblivion).has_value());
    }

    TEST(Textures, LeavesAndBillboardsComeFromTheTreeRecord)
    {
        EXPECT_EQ(Spt::getLeafTexture("OakLeaves.dds"), R"(Textures\Trees\Leaves\OakLeaves.dds)");
        EXPECT_EQ(Spt::getBillboardTexture(R"(\Oak.v2.spt)"), R"(Textures\Trees\Billboards\Oak.dds)");
        EXPECT_EQ(Spt::getBillboardTexture(R"(\Oak)"), R"(Textures\Trees\Billboards\Oak.dds)");
    }

    TEST(PhysicsShapes, ASphereIsScaled)
    {
        Spt::TreeFile file;
        file.mCollisionObjects = { Spt::CollisionSphere{ .mPosition = { .mX = 1, .mY = 2, .mZ = 3 }, .mRadius = 4 } };
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10);
        ASSERT_EQ(shapes.size(), 1u);
        const auto& sphere = std::get<Spt::PhysicsSphere>(shapes.front());
        expectNear(sphere.mCentre, { .mX = 10, .mY = 20, .mZ = 30 });
        EXPECT_EQ(sphere.mRadius, 40.f);
    }

    TEST(PhysicsShapes, ACapsulesEndsAreItsRadiusInsideItsLength)
    {
        Spt::TreeFile file;
        file.mCollisionObjects
            = { Spt::CollisionCapsule{ .mPosition = { .mX = 1, .mY = 2, .mZ = 3 }, .mRadius = 1, .mLength = 8 } };
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10);
        ASSERT_EQ(shapes.size(), 1u);
        const auto& capsule = std::get<Spt::PhysicsCapsule>(shapes.front());
        expectNear(capsule.mBottomCentre, { .mX = 10, .mY = 20, .mZ = 40 });
        expectNear(capsule.mTopCentre, { .mX = 10, .mY = 20, .mZ = 100 });
        EXPECT_EQ(capsule.mRadius, 10.f);
    }

    TEST(PhysicsShapes, ABoxStandsOnItsPosition)
    {
        Spt::TreeFile file;
        file.mCollisionObjects = { Spt::CollisionBox{
            .mPosition = { .mX = 1, .mY = 2, .mZ = 3 }, .mSize = { .mX = 2, .mY = 4, .mZ = 6 } } };
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10);
        ASSERT_EQ(shapes.size(), 1u);
        const auto& box = std::get<Spt::PhysicsBox>(shapes.front());
        expectNear(box.mCentre, { .mX = 10, .mY = 20, .mZ = 60 });
        expectNear(box.mHalfSize, { .mX = 10, .mY = 20, .mZ = 30 });
    }

    TEST(PhysicsShapes, OfSeveralObjectsOnlySpheresCount)
    {
        Spt::TreeFile file;
        EXPECT_TRUE(Spt::makePhysicsShapes(file, 10).empty());
        file.mCollisionObjects = { Spt::CollisionCapsule{}, Spt::CollisionSphere{}, Spt::CollisionBox{} };
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10);
        ASSERT_EQ(shapes.size(), 1u);
        EXPECT_TRUE(std::holds_alternative<Spt::PhysicsSphere>(shapes.front()));
    }

    TEST(OblivionBillboard, SmallTreesHaveNone)
    {
        EXPECT_FALSE(Spt::makeOblivionBillboard({ .mX = 270, .mY = 270 }).has_value());
        EXPECT_FALSE(Spt::makeOblivionBillboard({ .mX = 200, .mY = 900 }).has_value());
        EXPECT_FALSE(Spt::makeOblivionBillboard({ .mX = 900, .mY = 350 }).has_value());
    }

    TEST(OblivionBillboard, IsASquareAsHighAsTheRecordSays)
    {
        const Spt::OblivionBillboard billboard = require(Spt::makeOblivionBillboard({ .mX = 201, .mY = 800 }));
        expectEqual(billboard.mCorners[0], { .mX = -400, .mY = 0 });
        expectEqual(billboard.mCorners[2], { .mX = 400, .mY = 800 });
        expectEqual(billboard.mTextureCoordinates[0], { .mX = 1, .mY = 1 });
        expectEqual(billboard.mTextureCoordinates[2], { .mX = 0, .mY = 0 });
    }

    TEST(OblivionBillboard, WithoutASizeItIs1400High)
    {
        const Spt::OblivionBillboard billboard = require(Spt::makeOblivionBillboard({}));
        expectEqual(billboard.mCorners[1], { .mX = -700, .mY = 1400 });
    }

    Spt::DistantTreeType wideType()
    {
        return { .mNumber = 0,
            .mWidth = 100,
            .mHeight = 300,
            .mTopLeft = { .mX = 0.1f, .mY = 0.2f },
            .mBottomRight = { .mX = 0.3f, .mY = 0.4f } };
    }

    TEST(CrossedQuads, CrossOnTheVerticalAxis)
    {
        const Spt::CrossedQuads quads = Spt::makeCrossedQuads(wideType());
        expectNear(quads.mPositions[0], { .mX = -50, .mY = 0, .mZ = 300 });
        expectNear(quads.mPositions[3], { .mX = 50, .mY = 0, .mZ = 0 });
        expectNear(quads.mPositions[4], { .mX = 0, .mY = -50, .mZ = 300 });
        expectNear(quads.mPositions[7], { .mX = 0, .mY = 50, .mZ = 0 });
        for (const std::size_t quad : { 0u, 4u })
        {
            expectEqual(quads.mTextureCoordinates.at(quad), { .mX = 0.1f, .mY = 0.2f });
            expectEqual(quads.mTextureCoordinates.at(quad + 1), { .mX = 0.3f, .mY = 0.2f });
            expectEqual(quads.mTextureCoordinates.at(quad + 2), { .mX = 0.1f, .mY = 0.4f });
            expectEqual(quads.mTextureCoordinates.at(quad + 3), { .mX = 0.3f, .mY = 0.4f });
        }
    }

    TEST(CrossedQuads, AreScaledThenTurnedThenMoved)
    {
        const Spt::DistantTree tree{
            .mPosition = { .mX = 1000, .mY = 2000, .mZ = 30 }, .mRotation = std::numbers::pi_v<float> / 2, .mScale = 2
        };
        const Spt::CrossedQuads placed = Spt::placeDistantTree(Spt::makeCrossedQuads(wideType()), tree);
        expectNear(placed.mPositions[1], { .mX = 1000, .mY = 2100, .mZ = 630 });
        expectNear(placed.mPositions[7], { .mX = 900, .mY = 2000, .mZ = 30 });
        expectEqual(placed.mTextureCoordinates[3], { .mX = 0.3f, .mY = 0.4f });
    }
}
