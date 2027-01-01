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

    void count(std::size_t size)
    {
        ++sCount.mAllocations;
        sCount.mBytes += static_cast<std::int64_t>(size);
    }
}

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    count(size);
    return std::malloc(size == 0 ? 1 : size);
}

void* operator new(std::size_t size)
{
    if (void* const memory = operator new(size, std::nothrow))
        return memory;
    throw std::bad_alloc();
}

// What std::pmr asks for
void* operator new(std::size_t size, std::align_val_t alignment)
{
    count(size);
    const auto unit = static_cast<std::size_t>(alignment);
    if (void* const memory = std::aligned_alloc(unit, (size + unit - 1) / unit * unit))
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

void operator delete(void* memory, std::align_val_t /*alignment*/) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, std::size_t /*size*/, std::align_val_t /*alignment*/) noexcept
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
