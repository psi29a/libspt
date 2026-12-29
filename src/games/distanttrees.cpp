// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/distanttrees.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/treefile.hpp>

#include "../arithmetic.hpp"
#include "../bytereader.hpp"
#include "blockdistance.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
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

    Vector3 lightCrossedQuads(const SunLight& sun)
    {
        const Vector3& travel = sun.mTravelDirection;
        const double length = std::hypot(
            static_cast<double>(travel.mX), static_cast<double>(travel.mY), static_cast<double>(travel.mZ));
        const double sunHeight = length > 0 ? -static_cast<double>(travel.mZ) / length : 0;
        return forEachComponent(sun.mColour, sun.mAmbientColour, [sunHeight](float colour, float ambient) {
            return std::clamp(
                rounded(sunHeight * static_cast<double>(colour) + static_cast<double>(ambient)), 0.f, 1.f);
        });
    }

    std::string getDistantTreeAtlas(std::string_view worldspace)
    {
        const std::string_view name = worldspace.starts_with("DLC4") ? "TreeSwampLOD.dds" : "TreeDeadLOD.dds";
        return std::string(R"(Textures\Landscape\Trees\)").append(name);
    }

    std::uint32_t getDistantTreeReference(std::uint32_t referenceFormId, bool pluginHasMasters)
    {
        constexpr std::uint32_t numberInPlugin = 0x00ffffff;
        constexpr std::uint32_t firstPluginAfterMaster = 0x01000000;
        return (referenceFormId & numberInPlugin) | (pluginHasMasters ? firstPluginAfterMaster : 0);
    }

    bool isDistantTreeBlockLoaded(const DistantTreeBlock& block, const Vector2& viewer, float loadDistance)
    {
        return block.mLevel == sLoadedDistantTreeBlockLevel
            && getDistanceToBlock(block, viewer) < static_cast<double>(loadDistance);
    }

    double getDistanceToBlock(const DistantTreeBlock& block, const Vector2& viewer)
    {
        const auto distanceOutside = [&](float position, std::int32_t cell) {
            constexpr double cellSize = 4096;
            const double nearSide = cell * cellSize;
            const double farSide = nearSide + block.mLevel * cellSize;
            return std::max({ nearSide - static_cast<double>(position), static_cast<double>(position) - farSide, 0.0 });
        };
        return std::hypot(distanceOutside(viewer.mX, block.mCellX), distanceOutside(viewer.mY, block.mCellY));
    }

    float getDistantTreeFogAmount(float distance, float fogStart, float fogEnd, float fogPower)
    {
        return std::pow(1 - std::clamp((fogEnd - distance) / (fogEnd - fogStart), 0.f, 1.f), fogPower);
    }

    ColourWithAlpha shadeDistantTree(
        const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount)
    {
        const Vector3 lit = forEachComponent(texel.mColour, light, [](float one, float two) { return one * two; });
        return shadeDistantTreeSilhouette(texel.mAlpha, lit, fogColour, fogAmount);
    }

    ColourWithAlpha shadeDistantTreeSilhouette(
        float textureAlpha, const Vector3& light, const Vector3& fogColour, float fogAmount)
    {
        return { .mColour = sum(scaled(light, 1 - fogAmount), scaled(fogColour, fogAmount)), .mAlpha = textureAlpha };
    }
}
