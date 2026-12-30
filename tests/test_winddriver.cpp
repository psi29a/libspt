// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::WindDriverSettings;
    using SptTest::number;
    using SptTest::OracleCase;

    WindDriverSettings settingsOf(const OracleCase& oracle)
    {
        return { .mRockTimeScale = number(oracle, "rock_time_scale"),
            .mRustleTimeScale = number(oracle, "rustle_time_scale"),
            .mRockAmountSwayInfluence = number(oracle, "rock_amount"),
            .mRustleAmountSwayInfluence = number(oracle, "rustle_amount"),
            .mRockSpeedSwayInfluence = number(oracle, "rock_speed"),
            .mRustleSpeedSwayInfluence = number(oracle, "rustle_speed") };
    }

    std::vector<OracleCase> readFrames(std::string_view name, Game game)
    {
        std::vector<OracleCase> frames = SptTest::readOracle(name);
        // Oblivion's wind runs on the main thread, at 24 bits
        if (game == Game::Oblivion)
            std::erase_if(frames, [](const OracleCase& oracle) { return oracle.at("x87_bits") != "24"; });
        return frames;
    }

    void compareFrames(
        const std::vector<OracleCase>& frames, Game game, const std::optional<WindDriverSettings>& settings)
    {
        Spt::DrivenWind wind;
        std::string run;
        for (const OracleCase& oracle : frames)
        {
            SCOPED_TRACE(oracle.at("run") + " frame " + oracle.at("frame"));
            if (run != oracle.at("run"))
            {
                run = oracle.at("run");
                wind = {};
            }
            Spt::advanceWind(wind, number(oracle, "speed"), number(oracle, "seconds"),
                settings.has_value() ? *settings : settingsOf(oracle), game);
            for (std::size_t i = 0; i < Spt::sDrivenWindMatrixCount; ++i)
            {
                const std::string matrix = std::to_string(i);
                EXPECT_EQ(wind.mPhases.at(i), number(oracle, "phase" + matrix));
                EXPECT_EQ(wind.mAngles.at(i).mYaw, number(oracle, "yaw" + matrix));
                EXPECT_EQ(wind.mAngles.at(i).mPitch, number(oracle, "pitch" + matrix));
            }
            EXPECT_EQ(wind.mRockAmount, number(oracle, "rock_amount_now"));
            EXPECT_EQ(wind.mRustleAmount, number(oracle, "rustle_amount_now"));
            EXPECT_EQ(wind.mRockTime, number(oracle, "rock_time"));
            EXPECT_EQ(wind.mRustleTime, number(oracle, "rustle_time"));
        }
        EXPECT_FALSE(run.empty());
    }

    void compareWithGame(std::string_view name, Game game)
    {
        compareFrames(readFrames(name, game), game, std::nullopt);
    }

    void compareEmptySettings(std::string_view oracleName, std::string_view run, Game game)
    {
        std::vector<OracleCase> frames = readFrames(oracleName, game);
        std::erase_if(frames, [&](const OracleCase& oracle) { return oracle.at("run") != run; });
        compareFrames(frames, game, WindDriverSettings{});
    }

    TEST(WindDriver, EveryFrameIsOblivions)
    {
        compareWithGame("spt-wind-driver", Game::Oblivion);
    }

    TEST(WindDriver, EveryFrameIsFallout3s)
    {
        compareWithGame("spt-fo3-wind-driver", Game::Fallout3);
    }

    TEST(WindDriver, EmptySettingsAreThoseOfTheGameInPlay)
    {
        compareEmptySettings("spt-wind-driver", "settings of Oblivion.esm", Game::Oblivion);
        compareEmptySettings("spt-fo3-wind-driver", "constant", Game::Fallout3);
    }

    void expectMoved(const Spt::Vector3& from, const Spt::SwayAngles& angles, const Spt::Vector3& expected)
    {
        constexpr float wholly = 1;
        const Spt::Vector3 moved = Spt::moveByWind(from, wholly, Spt::makeWindMatrix(angles), Game::Oblivion);
        EXPECT_NEAR(moved.mX, expected.mX, 1e-6f);
        EXPECT_NEAR(moved.mY, expected.mY, 1e-6f);
        EXPECT_NEAR(moved.mZ, expected.mZ, 1e-6f);
    }

    TEST(WindDriver, MatricesTurnRowVectorsByPitchThenYaw)
    {
        const float sine = std::sin(0.3f);
        const float cosine = std::cos(0.3f);
        const Spt::Vector3 across{ .mX = 1, .mY = 0, .mZ = 0 };
        const Spt::Vector3 upward{ .mX = 0, .mY = 0, .mZ = 1 };
        expectMoved(upward, {}, upward);
        expectMoved(upward, { .mYaw = 0.3f, .mPitch = 0 }, { .mX = sine, .mY = 0, .mZ = cosine });
        expectMoved(across, { .mYaw = 0.3f, .mPitch = 0 }, { .mX = cosine, .mY = 0, .mZ = -sine });
        expectMoved(upward, { .mYaw = 0, .mPitch = 0.3f }, { .mX = 0, .mY = -sine, .mZ = cosine });
        expectMoved(
            upward, { .mYaw = 0.3f, .mPitch = 0.3f }, { .mX = cosine * sine, .mY = -sine, .mZ = cosine * cosine });
    }
}
