// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bytereader.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

namespace Spt
{
    void ByteReader::fail(std::string_view problem, std::size_t offset) const
    {
        throw ReadError(problem, offset, mBlockTag);
    }

    std::span<const std::byte> ByteReader::take(std::size_t size)
    {
        if (size > getRemaining())
            fail("the data ends too early", mOffset);
        const std::span<const std::byte> taken = mData.subspan(mOffset, size);
        mOffset += size;
        return taken;
    }

    std::int32_t ByteReader::readInt()
    {
        const std::span<const std::byte> bytes = take(4);
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            value |= std::to_integer<std::uint32_t>(bytes[i]) << (8 * i);
        return std::bit_cast<std::int32_t>(value);
    }

    float ByteReader::readFloat()
    {
        return std::bit_cast<float>(readInt());
    }

    std::uint8_t ByteReader::readByte()
    {
        return std::to_integer<std::uint8_t>(take(1).front());
    }

    Vector3 ByteReader::readVector()
    {
        const float x = readFloat();
        const float y = readFloat();
        const float z = readFloat();
        return { .mX = x, .mY = y, .mZ = z };
    }

    std::size_t ByteReader::readCount(std::size_t smallestEntrySize)
    {
        const std::size_t countOffset = mOffset;
        const std::int32_t count = readInt();
        if (count < 0 || static_cast<std::size_t>(count) > getRemaining() / smallestEntrySize)
            fail("the count doesn't fit the rest of the data", countOffset);
        return static_cast<std::size_t>(count);
    }

    std::string ByteReader::readString()
    {
        const std::int32_t length = readInt();
        if (length <= 0)
            return {};
        std::string text;
        std::ranges::transform(take(static_cast<std::size_t>(length)), std::back_inserter(text),
            [](std::byte value) { return std::to_integer<char>(value); });
        return text;
    }
}
