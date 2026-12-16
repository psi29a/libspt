// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/readtree.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(
    const std::uint8_t* data, std::size_t size) // NOLINT(readability-identifier-naming)
{
    try
    {
        if (Spt::readTree(std::as_bytes(std::span(data, size))).mBytesRead > size)
            std::abort();
    }
    catch (const Spt::ReadError& error)
    {
        if (error.getOffset() > size)
            std::abort();
    }
    return 0;
}
