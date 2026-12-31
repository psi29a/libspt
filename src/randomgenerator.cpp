// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "randomgenerator.hpp"

#include <spt/game.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace Spt
{
    float RandomGenerator::step()
    {
        constexpr std::int64_t modulus = 2147483647;
        constexpr std::int64_t multiplier = 16807;
        constexpr std::int64_t quotient = 127773;
        const auto state = static_cast<std::int64_t>(mState);
        auto next = static_cast<std::int32_t>(multiplier * state - (state / quotient) * modulus);
        if (next <= 0)
            next += static_cast<std::int32_t>(modulus);
        mState = next;
        return static_cast<float>(next) * 0x1p-31f;
    }

    void RandomGenerator::seed(std::int32_t seed)
    {
        // Growth often seeds twice in a row with the same number
        if (!mLastSeeded.has_value() || mLastSeeded->mSeed != seed)
        {
            mState = std::max(seed, 1);
            for (float& entry : mTable)
                entry = step();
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
        return result;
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
