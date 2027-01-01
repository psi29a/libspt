// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "leafmaps.hpp"

#include "arithmetic.hpp"
#include "randomgenerator.hpp"

#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Spt
{
    template <class Real>
    LeafMaps<Real>::LeafMaps(const TreeFile& file)
        : mMaps(file.mLeaves.mMaps)
        , mBlossomStart(file.mLeaves.mBlossomStart)
        , mBlossomShare(file.mLeaves.mBlossomShare)
    {
        const float size = file.mProperties.mSize;
        for (const LeafMap& map : mMaps)
        {
            const auto entry = static_cast<std::int32_t>(2 * mSizes.size());
            std::vector<std::int32_t>& entries = map.mIsBlossom ? mBlossomEntries : mLeafEntries;
            entries.insert(entries.end(), { entry, entry + 1 });
            mSizes.push_back(size <= 0 ? map.mSizeInTreeWithoutSize
                                       : Vector2{ .mX = map.mSize.mX * size, .mY = map.mSize.mY * size });
        }
    }

    template <class Real>
    std::optional<std::int32_t> LeafMaps<Real>::pickEntry(float blossomX, RandomGenerator& random) const
    {
        const bool isBlossom
            = !mBlossomEntries.empty() && mBlossomStart < blossomX && random.drawBetween(0, 1) <= mBlossomShare;
        const std::vector<std::int32_t>& entries = isBlossom ? mBlossomEntries : mLeafEntries;
        if (entries.empty())
            return std::nullopt;
        const std::int32_t number = truncated(random.drawBetween(0, isBlossom ? 100000.f : 1000000.f));
        // Only a draw past the generator's table is negative; the games then read outside of the list
        return entries[static_cast<std::size_t>(std::max(number, 0)) % entries.size()];
    }

    template <class Real>
    const LeafMap& LeafMaps<Real>::getMap(std::int32_t entry) const
    {
        const auto map = static_cast<std::size_t>(entry / 2);
        if (entry < 0 || map >= mMaps.size())
            throw GrowthError("a leaf uses a leaf map that the file doesn't have");
        return mMaps[map];
    }

    template <class Real>
    const Vector2& LeafMaps<Real>::getSize(std::int32_t entry) const
    {
        return mSizes[static_cast<std::size_t>(&getMap(entry) - mMaps.data())];
    }

    template <class Real>
    float LeafMaps<Real>::getLargerSize(std::int32_t entry) const
    {
        const Vector2& size = getSize(entry);
        return std::max(size.mX, size.mY);
    }

    template <class Real>
    float LeafMaps<Real>::getLongestReach(float collisionReach) const
    {
        float longest = 0;
        for (const Vector2& size : mSizes)
            longest = std::max(longest, collisionReach * std::max(size.mX, size.mY));
        return longest;
    }

    template <class Real>
    float LeafMaps<Real>::getMergeReach(float collisionReach) const
    {
        float reach = -1;
        for (const Vector2& size : mSizes)
        {
            const Real mapReach = Real(collisionReach) * Real(std::max(size.mX, size.mY));
            if (mapReach > Real(reach))
                reach = rounded(mapReach);
        }
        return (reach == -1 ? 10.f : reach) * 10.f;
    }

    template <class Real>
    float LeafMaps<Real>::getBoundsReach(std::int32_t entry) const
    {
        const Vector2& size = getSize(entry);
        const Vector2& origin = getMap(entry).mOrigin;
        const float pivotX = origin.mX * size.mX;
        const float pivotY = origin.mY * size.mY;
        float reach = 0;
        for (const auto& [x, y] :
            { std::pair{ Real(-pivotX), Real(-pivotY) }, { Real(size.mX) - Real(pivotX), Real(-pivotY) },
                { Real(size.mX) - Real(pivotX), Real(size.mY) - Real(pivotY) },
                { Real(-pivotX), Real(size.mY) - Real(pivotY) } })
            reach = std::max(reach, approximateSquareRoot(rounded(x * x + y * y)));
        return reach;
    }

    template <class Real>
    Quad LeafMaps<Real>::getCorners(std::int32_t entry, float sizeFactor) const
    {
        const Vector2& size = getSize(entry);
        const Vector2& origin = getMap(entry).mOrigin;
        const float originX = entry % 2 == 0 ? 1 - origin.mX : origin.mX;
        const float right = rounded((Real(1) - Real(originX)) * Real(sizeFactor) * Real(size.mX));
        const float top = rounded((Real(1) - Real(origin.mY)) * Real(sizeFactor) * Real(size.mY));
        const float left = rounded(-(Real(originX) * Real(size.mX) * Real(sizeFactor)));
        const float bottom = rounded(-(Real(origin.mY) * Real(size.mY) * Real(sizeFactor)));
        return { Vector2{ .mX = right, .mY = top }, { .mX = left, .mY = top }, { .mX = left, .mY = bottom },
            { .mX = right, .mY = bottom } };
    }

    template <class Real>
    std::vector<Quad> LeafMaps<Real>::getTextureCoordinates(const TreeFile& file, bool isFlipped) const
    {
        constexpr Quad wholeTexture{ Vector2{ .mX = 0, .mY = 1 }, { .mX = 1, .mY = 1 }, { .mX = 1, .mY = 0 },
            { .mX = 0, .mY = 0 } };
        const std::vector<Quad>& quads = file.mCompositeMap.mLeafQuads;
        std::vector<Quad> coordinates;
        coordinates.reserve(getEntryCount());
        for (std::size_t map = 0; map < mMaps.size(); ++map)
        {
            const bool hasQuad = map < quads.size();
            Quad quad = hasQuad ? quads[map] : wholeTexture;
            if (hasQuad && isFlipped)
                for (Vector2& corner : quad)
                    corner.mY = -corner.mY;
            Quad mirrored = quad;
            if (hasQuad)
            {
                std::swap(mirrored[0].mX, mirrored[1].mX);
                std::swap(mirrored[2].mX, mirrored[3].mX);
            }
            coordinates.push_back(quad);
            coordinates.push_back(mirrored);
        }
        return coordinates;
    }

    template class LeafMaps<float>;
    template class LeafMaps<double>;
}
