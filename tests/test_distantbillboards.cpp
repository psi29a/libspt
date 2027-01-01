// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "require.hpp"
#include "sptwriter.hpp"

#include <spt/games/distantbillboards.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/shading.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace
{
    using Spt::Vector2;
    using Spt::Vector3;
    using SptTest::number;
    using SptTest::OracleCase;
    using SptTest::require;
    using SptTest::SptWriter;

    void expectEqual(const Vector2& actual, const Vector2& expected)
    {
        EXPECT_EQ(actual.mX, expected.mX);
        EXPECT_EQ(actual.mY, expected.mY);
    }

    void expectNear(const Vector3& actual, const Vector3& expected, float tolerance)
    {
        EXPECT_NEAR(actual.mX, expected.mX, tolerance);
        EXPECT_NEAR(actual.mY, expected.mY, tolerance);
        EXPECT_NEAR(actual.mZ, expected.mZ, tolerance);
    }

    Vector3 point(const OracleCase& oracle, const std::string& prefix)
    {
        return {
            .mX = number(oracle, prefix + "x"), .mY = number(oracle, prefix + "y"), .mZ = number(oracle, prefix + "z")
        };
    }

    Vector3 colour(const OracleCase& oracle, const std::string& name)
    {
        return {
            .mX = number(oracle, name + "_r"), .mY = number(oracle, name + "_g"), .mZ = number(oracle, name + "_b")
        };
    }

    Spt::BillboardTree treeOf(const OracleCase& oracle)
    {
        return { .mPosition = point(oracle, ""), .mRotation = {}, .mScalePercent = number(oracle, "scale") };
    }

    SptWriter twoTypes()
    {
        SptWriter data;
        data.number(2).number(0x1234).number(2);
        data.vector(1, 2, 3).vector(4, 5, 6);
        data.vector(0.1f, 0.2f, 0.3f).vector(0.4f, 0.5f, 0.6f);
        data.real(90.97f).real(110.97f);
        return data.number(0x5678).number(0);
    }

    TEST(BillboardTrees, AreReadByType)
    {
        const std::vector<Spt::BillboardTreeGroup> groups = Spt::readBillboardTrees(twoTypes().number(99).data());
        ASSERT_EQ(groups.size(), 2u);
        EXPECT_EQ(groups.front().mTreeRecord, 0x1234u);
        ASSERT_EQ(groups.front().mTrees.size(), 2u);
        const Spt::BillboardTree& tree = groups.front().mTrees.back();
        expectNear(tree.mPosition, { .mX = 4, .mY = 5, .mZ = 6 }, 0);
        expectNear(tree.mRotation, { .mX = 0.4f, .mY = 0.5f, .mZ = 0.6f }, 0);
        EXPECT_EQ(tree.mScalePercent, 110.97f);
        EXPECT_EQ(groups.back().mTreeRecord, 0x5678u);
        EXPECT_TRUE(groups.back().mTrees.empty());
    }

    TEST(BillboardTrees, BrokenDataIsRefused)
    {
        const SptWriter data = twoTypes();
        for (std::size_t size = 0; size < data.size(); ++size)
            EXPECT_THROW(Spt::readBillboardTrees(data.data().first(size)), Spt::ReadError);
        for (const std::int32_t count : { -1, 0x7fffffff })
        {
            EXPECT_THROW(Spt::readBillboardTrees(SptWriter().number(count).data()), Spt::ReadError);
            EXPECT_THROW(Spt::readBillboardTrees(SptWriter().number(1).number(7).number(count).data()), Spt::ReadError);
        }
    }

    TEST(Billboard, SmallTreesHaveNone)
    {
        EXPECT_FALSE(Spt::makeBillboard({ .mX = 270, .mY = 270 }).has_value());
        EXPECT_FALSE(Spt::makeBillboard({ .mX = 200, .mY = 900 }).has_value());
        EXPECT_FALSE(Spt::makeBillboard({ .mX = 900, .mY = 350 }).has_value());
    }

    TEST(Billboard, IsASquareAsHighAsTheRecordSays)
    {
        const Spt::Billboard billboard = require(Spt::makeBillboard({ .mX = 201, .mY = 800 }));
        expectEqual(billboard.mCorners[0], { .mX = -400, .mY = 0 });
        expectEqual(billboard.mCorners[2], { .mX = 400, .mY = 800 });
        expectEqual(billboard.mTextureCoordinates[0], { .mX = 1, .mY = 1 });
        expectEqual(billboard.mTextureCoordinates[2], { .mX = 0, .mY = 0 });
    }

    TEST(Billboard, WithoutASizeItIs1400High)
    {
        const Spt::Billboard billboard = require(Spt::makeBillboard({}));
        expectEqual(billboard.mCorners[1], { .mX = -700, .mY = 1400 });
    }

    TEST(LastLodBillboard, HasTheGamesSizeAlsoForSmallTrees)
    {
        const std::vector<OracleCase> oracles = SptTest::readOracle("spt-last-lod-billboard");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            const Spt::Billboard billboard = Spt::makeLastLodBillboard(number(oracle, "height"));
            for (std::size_t i = 0; i < billboard.mCorners.size(); ++i)
            {
                const Vector3 corner = point(oracle, std::format("corner{}_", i));
                expectEqual(billboard.mCorners.at(i), { .mX = corner.mX, .mY = corner.mY });
            }
        }
    }

    Spt::ReferenceRotation rotationOf(const OracleCase& oracle)
    {
        return { .mRows = { point(oracle, "rotation_x"), point(oracle, "rotation_y"), point(oracle, "rotation_z") } };
    }

    // The games' quarter turn is slightly off, which shows when the camera is nearly above the tree
    float getTurningTolerance(const Vector3& camera, float size)
    {
        constexpr float quarterTurnError = 4.5e-8f;
        const float aside = std::hypot(camera.mX, camera.mY);
        const float steepness = aside > 0 ? std::abs(camera.mZ) / aside : 0;
        return 1e-3f + quarterTurnError * steepness * size;
    }

    TEST(LastLodBillboard, TurnsToTheCameraAboutTheTreesOwnAxis)
    {
        for (const std::string name : { "spt-last-lod-turning", "spt-fo3-last-lod-turning" })
        {
            const std::vector<OracleCase> oracles = SptTest::readOracle(name);
            EXPECT_FALSE(oracles.empty());
            for (std::size_t row = 0; row < oracles.size(); ++row)
            {
                SCOPED_TRACE(std::format("{}, row {}", name, row));
                const OracleCase& oracle = oracles[row];
                const Spt::ReferenceRotation rotation = rotationOf(oracle);
                const Vector3 tree = point(oracle, "tree_");
                const Vector3 camera = point(oracle, "camera_");
                const Vector3 cameraInTreeSpace = Spt::turnFromWorldToTree(
                    rotation, { .mX = camera.mX - tree.mX, .mY = camera.mY - tree.mY, .mZ = camera.mZ - tree.mZ });
                const float side = number(oracle, "side");
                const float scale = number(oracle, "scale");
                const Spt::Billboard billboard = Spt::makeLastLodBillboard(side);
                for (std::size_t i = 0; i < billboard.mCorners.size(); ++i)
                {
                    const std::string corner = std::format("corner{}_", i);
                    const Vector3 turned = Spt::turnFromTreeToWorld(
                        rotation, Spt::turnLastLodBillboardCorner(billboard.mCorners.at(i), cameraInTreeSpace));
                    expectNear({ .mX = tree.mX + scale * turned.mX,
                                   .mY = tree.mY + scale * turned.mY,
                                   .mZ = tree.mZ + scale * turned.mZ },
                        point(oracle, corner), getTurningTolerance(cameraInTreeSpace, side * scale));
                    expectEqual(billboard.mTextureCoordinates.at(i),
                        { .mX = number(oracle, corner + "u"), .mY = number(oracle, corner + "v") });
                }
                expectNear(
                    Spt::turnFromTreeToWorld(rotation, Spt::sLastLodBillboardNormal), point(oracle, "normal_"), 1e-6f);
            }
        }
    }

    TEST(LastLodBillboard, IsLitLikeFlatGround)
    {
        const auto lightFrom = [](const Vector3& travel) {
            return Spt::lightLastLodBillboard(Spt::sLastLodBillboardNormal,
                { .mTravelDirection = travel,
                    .mColour = { .mX = 1, .mY = 0.5f, .mZ = 0 },
                    .mAmbientColour = { .mX = 0.1f, .mY = 0.2f, .mZ = 0.3f } });
        };
        constexpr float tolerance = 1e-6f;
        expectNear(lightFrom({ .mX = 0, .mY = 0, .mZ = -1 }), { .mX = 0.95f, .mY = 0.625f, .mZ = 0.3f }, tolerance);
        const Vector3 thirtyDegreesHigh{ .mX = 0.525f, .mY = 0.4125f, .mZ = 0.3f };
        constexpr float across = std::numbers::sqrt3_v<float>;
        expectNear(lightFrom({ .mX = across, .mY = 0, .mZ = -1 }), thirtyDegreesHigh, tolerance);
        expectNear(lightFrom({ .mX = 0, .mY = -across, .mZ = -1 }), thirtyDegreesHigh, tolerance);
        expectNear(lightFrom({ .mX = across, .mY = 0, .mZ = 1 }), { .mX = 0.1f, .mY = 0.2f, .mZ = 0.3f }, tolerance);
    }

    TEST(LastLodBillboard, WithoutALampHasTheGamesLight)
    {
        for (const std::string name : { "spt-last-lod-light", "spt-fo3-last-lod-light" })
        {
            SCOPED_TRACE(name);
            std::size_t checkedCount = 0;
            for (const OracleCase& oracle : SptTest::readOracle(name))
            {
                if (oracle.at("what") != "billboard" || oracle.at("black_lamps") != "0")
                    continue;
                ++checkedCount;
                SCOPED_TRACE(std::format(
                    "height {}, ambient {}, sun {}", oracle.at("height"), oracle.at("ambient"), oracle.at("sun")));
                const float height = number(oracle, "height") * std::numbers::pi_v<float> / 180;
                const float ambient = number(oracle, "ambient");
                const float sun = number(oracle, "sun");
                const Vector3 light = Spt::lightLastLodBillboard(Spt::sLastLodBillboardNormal,
                    { .mTravelDirection = { .mX = -std::cos(height), .mY = 0, .mZ = -std::sin(height) },
                        .mColour = { .mX = sun, .mY = sun, .mZ = sun },
                        .mAmbientColour = { .mX = ambient, .mY = ambient, .mZ = ambient } });
                EXPECT_NEAR(light.mX, number(oracle, "light_high_range"), 0.005f);
            }
            EXPECT_EQ(checkedCount, 32u);
        }
    }

    TEST(Billboard, HasTheGamesSize)
    {
        const std::vector<OracleCase> oracles = SptTest::readOracle("spt-billboard-size");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            const std::optional<Spt::Billboard> billboard
                = Spt::makeBillboard({ .mX = number(oracle, "width"), .mY = number(oracle, "height") });
            EXPECT_EQ(billboard.has_value(), oracle.at("billboard") == "1");
            if (!billboard.has_value())
                continue;
            for (std::size_t i = 0; i < billboard->mCorners.size(); ++i)
            {
                const std::string corner = std::format("corner{}_", i);
                expectEqual(billboard->mCorners.at(i),
                    { .mX = number(oracle, corner + "x"), .mY = number(oracle, corner + "z") });
            }
        }
    }

    TEST(Billboard, IsPlacedAsInTheGame)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-billboard-light"))
        {
            const Vector2 corner{ .mX = number(oracle, "across"), .mY = number(oracle, "up") };
            const Vector2 view{ .mX = number(oracle, "view_x"), .mY = number(oracle, "view_y") };
            const Vector3 expected = point(oracle, "placed_");
            const Vector3 placed = Spt::placeBillboardCorner(corner, treeOf(oracle), view);
            constexpr float relativeRounding = 3e-7f;
            EXPECT_NEAR(placed.mX, expected.mX, relativeRounding * std::abs(expected.mX) + 1e-3f);
            EXPECT_NEAR(placed.mY, expected.mY, relativeRounding * std::abs(expected.mY) + 1e-3f);
            EXPECT_NEAR(placed.mZ, expected.mZ, relativeRounding * std::abs(expected.mZ) + 1e-3f);
        }
    }

    TEST(Billboard, IsLitFoggedAndFadedAsInTheGame)
    {
        constexpr float tolerance = 1e-6f;
        const std::vector<OracleCase> oracles = SptTest::readOracle("spt-billboard-light");
        EXPECT_EQ(oracles.size(), 200u);
        for (const OracleCase& oracle : oracles)
        {
            const Spt::BillboardTree tree = treeOf(oracle);
            const Vector3 light = Spt::lightBillboard(tree,
                { .mTravelDirection = point(oracle, "light_travel_"),
                    .mColour = colour(oracle, "diffuse"),
                    .mAmbientColour = colour(oracle, "ambient") });
            expectNear(light, colour(oracle, "light"), tolerance);

            const float fogAmount = Spt::getBillboardFogAmount(
                number(oracle, "fog_distance"), number(oracle, "fog_start"), number(oracle, "fog_end"));
            EXPECT_NEAR(fogAmount, number(oracle, "fog_amount"), tolerance);

            const float fade = Spt::getBillboardFade(
                tree.mPosition, point(oracle, "camera_"), number(oracle, "fade_start"), number(oracle, "fade_length"));
            EXPECT_NEAR(fade, number(oracle, "fade"), tolerance);

            const Spt::ColourWithAlpha pixel
                = Spt::shadeBillboard({ .mColour = colour(oracle, "texel"), .mAlpha = number(oracle, "texel_a") },
                    light, colour(oracle, "fog"), fogAmount, fade);
            expectNear(pixel.mColour, colour(oracle, "colour"), tolerance);
            EXPECT_NEAR(pixel.mAlpha, number(oracle, "alpha"), tolerance);
            EXPECT_EQ(pixel.mAlpha > 0 ? 1.f : 0.f, number(oracle, "alpha_older_cards"));
        }
    }

    TEST(Billboard, InTamrielOnlyTheSunsHeightCounts)
    {
        const Spt::BillboardTree tree{
            .mPosition = { .mX = 20480.5f, .mY = -8191.5f, .mZ = 512.97f }, .mRotation = {}, .mScalePercent = 120.97f
        };
        const Vector3 light = Spt::lightBillboard(tree,
            { .mTravelDirection = { .mX = 0, .mY = 0, .mZ = -2 },
                .mColour = { .mX = 1, .mY = 0.5f, .mZ = 0 },
                .mAmbientColour = { .mX = 0.1f, .mY = 0.2f, .mZ = 0.3f } });
        expectNear(light, { .mX = 1.0118f, .mY = 0.6559f, .mZ = 0.3f }, 1e-4f);
    }

    TEST(Billboard, FadesOutAfterTheStart)
    {
        const auto fadeAt
            = [](float distance) { return Spt::getBillboardFade({}, { .mX = 0, .mY = distance, .mZ = 0 }, 1000, 200); };
        EXPECT_EQ(fadeAt(1000), 1.f);
        EXPECT_EQ(fadeAt(1050), 0.75f);
        EXPECT_EQ(fadeAt(1200), 0.f);
        EXPECT_EQ(fadeAt(5000), 0.f);
    }

    TEST(Billboard, TheStandInHasItsOwnAlphaTest)
    {
        const std::vector<OracleCase> oracles = SptTest::readOracle("spt-billboard-alpha-test");
        ASSERT_EQ(oracles.size(), 1u);
        EXPECT_EQ(oracles.front().at("comparison"), "greater");
        EXPECT_EQ(std::stoi(oracles.front().at("reference")), Spt::sStandInBillboardKeepsAlphaAbove);
    }

    TEST(Billboard, OnlyTheHeadingOfTheViewCounts)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-billboard-view"))
        {
            const Vector3 placed
                = Spt::placeBillboardCorner({ .mX = number(oracle, "across"), .mY = number(oracle, "up") }, {},
                    { .mX = number(oracle, "view_x"), .mY = number(oracle, "view_y") });
            expectNear(placed, point(oracle, "placed_"), 1e-4f);
        }
    }

    TEST(Billboard, HasNoWidthSeenFromStraightAbove)
    {
        const Vector3 placed = Spt::placeBillboardCorner({ .mX = 100, .mY = 300 }, {}, {});
        expectNear(placed, { .mX = 0, .mY = 0, .mZ = 300 }, 0);
    }

    TEST(Billboard, ShowsInTheGamesCells)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-billboard-cells"))
        {
            Spt::DistantGridSettings settings;
            settings.mGridsToLoad = std::stoi(oracle.at("grids_to_load"));
            settings.mGridDistantTreeRange = std::stoi(oracle.at("tree_range"));
            EXPECT_EQ(Spt::showsBillboards(std::stoi(oracle.at("cells_from_centre_x")),
                          std::stoi(oracle.at("cells_from_centre_y")), false, settings),
                oracle.at("after") == "1");
        }
    }

    TEST(Billboard, CitiesHaveTheirOwnRange)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-billboard-city"))
        {
            const Spt::DistantGridSettings settings{ .mGridDistantCount = std::stoi(oracle.at("distant_count")),
                .mGridDistantTreeRange = std::stoi(oracle.at("tree_range")),
                .mGridDistantCountCity = std::stoi(oracle.at("distant_count_city")),
                .mGridDistantTreeRangeCity = std::stoi(oracle.at("tree_range_city")) };
            constexpr std::int32_t farthestTried = 20;
            std::int32_t cellCount = 0;
            for (std::int32_t x = -farthestTried; x <= farthestTried; ++x)
                for (std::int32_t y = -farthestTried; y <= farthestTried; ++y)
                    cellCount
                        += Spt::showsBillboards(x, y, oracle.at("worldspace_has_parent") == "1", settings) ? 1 : 0;
            EXPECT_EQ(std::to_string(cellCount), oracle.at("cells_shown"));
            const Spt::FadeRange fade = Spt::getBillboardFadeRange(settings);
            EXPECT_EQ(fade.mStart + fade.mLength, number(oracle, "fade_end"));
        }
    }

    TEST(Billboard, FadesWhereTheGameDoes)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-billboard-fade"))
        {
            const Spt::DistantGridSettings settings{ .mGridsToLoad = std::stoi(oracle.at("grids_to_load")),
                .mGridDistantCount = std::stoi(oracle.at("distant_count")),
                .mFadeDistance = number(oracle, "fade_distance") };
            std::optional<Spt::FogRange> fog;
            if (!oracle.at("fog_start").empty())
                fog = { .mStart = number(oracle, "fog_start"), .mEnd = number(oracle, "fog_end") };
            const Spt::FadeRange fade = Spt::getBillboardFadeRange(settings, fog);
            EXPECT_EQ(fade.mStart, number(oracle, "start"));
            EXPECT_EQ(fade.mLength, number(oracle, "length"));
        }
    }

    TEST(DistantBillboards, MipmapBiases)
    {
        std::size_t compared = 0;
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-billboard-mipmap-bias"))
        {
            // The other rows have settings that no game ships
            if (SptTest::number(oracle, "lod_tree_bias") != -0.75f)
                continue;
            const float bias = oracle.at("what") == "distant billboards" ? Spt::sBillboardMipmapBias
                                                                         : Spt::sStandInBillboardMipmapBias;
            EXPECT_EQ(bias, SptTest::number(oracle, "bias_while_drawn")) << oracle.at("what");
            ++compared;
        }
        EXPECT_GT(compared, 0u);
    }
}
