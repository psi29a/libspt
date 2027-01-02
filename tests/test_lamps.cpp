// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/lamps.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using Spt::BoundingSphere;
    using Spt::Game;
    using Spt::NearbyLight;
    using Spt::Vector3;
    using SptTest::number;
    using SptTest::OracleCase;

    Vector3 vectorOf(const OracleCase& oracle, const std::string& prefix)
    {
        return {
            .mX = number(oracle, prefix + "x"), .mY = number(oracle, prefix + "y"), .mZ = number(oracle, prefix + "z")
        };
    }

    NearbyLight lampOf(const OracleCase& oracle)
    {
        return { .mPosition = vectorOf(oracle, ""), .mRadius = number(oracle, "radius"), .mColour = {} };
    }

    class Lamps : public testing::TestWithParam<Game>
    {
    protected:
        static std::vector<OracleCase> oracleCases(const std::string& name)
        {
            return SptTest::readOracle((GetParam() == Game::Fallout3 ? "spt-fo3-" : "spt-") + name);
        }
    };

    INSTANTIATE_TEST_SUITE_P(
        , Lamps, testing::Values(Game::Oblivion, Game::Fallout3), [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Fallout3 ? "Fallout3" : "Oblivion";
        });

    TEST_P(Lamps, FadeWithDistance)
    {
        const std::vector<OracleCase> oracles = oracleCases("lamp-fade");
        EXPECT_EQ(oracles.size(), 73u);
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("x") + " " + oracle.at("y") + " " + oracle.at("z"));
            const std::optional<float> fade = Spt::getLampFade(lampOf(oracle), vectorOf(oracle, "camera_"),
                { .mStart = number(oracle, "start"), .mEnd = number(oracle, "end") });
            ASSERT_EQ(fade.has_value(), oracle.at("lit") == "1");
            if (fade.has_value())
            {
                EXPECT_NEAR(*fade, number(oracle, "fade"), 2e-6f);
            }
        }
    }

    TEST_P(Lamps, AreSkippedOutsideTheView)
    {
        const std::vector<OracleCase> oracles = oracleCases("lamp-view");
        EXPECT_EQ(oracles.size(), 18u);
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("x") + " " + oracle.at("y") + " " + oracle.at("z"));
            const std::array planes{ Spt::ViewPlane{
                .mUnitNormal = vectorOf(oracle, "plane_"), .mDistance = number(oracle, "plane_distance") } };
            EXPECT_EQ(Spt::isLampInView(lampOf(oracle), planes), oracle.at("lit") == "1");
        }
    }

    TEST_P(Lamps, HaveTheGamesOrder)
    {
        std::map<std::string, std::vector<OracleCase>> byObject;
        for (const OracleCase& oracle : oracleCases("lamp-order"))
            byObject[oracle.at("object")].push_back(oracle);
        EXPECT_EQ(byObject.size(), 40u);
        for (auto& [name, cases] : byObject)
        {
            SCOPED_TRACE("object " + name);
            std::ranges::sort(cases, {}, [](const OracleCase& oracle) { return std::stoi(oracle.at("added")); });
            const BoundingSphere object{ .mCentre = vectorOf(cases.front(), "object_"),
                .mRadius = number(cases.front(), "object_radius") };
            std::vector<NearbyLight> lamps;
            std::vector<std::size_t> expected(cases.size());
            for (std::size_t i = 0; i < cases.size(); ++i)
            {
                lamps.push_back(lampOf(cases[i]));
                expected.at(std::stoul(cases[i].at("place"))) = i;
                EXPECT_EQ(Spt::isReachedByLamp(object, lamps.back()), cases[i].at("reaches") == "1") << i;
            }
            EXPECT_EQ(Spt::orderLamps(lamps, object), expected);
        }
    }

    TEST(LampsWithoutARadius, ComeLast)
    {
        const std::array lamps{ NearbyLight{ .mPosition = { .mX = 10 }, .mRadius = 0, .mColour = {} },
            NearbyLight{ .mPosition = { .mX = 10 }, .mRadius = 1, .mColour = {} } };
        EXPECT_EQ(Spt::orderLamps(lamps, { .mCentre = {}, .mRadius = 10 }), (std::vector<std::size_t>{ 1, 0 }));
    }

    TEST(ChosenLamps, AreThoseThatLightTheObject)
    {
        constexpr float radius = 500;
        const auto lampAt = [](float x, float red) {
            return NearbyLight{ .mPosition = { .mX = x }, .mRadius = radius, .mColour = { .mX = red } };
        };
        const BoundingSphere object{ .mCentre = {}, .mRadius = 100 };
        const std::vector<NearbyLight> lamps{ lampAt(400, 1), lampAt(-300, 2), lampAt(600, 3), lampAt(200, 4) };
        Spt::LampView view{ .mCamera = { .mX = 2050 }, .mPlanes = {}, .mFadeRange = {} };

        const auto redOf = [&] {
            std::vector<float> reds;
            for (const NearbyLight& lamp : Spt::chooseLamps(lamps, object, view))
                reds.push_back(lamp.mColour.mX);
            return reds;
        };
        // 1350, 1850 and 1150 from the edges of the lamps' light; the third doesn't reach the object
        const std::vector<float> reds = redOf();
        ASSERT_EQ(reds.size(), 2u);
        EXPECT_NEAR(reds[0], 4 * 0.3f, 1e-5f);
        EXPECT_NEAR(reds[1], 1 * 0.7f, 1e-5f);

        view.mCamera = {};
        EXPECT_EQ(redOf(), (std::vector<float>{ 4, 2, 1 }));
        view.mPlanes = { { .mUnitNormal = { .mX = 1 }, .mDistance = 250 } };
        EXPECT_EQ(redOf(), (std::vector<float>{ 4, 1 }));
    }
}
