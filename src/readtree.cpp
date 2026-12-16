// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include "blocks.hpp"
#include "bytereader.hpp"
#include "fields.hpp"
#include "header.hpp"
#include "tags.hpp"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace Spt
{
    namespace
    {
        constexpr std::string_view sVersion02 = "__IdvSpt_02_";

        std::string describeError(
            std::string_view problem, std::size_t offset, const std::optional<std::int32_t>& blockTag)
        {
            if (blockTag.has_value())
                return std::format("Can't read .spt data: {} (byte {}, block {})", problem, offset, *blockTag);
            return std::format("Can't read .spt data: {} (byte {})", problem, offset);
        }

        void readVersion(ByteReader& reader)
        {
            expectTag(reader, FileStart);
            const std::size_t versionOffset = reader.getOffset();
            if (reader.readString() != sVersion02)
                reader.fail("unsupported file version", versionOffset);
        }
    }

    ReadError::ReadError(std::string_view problem, std::size_t offset, std::optional<std::int32_t> blockTag)
        : std::runtime_error(describeError(problem, offset, blockTag))
        , mOffset(offset)
        , mBlockTag(blockTag)
    {
    }

    TreeFile readTree(std::span<const std::byte> data, const ReadSettings& settings)
    {
        ByteReader reader(data);
        readVersion(reader);

        TreeFile tree;
        readHeader(reader, tree);
        tree.mBytesRead = readBlocksAfterHeader(reader, settings, tree);
        return tree;
    }
}
