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
#include <sstream>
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

    void expectNear(const Vector3& actual, const Vector3& expected)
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
            expectNear(Spt::getRoomLightDirection(
                           asTheGamesRead(oracle.at("angle_around")), asTheGamesRead(oracle.at("angle_up"))),
                travelOf(oracle));
        }
    }

    TEST(RoomLightTemplate, WorksAsTheRoomsOwn)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-room-light-template"))
        {
            const std::string source = oracle.at("taken_from_template") == "1" ? "template_" : "angle_";
            expectNear(Spt::getRoomLightDirection(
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

    Spt::SunPathSettings pathOf(const OracleCase& oracle)
    {
        return { .mExtremes = Vector3{ .mX = number(oracle, "extreme_x"),
                     .mY = number(oracle, "extreme_y"),
                     .mZ = number(oracle, "extreme_z") },
            .mFadingHours = number(oracle, "fading_time") };
    }

    void compareSunlight(std::string_view name, Game game)
    {
        const std::vector<OracleCase> oracles = readOracle(name);
        int shippedCases = 0;
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("extreme_x") + " from " + oracle.at("sunrise_begin") + " at " + oracle.at("hour"));
            const float hour = number(oracle, "hour");
            expectNear(Spt::getSunlightDirection(hour, climateOf(oracle), pathOf(oracle), game), travelOf(oracle));
            // The first path in the file is the shipped one
            if (oracle.at("extreme_x") != oracles.front().at("extreme_x"))
                continue;
            ++shippedCases;
            expectNear(Spt::getSunlightDirection(hour, climateOf(oracle), {}, game), travelOf(oracle));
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

    void compareSunInSky(std::string_view name, Game game)
    {
        const std::vector<OracleCase> oracles = readOracle(name);
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("extreme_x") + " from " + oracle.at("sunrise_begin") + " at " + oracle.at("hour"));
            const Vector3 sun = Spt::getSunInSky(number(oracle, "hour"), climateOf(oracle), pathOf(oracle), game);
            constexpr float tolerance = 1e-3f;
            EXPECT_NEAR(sun.mX, number(oracle, "sky_x"), tolerance);
            EXPECT_NEAR(sun.mY, number(oracle, "sky_y"), tolerance);
            EXPECT_NEAR(sun.mZ, number(oracle, "sky_z"), tolerance);
        }
    }

    TEST(SunInSky, IsOblivions)
    {
        compareSunInSky("spt-sun-in-sky", Game::Oblivion);
    }

    TEST(SunInSky, IsFallout3s)
    {
        compareSunInSky("spt-fo3-sun-in-sky", Game::Fallout3);
    }

    class SunlightColour : public testing::TestWithParam<Game>
    {
    protected:
        std::vector<OracleCase> readGamesOracle(const std::string& name) const
        {
            return readOracle((GetParam() == Game::Fallout3 ? "spt-fo3-" : "spt-") + name);
        }
    };

    INSTANTIATE_TEST_SUITE_P(, SunlightColour, testing::Values(Game::Oblivion, Game::Fallout3),
        [](const auto& game) { return game.param == Game::Fallout3 ? "Fallout3" : "Oblivion"; });

    TEST_P(SunlightColour, GoesByTheHour)
    {
        constexpr Vector3 red{ .mX = 1, .mY = 0, .mZ = 0 };
        constexpr Vector3 green{ .mX = 0, .mY = 1, .mZ = 0 };
        constexpr Vector3 blue{ .mX = 0, .mY = 0, .mZ = 1 };
        const float extensionInPlay = GetParam() == Game::Fallout3 ? 0.5f : 1.f;
        int casesInPlay = 0;
        for (const OracleCase& oracle : readGamesOracle("sunlight-colour"))
        {
            SCOPED_TRACE(oracle.at("extension") + " from " + oracle.at("sunrise_begin") + " at " + oracle.at("hour"));
            const float hour = number(oracle, "hour");
            const float extension = number(oracle, "extension");
            const Vector3 threeShares{
                .mX = number(oracle, "sunrise"), .mY = number(oracle, "day"), .mZ = number(oracle, "sunset")
            };
            const Spt::SunlightColours threeColours{ .mSunrise = red, .mDay = green, .mSunset = blue, .mNight = {} };
            expectNear(
                Spt::getSunlightColour(hour, climateOf(oracle), threeColours, GetParam(), extension), threeShares);
            const Spt::SunlightColours nightOnly{ .mSunrise = {}, .mDay = {}, .mSunset = {}, .mNight = red };
            EXPECT_NEAR(Spt::getSunlightColour(hour, climateOf(oracle), nightOnly, GetParam(), extension).mX,
                number(oracle, "night"), sTolerance);
            if (extension != extensionInPlay)
                continue;
            ++casesInPlay;
            expectNear(Spt::getSunlightColour(hour, climateOf(oracle), threeColours, GetParam()), threeShares);
        }
        EXPECT_GT(casesInPlay, 0);
    }

    TEST_P(SunlightColour, MixesTwoWeathers)
    {
        // The oracle doesn't name these two, but its colours at 6 o'clock only fit them
        constexpr Spt::ClimateTimes climate{
            .mSunriseBegin = 36, .mSunriseEnd = 60, .mSunsetBegin = 96, .mSunsetEnd = 120
        };
        constexpr float extension = 0.5f;
        const std::vector<OracleCase> oracles = readGamesOracle("sunlight-mix");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("arrived") + " at " + oracle.at("hour"));
            const auto colourOf = [&](const std::string& column) {
                std::istringstream bytes(oracle.at(column));
                Vector3 colour;
                bytes >> colour.mX >> colour.mY >> colour.mZ;
                return Vector3{ .mX = colour.mX / 255, .mY = colour.mY / 255, .mZ = colour.mZ / 255 };
            };
            const auto lightOf = [&](const std::string& weather) {
                return Spt::getSunlightColour(number(oracle, "hour"), climate,
                    { .mSunrise = colourOf(weather + "_sunrise"),
                        .mDay = colourOf(weather + "_day"),
                        .mSunset = colourOf(weather + "_sunset"),
                        .mNight = colourOf(weather + "_night") },
                    GetParam(), extension);
            };
            expectNear(Spt::mixSunlightOfWeathers(lightOf("old"), lightOf("new"), number(oracle, "arrived")),
                { .mX = number(oracle, "red"), .mY = number(oracle, "green"), .mZ = number(oracle, "blue") });
        }
    }

    TEST(Sunlight, HasAColourWithoutTwilights)
    {
        constexpr Spt::ClimateTimes climate{
            .mSunriseBegin = 36, .mSunriseEnd = 36, .mSunsetBegin = 120, .mSunsetEnd = 120
        };
        const Spt::SunlightColours colours{
            .mSunrise = {}, .mDay = { .mX = 1, .mY = 1, .mZ = 1 }, .mSunset = {}, .mNight = {}
        };
        const auto lightAt
            = [&](float hour) { return Spt::getSunlightColour(hour, climate, colours, Game::Oblivion, 0.f).mX; };
        EXPECT_EQ(lightAt(5), 0);
        EXPECT_EQ(lightAt(6), 1);
        EXPECT_EQ(lightAt(20), 1);
        EXPECT_EQ(lightAt(21), 0);
    }

    TEST(Sunlight, HasNoDirectionWhereThePathCrossesTheOrigin)
    {
        const Spt::ClimateTimes climate{
            .mSunriseBegin = 36, .mSunriseEnd = 60, .mSunsetBegin = 96, .mSunsetEnd = 120
        };
        const Spt::SunPathSettings level{ .mExtremes = Vector3{ .mX = -400, .mY = 0, .mZ = 0 } };
        expectNear(Spt::getSunlightDirection(12, climate, level, Game::Oblivion), { .mX = -1, .mY = 0, .mZ = 0 });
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
