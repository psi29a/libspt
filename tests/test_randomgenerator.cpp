// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include "../src/randomgenerator.hpp"

#include <spt/game.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <string_view>

namespace
{
    using Spt::Game;
    using Spt::RandomGenerator;
    using SptTest::OracleCase;

    void compareWithOracle(std::string_view name, Game game)
    {
        RandomGenerator random(game);
        for (const OracleCase& oracle : SptTest::readOracle(name))
        {
            const std::string& start = oracle.at("seed");
            SCOPED_TRACE(start + " draw " + oracle.at("index"));
            if (oracle.at("index") == "0")
            {
                random = RandomGenerator(game);
                random.seed(std::stoi(start));
                constexpr std::string_view stateLabel = "x=";
                const std::size_t state = start.find(stateLabel);
                if (state != std::string::npos)
                    random.setState(std::stod(start.substr(state + stateLabel.size())));
            }
            EXPECT_EQ(std::format("{:08x}", std::bit_cast<std::uint32_t>(random.draw())), oracle.at("bits"));
        }
    }

    TEST(RandomGenerator, OblivionsDrawsAreTheOracles)
    {
        compareWithOracle("spt-random", Game::Oblivion);
    }

    TEST(RandomGenerator, Fallout3sDrawsAreTheOracles)
    {
        compareWithOracle("spt-fo3-random", Game::Fallout3);
    }

    TEST(RandomGenerator, SeedingAgainStartsTheSameDrawsAgain)
    {
        for (const Game game : { Game::Oblivion, Game::Fallout3 })
        {
            RandomGenerator random(game);
            for (const std::int32_t seed : { 1234, 1234, 99, 1234 })
            {
                random.seed(seed);
                RandomGenerator expected(game);
                expected.seed(seed);
                for (int draw = 0; draw < 300; ++draw)
                    ASSERT_EQ(random.draw(), expected.draw()) << "seed " << seed << " draw " << draw;
            }
        }
    }

    TEST(RandomGenerator, SeedsBelow1Are1)
    {
        for (const std::int32_t seed : { 0, -5 })
        {
            RandomGenerator random(Game::Oblivion);
            random.seed(seed);
            RandomGenerator expected(Game::Oblivion);
            expected.seed(1);
            EXPECT_EQ(random.draw(), expected.draw());
        }
    }

    TEST(RandomGenerator, SeedingStepsLikeTheMinimalStandardGenerator)
    {
        constexpr std::int32_t largest = std::numeric_limits<std::int32_t>::max();
        for (const std::int32_t seed : { std::numeric_limits<std::int32_t>::min(), -1, 0, 1, 2, 127773, 127774, 1234567,
                 largest - 2, largest - 1, largest })
        {
            SCOPED_TRACE(seed);
            std::int64_t state = std::max(seed, 1);
            const auto step = [&] {
                state = state * 16807 % largest;
                if (state == 0)
                    state = largest;
                return static_cast<float>(state) * 0x1p-31f;
            };
            std::array<float, 128> table{};
            for (float& entry : table)
                entry = step();

            RandomGenerator random(Spt::Game::Oblivion);
            random.seed(seed);
            for (int draw = 0; draw < 1000; ++draw)
            {
                const auto index = static_cast<std::size_t>(step() * 128.f);
                if (index >= table.size())
                    break;
                ASSERT_EQ(random.draw(), table.at(index)) << draw;
                table.at(index) = step();
            }
        }
    }
}
