// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TREEFILE_HPP
#define LIBSPT_TREEFILE_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Spt
{
    struct Vector2
    {
        float mX = 0;
        float mY = 0;
    };

    struct Vector3
    {
        float mX = 0;
        float mY = 0;
        float mZ = 0;
    };

    struct CurvePoint
    {
        Vector2 mPosition;
        Vector2 mDirection;
        float mDirectionLength = 0;
    };

    struct Curve
    {
        float mMinimum = 0;
        float mMaximum = 0;
        float mVariance = 0;
        std::vector<CurvePoint> mPoints;
    };

    struct Level
    {
        std::optional<Curve> mDisturbanceCurve;
        std::optional<Curve> mGravityCurve;
        std::optional<Curve> mFlexibilityCurve;
        std::optional<Curve> mFlexibilityProfileCurve;
        std::optional<Curve> mLengthCurve;
        std::optional<Curve> mRadiusCurve;
        std::optional<Curve> mRadiusProfileCurve;
        std::optional<Curve> mStartAngleCurve;
        std::optional<Curve> mGravityProfileCurve;
        std::optional<std::int32_t> mSegmentsAround;
        std::optional<std::int32_t> mSegmentsAlong;
        std::optional<float> mFirstChildPosition;
        std::optional<float> mLastChildPosition;
        std::optional<float> mChildrenPerLength;
        std::optional<float> mTilingAround;
        std::optional<float> mTilingAlong;
        std::optional<bool> mTilingAroundIsAbsolute;
        std::optional<bool> mTilingAlongIsAbsolute;
    };

    struct TreeProperties
    {
        std::optional<std::string> mBranchTexture;
        std::optional<float> mFarLodDistance;
        std::optional<float> mNearLodDistance;
        std::optional<std::int32_t> mSeed;
        std::optional<float> mSize;
        std::optional<float> mSizeVariance;
        std::vector<Level> mLevels;
    };

    struct LeafMap
    {
        bool mIsBlossom = false;
        Vector3 mColour{ .mX = 0.8f, .mY = 0.8f, .mZ = 0.8f };
        float mColourVariance = 0.2f;
        std::string mTexture;
        Vector2 mOrigin{ .mX = 0.5f, .mY = 1.f };
        Vector2 mSize{ .mX = 0.12f, .mY = 0.12f };
    };

    struct LeafData
    {
        std::optional<float> mBlossomStart;
        std::optional<std::int32_t> mOrientationLevelsUp;
        std::optional<float> mBlossomShare;
        std::optional<float> mCollisionReach;
        std::optional<std::int32_t> mCollisionTest;
        std::optional<bool> mShadeByDepth;
        std::optional<float> mShadingAmount;
        std::vector<LeafMap> mMaps;
    };

    struct GeneralWind
    {
        std::optional<Vector2> mSettings;
        std::optional<float> mStrength;
    };

    struct TreeFile
    {
        std::optional<TreeProperties> mProperties;
        std::optional<LeafData> mLeaves;
        std::optional<GeneralWind> mWind;
        std::size_t mBytesRead = 0;
    };
}

#endif
