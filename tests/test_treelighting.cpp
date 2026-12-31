// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace
{
    using Spt::ColourWithAlpha;
    using Spt::Game;
    using Spt::LightRange;
    using Spt::Vector3;
    using SptTest::OracleCase;
    using SptTest::readOracle;

    constexpr float sNoLimit = std::numeric_limits<float>::infinity();

    // Some of these are too small for a float, which std::stof refuses
    float number(const OracleCase& oracle, const std::string& column)
    {
        return static_cast<float>(std::stod(oracle.at(column)));
    }

    Vector3 position(const OracleCase& oracle, const std::string& prefix)
    {
        return { .mX = number(oracle, prefix + "_x"),
            .mY = number(oracle, prefix + "_y"),
            .mZ = number(oracle, prefix + "_z") };
    }

    Vector3 colour(const OracleCase& oracle, const std::string& prefix)
    {
        return { .mX = number(oracle, prefix + "_r"),
            .mY = number(oracle, prefix + "_g"),
            .mZ = number(oracle, prefix + "_b") };
    }

    ColourWithAlpha colourWithAlpha(const OracleCase& oracle, const std::string& prefix)
    {
        return { .mColour = colour(oracle, prefix), .mAlpha = number(oracle, prefix + "_a") };
    }

    Spt::NearbyLight nearbyLight(const OracleCase& oracle, const std::string& prefix)
    {
        return { .mPosition = position(oracle, prefix),
            .mRadius = number(oracle, prefix + "_radius"),
            .mColour = colour(oracle, prefix) };
    }

    // Oblivion's shaders have no fog power
    Spt::Fog fogOf(const OracleCase& oracle, Game game)
    {
        return { .mRange = { .mStart = number(oracle, "fog_start"), .mEnd = number(oracle, "fog_end") },
            .mPower = game == Game::Fallout3 ? number(oracle, "fog_power") : 1,
            .mColour = colour(oracle, "fog") };
    }

    void expectNear(const Vector3& actual, const Vector3& expected, float tolerance)
    {
        EXPECT_NEAR(actual.mX, expected.mX, tolerance);
        EXPECT_NEAR(actual.mY, expected.mY, tolerance);
        EXPECT_NEAR(actual.mZ, expected.mZ, tolerance);
    }

    void expectNear(const ColourWithAlpha& actual, const ColourWithAlpha& expected, float tolerance)
    {
        expectNear(actual.mColour, expected.mColour, tolerance);
        EXPECT_NEAR(actual.mAlpha, expected.mAlpha, tolerance);
    }

    Vector3 limited(const Vector3& vector, float highest)
    {
        return {
            .mX = std::min(vector.mX, highest), .mY = std::min(vector.mY, highest), .mZ = std::min(vector.mZ, highest)
        };
    }

    void addTo(Vector3& total, const Vector3& vector)
    {
        total = { .mX = total.mX + vector.mX, .mY = total.mY + vector.mY, .mZ = total.mZ + vector.mZ };
    }

    float sumOf(const Vector3& vector)
    {
        return vector.mX + vector.mY + vector.mZ;
    }

    // The oracles' projection only moves the eye to the origin
    float clipSpaceLengthOf(const OracleCase& oracle, const Vector3& place)
    {
        const Vector3 eye = position(oracle, "eye");
        return std::hypot(place.mX - eye.mX, place.mY - eye.mY, place.mZ - eye.mZ);
    }

    class BranchPass
    {
    public:
        BranchPass(const OracleCase& oracle, Game game)
            : mName(oracle.at("pass"))
            , mPoint{ .mPosition = position(oracle, "position"),
                .mTangent = position(oracle, "tangent"),
                .mBinormal = position(oracle, "binormal"),
                .mNormal = position(oracle, "normal"),
                .mShade = number(oracle, "shade"),
                .mClipSpaceLength = clipSpaceLengthOf(oracle, position(oracle, "position")) }
            , mLights{ .mAmbientColour = colour(oracle, "ambient"),
                .mUnitVectorToSun = position(oracle, "to_sun"),
                .mSunColour = colour(oracle, "sun"),
                .mNearby = {} }
            , mCamera(position(oracle, "eye"))
            , mFog(fogOf(oracle, game))
            , mGloss(number(oracle, "gloss"))
            , mSunHighlightFactor(game == Game::Fallout3 ? number(oracle, "sun_specular") : 1)
            , mTreeFade(number(oracle, "fade"))
        {
            for (int i = 1; i <= std::stoi(oracle.at("points")); ++i)
                mLights.mNearby.push_back(nearbyLight(oracle, "point" + std::to_string(i)));
            mTexels.mTexture = colourWithAlpha(oracle, "texture");
            mTexels.mNormalMap = colourWithAlpha(oracle, "normal_map");
            if (oracle.at("shadow") == "1")
            {
                mTexels.mShadowMap = colour(oracle, "shadow_map");
                mTexels.mShadowMask = number(oracle, "shadow_mask");
            }
        }

        ColourWithAlpha draw(LightRange range) const
        {
            if (mName == "lit" || mName == "lit and specular")
                return Spt::shadeBranch(mPoint, mTexels, mLights, mCamera, mFog,
                    { .mRange = range,
                        .mHasHighlights = mName == "lit and specular",
                        .mGloss = mGloss,
                        .mSunHighlightFactor = mSunHighlightFactor,
                        .mTreeFade = mTreeFade });

            const Spt::BranchLight sun = Spt::lightBranchFromSun(mPoint, mTexels, mLights, mCamera, range, mGloss);
            if (mName == "sun specular")
            {
                const Vector3 shadow = Spt::getSunShadow(mTexels);
                const Vector3 highlight{ .mX = sun.mHighlight.mX * shadow.mX,
                    .mY = sun.mHighlight.mY * shadow.mY,
                    .mZ = sun.mHighlight.mZ * shadow.mZ };
                return { .mColour = limited(highlight, 1), .mAlpha = sumOf(highlight) };
            }

            Vector3 diffuse;
            Vector3 highlight;
            float shine = 0;
            for (const Spt::NearbyLight& light : mLights.mNearby)
            {
                const Spt::BranchLight lit = Spt::lightBranchFromNearby(mPoint, mTexels, light, mCamera, range, mGloss);
                addTo(diffuse, lit.mDiffuse);
                addTo(highlight, lit.mHighlight);
                shine += lit.mShine;
            }
            if (mName == "point specular")
                return { .mColour = limited(highlight, 1),
                    .mAlpha = mLights.mNearby.size() == 1 ? sumOf(highlight) : std::min(shine, 1.f) };
            if (mName == "points")
                return { .mColour = limited(diffuse, range == LightRange::LimitedTo1 ? 1 : sNoLimit), .mAlpha = 1 };
            EXPECT_EQ(mName, "light only");
            addTo(diffuse, sun.mDiffuse);
            addTo(diffuse, mLights.mAmbientColour);
            return { .mColour = diffuse, .mAlpha = mTexels.mTexture.mAlpha };
        }

    private:
        std::string mName;
        Spt::BranchPoint mPoint;
        Spt::BranchTexels mTexels;
        Spt::TreeLights mLights;
        Vector3 mCamera;
        Spt::Fog mFog;
        float mGloss;
        float mSunHighlightFactor;
        float mTreeFade;
    };

    class TreeLighting : public testing::TestWithParam<Game>
    {
    protected:
        static std::vector<OracleCase> oracleCases(const std::string& name)
        {
            return readOracle((GetParam() == Game::Fallout3 ? "spt-fo3-" : "spt-") + name);
        }
    };

    INSTANTIATE_TEST_SUITE_P(
        , TreeLighting, testing::Values(Game::Oblivion, Game::Fallout3), [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Fallout3 ? "Fallout3" : "Oblivion";
        });

    TEST_P(TreeLighting, BranchPixels)
    {
        constexpr float tolerance = 2e-6f;
        for (const OracleCase& oracle : oracleCases("branch-pixels"))
        {
            SCOPED_TRACE(oracle.at("pass") + " " + oracle.at("points") + " " + oracle.at("shadow") + " "
                + oracle.at("position_x"));
            // Fallout 3 drops these by a value that the engine gives
            if (oracle.at("dropped") == "1")
            {
                EXPECT_LT(number(oracle, "texture_a"), number(oracle, "alpha_reference"));
                continue;
            }
            const BranchPass pass(oracle, GetParam());
            expectNear(pass.draw(LightRange::LimitedTo1), colourWithAlpha(oracle, "clamped"), tolerance);
            expectNear(pass.draw(LightRange::High), colourWithAlpha(oracle, "high_range"), tolerance);
        }
    }

    Spt::TreeLights vertexLights(const OracleCase& oracle)
    {
        Spt::TreeLights lights{ .mAmbientColour = colour(oracle, "ambient"),
            .mUnitVectorToSun = position(oracle, "to_sun"),
            .mSunColour = colour(oracle, "sun"),
            .mNearby = {} };
        if (oracle.at("points") == "1")
            lights.mNearby.push_back(nearbyLight(oracle, "point"));
        return lights;
    }

    float fogAmountOf(const OracleCase& oracle, const Vector3& place, Game game)
    {
        if (oracle.at("fogged") == "0")
            return 0;
        return Spt::getFogAmount(clipSpaceLengthOf(oracle, place), fogOf(oracle, game));
    }

    TEST(HighlightFade, IsFallout3s)
    {
        const std::vector<OracleCase> oracles = readOracle("spt-fo3-highlight-fade");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("start") + " + " + oracle.at("range") + " at " + oracle.at("distance"));
            const float distance = Spt::getDistanceToSphere(
                position(oracle, "camera"), position(oracle, "centre"), number(oracle, "radius"));
            if (oracle.at("distance") != "not measured")
            {
                EXPECT_EQ(distance, number(oracle, "distance"));
            }
            const Spt::HighlightRange range{ .mFadeStart = number(oracle, "start"),
                .mFadeLength = number(oracle, "range") };
            const std::optional<float> fade = Spt::getHighlightFade(distance, range);
            if (fade.has_value())
            {
                EXPECT_EQ(*fade, number(oracle, "fade"));
            }
            else
            {
                EXPECT_TRUE(number(oracle, "fade") == 0 || range.mFadeStart + range.mFadeLength < 0);
            }
        }
    }

    TEST(HighlightFade, EndsWhereFallout3DrawsNoHighlights)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-highlight-passes"))
        {
            SCOPED_TRACE(oracle.at("start") + " + " + oracle.at("range") + " at " + oracle.at("distance"));
            const std::optional<float> fade = Spt::getHighlightFade(number(oracle, "distance"),
                { .mFadeStart = number(oracle, "start"), .mFadeLength = number(oracle, "range") });
            EXPECT_EQ(fade.has_value(), oracle.at("highlights_drawn") == "1");
        }
    }

    TEST(FadingBranch, LosesThePixelsThatFallout3Drops)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-fading-branches"))
        {
            SCOPED_TRACE(oracle.at("fade") + " " + oracle.at("texture_alpha_byte"));
            const float textureAlpha = number(oracle, "texture_alpha_byte") / 255;
            EXPECT_EQ(Spt::isDroppedWhileFading(textureAlpha, number(oracle, "fade")), oracle.at("dropped") == "1");
        }
    }

    TEST_P(TreeLighting, LeafPixels)
    {
        constexpr float tolerance = 1e-4f;
        for (const OracleCase& oracle : oracleCases("leaf-pixels"))
        {
            SCOPED_TRACE(oracle.at("points") + " " + oracle.at("fogged") + " " + oracle.at("centre_x"));
            const Spt::Vector2 corner{ .mX = number(oracle, "corner_y"), .mY = number(oracle, "corner_z") };
            const float size = number(oracle, "size_factor");
            const Vector3 right = position(oracle, "right");
            const Vector3 upward = position(oracle, "up");
            const Vector3 centre = position(oracle, "centre");
            const auto place = [&](float from, float rightPart, float upPart) {
                return from + size * (corner.mX * rightPart + corner.mY * upPart);
            };
            const Spt::LeafPoint point{ .mPosition = { .mX = place(centre.mX, right.mX, upward.mX),
                                            .mY = place(centre.mY, right.mY, upward.mY),
                                            .mZ = place(centre.mZ, right.mZ, upward.mZ) },
                .mNormal = Spt::bendLeafNormal(position(oracle, "normal"), corner, number(oracle, "normal_adjustment")),
                .mShade = number(oracle, "shade") };
            const Spt::TreeLights lights = vertexLights(oracle);
            const float fogAmount = fogAmountOf(oracle, point.mPosition, GetParam());
            EXPECT_NEAR(fogAmount, number(oracle, "fog_amount"), tolerance);
            const Vector3 oldLight = Spt::lightLeaf(point, lights, 1);
            const Vector3 newLight = Spt::lightLeaf(point, lights, number(oracle, "sun_dimmer"));
            expectNear(oldLight, colour(oracle, "old_light"), tolerance);
            expectNear(newLight, colour(oracle, "light"), tolerance);
            const ColourWithAlpha texel = colourWithAlpha(oracle, "texture");
            const Vector3 fogColour = colour(oracle, "fog");
            expectNear(Spt::shadeLeafOrFrond(texel, oldLight, fogColour, fogAmount), colourWithAlpha(oracle, "old"),
                tolerance);
            expectNear(Spt::shadeLeafOrFrond(texel, newLight, fogColour, fogAmount), colourWithAlpha(oracle, "new"),
                tolerance);
        }
    }

    TEST_P(TreeLighting, FrondLight)
    {
        constexpr float tolerance = 2e-6f;
        for (const OracleCase& oracle : oracleCases("frond-pixels"))
        {
            SCOPED_TRACE(oracle.at("points") + " " + oracle.at("fogged") + " " + oracle.at("position_x"));
            const Spt::FrondPoint point{ .mPosition = position(oracle, "position"),
                .mNormal = position(oracle, "normal"),
                .mVertexColour = colour(oracle, "vertex") };
            EXPECT_NEAR(fogAmountOf(oracle, point.mPosition, GetParam()), number(oracle, "fog_amount"), tolerance);
            // With a nearby light the shaders take the sun from its direction, which libspt doesn't
            if (oracle.at("points") != "0")
                continue;
            const Spt::TreeLights lights = vertexLights(oracle);
            expectNear(Spt::lightFrond(point, lights, 1), colour(oracle, "old_light"), tolerance);
            expectNear(
                Spt::lightFrond(point, lights, number(oracle, "sun_dimmer")), colour(oracle, "light"), tolerance);
        }
    }

    TEST_P(TreeLighting, AttenuationMap)
    {
        const std::vector<std::uint8_t> map = Spt::makeAttenuationMap();
        ASSERT_EQ(map.size(), Spt::sAttenuationMapSide * Spt::sAttenuationMapSide);
        for (const OracleCase& oracle : oracleCases("attenuation-map"))
        {
            const std::size_t texel
                = std::stoul(oracle.at("y")) * Spt::sAttenuationMapSide + std::stoul(oracle.at("x"));
            EXPECT_EQ(std::to_string(map.at(texel)), oracle.at("value")) << texel;
        }
    }

    TEST_P(TreeLighting, ShaderPackage)
    {
        for (const OracleCase& oracle : oracleCases("shader-package"))
        {
            const auto whole = [&](const std::string& column) { return std::stoi(oracle.at(column)); };
            const Spt::GraphicsCard card{ .mDriverFile = oracle.at("driver"),
                .mPixelShaderVersion = whole("pixel_shader_version"),
                .mVertexShaderVersion = whole("vertex_shader_version"),
                .mPixelShader2Slots = whole("instruction_slots"),
                .mFiltersHalfFloats = whole("filters_half_floats") == 1 };
            const Spt::ShaderSettings settings{ .mForce1XShaders = whole("force_1x") == 1,
                .mHighDynamicRange = whole("high_dynamic_range") == 1 };
            EXPECT_EQ(Spt::chooseShaderPackage(card, settings, GetParam()), whole("package"))
                << oracle.at("driver") << " " << card.mPixelShaderVersion << " " << card.mVertexShaderVersion << " "
                << card.mPixelShader2Slots;
        }
    }

    void compareRoomFog(const std::string& name)
    {
        const std::vector<OracleCase> oracles = readOracle(name);
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("record_start") + " to " + oracle.at("record_end"));
            const Spt::FogRange range = Spt::getRoomFogRange(
                { .mStart = number(oracle, "record_start"), .mEnd = number(oracle, "record_end") });
            EXPECT_EQ(range.mStart, number(oracle, "start"));
            EXPECT_EQ(range.mEnd, number(oracle, "end"));
        }
    }

    TEST(RoomFog, IsOblivions)
    {
        compareRoomFog("spt-room-fog");
    }

    TEST(RoomFog, IsFallout3s)
    {
        compareRoomFog("spt-fo3-room-fog");
    }

    TEST(SunFactors, LeavesGetBothDimmersOutdoorsAndRoomsHaveNoSunlightDimmer)
    {
        const auto expectFactors = [](const Spt::SunFactors& factors, float onBranches, float onLeaves) {
            EXPECT_FLOAT_EQ(factors.mOnBranches, onBranches);
            EXPECT_FLOAT_EQ(factors.mOnLeaves, onLeaves);
        };
        expectFactors(Spt::getSunFactors({}, Spt::Place::Outdoors, Game::Oblivion), 1.3f, 1.56f);
        expectFactors(Spt::getSunFactors({}, Spt::Place::Room, Game::Oblivion), 1, 1.2f);
        expectFactors(Spt::getSunFactors({}, Spt::Place::Outdoors, Game::Fallout3), 1.5f, 1.5f);
        expectFactors(Spt::getSunFactors({}, Spt::Place::Room, Game::Fallout3), 1, 1);
        const Spt::SunDimmers ofWeather{ .mSunlight = 0.5f, .mTrees = 2 };
        expectFactors(Spt::getSunFactors(ofWeather, Spt::Place::Outdoors, Game::Oblivion), 0.5f, 1);
        expectFactors(
            Spt::getSunFactors({ .mSunlight = 2, .mTrees = -1 }, Spt::Place::Outdoors, Game::Oblivion), 2, 2.4f);
    }

    TEST(LeafLight, ALampLightsTheDarkInsideOfACrown)
    {
        const Spt::LeafPoint point{ .mPosition = {}, .mNormal = { .mX = 0, .mY = 0, .mZ = 1 }, .mShade = 0 };
        const Spt::TreeLights lights{ .mAmbientColour = { .mX = 1, .mY = 1, .mZ = 1 },
            .mUnitVectorToSun = { .mX = 0, .mY = 0, .mZ = 1 },
            .mSunColour = { .mX = 1, .mY = 1, .mZ = 1 },
            .mNearby = { { .mPosition = { .mX = 0, .mY = 0, .mZ = 50 },
                .mRadius = 100,
                .mColour = { .mX = 1, .mY = 0.5f, .mZ = 0 } } } };
        expectNear(Spt::lightLeaf(point, lights, 1.2f), { .mX = 0.75f, .mY = 0.375f, .mZ = 0 }, 1e-6f);
    }

    TEST(NearbyLight, GivesNothingToAPointAtItsOwnPlace)
    {
        const Vector3 place{ .mX = 1, .mY = 2, .mZ = 3 };
        const Vector3 white{ .mX = 1, .mY = 1, .mZ = 1 };
        const Vector3 upward{ .mX = 0, .mY = 0, .mZ = 1 };
        const Spt::TreeLights lights{ .mAmbientColour = { .mX = 0.25f, .mY = 0.5f, .mZ = 0.75f },
            .mUnitVectorToSun = upward,
            .mSunColour = {},
            .mNearby = { { .mPosition = place, .mRadius = 100, .mColour = white } } };
        expectNear(Spt::lightLeaf({ .mPosition = place, .mNormal = upward }, lights, 1), lights.mAmbientColour, 0);

        const Spt::BranchPoint point{ .mPosition = place,
            .mTangent = { .mX = 1, .mY = 0, .mZ = 0 },
            .mBinormal = { .mX = 0, .mY = 1, .mZ = 0 },
            .mNormal = upward };
        const Spt::BranchTexels texels{ .mTexture = { .mColour = white, .mAlpha = 1 } };
        expectNear(Spt::shadeBranch(point, texels, lights, {}).mColour, lights.mAmbientColour, 0);
    }
}
