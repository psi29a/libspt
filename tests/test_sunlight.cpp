// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Vector3;
    using SptTest::number;
    using SptTest::OracleCase;
    using SptTest::readOracle;

    constexpr float sTolerance = 1e-5f;

    void expectTravels(const Vector3& actual, const Vector3& expected)
    {
        EXPECT_NEAR(actual.mX, expected.mX, sTolerance);
        EXPECT_NEAR(actual.mY, expected.mY, sTolerance);
        EXPECT_NEAR(actual.mZ, expected.mZ, sTolerance);
    }

    // Oblivion's own vector gets its length of 1 only later
    Vector3 travelOf(const OracleCase& oracle)
    {
        const Vector3 travel{
            .mX = number(oracle, "travel_x"), .mY = number(oracle, "travel_y"), .mZ = number(oracle, "travel_z")
        };
        const float length = std::hypot(travel.mX, travel.mY, travel.mZ);
        return { .mX = travel.mX / length, .mY = travel.mY / length, .mZ = travel.mZ / length };
    }

    std::uint32_t asTheGamesRead(const std::string& degrees)
    {
        return static_cast<std::uint32_t>(std::stoll(degrees));
    }

    class RoomLight : public testing::TestWithParam<std::string_view>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, RoomLight, testing::Values("spt-room-light", "spt-fo3-room-light"),
        [](const auto& oracle) { return oracle.index == 0 ? "Oblivion" : "Fallout3"; });

    TEST_P(RoomLight, GoesByTwoAngles)
    {
        const std::vector<OracleCase> oracles = readOracle(GetParam());
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("angle_around") + ", " + oracle.at("angle_up"));
            expectTravels(Spt::getRoomLightDirection(
                              asTheGamesRead(oracle.at("angle_around")), asTheGamesRead(oracle.at("angle_up"))),
                travelOf(oracle));
        }
    }

    TEST(RoomLightTemplate, WorksAsTheRoomsOwn)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-room-light-template"))
        {
            const std::string source = oracle.at("taken_from_template") == "1" ? "template_" : "angle_";
            expectTravels(Spt::getRoomLightDirection(
                              asTheGamesRead(oracle.at(source + "around")), asTheGamesRead(oracle.at(source + "up"))),
                travelOf(oracle));
        }
    }

    Spt::ClimateTimes climateOf(const OracleCase& oracle)
    {
        const auto time
            = [&](const std::string& name) { return static_cast<std::uint8_t>(std::stoi(oracle.at(name))); };
        return { .mSunriseBegin = time("sunrise_begin"),
            .mSunriseEnd = time("sunrise_end"),
            .mSunsetBegin = time("sunset_begin"),
            .mSunsetEnd = time("sunset_end") };
    }

    void compareSunlight(std::string_view name, Game game)
    {
        const std::vector<OracleCase> oracles = readOracle(name);
        int shippedCases = 0;
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("extreme_x") + " from " + oracle.at("sunrise_begin") + " at " + oracle.at("hour"));
            const Spt::SunPathSettings settings{ .mExtremes = Vector3{ .mX = number(oracle, "extreme_x"),
                                                     .mY = number(oracle, "extreme_y"),
                                                     .mZ = number(oracle, "extreme_z") },
                .mFadingHours = number(oracle, "fading_time") };
            const float hour = number(oracle, "hour");
            expectTravels(Spt::getSunlightDirection(hour, climateOf(oracle), settings, game), travelOf(oracle));
            // The first path in the file is the shipped one
            if (oracle.at("extreme_x") != oracles.front().at("extreme_x"))
                continue;
            ++shippedCases;
            expectTravels(Spt::getSunlightDirection(hour, climateOf(oracle), {}, game), travelOf(oracle));
        }
        EXPECT_GT(shippedCases, 0);
    }

    TEST(Sunlight, IsOblivions)
    {
        compareSunlight("spt-sunlight", Game::Oblivion);
    }

    TEST(Sunlight, IsFallout3s)
    {
        compareSunlight("spt-fo3-sunlight", Game::Fallout3);
    }

    TEST(Sunlight, HasNoDirectionWhereThePathCrossesTheOrigin)
    {
        const Spt::ClimateTimes climate{
            .mSunriseBegin = 36, .mSunriseEnd = 60, .mSunsetBegin = 96, .mSunsetEnd = 120
        };
        const Spt::SunPathSettings level{ .mExtremes = Vector3{ .mX = -400, .mY = 0, .mZ = 0 } };
        expectTravels(Spt::getSunlightDirection(12, climate, level, Game::Oblivion), { .mX = -1, .mY = 0, .mZ = 0 });
        const Vector3 noon = Spt::getSunlightDirection(13, climate, level, Game::Oblivion);
        EXPECT_EQ(noon.mX, 0);
        EXPECT_EQ(noon.mY, 0);
        EXPECT_EQ(noon.mZ, 0);
    }

    TEST(Sunlight, HasADirectionWithoutANight)
    {
        const Spt::ClimateTimes climate{ .mSunriseBegin = 0, .mSunriseEnd = 0, .mSunsetBegin = 141, .mSunsetEnd = 141 };
        const Vector3 travel = Spt::getSunlightDirection(23.75f, climate, {}, Game::Oblivion);
        EXPECT_NEAR(std::hypot(travel.mX, travel.mY, travel.mZ), 1, sTolerance);
        EXPECT_GT(travel.mX, 0);
    }
}
