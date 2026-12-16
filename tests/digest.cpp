// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

namespace SptTest
{
    namespace
    {
        constexpr std::size_t sRounds = 64;
        constexpr std::size_t sBlockSize = 64;

        // The first 32 bits of the fractional parts of the first primes' roots (FIPS 180-4)
        template <std::size_t size>
        std::array<std::uint32_t, size> fractionsOfPrimeRoots(long double (*root)(long double))
        {
            std::array<std::uint32_t, size> fractions{};
            unsigned candidate = 2;
            for (std::uint32_t& fraction : fractions)
            {
                const auto isPrime = [](unsigned number) {
                    for (unsigned divisor = 2; divisor * divisor <= number; ++divisor)
                        if (number % divisor == 0)
                            return false;
                    return true;
                };
                while (!isPrime(candidate))
                    ++candidate;
                const long double value = root(static_cast<long double>(candidate));
                fraction = static_cast<std::uint32_t>((value - std::floor(value)) * 0x1p32L);
                ++candidate;
            }
            return fractions;
        }

        std::uint32_t readBigEndian(const std::uint8_t* bytes)
        {
            std::uint32_t value = 0;
            for (std::size_t i = 0; i < 4; ++i)
                value = (value << 8) | bytes[i];
            return value;
        }

        void addBlock(std::array<std::uint32_t, 8>& hash, const std::uint8_t* block)
        {
            static const std::array<std::uint32_t, sRounds> sConstants
                = fractionsOfPrimeRoots<sRounds>([](long double value) { return std::cbrt(value); });
            std::array<std::uint32_t, sRounds> words{};
            for (std::size_t i = 0; i < 16; ++i)
                words[i] = readBigEndian(block + 4 * i);
            for (std::size_t i = 16; i < sRounds; ++i)
            {
                const std::uint32_t early = words[i - 15];
                const std::uint32_t late = words[i - 2];
                words[i] = words[i - 16] + words[i - 7] + (std::rotr(early, 7) ^ std::rotr(early, 18) ^ (early >> 3))
                    + (std::rotr(late, 17) ^ std::rotr(late, 19) ^ (late >> 10));
            }
            std::array<std::uint32_t, 8> state = hash;
            for (std::size_t i = 0; i < sRounds; ++i)
            {
                const std::uint32_t high = std::rotr(state[4], 6) ^ std::rotr(state[4], 11) ^ std::rotr(state[4], 25);
                const std::uint32_t choice = (state[4] & state[5]) ^ (~state[4] & state[6]);
                const std::uint32_t first = state[7] + high + choice + sConstants[i] + words[i];
                const std::uint32_t low = std::rotr(state[0], 2) ^ std::rotr(state[0], 13) ^ std::rotr(state[0], 22);
                const std::uint32_t majority = (state[0] & state[1]) ^ (state[0] & state[2]) ^ (state[1] & state[2]);
                state = { first + low + majority, state[0], state[1], state[2], state[3] + first, state[4], state[5],
                    state[6] };
            }
            for (std::size_t i = 0; i < hash.size(); ++i)
                hash[i] += state[i];
        }
    }

    std::string Digest::get() const
    {
        std::vector<std::uint8_t> bytes = mBytes;
        const std::uint64_t bitCount = 8 * static_cast<std::uint64_t>(bytes.size());
        bytes.push_back(0x80);
        while (bytes.size() % sBlockSize != sBlockSize - 8)
            bytes.push_back(0);
        for (int shift = 56; shift >= 0; shift -= 8)
            bytes.push_back(static_cast<std::uint8_t>(bitCount >> shift));

        std::array<std::uint32_t, 8> hash
            = fractionsOfPrimeRoots<8>([](long double value) { return std::sqrt(value); });
        for (std::size_t offset = 0; offset < bytes.size(); offset += sBlockSize)
            addBlock(hash, bytes.data() + offset);
        return std::format("{:08x}{:08x}", hash[0], hash[1]);
    }
}
