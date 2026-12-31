// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/distantbillboards.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/treefile.hpp>

#include "../arithmetic.hpp"
#include "../bytereader.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    namespace
    {
        double fractionOf(float value)
        {
            return static_cast<double>(value) - std::floor(static_cast<double>(value));
        }

        double centredFractionOf(float value)
        {
            return 2 * (fractionOf(value) - 0.5);
        }
    }

    std::vector<BillboardTreeGroup> readBillboardTrees(std::span<const std::byte> data)
    {
        constexpr std::size_t groupHeaderSize = 8;
        constexpr std::size_t treeSize = 28;
        ByteReader reader(data);
        std::vector<BillboardTreeGroup> groups(reader.readCount(groupHeaderSize));
        for (BillboardTreeGroup& group : groups)
        {
            group.mTreeRecord = static_cast<std::uint32_t>(reader.readInt());
            group.mTrees.resize(reader.readCount(treeSize));
            for (BillboardTree& tree : group.mTrees)
                tree.mPosition = reader.readVector();
            for (BillboardTree& tree : group.mTrees)
                tree.mRotation = reader.readVector();
            for (BillboardTree& tree : group.mTrees)
                tree.mScalePercent = reader.readFloat();
        }
        return groups;
    }

    std::optional<Billboard> makeBillboard(const Vector2& treeRecordSize)
    {
        constexpr float widestWithout = 200;
        constexpr float highestWithout = 350;
        const float width = treeRecordSize.mX;
        const float height = treeRecordSize.mY;
        if ((width > 0 && width <= widestWithout) || (height > 0 && height <= highestWithout))
            return std::nullopt;
        return makeLastLodBillboard(height);
    }

    Billboard makeLastLodBillboard(float treeRecordHeight)
    {
        constexpr float defaultSide = 1400;
        const float side = treeRecordHeight <= 0 ? defaultSide : treeRecordHeight;
        const float half = side / 2;
        return {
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

    Vector3 turnLastLodBillboardCorner(const Vector2& corner, const Vector3& camera)
    {
        const bool isOnAxis = camera.mX == 0 && camera.mY == 0;
        return placeBillboardCorner(corner, {}, { .mX = -camera.mX, .mY = isOnAxis ? -1 : -camera.mY });
    }

    Vector3 lightLastLodBillboard(const Vector3& unitNormalInWorld, const SunLight& sun)
    {
        // Measured in the running games
        constexpr float measuredShare = 0.85f;
        const float towardSun = -dot<double>(unitNormalInWorld, normalised<double>(sun.mTravelDirection));
        return sum(sun.mAmbientColour, scaled(sun.mColour, measuredShare * std::max(towardSun, 0.f)));
    }

    Vector3 placeBillboardCorner(
        const Vector2& corner, const BillboardTree& tree, const Vector2& horizontalViewDirection)
    {
        const double viewX = horizontalViewDirection.mX;
        const double viewY = horizontalViewDirection.mY;
        const double viewLength = std::hypot(viewX, viewY);
        const double scale = static_cast<double>(tree.mScalePercent) / 100;
        const double across = viewLength > 0 ? corner.mX * scale / viewLength : 0;
        return { .mX = rounded(tree.mPosition.mX + across * viewY),
            .mY = rounded(tree.mPosition.mY - across * viewX),
            .mZ = rounded(tree.mPosition.mZ + corner.mY * scale) };
    }

    Vector3 lightBillboard(const BillboardTree& tree, const SunLight& sun)
    {
        const Vector3& travel = sun.mTravelDirection;
        const double travelLength = std::hypot(
            static_cast<double>(travel.mX), static_cast<double>(travel.mY), static_cast<double>(travel.mZ));
        const double alongTravel = centredFractionOf(tree.mPosition.mX) * travel.mX
            + centredFractionOf(tree.mPosition.mY) * travel.mY + centredFractionOf(tree.mPosition.mZ) * travel.mZ;
        const double shade = fractionOf(tree.mScalePercent);
        const double sunShare = -alongTravel / travelLength * shade;
        return forEachComponent(sun.mColour, sun.mAmbientColour,
            [sunShare](float colour, float ambient) { return rounded(sunShare * colour + ambient); });
    }

    float getBillboardFogAmount(float distance, float fogStart, float fogEnd)
    {
        const double clear
            = (static_cast<double>(fogEnd) - distance) / (static_cast<double>(fogEnd) - static_cast<double>(fogStart));
        return rounded(1 - std::clamp(clear, 0.0, 1.0));
    }

    float getBillboardFade(const Vector3& treePosition, const Vector3& camera, float fadeStart, float fadeLength)
    {
        const double distance = std::hypot(static_cast<double>(treePosition.mX) - camera.mX,
            static_cast<double>(treePosition.mY) - camera.mY, static_cast<double>(treePosition.mZ) - camera.mZ);
        if (distance <= fadeStart)
            return 1;
        return rounded(std::max(0.0, 1 - (distance - fadeStart) / fadeLength));
    }

    bool showsBillboards(std::int32_t cellsFromCentreX, std::int32_t cellsFromCentreY, bool worldspaceHasParent,
        const DistantGridSettings& settings)
    {
        if (worldspaceHasParent && settings.mGridDistantCountCity == 0)
            return false;
        const std::int32_t cells = std::max(std::abs(cellsFromCentreX), std::abs(cellsFromCentreY));
        const std::int32_t loaded = settings.mGridsToLoad / 2;
        const std::int32_t range
            = worldspaceHasParent ? settings.mGridDistantTreeRangeCity : settings.mGridDistantTreeRange;
        return cells > loaded && cells - loaded <= std::min(range, settings.mGridDistantCount);
    }

    FadeRange getBillboardFadeRange(const DistantGridSettings& settings, const std::optional<FogRange>& fog)
    {
        constexpr float cellSize = 4096;
        float end = cellSize
            * (static_cast<float>(settings.mGridDistantCount) + static_cast<float>(settings.mGridsToLoad) / 2);
        float start = end - settings.mFadeDistance;
        if (fog.has_value())
        {
            end = std::min(end, fog->mEnd);
            start = std::min(start, (fog->mStart + fog->mEnd) / 2);
        }
        return { .mStart = start, .mLength = end - start };
    }

    ColourWithAlpha shadeBillboard(
        const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount, float fade)
    {
        const Vector3 lit = forEachComponent(light, texel.mColour, [](float one, float two) { return one * two; });
        return { .mColour = sum(scaled(lit, 1 - fogAmount), scaled(fogColour, fogAmount)),
            .mAlpha = texel.mAlpha > sBillboardKeepsAlphaAbove ? fade : 0 };
    }
}
