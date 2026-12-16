// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "seed.hpp"

#include "arithmetic.hpp"
#include "levelvalues.hpp"
#include "randomgenerator.hpp"
#include "tags.hpp"

#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <chrono>
#include <cstdint>

namespace Spt
{
    std::int32_t chooseSeed(const TreeFile& file, const GrowthSettings& settings)
    {
        std::int32_t seed = settings.mSeed;
        if (seed == sFileSeed)
            seed = require(require(file.mProperties, TreePropertiesStart).mSeed, Seed);
        if (seed == sFileSeed)
            throw GrowthError("the file keeps the seed in use, so growth needs one in its settings");
        if (seed != sPickSeed)
            return seed;
        const auto time = std::chrono::system_clock::now().time_since_epoch();
        RandomGenerator random(settings.mGame);
        random.seed(static_cast<std::int32_t>(time.count() & 0x7fffffff));
        return truncated(static_cast<double>(random.drawBetween(2, 1000000)));
    }
}
