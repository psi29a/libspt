// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_SPTWRITER_HPP
#define LIBSPT_TESTS_SPTWRITER_HPP

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace SptTest
{
    class SptWriter
    {
    public:
        SptWriter& number(std::int32_t value)
        {
            const auto bits = std::bit_cast<std::uint32_t>(value);
            for (unsigned shift = 0; shift < 32; shift += 8)
                mData.push_back(static_cast<std::byte>((bits >> shift) & 0xffu));
            return *this;
        }

        SptWriter& real(float value) { return number(std::bit_cast<std::int32_t>(value)); }

        SptWriter& byte(std::uint8_t value)
        {
            mData.push_back(std::byte{ value });
            return *this;
        }

        SptWriter& vector(float x, float y, float z) { return real(x).real(y).real(z); }

        SptWriter& string(std::string_view value)
        {
            number(static_cast<std::int32_t>(value.size()));
            for (const char letter : value)
                byte(static_cast<std::uint8_t>(letter));
            return *this;
        }

        SptWriter& append(const SptWriter& other)
        {
            const std::vector<std::byte> copy = other.mData;
            mData.insert(mData.end(), copy.begin(), copy.end());
            return *this;
        }

        std::size_t size() const { return mData.size(); }
        std::span<const std::byte> data() const { return mData; }

    private:
        std::vector<std::byte> mData;
    };
}

#endif
