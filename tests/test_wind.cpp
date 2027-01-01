// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>

namespace
{
    using Spt::Game;
    using SptTest::floatFromBits;
    using SptTest::OracleCase;

    std::optional<float> givenOrOwn(const std::string& value)
    {
        return value == "-1" ? std::nullopt : std::optional<float>(std::stof(value));
    }

    Spt::WindState makeStateOf(const OracleCase& untouchedTree, Game game)
    {
        Spt::TreeFile file;
        file.mWind
            = { .mSettings = { .mX = floatFromBits(untouchedTree.at("x")), .mY = floatFromBits(untouchedTree.at("y")) },
                  .mStrength = floatFromBits(untouchedTree.at("strength_after")) };
        return Spt::makeWindState(file, game);
    }

    void checkStrengths(const std::string& oracleName, Game game)
    {
        std::size_t callCount = 0;
        Spt::WindState wind;
        for (const OracleCase& oracle : SptTest::readOracle(oracleName))
        {
            SCOPED_TRACE(oracle.at("file") + " call " + oracle.at("call"));
            if (oracle.at("call").empty())
                wind = makeStateOf(oracle, game);
            else
            {
                Spt::setWindStrength(wind, std::stof(oracle.at("strength")), std::stof(oracle.at("time")), game,
                    givenOrOwn(oracle.at("previous_strength")), givenOrOwn(oracle.at("previous_phase")));
                ++callCount;
            }
            EXPECT_EQ(wind.mPhase, floatFromBits(oracle.at("phase")));
            EXPECT_EQ(wind.mStrength, floatFromBits(oracle.at("strength_after")));
            EXPECT_EQ(wind.mRates.mX, floatFromBits(oracle.at("rate_x")));
            EXPECT_EQ(wind.mRates.mY, floatFromBits(oracle.at("rate_y")));
        }
        EXPECT_EQ(callCount, 1043u);
    }

    TEST(WindStrength, GivesOblivionsRatesAndPhase)
    {
        checkStrengths("spt-wind-strength", Game::Oblivion);
    }

    TEST(WindStrength, GivesFallout3sRatesAndPhase)
    {
        checkStrengths("spt-fo3-wind-strength", Game::Fallout3);
    }
}
