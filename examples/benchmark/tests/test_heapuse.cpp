// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "madeupfile.hpp"
#include "measure.hpp"

#include <spt/game.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace
{
    struct HeapUse
    {
        std::int64_t mAllocations = 0;
        std::int64_t mBytes = 0;
    };

    // Lower a number when the library gets better. Raise one only for a reason that the pull request gives
    // (docs/library/performance.md)
    std::map<std::string, HeapUse> getMostAllowed()
    {
        return {
            { "read", { .mAllocations = 222, .mBytes = 16'216 } },
            { "grow", { .mAllocations = 660, .mBytes = 462'328 } },
            { "leaf-meshes", { .mAllocations = 132, .mBytes = 54'832 } },
            { "choose-lods-1000x", { .mAllocations = 4000, .mBytes = 91'232 } },
            { "trunk-capsule-1000x", { .mAllocations = 0, .mBytes = 0 } },
            { "wind-10000-frames", { .mAllocations = 0, .mBytes = 0 } },
        };
    }

    TEST(HeapUse, NeverGrows)
    {
        const std::vector<SptBenchmark::BenchmarkTree> trees{
            { .mFile = SptTest::madeUpFileWith(""), .mGame = Spt::Game::Oblivion },
            { .mFile = SptTest::madeUpFileWith(""), .mGame = Spt::Game::Fallout3 },
        };
        std::map<std::string, SptBenchmark::Cost> costs;
        for (const SptBenchmark::Step& step : SptBenchmark::measure(trees, 1))
            costs[step.mName] = step.mCost;
        for (const auto& [step, most] : getMostAllowed())
        {
            ASSERT_TRUE(costs.contains(step)) << step;
            EXPECT_LE(costs[step].mAllocations, most.mAllocations) << step;
            EXPECT_LE(costs[step].mAllocatedBytes, most.mBytes) << step;
        }
        EXPECT_GT(costs["grow"].mAllocations, 0) << "nothing is counted";
    }
}
