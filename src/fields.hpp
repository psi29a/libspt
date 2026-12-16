// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_FIELDS_HPP
#define LIBSPT_FIELDS_HPP

#include "bytereader.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace Spt
{
    inline constexpr std::size_t sByteSize = 1;
    inline constexpr std::size_t sNumberSize = 4;
    inline constexpr std::size_t sVectorSize = 3 * sNumberSize;

    class SeenTags
    {
    public:
        bool isEmpty() const { return mTags.empty(); }

        // The specification doesn't say yet what the games do with a repeated tag
        void add(const ByteReader& reader, std::int32_t tag, std::size_t tagOffset)
        {
            if (std::ranges::find(mTags, tag) != mTags.end())
                reader.fail(std::format("tag {} is repeated", tag), tagOffset);
            mTags.push_back(tag);
        }

    private:
        std::vector<std::int32_t> mTags;
    };

    // The specification says that a block without fields is an error, but not yet whether that goes for
    // the sequences inside blocks too; they are refused as well.
    template <class ReadEntry>
    void readEntriesUntil(ByteReader& reader, std::int32_t endTag, ReadEntry&& readEntry)
    {
        for (bool isFirst = true;; isFirst = false)
        {
            const std::size_t tagOffset = reader.getOffset();
            const std::int32_t tag = reader.readInt();
            if (tag == endTag && isFirst)
                reader.fail("no fields before the end tag", tagOffset);
            if (tag == endTag)
                return;
            if (!readEntry(tag, tagOffset))
                reader.fail(std::format("unknown tag {}", tag), tagOffset);
        }
    }

    template <class ReadField>
    void readFieldsUntil(ByteReader& reader, std::int32_t endTag, ReadField&& readField)
    {
        SeenTags seenTags;
        readEntriesUntil(reader, endTag, [&](std::int32_t tag, std::size_t tagOffset) {
            seenTags.add(reader, tag, tagOffset);
            return readField(tag);
        });
    }

    void expectTag(ByteReader& reader, std::int32_t expected);
    std::size_t readListEntryCount(ByteReader& reader);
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
