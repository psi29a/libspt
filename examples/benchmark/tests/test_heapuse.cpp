// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "heapcount.hpp"
#include "madeupfile.hpp"
#include "measure.hpp"

#include <spt/game.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <memory_resource>
#include <string>
#include <vector>

namespace
{
    struct HeapUse
    {
        std::int64_t mAllocations = 0;
        std::int64_t mBytes = 0;
    };

#ifdef _MSC_VER
    // Its vectors grow in smaller steps than those of GCC's library
    constexpr HeapUse sMostForGrow{ .mAllocations = 124, .mBytes = 97'744 };
#elif defined(_LIBCPP_VERSION)
    // Its memory pools double their blocks, where those of GCC's library take half more
    constexpr HeapUse sMostForGrow{ .mAllocations = 118, .mBytes = 100'032 };
#else
    constexpr HeapUse sMostForGrow{ .mAllocations = 120, .mBytes = 97'744 };
#endif

    // Lower a number when the library gets better. Raise one only for a reason that the pull request gives
    // (docs/library/performance.md)
    std::map<std::string, HeapUse> getMostAllowed()
    {
        return {
            { "read", { .mAllocations = 70, .mBytes = 6'224 } },
            { "grow", sMostForGrow },
            { "leaf-meshes", { .mAllocations = 20, .mBytes = 18'576 } },
            { "choose-lods-1000x", { .mAllocations = 0, .mBytes = 0 } },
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

    TEST(HeapCount, SeesWhatMemoryPoolsAskFor)
    {
#ifdef _MSC_VER
        GTEST_SKIP() << "MSVC's pools call the operator new of their own DLL, which a program can't replace";
#else
        const SptBenchmark::HeapCount before = SptBenchmark::getHeapCount();
        std::pmr::monotonic_buffer_resource pool(1000, std::pmr::new_delete_resource());
        const std::pmr::vector<int> numbers(100, &pool);
        const SptBenchmark::HeapCount after = SptBenchmark::getHeapCount();
        EXPECT_EQ(after.mAllocations - before.mAllocations, 1);
        EXPECT_GE(after.mBytes - before.mBytes, 1000);
#endif
    }
}
