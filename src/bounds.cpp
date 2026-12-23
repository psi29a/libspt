// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bounds.hpp"

#include "arithmetic.hpp"
#include "leafmaps.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace Spt
{
    namespace
    {
        void extend(Bounds& bounds, const Vector3& point)
        {
            bounds.mMinimum = forEachComponent(
                bounds.mMinimum, point, [](float least, float value) { return value < least ? value : least; });
            bounds.mMaximum = forEachComponent(
                bounds.mMaximum, point, [](float most, float value) { return value > most ? value : most; });
        }

        // The coordinate of a point along an axis of the self-shadow map through the tree's box
        template <class Real>
        class ShadowAxis
        {
        public:
            ShadowAxis(const Vector3& axis, const Vector3& centre, float reach)
                : mStart(difference(centre, scaled(axis, reach)))
                , mLength(Real(2) * Real(reach))
            {
                const Vector3 end = sum(scaled(axis, reach), centre);
                const Vector3 line = difference(end, mStart);
                mIsPoint = line.mX == 0 && line.mY == 0 && line.mZ == 0;
                mDirection = normalised<Real>(line);
            }

            float locate(const Vector3& point) const
            {
                Vector3 foot = mStart;
                if (!mIsPoint)
                    foot = sum(mStart, scaled(mDirection, dot<Real>(difference(point, mStart), mDirection)));
                return rounded(Real(approximateDistance<Real>(mStart, foot)) / mLength);
            }

        private:
            Vector3 mStart;
            Real mLength;
            Vector3 mDirection;
            bool mIsPoint = false;
        };
    }

    template <class Real>
    Bounds findBounds(const Tree& tree, const LeafMaps<Real>& leafMaps)
    {
        constexpr float most = std::numeric_limits<float>::max();
        Bounds bounds{ .mMinimum = { .mX = most, .mY = most, .mZ = most },
            .mMaximum = { .mX = -most, .mY = -most, .mZ = -most } };
        for (const Vector3& position : tree.mBranches.mPositions)
            extend(bounds, position);

        std::vector<float> reaches;
        reaches.reserve(leafMaps.getEntryCount());
        for (std::size_t entry = 0; entry < leafMaps.getEntryCount(); ++entry)
            reaches.push_back(leafMaps.getBoundsReach(static_cast<std::int32_t>(entry)));
        for (const LeafLod& lod : tree.mLeafLods)
        {
            for (const Leaf& leaf : lod.mLeaves)
            {
                const float reach = reaches[static_cast<std::size_t>(leaf.mMapEntry)];
                const Vector3 corner{ .mX = reach, .mY = reach, .mZ = reach };
                extend(bounds, difference(leaf.mCentre, corner));
                extend(bounds, sum(leaf.mCentre, corner));
            }
        }
        for (const Vector3& position : tree.mFronds.mPositions)
            extend(bounds, position);

        for (const float x : { bounds.mMinimum.mX, bounds.mMaximum.mX })
            for (const float y : { bounds.mMinimum.mY, bounds.mMaximum.mY })
                bounds.mRadius
                    = std::max(bounds.mRadius, approximateSquareRoot(rounded(Real(x) * Real(x) + Real(y) * Real(y))));
        bounds.mRadius *= 2;
        return bounds;
    }

    template <class Real>
    void addSelfShadowCoordinates(const SelfShadowMap& map, const Bounds& bounds, Geometry& geometry)
    {
        const Vector3 centre = scaled(sum(bounds.mMaximum, bounds.mMinimum), 0.5f);
        const Real x = Real(bounds.mMaximum.mX) - Real(bounds.mMinimum.mX);
        const Real y = Real(bounds.mMaximum.mY) - Real(bounds.mMinimum.mY);
        const Real z = Real(bounds.mMaximum.mZ) - Real(bounds.mMinimum.mZ);
        const float reach = approximateSquareRoot(rounded((y * y + x * x) + z * z)) * 0.5f;
        const ShadowAxis<Real> axisU(map.mShadow.mAxisU, centre, reach);
        const ShadowAxis<Real> axisV(map.mShadow.mAxisV, centre, reach);
        geometry.mSelfShadowCoordinates.reserve(geometry.mPositions.size());
        for (const Vector3& position : geometry.mPositions)
        {
            Vector2 coordinates{ .mX = axisU.locate(position), .mY = axisV.locate(position) };
            if (map.mQuad.has_value())
                coordinates = mappedInto<Real>(*map.mQuad, coordinates);
            if (map.mIsFlipped)
                coordinates.mY = -coordinates.mY;
            geometry.mSelfShadowCoordinates.push_back(coordinates);
        }
    }

    template Bounds findBounds(const Tree&, const LeafMaps<float>&);
    template Bounds findBounds(const Tree&, const LeafMaps<double>&);
    template void addSelfShadowCoordinates<float>(const SelfShadowMap&, const Bounds&, Geometry&);
    template void addSelfShadowCoordinates<double>(const SelfShadowMap&, const Bounds&, Geometry&);
}
