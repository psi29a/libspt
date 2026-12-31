// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTBENCHMARK_MEASURE_HPP
#define SPTBENCHMARK_MEASURE_HPP

#include <spt/game.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace SptBenchmark
{
    struct BenchmarkTree
    {
        std::vector<std::byte> mFile;
        Spt::Game mGame = Spt::Game::Oblivion;
    };

    struct Cost
    {
        std::int64_t mNanoseconds = 0;
        std::optional<std::int64_t> mInstructions;
        std::int64_t mAllocations = 0;
        std::int64_t mAllocatedBytes = 0;
    };

    struct Step
    {
        std::string mName;
        Cost mCost;
    };

    // Each step's cost for all trees together, every one at its best of the repetitions
    std::vector<Step> measure(const std::vector<BenchmarkTree>& trees, int repetitions);
}

#endif
