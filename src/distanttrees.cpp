// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/distanttrees.hpp>
#include <spt/treefile.hpp>

#include "bytereader.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr std::size_t sRecordSize = 32;
        constexpr std::size_t sGroupHeaderSize = 8;

        std::size_t readCount(ByteReader& reader, std::size_t smallestEntrySize)
        {
            const std::size_t countOffset = reader.getOffset();
            const std::int32_t count = reader.readInt();
            if (count < 0 || static_cast<std::size_t>(count) > reader.getRemaining() / smallestEntrySize)
                reader.fail("the count doesn't fit the rest of the data", countOffset);
            return static_cast<std::size_t>(count);
        }

        Vector2 readVector2(ByteReader& reader)
        {
            const float x = reader.readFloat();
            const float y = reader.readFloat();
            return { .mX = x, .mY = y };
        }

        DistantTreeType readType(ByteReader& reader)
        {
            DistantTreeType type;
            type.mNumber = reader.readInt();
            type.mWidth = reader.readFloat();
            type.mHeight = reader.readFloat();
            type.mTopLeft = readVector2(reader);
            type.mBottomRight = readVector2(reader);
            reader.skip(4);
            return type;
        }

        DistantTree readTree(ByteReader& reader)
        {
            DistantTree tree;
            tree.mPosition = reader.readVector();
            tree.mRotation = reader.readFloat();
            tree.mScale = reader.readFloat();
            tree.mReference = static_cast<std::uint32_t>(reader.readInt());
            reader.skip(8);
            return tree;
        }
    }

    std::vector<DistantTreeType> readDistantTreeTypes(std::span<const std::byte> data)
    {
        ByteReader reader(data);
        std::vector<DistantTreeType> types(readCount(reader, sRecordSize));
        for (DistantTreeType& type : types)
            type = readType(reader);
        return types;
    }

    std::vector<DistantTreeGroup> readDistantTreeBlock(std::span<const std::byte> data)
    {
        ByteReader reader(data);
        std::vector<DistantTreeGroup> groups(readCount(reader, sGroupHeaderSize));
        for (DistantTreeGroup& group : groups)
        {
            group.mType = reader.readInt();
            group.mTrees.resize(readCount(reader, sRecordSize));
            for (DistantTree& tree : group.mTrees)
                tree = readTree(reader);
        }
        return groups;
    }
}
