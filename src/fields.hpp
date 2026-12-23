// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_FIELDS_HPP
#define LIBSPT_FIELDS_HPP

#include "bytereader.hpp"

#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>

namespace Spt
{
    inline constexpr std::size_t sByteSize = 1;
    inline constexpr std::size_t sNumberSize = 4;
    inline constexpr std::size_t sVectorSize = 3 * sNumberSize;

    template <class ReadEntry>
    void readEntriesUntil(ByteReader& reader, std::int32_t endTag, ReadEntry&& readEntry)
    {
        while (true)
        {
            const std::size_t tagOffset = reader.getOffset();
            const std::int32_t tag = reader.readInt();
            if (tag == endTag)
                return;
            if (!readEntry(tag))
                reader.fail(std::format("unknown tag {}", tag), tagOffset);
        }
    }

    template <class ReadField>
    void readFieldsUntil(ByteReader& reader, std::int32_t endTag, ReadField&& readField)
    {
        const std::size_t start = reader.getOffset();
        bool isEmpty = true;
        readEntriesUntil(reader, endTag, [&](std::int32_t tag) {
            isEmpty = false;
            return readField(tag);
        });
        if (isEmpty)
            reader.fail("no fields before the end tag", start);
    }

    enum class NegativeCount : std::uint8_t
    {
        IsNone,
        IsAnError,
    };

    void expectTag(ByteReader& reader, std::int32_t expected);
    std::size_t readListEntryCount(ByteReader& reader, NegativeCount negativeCount);
    void readValue(ByteReader& reader, std::int32_t& value);
    void readValue(ByteReader& reader, float& value);
    void readValue(ByteReader& reader, std::uint8_t& value);
    void readValue(ByteReader& reader, bool& value);
    void readValue(ByteReader& reader, std::string& value);
    void readValue(ByteReader& reader, Vector3& value);
    void readValue(ByteReader& reader, Vector2& value);
    void readValue(ByteReader& reader, Curve& value);
    void readValue(ByteReader& reader, std::array<float, 13>& value);

    template <class T>
    bool readInto(ByteReader& reader, T& field)
    {
        readValue(reader, field);
        return true;
    }

    template <class T>
    bool readInto(ByteReader& reader, std::optional<T>& field)
    {
        return readInto(reader, field.emplace());
    }

    inline bool skip(ByteReader& reader, std::size_t size)
    {
        reader.skip(size);
        return true;
    }
}

#endif
