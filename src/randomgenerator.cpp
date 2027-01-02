// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "randomgenerator.hpp"

#include "arithmetic.hpp"

#include <spt/game.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace Spt
{
    namespace
    {
        constexpr std::int64_t sModulus = 2147483647;
        constexpr std::int64_t sMultiplier = 16807;

        float scaled(std::int32_t state)
        {
            return static_cast<float>(state) * 0x1p-31f;
        }

        // The remainder, but the modulus instead of 0, as the steps of the games give
        constexpr std::uint32_t multipliedState(std::uint32_t state, std::uint32_t factor)
        {
            constexpr auto divisor = static_cast<std::uint32_t>(sModulus);
            const std::uint64_t product = std::uint64_t{ state } * factor;
            const std::uint32_t sum
                = (static_cast<std::uint32_t>(product) & divisor) + static_cast<std::uint32_t>(product >> 31);
            return sum > divisor ? sum - divisor : sum;
        }

        // Steps several at once, because each step of one state has to wait for the one before.
        // Gives the last state
        template <std::size_t size>
        std::int32_t fillWithSteps(std::array<float, size>& table, std::int32_t start)
        {
            constexpr std::size_t lanes = 8;
            static_assert(size % lanes == 0);
            std::array<std::uint32_t, lanes> states{};
            auto state = static_cast<std::uint32_t>(start);
            for (std::uint32_t& lane : states)
                lane = state = multipliedState(state, sMultiplier);
            constexpr std::uint32_t jump = [] {
                std::uint32_t power = 1;
                for (std::size_t i = 0; i < lanes; ++i)
                    power = multipliedState(power, sMultiplier);
                return power;
            }();
            for (std::size_t first = 0;; first += lanes)
            {
                for (std::size_t lane = 0; lane < lanes; ++lane)
                    table[first + lane] = scaled(static_cast<std::int32_t>(states[lane]));
                if (first + lanes == size)
                    return static_cast<std::int32_t>(states.back());
                for (std::uint32_t& lane : states)
                    lane = multipliedState(lane, jump);
            }
        }
    }

    float RandomGenerator::step()
    {
        constexpr std::int64_t quotient = 127773;
        const auto state = static_cast<std::int64_t>(mState);
        auto next = static_cast<std::int32_t>(sMultiplier * state - (state / quotient) * sModulus);
        if (next <= 0)
            next += static_cast<std::int32_t>(sModulus);
        mState = next;
        return scaled(next);
    }

    void RandomGenerator::seed(std::int32_t seed)
    {
        // Growth often seeds twice in a row with the same number
        if (!mLastSeeded.has_value() || mLastSeeded->mSeed != seed)
        {
            mState = fillWithSteps(mTable, std::max(seed, 1));
            mLastSeeded = { .mSeed = seed, .mState = mState, .mTable = mTable };
            return;
        }
        mState = mLastSeeded->mState;
        mTable = mLastSeeded->mTable;
    }

    float RandomGenerator::drawPastTheTable()
    {
        if (mGame == Game::Fallout3)
        {
            const float result = mValueAfterTheTable;
            mValueAfterTheTable = step();
            return result;
        }
        const auto result = std::bit_cast<float>(static_cast<std::uint32_t>(std::bit_cast<std::uint64_t>(mState)));
        const std::uint64_t refill = std::bit_cast<std::uint32_t>(step());
        mState = std::bit_cast<double>((std::bit_cast<std::uint64_t>(mState) & 0xffffffff00000000u) | refill);
        return withThisProcessorsNan(result);
    }

    float RandomGenerator::draw()
    {
        const auto index = static_cast<std::size_t>(step() * 128.f);
        if (index >= mTable.size())
            return drawPastTheTable();
        const float result = mTable[index];
        mTable[index] = step();
        return result;
    }

    double RandomGenerator::drawUnroundedBetween(float low, float high)
    {
        if (mObserver != nullptr)
            mObserver->onDraw(low, high);
        const double lowest = low;
        return static_cast<double>(draw()) * (static_cast<double>(high) - lowest) + lowest;
    }
}
