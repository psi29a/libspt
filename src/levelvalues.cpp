// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "levelvalues.hpp"

#include "tags.hpp"

#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <vector>

namespace Spt
{
    namespace
    {
        const Level& getLevel(const TreeFile& file, std::size_t index)
        {
            return require(file.mProperties, TreePropertiesStart).mLevels.at(index);
        }

        template <class Entry>
        const Entry& getEntry(const std::vector<Entry>& entries, std::size_t index, std::int32_t tag)
        {
            if (index >= entries.size())
                throw GrowthError(std::format("growth needs {} for every level", tag));
            return entries[index];
        }
    }

    template <class Real>
    BranchLevel<Real>::BranchLevel(const TreeFile& file, std::size_t index)
        : mDisturbance(getLevel(file, index).mDisturbanceCurve, DisturbanceCurve)
        , mGravity(getLevel(file, index).mGravityCurve, GravityCurve)
        , mFlexibility(getLevel(file, index).mFlexibilityCurve, FlexibilityCurve)
        , mFlexibilityProfile(getLevel(file, index).mFlexibilityProfileCurve, FlexibilityProfileCurve)
        , mLength(getLevel(file, index).mLengthCurve, LengthCurve)
        , mRadius(getLevel(file, index).mRadiusCurve, RadiusCurve)
        , mRadiusProfile(getLevel(file, index).mRadiusProfileCurve, RadiusProfileCurve)
        , mStartAngle(getLevel(file, index).mStartAngleCurve, StartAngleCurve)
        , mGravityProfile(getLevel(file, index).mGravityProfileCurve, GravityProfileCurve)
        , mSegmentsAround(require(getLevel(file, index).mSegmentsAround, SegmentsAround))
        , mSegmentsAlong(require(getLevel(file, index).mSegmentsAlong, SegmentsAlong))
        , mFirstChildPosition(require(getLevel(file, index).mFirstChildPosition, FirstChildPosition))
        , mLastChildPosition(require(getLevel(file, index).mLastChildPosition, LastChildPosition))
        , mChildrenPerLength(require(getLevel(file, index).mChildrenPerLength, ChildrenPerLength))
        , mTilingAround(require(getLevel(file, index).mTilingAround, TilingAround))
        , mTilingAlong(require(getLevel(file, index).mTilingAlong, TilingAlong))
        , mTilingAroundIsAbsolute(require(getLevel(file, index).mTilingAroundIsAbsolute, TilingAroundIsAbsolute))
        , mTilingAlongIsAbsolute(require(getLevel(file, index).mTilingAlongIsAbsolute, TilingAlongIsAbsolute))
        , mTexture(getEntry(file.mTextureControls, index, TextureControlsStart))
        , mFlares(getEntry(file.mFlares, index, FlaresStart))
    {
        if (mSegmentsAround < 1 || mSegmentsAlong < 1)
            throw GrowthError("a branch level has no segments");
    }

    template <class Real>
    LeafLevel<Real>::LeafLevel(const Level& level)
        : mDistance(level.mLengthCurve, LengthCurve)
        , mSegmentsAlong(require(level.mSegmentsAlong, SegmentsAlong))
    {
        if (mSegmentsAlong < 1)
            throw GrowthError("the leaf level has no segments");
    }

    template struct BranchLevel<float>;
    template struct BranchLevel<double>;
    template struct LeafLevel<float>;
    template struct LeafLevel<double>;
}
