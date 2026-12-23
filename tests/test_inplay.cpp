// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "require.hpp"

#include "../src/games/treewind.hpp"

#include <spt/game.hpp>
#include <spt/games/distanttrees.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/textures.hpp>
#include <spt/games/treewind.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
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

    TEST(Textures, LeafTextureIsTurnedOverWhenTheNamesDiffer)
    {
        const auto isTurnedOver = [](const std::vector<std::string>& names) {
            Spt::TreeFile file;
            for (const std::string& name : names)
                file.mLeaves.mMaps.emplace_back().mTexture = name;
            return Spt::isLeafTextureTurnedOver(file);
        };
        EXPECT_FALSE(isTurnedOver({}));
        EXPECT_FALSE(isTurnedOver({ "Leaves.tga" }));
        EXPECT_FALSE(isTurnedOver({ R"(C:\A\Leaves.tga)", "D:/b/Leaves.tga", "Leaves.tga" }));
        EXPECT_TRUE(isTurnedOver({ "Leaves.tga", "leaves.tga" }));
        EXPECT_TRUE(isTurnedOver({ "Leaves.tga", "Leaves.tga", "Leaves.dds" }));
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

    std::vector<Spt::CollisionObject> collisionObjectsOf(const OracleCase& oracle)
    {
        const std::vector<float> positions = numbersIn(oracle.at("positions"));
        const std::vector<float> sizes = numbersIn(oracle.at("sizes"));
        std::vector<Spt::CollisionObject> objects;
        std::size_t nextSize = 0;
        for (const float type : numbersIn(oracle.at("types")))
        {
            const std::size_t first = 3 * objects.size();
            const Vector3 position{
                .mX = positions.at(first), .mY = positions.at(first + 1), .mZ = positions.at(first + 2)
            };
            if (type == 0)
            {
                objects.emplace_back(Spt::CollisionSphere{ .mPosition = position, .mRadius = sizes.at(nextSize) });
                nextSize += 1;
            }
            else if (type == 1)
            {
                objects.emplace_back(Spt::CollisionCapsule{
                    .mPosition = position, .mRadius = sizes.at(nextSize), .mLength = sizes.at(nextSize + 1) });
                nextSize += 2;
            }
            else
            {
                objects.emplace_back(Spt::CollisionBox{ .mPosition = position,
                    .mSize
                    = { .mX = sizes.at(nextSize), .mY = sizes.at(nextSize + 1), .mZ = sizes.at(nextSize + 2) } });
                nextSize += 3;
            }
        }
        return objects;
    }

    class BitsOfShapes
    {
    public:
        void operator()(const Spt::PhysicsSphere& sphere) { add(sphere.mCentre).add(sphere.mRadius); }

        void operator()(const Spt::PhysicsCapsule& capsule)
        {
            add(capsule.mBottomCentre).add(capsule.mTopCentre).add(capsule.mRadius);
        }

        void operator()(const Spt::PhysicsBox& box) { add(box.mCentre).add(box.mHalfSize); }

        void startNext() { mStartsNext = !mBits.empty(); }

        const std::string& get() const { return mBits; }

    private:
        BitsOfShapes& add(float value)
        {
            const std::string_view separator = mStartsNext ? ";" : ",";
            mBits += std::format("{}{:08x}", mBits.empty() ? "" : separator, std::bit_cast<std::uint32_t>(value));
            mStartsNext = false;
            return *this;
        }

        BitsOfShapes& add(const Vector3& vector) { return add(vector.mX).add(vector.mY).add(vector.mZ); }

        std::string mBits;
        bool mStartsNext = false;
    };

    void compareShapes(Spt::Game game, std::string_view oracleName)
    {
        for (const OracleCase& oracle : readOracle(oracleName))
        {
            const bool isOnMainThread = oracle.contains("x87_bits") && oracle.at("x87_bits") == "24";
            // With bTreeTops off the games don't read the objects
            if (isOnMainThread || oracle.at("tree_tops") == "0")
                continue;
            SCOPED_TRACE(oracle.at("objects") + " " + oracle.at("reference_scale"));
            Spt::TreeFile file;
            file.mCollisionObjects = collisionObjectsOf(oracle);
            BitsOfShapes bits;
            for (const Spt::PhysicsShape& shape :
                Spt::makePhysicsShapes(file, std::stof(oracle.at("reference_scale")), game))
            {
                bits.startNext();
                std::visit(bits, shape);
            }
            EXPECT_EQ(bits.get(), oracle.at("shape_numbers"));
        }
    }

    TEST(PhysicsShapes, AreTheOracles)
    {
        compareShapes(Spt::Game::Oblivion, "spt-physics-shapes");
        compareShapes(Spt::Game::Fallout3, "spt-fo3-physics-shapes");
        EXPECT_TRUE(Spt::makePhysicsShapes({}, 1, Spt::Game::Oblivion).empty());
    }

    void compareWind(Spt::Game game, std::string_view oracleName)
    {
        std::string run;
        Spt::TreeWind wind;
        for (const OracleCase& oracle : readOracle(oracleName))
        {
            // Oblivion's main thread runs the x87 at 24 bits
            if (oracle.contains("x87_bits") && oracle.at("x87_bits") != "24")
                continue;
            SCOPED_TRACE(oracle.at("run") + " " + oracle.at("frame"));
            if (run != oracle.at("run"))
                wind = {};
            run = oracle.at("run");
            const auto number = [&](const std::string& column) { return std::stof(oracle.at(column)); };
            const Spt::LeafSwaySettings settings{ .mRockTimeScale = number("rock_time_scale"),
                .mRustleTimeScale = number("rustle_time_scale"),
                .mRockSpeedInfluence = number("rock_speed"),
                .mRustleSpeedInfluence = number("rustle_speed"),
                .mRockAmountInfluence = number("rock_amount"),
                .mRustleAmountInfluence = number("rustle_amount") };
            const float speed = number("speed");
            Spt::advanceTreeWind(wind, speed, number("seconds"), game, settings);
            for (std::size_t i = 0; i < Spt::TreeWind::sMatrixCount; ++i)
            {
                const std::string index = std::to_string(i);
                EXPECT_EQ(wind.mPhases.at(i), number("phase" + index)) << i;
                const float strongest = Spt::getStrongestWindTurn(speed);
                const Spt::WindAngles angles = Spt::findWindAngles(i, wind.mPhases.at(i), speed, game);
                EXPECT_EQ(angles.mYaw * strongest, number("yaw" + index)) << i;
                EXPECT_EQ(angles.mPitch * strongest, number("pitch" + index)) << i;
            }
            EXPECT_EQ(wind.mRockAmount, number("rock_amount_now"));
            EXPECT_EQ(wind.mRustleAmount, number("rustle_amount_now"));
            EXPECT_EQ(wind.mRockTime, number("rock_time"));
            EXPECT_EQ(wind.mRustleTime, number("rustle_time"));
        }
    }

    TEST(TreeWind, IsTheOracles)
    {
        compareWind(Spt::Game::Oblivion, "spt-wind-driver");
        compareWind(Spt::Game::Fallout3, "spt-fo3-wind-driver");
    }

    TEST(TreeWind, TurnsRowVectorsByThePitchThenTheYaw)
    {
        constexpr float speed = 0.5f;
        Spt::TreeWind wind;
        Spt::advanceTreeWind(wind, speed, 0.7f, Spt::Game::Oblivion);
        const Spt::WindAngles angles = Spt::findWindAngles(1, wind.mPhases.at(1), speed, Spt::Game::Oblivion);
        const float yaw = angles.mYaw * Spt::getStrongestWindTurn(speed);
        const float pitch = angles.mPitch * Spt::getStrongestWindTurn(speed);
        const Vector3 position{ .mX = 3, .mY = 4, .mZ = 5 };
        const float pitchedY = std::cos(pitch) * position.mY - std::sin(pitch) * position.mZ;
        const float pitchedZ = std::sin(pitch) * position.mY + std::cos(pitch) * position.mZ;
        expectNear(Spt::moveByWind(position, 1, wind.mMatrices.at(1), Spt::Game::Oblivion),
            { .mX = std::cos(yaw) * position.mX + std::sin(yaw) * pitchedZ,
                .mY = pitchedY,
                .mZ = -std::sin(yaw) * position.mX + std::cos(yaw) * pitchedZ });
    }

    TEST(TreeWind, CalmLeavesTheTreeStill)
    {
        Spt::TreeWind wind;
        Spt::advanceTreeWind(wind, 0, 1, Spt::Game::Fallout3);
        for (const Spt::WindMatrix& matrix : wind.mMatrices)
            expectNear(Spt::moveByWind({ .mX = 1, .mY = 2, .mZ = 3 }, 1, matrix, Spt::Game::Fallout3),
                { .mX = 1, .mY = 2, .mZ = 3 });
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
