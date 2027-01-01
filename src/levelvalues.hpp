// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LEVELVALUES_HPP
#define LIBSPT_LEVELVALUES_HPP

#include "curvetable.hpp"

#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    template <class Real>
    struct BranchLevel
    {
        BranchLevel(const TreeFile& file, std::size_t index, SharedCurves<Real>& sharedCurves);

        CurveTable<Real> mDisturbance;
        CurveTable<Real> mGravity;
        CurveTable<Real> mFlexibility;
        CurveTable<Real> mFlexibilityProfile;
        CurveTable<Real> mLength;
        CurveTable<Real> mRadius;
        CurveTable<Real> mRadiusProfile;
        CurveTable<Real> mStartAngle;
        CurveTable<Real> mGravityProfile;
        std::int32_t mSegmentsAround;
        std::int32_t mSegmentsAlong;
        float mFirstChildPosition;
        float mLastChildPosition;
        float mChildrenPerLength;
        float mTilingAround;
        float mTilingAlong;
        bool mTilingAroundIsAbsolute;
        bool mTilingAlongIsAbsolute;
        TextureControl mTexture;
        Flares mFlares;
    };

    template <class Real>
    struct LeafLevel
    {
        LeafLevel(const Level& level, SharedCurves<Real>& sharedCurves);

        CurveTable<Real> mDistance;
        std::int32_t mSegmentsAlong;
    };

    extern template struct BranchLevel<float>;
    extern template struct BranchLevel<double>;
    extern template struct LeafLevel<float>;
    extern template struct LeafLevel<double>;
}

#endif
