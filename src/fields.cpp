// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fields.hpp"

#include "bytereader.hpp"
#include "curvetext.hpp"

#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Spt
{
    namespace
    {
        constexpr std::size_t sSmallestFieldSize = sNumberSize + sByteSize;
        constexpr std::size_t sSmallestListEntrySize = sNumberSize + sSmallestFieldSize + sNumberSize;
    }

    void expectTag(ByteReader& reader, std::int32_t expected)
    {
        const std::size_t tagOffset = reader.getOffset();
        const std::int32_t tag = reader.readInt();
        if (tag != expected)
            reader.fail("expected tag " + std::to_string(expected) + ", found " + std::to_string(tag), tagOffset);
    }

    std::size_t readListEntryCount(ByteReader& reader, NegativeCount negativeCount)
    {
        const std::size_t countOffset = reader.getOffset();
        const std::int32_t count = reader.readInt();
        if (count < 0 && negativeCount == NegativeCount::IsNone)
            return 0;
        if (count < 0)
            reader.fail("negative count " + std::to_string(count), countOffset);
        const auto entries = static_cast<std::size_t>(count);
        if (entries > reader.getRemaining() / sSmallestListEntrySize)
            reader.fail(std::to_string(count) + " entries don't fit in the rest of the data", countOffset);
        return entries;
    }

    void readValue(ByteReader& reader, std::int32_t& value)
    {
        value = reader.readInt();
    }

    void readValue(ByteReader& reader, float& value)
    {
        value = reader.readFloat();
    }

    void readValue(ByteReader& reader, std::uint8_t& value)
    {
        value = reader.readByte();
    }

    void readValue(ByteReader& reader, bool& value)
    {
        value = reader.readFlag();
    }

    void readValue(ByteReader& reader, std::string& value)
    {
        value = reader.readString();
    }

    void readValue(ByteReader& reader, Vector3& value)
    {
        value = reader.readVector();
    }

    void readValue(ByteReader& reader, Vector2& value)
    {
        const Vector3 vector = reader.readVector();
        value = { .mX = vector.mX, .mY = vector.mY };
    }

    void readValue(ByteReader& reader, Curve& value)
    {
        value = readCurve(reader);
    }

    void readValue(ByteReader& reader, std::array<float, 13>& value)
    {
        for (float& number : value)
            number = reader.readFloat();
    }
}
