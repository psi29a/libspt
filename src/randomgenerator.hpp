// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_RANDOMGENERATOR_HPP
#define LIBSPT_RANDOMGENERATOR_HPP

#include <spt/game.hpp>

#include <array>
#include <cstdint>

namespace Spt
{
    class RandomGenerator
    {
    public:
        explicit RandomGenerator(Game game)
            : mGame(game)
        {
        }

        void seed(std::int32_t seed);
        void setState(double state) { mState = state; }

        float draw();

        float drawBetween(float low, float high) { return static_cast<float>(drawUnroundedBetween(low, high)); }
        double drawUnroundedBetween(float low, float high);

    private:
        float step();
        float drawPastTheTable();

        Game mGame;
        double mState = 1;
        std::array<float, 128> mTable{};
        float mValueAfterTheTable = 106;
    };
}

#endif
