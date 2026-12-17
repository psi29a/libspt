// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/distanttrees.hpp>
#include <spt/treefile.hpp>

#include "arithmetic.hpp"
#include "bytereader.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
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

    CrossedQuads makeCrossedQuads(const DistantTreeType& type)
    {
        const float halfWidth = type.mWidth / 2;
        const float height = type.mHeight;
        const Vector2 topLeft = type.mTopLeft;
        const Vector2 bottomRight = type.mBottomRight;
        const Vector2 topRight{ .mX = bottomRight.mX, .mY = topLeft.mY };
        const Vector2 bottomLeft{ .mX = topLeft.mX, .mY = bottomRight.mY };
        return {
            .mPositions = { {
                { .mX = -halfWidth, .mY = 0, .mZ = height },
                { .mX = halfWidth, .mY = 0, .mZ = height },
                { .mX = -halfWidth, .mY = 0, .mZ = 0 },
                { .mX = halfWidth, .mY = 0, .mZ = 0 },
                { .mX = 0, .mY = -halfWidth, .mZ = height },
                { .mX = 0, .mY = halfWidth, .mZ = height },
                { .mX = 0, .mY = -halfWidth, .mZ = 0 },
                { .mX = 0, .mY = halfWidth, .mZ = 0 },
            } },
            .mTextureCoordinates
            = { topLeft, topRight, bottomLeft, bottomRight, topLeft, topRight, bottomLeft, bottomRight },
        };
    }

    CrossedQuads placeDistantTree(const CrossedQuads& quads, const DistantTree& tree)
    {
        const SineCosine rotation(tree.mRotation);
        CrossedQuads placed = quads;
        for (Vector3& position : placed.mPositions)
        {
            const Vector3 corner = scaled(position, tree.mScale);
            const Vector3 turned{ .mX = rotation.mCosine * corner.mX - rotation.mSine * corner.mY,
                .mY = rotation.mSine * corner.mX + rotation.mCosine * corner.mY,
                .mZ = corner.mZ };
            position = sum(turned, tree.mPosition);
        }
        return placed;
    }

    std::optional<OblivionBillboard> makeOblivionBillboard(const Vector2& treeRecordSize)
    {
        constexpr float widestWithout = 200;
        constexpr float highestWithout = 350;
        constexpr float defaultSide = 1400;
        const float width = treeRecordSize.mX;
        const float height = treeRecordSize.mY;
        if ((width > 0 && width <= widestWithout) || (height > 0 && height <= highestWithout))
            return std::nullopt;
        const float side = height <= 0 ? defaultSide : height;
        const float half = side / 2;
        return OblivionBillboard{
            .mCorners = { {
                { .mX = -half, .mY = 0 },
                { .mX = -half, .mY = side },
                { .mX = half, .mY = side },
                { .mX = half, .mY = 0 },
            } },
            .mTextureCoordinates = { {
                { .mX = 1, .mY = 1 },
                { .mX = 1, .mY = 0 },
                { .mX = 0, .mY = 0 },
                { .mX = 0, .mY = 1 },
            } },
        };
    }
}
