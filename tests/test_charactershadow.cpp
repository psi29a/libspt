// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/games/charactershadow.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace
{
    using Spt::Game;
    using SptTest::number;
    using SptTest::OracleCase;
    using SptTest::readOracle;

    Spt::Vector3 vector(const OracleCase& oracle, const std::string& prefix)
    {
        return {
            .mX = number(oracle, prefix + "x"), .mY = number(oracle, prefix + "y"), .mZ = number(oracle, prefix + "z")
        };
    }

    Spt::ShadowLight lightOf(const OracleCase& oracle)
    {
        return { .mPosition = vector(oracle, "light_"),
            .mRadius = number(oracle, "radius"),
            .mColour
            = { .mX = number(oracle, "light_r"), .mY = number(oracle, "light_g"), .mZ = number(oracle, "light_b") },
            .mStrength = number(oracle, "strength") };
    }

    void expectPlaces(const Spt::ShadowMapPlaces& places, const OracleCase& oracle)
    {
        constexpr float tolerance = 1e-5f;
        EXPECT_NEAR(places.mFirst.mX, number(oracle, "first_u"), tolerance);
        EXPECT_NEAR(places.mFirst.mY, number(oracle, "first_v"), tolerance);
        EXPECT_NEAR(places.mSecond.mX, number(oracle, "second_u"), tolerance);
        EXPECT_NEAR(places.mSecond.mY, number(oracle, "second_v"), tolerance);
    }

    void expectColour(const Spt::Vector3& actual, const OracleCase& oracle, const std::string& suffix)
    {
        constexpr float tolerance = 1e-5f;
        EXPECT_NEAR(actual.mX, number(oracle, "red" + suffix), tolerance);
        EXPECT_NEAR(actual.mY, number(oracle, "green" + suffix), tolerance);
        EXPECT_NEAR(actual.mZ, number(oracle, "blue" + suffix), tolerance);
    }

    TEST(CharacterShadow, IsOblivions)
    {
        int shadowed = 0;
        for (const OracleCase& oracle : readOracle("spt-received-shadow-pixels"))
        {
            const Spt::Vector3 position = vector(oracle, "position_");
            const Spt::ShadowLight light = lightOf(oracle);
            SCOPED_TRACE(oracle.at("position_x"));
            expectPlaces(Spt::getShadowMapPlaces(
                             position, { .mX = number(oracle, "u"), .mY = number(oracle, "v") }, light, Game::Oblivion),
                oracle);
            const Spt::Vector3 eye = vector(oracle, "eye_");
            const float distance = std::hypot(position.mX - eye.mX, position.mY - eye.mY, position.mZ - eye.mZ);
            const Spt::Fog fog{ .mRange = { .mStart = number(oracle, "fog_start"), .mEnd = number(oracle, "fog_end") },
                .mPower = 1,
                .mColour = {} };
            const Spt::Vector3 colour
                = Spt::getCharacterShadow({ .mPosition = position,
                                              .mDepth = number(oracle, "depth"),
                                              .mFirstTexel = number(oracle, "map_depth"),
                                              .mSecondTexel = number(oracle, "moved_map_depth"),
                                              .mShownShare = 1 - Spt::getFogAmount(distance, fog) },
                    light, Spt::getShadowBias(3, Game::Oblivion));
            expectColour(colour, oracle, "");
            shadowed += colour.mX < 1 ? 1 : 0;
        }
        EXPECT_GT(shadowed, 0);
    }

    TEST(CharacterShadow, IsFallout3s)
    {
        int shadowed = 0;
        for (const OracleCase& oracle : readOracle("spt-fo3-actor-shadow-pixels"))
        {
            const Spt::Vector3 position = vector(oracle, "");
            const Spt::ShadowLight light = lightOf(oracle);
            SCOPED_TRACE(oracle.at("x"));
            const Spt::Vector2 placeOnMap{ .mX = 0.5f + 0.5f * number(oracle, "projected_x"),
                .mY = 0.5f - 0.5f * number(oracle, "projected_y") };
            expectPlaces(Spt::getShadowMapPlaces(position, placeOnMap, light, Game::Fallout3), oracle);
            const Spt::ShadowedPoint point{ .mPosition = position,
                .mDepth = number(oracle, "depth"),
                .mFirstTexel = number(oracle, "first_stored"),
                .mSecondTexel = number(oracle, "second_stored"),
                .mShownShare
                = (1 - std::clamp(number(oracle, "facing_away"), 0.f, 1.f)) * number(oracle, "texture_alpha") };
            const Spt::Vector3 colour = Spt::getCharacterShadow(point, light, Spt::getShadowBias(3, Game::Fallout3));
            expectColour(colour, oracle, "_small_bias");
            expectColour(
                Spt::getCharacterShadow(point, light, Spt::getShadowBias(14, Game::Fallout3)), oracle, "_large_bias");
            shadowed += colour.mX < 1 ? 1 : 0;
        }
        EXPECT_GT(shadowed, 0);
    }

    TEST(BranchShadows, AreOblivions)
    {
        std::vector<OracleCase> oracles = readOracle("spt-canopy-chosen");
        const std::vector<OracleCase> onGrass = readOracle("spt-canopy-grass-chosen");
        EXPECT_FALSE(onGrass.empty());
        oracles.insert(oracles.end(), onGrass.begin(), onGrass.end());
        for (const OracleCase& oracle : oracles)
        {
            const bool isLoaded = oracle.at("pattern_loaded") == "1" && oracle.at("mask_drawn") == "1";
            const std::int32_t firstPackageOfTier = std::min(std::stoi(oracle.at("card_tier")), 3);
            EXPECT_EQ(isLoaded && Spt::showsCanopyShadow(firstPackageOfTier, number(oracle, "pattern_size")),
                oracle.at("shadowed") == "1")
                << oracle.at("card_tier") << " " << oracle.at("pattern_size");
        }
    }

    TEST(CharacterShadow, FallsOnOblivionsBranchesWithTheRightShaders)
    {
        const std::vector<OracleCase> oracles = readOracle("spt-received-shadow-chosen");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            const std::int32_t firstPackageOfTier = std::min(std::stoi(oracle.at("card_tier")), 3);
            const bool receives = oracle.at("part") == "branches" && oracle.at("shadows_on") == "1"
                && Spt::receivesCharacterShadows(firstPackageOfTier);
            EXPECT_EQ(receives ? oracle.at("shadow_lights") : "0", oracle.at("shadow_passes"))
                << oracle.at("part") << " " << oracle.at("lamps") << " " << oracle.at("card_tier");
        }
    }

    TEST(BranchShadows, AreFallout3s)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-shadow-passes"))
        {
            if (oracle.at("part") != "branch")
            {
                EXPECT_EQ(oracle.at("canopy_shadow"), "0");
                EXPECT_EQ(oracle.at("actor_shadow_passes"), "0");
                continue;
            }
            // Drawing modes nobody has identified
            const std::string& mode = oracle.at("scene_mode");
            const bool isOff = oracle.at("indoors") == "1" || oracle.at("canopy_loaded") == "0"
                || oracle.at("mask_map_used") == "0" || oracle.at("no_canopy_flag") == "1" || mode == "1"
                || mode == "3";
            const std::int32_t firstPackageOfTier = std::min(std::stoi(oracle.at("tier")), 3);
            EXPECT_EQ(!isOff && Spt::showsCanopyShadow(firstPackageOfTier, number(oracle, "canopy_scale")),
                oracle.at("canopy_shadow") == "1");
            const bool hasShadows
                = oracle.at("actor_shadows_on") == "1" && Spt::receivesCharacterShadows(firstPackageOfTier);
            EXPECT_EQ(hasShadows ? oracle.at("actor_lights") : "0", oracle.at("actor_shadow_passes"));
        }
    }

    TEST(CanopyCells, HaveAMaskOutdoors)
    {
        for (const OracleCase& oracle : readOracle("spt-canopy-cells"))
        {
            const Spt::Place place = oracle.at("cell") == "indoors" ? Spt::Place::Room : Spt::Place::Outdoors;
            EXPECT_EQ(Spt::hasCanopyMask(place, "", Game::Oblivion), oracle.at("marked") == "1") << oracle.at("cell");
        }
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-cells"))
        {
            const Spt::Place place = oracle.at("indoors") == "1" ? Spt::Place::Room : Spt::Place::Outdoors;
            const std::string path = oracle.at("canopy_texture_name") == "given" ? "a.dds" : "";
            EXPECT_EQ(Spt::hasCanopyMask(place, path, Game::Fallout3), oracle.at("stamped") == "1");
        }
    }
}
