// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "seed.hpp"

#include "arithmetic.hpp"
#include "randomgenerator.hpp"

#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <chrono>
#include <cstdint>

namespace Spt
{
    std::int32_t chooseSeed(const TreeFile& file, const GrowthSettings& settings)
    {
        constexpr std::int32_t refusedFileSeed = -1;
        std::int32_t seed = settings.mSeed;
        if (seed == sFileSeed)
        {
            seed = file.mProperties.mSeed;
            if (seed == refusedFileSeed)
                throw GrowthError("the file has seed -1");
            if (seed == sFileSeed)
                seed = TreeProperties::sStartingSeed;
        }
        if (seed != sPickSeed)
            return seed;
        const auto time = std::chrono::system_clock::now().time_since_epoch();
        RandomGenerator random(settings.mGame);
        random.seed(static_cast<std::int32_t>(time.count() & 0x7fffffff));
        return truncated(static_cast<double>(random.drawBetween(2, 1000000)));
    }
}
