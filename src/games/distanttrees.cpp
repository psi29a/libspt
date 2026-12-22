// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/distanttrees.hpp>
#include <spt/treefile.hpp>

#include "../arithmetic.hpp"
#include "../bytereader.hpp"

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
        std::vector<DistantTreeType> types(reader.readCount(sRecordSize));
        for (DistantTreeType& type : types)
            type = readType(reader);
        return types;
    }

    std::vector<DistantTreeGroup> readDistantTreeBlock(std::span<const std::byte> data)
    {
        ByteReader reader(data);
        std::vector<DistantTreeGroup> groups(reader.readCount(sGroupHeaderSize));
        for (DistantTreeGroup& group : groups)
        {
            group.mType = reader.readInt();
            group.mTrees.resize(reader.readCount(sRecordSize));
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
}
