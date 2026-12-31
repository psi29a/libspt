// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "heapcount.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace
{
    thread_local SptBenchmark::HeapCount sCount;
}

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    ++sCount.mAllocations;
    sCount.mBytes += static_cast<std::int64_t>(size);
    return std::malloc(size == 0 ? 1 : size);
}

void* operator new(std::size_t size)
{
    if (void* const memory = operator new(size, std::nothrow))
        return memory;
    throw std::bad_alloc();
}

void operator delete(void* memory) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, std::size_t /*size*/) noexcept
{
    std::free(memory);
}

namespace SptBenchmark
{
    HeapCount getHeapCount()
    {
        return sCount;
    }
}
