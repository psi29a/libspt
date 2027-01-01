// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_BYTEREADER_HPP
#define LIBSPT_BYTEREADER_HPP

#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Spt
{
    class ByteReader
    {
    public:
        explicit ByteReader(std::span<const std::byte> data)
            : mData(data)
        {
        }

        std::size_t getOffset() const { return mOffset; }
        std::size_t getRemaining() const { return mData.size() - mOffset; }

        std::int32_t readInt();
        float readFloat();
        std::uint8_t readByte();
        bool readFlag() { return readByte() != 0; }
        Vector3 readVector();
        // Lives as long as the data
        std::string_view readText();
        std::string readString() { return std::string(readText()); }
        std::size_t readCount(std::size_t smallestEntrySize);
        void skip(std::size_t size) { take(size); }

        [[noreturn]] void fail(std::string_view problem, std::size_t offset) const;

    private:
        friend class BlockScope;

        std::span<const std::byte> take(std::size_t size);

        std::span<const std::byte> mData;
        std::size_t mOffset = 0;
        std::optional<std::int32_t> mBlockTag;
    };

    class BlockScope
    {
    public:
        BlockScope(ByteReader& reader, std::int32_t blockTag)
            : mReader(reader)
            , mOuterBlockTag(reader.mBlockTag)
        {
            mReader.mBlockTag = blockTag;
        }

        ~BlockScope() { mReader.mBlockTag = mOuterBlockTag; }

        BlockScope(const BlockScope&) = delete;
        BlockScope(BlockScope&&) = delete;
        BlockScope& operator=(const BlockScope&) = delete;
        BlockScope& operator=(BlockScope&&) = delete;

    private:
        ByteReader& mReader;
        std::optional<std::int32_t> mOuterBlockTag;
    };
}

#endif
