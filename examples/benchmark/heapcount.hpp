// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTBENCHMARK_HEAPCOUNT_HPP
#define SPTBENCHMARK_HEAPCOUNT_HPP

#include <cstdint>

namespace SptBenchmark
{
    struct HeapCount
    {
        std::int64_t mAllocations = 0;
        std::int64_t mBytes = 0;
    };

    // Of this thread since it started. Linking this replaces the program's operator new
    HeapCount getHeapCount();
}

#endif
