// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_DIGEST_HPP
#define LIBSPT_TESTS_DIGEST_HPP

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace SptTest
{
    // The oracles' digests: the first 16 hex digits of the SHA-256 of an array's little-endian bytes
    class Digest
    {
    public:
        Digest& add(std::uint8_t value)
        {
            mBytes.push_back(value);
            return *this;
        }

        template <std::integral Integer>
        Digest& add(Integer value)
        {
            for (std::size_t i = 0; i < sizeof(Integer); ++i)
                add(static_cast<std::uint8_t>(value >> (8 * i)));
            return *this;
        }

        Digest& add(float value) { return add(std::bit_cast<std::uint32_t>(value)); }

        std::string get() const;

    private:
        std::vector<std::uint8_t> mBytes;
    };
}

#endif
