// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "levelvalues.hpp"

#include "curvetable.hpp"
#include "tags.hpp"

#include <spt/treefile.hpp>

#include <cstddef>
#include <vector>

namespace Spt
{
    namespace
    {
        const Level& getLevel(const TreeFile& file, std::size_t index)
        {
            return file.mProperties.mLevels.at(index);
        }

        template <class Entry>
        Entry getEntry(const std::vector<Entry>& entries, std::size_t index)
        {
            return index < entries.size() ? entries[index] : Entry();
        }
    }

    template <class Real>
    BranchLevel<Real>::BranchLevel(const TreeFile& file, std::size_t index)
        : mDisturbance(getLevel(file, index).mDisturbanceCurve, DisturbanceCurve, MissingCurve::IsAnError)
        , mGravity(getLevel(file, index).mGravityCurve, GravityCurve, MissingCurve::ReadsAsZero)
        , mFlexibility(getLevel(file, index).mFlexibilityCurve, FlexibilityCurve, MissingCurve::ReadsAsZero)
        , mFlexibilityProfile(
              getLevel(file, index).mFlexibilityProfileCurve, FlexibilityProfileCurve, MissingCurve::IsAnError)
        , mLength(getLevel(file, index).mLengthCurve, LengthCurve, MissingCurve::ReadsAsZero)
        , mRadius(getLevel(file, index).mRadiusCurve, RadiusCurve, MissingCurve::ReadsAsZero)
        , mRadiusProfile(getLevel(file, index).mRadiusProfileCurve, RadiusProfileCurve, MissingCurve::ReadsAsZero)
        , mStartAngle(getLevel(file, index).mStartAngleCurve, StartAngleCurve, MissingCurve::ReadsAsZero)
        , mGravityProfile(getLevel(file, index).mGravityProfileCurve, GravityProfileCurve, MissingCurve::IsAnError)
        , mSegmentsAround(getLevel(file, index).mSegmentsAround)
        , mSegmentsAlong(getLevel(file, index).mSegmentsAlong)
        , mFirstChildPosition(getLevel(file, index).mFirstChildPosition)
        , mLastChildPosition(getLevel(file, index).mLastChildPosition)
        , mChildrenPerLength(getLevel(file, index).mChildrenPerLength)
        , mTilingAround(getLevel(file, index).mTilingAround)
        , mTilingAlong(getLevel(file, index).mTilingAlong)
        , mTilingAroundIsAbsolute(getLevel(file, index).mTilingAroundIsAbsolute)
        , mTilingAlongIsAbsolute(getLevel(file, index).mTilingAlongIsAbsolute)
        , mTexture(getEntry(file.mTextureControls, index))
        , mFlares(getEntry(file.mFlares, index))
    {
    }

    template <class Real>
    LeafLevel<Real>::LeafLevel(const Level& level)
        : mDistance(level.mLengthCurve, LengthCurve, MissingCurve::ReadsAsZero)
        , mSegmentsAlong(level.mSegmentsAlong)
    {
    }

    template struct BranchLevel<float>;
    template struct BranchLevel<double>;
    template struct LeafLevel<float>;
    template struct LeafLevel<double>;
}
