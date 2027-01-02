// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "heapcount.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace
{
    thread_local SptBenchmark::HeapCount sCount;

    void count(std::size_t size)
    {
        ++sCount.mAllocations;
        sCount.mBytes += static_cast<std::int64_t>(size);
    }

    // Windows has no aligned_alloc, and its aligned memory can't be given to free
    void* allocateAligned(std::size_t size, std::size_t alignment)
    {
#ifdef _WIN32
        return _aligned_malloc(size, alignment);
#else
        return std::aligned_alloc(alignment, (size + alignment - 1) / alignment * alignment);
#endif
    }

    void freeAligned(void* memory)
    {
#ifdef _WIN32
        _aligned_free(memory);
#else
        std::free(memory);
#endif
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
    if (void* const memory = allocateAligned(size, static_cast<std::size_t>(alignment)))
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
    freeAligned(memory);
}

void operator delete(void* memory, std::size_t /*size*/, std::align_val_t /*alignment*/) noexcept
{
    freeAligned(memory);
}

namespace SptBenchmark
{
    HeapCount getHeapCount()
    {
        return sCount;
    }
}
