// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "require.hpp"

#include <spt/game.hpp>
#include <spt/games/distanttrees.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/textures.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Vector2;
    using Spt::Vector3;
    using SptTest::OracleCase;
    using SptTest::readOracle;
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
        file.mProperties.mBranchTexture = name;
        return file;
    }

    std::vector<float> numbersIn(const std::string& text)
    {
        std::istringstream stream(text);
        return { std::istream_iterator<float>(stream), {} };
    }

    TEST(RecordSeed, IsTheOracles)
    {
        for (const std::string_view name : { "spt-seed-choice", "spt-fo3-seed-choice" })
            for (const OracleCase& oracle : readOracle(name))
            {
                SCOPED_TRACE(oracle.at("record_seeds") + " | " + oracle.at("reference_byte"));
                std::istringstream stream(oracle.at("record_seeds"));
                const std::vector<std::int32_t> seeds{ std::istream_iterator<std::int32_t>(stream), {} };
                const std::string& random = oracle.at("random_number");
                EXPECT_EQ(Spt::getRecordSeed(seeds, static_cast<std::uint8_t>(std::stoi(oracle.at("reference_byte"))),
                              random.empty() ? 0 : static_cast<std::uint32_t>(std::stoul(random))),
                    std::stoi(oracle.at("seed")));
            }
    }

    void expectValue(const std::optional<float>& value, const std::string& expected)
    {
        EXPECT_EQ(value.has_value(), !expected.empty());
        if (value.has_value() && !expected.empty())
        {
            EXPECT_EQ(*value, std::stof(expected));
        }
    }

    TEST(RecordValues, AreTheOracles)
    {
        for (const std::string_view name : { "spt-record-values", "spt-fo3-record-values" })
            for (const OracleCase& oracle : readOracle(name))
            {
                const auto valuesOf = [&](const std::string& source) {
                    const auto number = [&](const std::string& value) { return std::stof(oracle.at(source + value)); };
                    return Spt::TreeRecordValues{ .mCornerBend = number("_corner_bend"),
                        .mBranchDimming = number("_branch_dimming"),
                        .mLeafDimming = number("_leaf_dimming") };
                };
                const Spt::ValidRecordValues used = Spt::chooseRecordValues(valuesOf("record"), valuesOf("ini"));
                expectValue(used.mCornerBend, oracle.at("used_corner_bend"));
                expectValue(used.mBranchDimming, oracle.at("used_branch_dimming"));
                expectValue(used.mLeafDimming, oracle.at("used_leaf_dimming"));
            }
    }

    TEST(Textures, PathsAreTheGames)
    {
        for (const std::string_view name : { "spt-texture-paths", "spt-fo3-texture-paths" })
        {
            const std::vector<SptTest::OracleCase> oracles = SptTest::readOracle(name);
            EXPECT_FALSE(oracles.empty());
            for (const SptTest::OracleCase& oracle : oracles)
            {
                const Spt::BranchTextures textures
                    = require(Spt::getBranchTextures(withBranchTexture(oracle.at("branch_texture"))));
                EXPECT_EQ(textures.mColour, oracle.at("branch_path"));
                const std::string normalMap
                    = textures.mNormal.has_value() ? R"(Data\)" + *textures.mNormal : std::string();
                EXPECT_EQ(normalMap, oracle.at("normal_map_path"));
                EXPECT_EQ(Spt::getLeafTexture(oracle.at("icon")), oracle.at("leaf_path"));
                EXPECT_EQ(Spt::getBillboardTexture(oracle.at("model")), oracle.at("billboard_path"));
            }
        }
    }

    TEST(Textures, BranchesUseTheNameWithoutItsFolders)
    {
        for (const std::string name : { R"(C:\Trees\Oak\OakBark.tga)", "C:/Trees/Oak/OakBark.tga" })
            EXPECT_EQ(require(Spt::getBranchTextures(withBranchTexture(name))).mColour,
                R"(Textures\Trees\Branches\OakBark.dds)");
    }

    TEST(Textures, ATreeWithoutABranchTextureNameHasNone)
    {
        EXPECT_FALSE(Spt::getBranchTextures({}).has_value());
        for (const std::string name : { "", "ab", R"(C:\Trees\)" })
            EXPECT_FALSE(Spt::getBranchTextures(withBranchTexture(name)).has_value());
    }

    TEST(PhysicsShapes, ASphereIsScaled)
    {
        Spt::TreeFile file;
        file.mCollisionObjects = { Spt::CollisionSphere{ .mPosition = { .mX = 1, .mY = 2, .mZ = 3 }, .mRadius = 4 } };
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10, Game::Oblivion);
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
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10, Game::Oblivion);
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
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10, Game::Oblivion);
        ASSERT_EQ(shapes.size(), 1u);
        const auto& box = std::get<Spt::PhysicsBox>(shapes.front());
        expectNear(box.mCentre, { .mX = 10, .mY = 20, .mZ = 60 });
        expectNear(box.mHalfSize, { .mX = 10, .mY = 20, .mZ = 30 });
    }

    TEST(PhysicsShapes, OfSeveralObjectsOnlySpheresCount)
    {
        Spt::TreeFile file;
        EXPECT_TRUE(Spt::makePhysicsShapes(file, 10, Game::Oblivion).empty());
        file.mCollisionObjects = { Spt::CollisionCapsule{}, Spt::CollisionSphere{}, Spt::CollisionBox{} };
        const std::vector<Spt::PhysicsShape> shapes = Spt::makePhysicsShapes(file, 10, Game::Oblivion);
        ASSERT_EQ(shapes.size(), 1u);
        EXPECT_TRUE(std::holds_alternative<Spt::PhysicsSphere>(shapes.front()));
    }

    std::vector<Spt::CollisionObject> collisionObjectsOf(const SptTest::OracleCase& oracle)
    {
        const std::vector<float> positions = numbersIn(oracle.at("positions"));
        const std::vector<float> sizes = numbersIn(oracle.at("sizes"));
        std::size_t nextPosition = 0;
        std::size_t nextSize = 0;
        std::vector<Spt::CollisionObject> objects;
        for (const float type : numbersIn(oracle.at("types")))
        {
            const Vector3 position{ .mX = positions.at(nextPosition),
                .mY = positions.at(nextPosition + 1),
                .mZ = positions.at(nextPosition + 2) };
            nextPosition += 3;
            const auto takeSize = [&] { return sizes.at(nextSize++); };
            if (type == 0)
            {
                objects.emplace_back(Spt::CollisionSphere{ .mPosition = position, .mRadius = takeSize() });
            }
            else if (type == 1)
            {
                const float radius = takeSize();
                objects.emplace_back(
                    Spt::CollisionCapsule{ .mPosition = position, .mRadius = radius, .mLength = takeSize() });
            }
            else
            {
                const float x = takeSize();
                const float y = takeSize();
                objects.emplace_back(
                    Spt::CollisionBox{ .mPosition = position, .mSize = { .mX = x, .mY = y, .mZ = takeSize() } });
            }
        }
        return objects;
    }

    class ShapeDescriber
    {
    public:
        void operator()(const Spt::PhysicsSphere& sphere)
        {
            add(sphere.mCentre);
            add(sphere.mRadius);
        }

        void operator()(const Spt::PhysicsCapsule& capsule)
        {
            add(capsule.mBottomCentre);
            add(capsule.mTopCentre);
            add(capsule.mRadius);
        }

        void operator()(const Spt::PhysicsBox& box)
        {
            add(box.mCentre);
            add(box.mHalfSize);
        }

        const std::vector<float>& getNumbers() const { return mNumbers; }

    private:
        void add(float value) { mNumbers.push_back(value); }

        void add(const Vector3& vector)
        {
            add(vector.mX);
            add(vector.mY);
            add(vector.mZ);
        }

        std::vector<float> mNumbers;
    };

    std::vector<float> numbersFromBits(const std::string& text)
    {
        std::vector<float> numbers;
        std::string separated = text;
        std::ranges::replace_if(separated, [](char letter) { return letter == ',' || letter == ';'; }, ' ');
        std::istringstream stream(separated);
        for (std::string bits; stream >> bits;)
            numbers.push_back(SptTest::floatFromBits(bits));
        return numbers;
    }

    void comparePhysicsShapes(const SptTest::OracleCase& oracle, Game game)
    {
        SCOPED_TRACE(oracle.at("objects") + " at scale " + oracle.at("reference_scale"));
        Spt::TreeFile file;
        file.mCollisionObjects = collisionObjectsOf(oracle);
        ShapeDescriber describer;
        const float scale = 10 * SptTest::number(oracle, "reference_scale");
        for (const Spt::PhysicsShape& shape : Spt::makePhysicsShapes(file, scale, game, Spt::sHavokUnitsPerGameUnit))
            std::visit(describer, shape);
        EXPECT_EQ(describer.getNumbers(), numbersFromBits(oracle.at("shape_numbers")));
    }

    TEST(PhysicsShapes, AreTheGames)
    {
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-physics-shapes"))
            if (oracle.at("tree_tops") == "1" && oracle.at("x87_bits") == "53")
                comparePhysicsShapes(oracle, Game::Oblivion);
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-fo3-physics-shapes"))
            if (oracle.at("tree_tops") == "1")
                comparePhysicsShapes(oracle, Game::Fallout3);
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

    TEST(CrossedQuads, ArePlacedAsInTheGame)
    {
        const std::vector<SptTest::OracleCase> oracles = SptTest::readOracle("spt-fo3-distant-tree-corners");
        EXPECT_FALSE(oracles.empty());
        for (const SptTest::OracleCase& oracle : oracles)
        {
            const auto number = [&](const std::string& column) { return std::stof(oracle.at(column)); };
            const Spt::CrossedQuads quads = Spt::makeCrossedQuads({ .mNumber = 0,
                .mWidth = number("width"),
                .mHeight = number("height"),
                .mTopLeft = { .mX = 0.25f, .mY = 0.5f },
                .mBottomRight = { .mX = 0.75f, .mY = 1 } });
            const Spt::DistantTree tree{ .mPosition = { .mX = number("x"), .mY = number("y"), .mZ = number("z") },
                .mRotation = number("rotation"),
                .mScale = number("scale") };
            const std::size_t corner = std::stoul(oracle.at("corner"));
            const Vector3& unplaced = quads.mPositions.at(corner);
            EXPECT_EQ(unplaced.mX, number("corner_x"));
            EXPECT_EQ(unplaced.mY, number("corner_y"));
            EXPECT_EQ(unplaced.mZ, number("corner_z"));
            expectEqual(quads.mTextureCoordinates.at(corner), { .mX = number("u"), .mY = number("v") });

            const Vector3 placed = Spt::placeDistantTree(quads, tree).mPositions.at(corner);
            constexpr float tolerance = 1e-3f;
            constexpr float relativeRounding = 3e-7f;
            EXPECT_NEAR(placed.mX, number("placed_x"), tolerance + relativeRounding * std::abs(number("x")));
            EXPECT_NEAR(placed.mY, number("placed_y"), tolerance + relativeRounding * std::abs(number("y")));
            EXPECT_NEAR(placed.mZ, number("placed_z"), tolerance + relativeRounding * std::abs(number("z")));
        }
    }
}
