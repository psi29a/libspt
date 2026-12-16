// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TREEFILE_HPP
#define LIBSPT_TREEFILE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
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

    struct LeafCard
    {
        std::optional<std::array<std::uint8_t, 4>> mColour;
        std::optional<std::uint8_t> mGroup;
        std::optional<std::uint8_t> mShade;
        std::optional<Vector3> mNormal;
        std::optional<std::uint8_t> mMapEntry;
        std::optional<float> mWindWeight;
        std::optional<std::int32_t> mWindMatrixInput;
        std::optional<Vector3> mCentre;
    };

    struct LeafLods
    {
        std::int32_t mCount = 0;
        std::vector<std::vector<LeafCard>> mLods;
    };

    struct LeafLighting
    {
        std::optional<std::int32_t> mMethod;
        std::optional<std::array<float, 13>> mMaterial;
        std::optional<float> mDarkestLevel;
        std::optional<std::int32_t> mStaticMethods;
    };

    struct Lod
    {
        std::optional<std::int32_t> mChoice;
        std::optional<float> mLeafFadeWidth;
        std::optional<float> mLeafFadeExponent;
        float mLeafGrowthPerLod = 0.5f;
        std::optional<std::int32_t> mLeafLodCount;
        std::optional<float> mLeafMergeThreshold;
        std::optional<std::int32_t> mBranchLodCount;
        std::optional<float> mFirstBranchLodShare;
        std::optional<float> mLastBranchLodShare;
        std::optional<float> mBranchRandomness;
        std::optional<float> mBigBranchMargin;
    };

    using Quad = std::array<Vector2, 4>;

    struct CompositeMap
    {
        std::vector<Quad> mLeafQuads;
        std::vector<Quad> mBillboardQuads;
    };

    struct CollisionSphere
    {
        Vector3 mPosition;
        float mRadius = 0;
    };

    struct CollisionCapsule
    {
        Vector3 mPosition;
        float mRadius = 0;
        float mLength = 0;
    };

    struct CollisionBox
    {
        Vector3 mPosition;
        Vector3 mSize;
    };

    using CollisionObject = std::variant<CollisionSphere, CollisionCapsule, CollisionBox>;

    struct FrondTexture
    {
        std::string mTexture;
        float mSize = 0.5f;
        float mSizeFactor = 1;
        float mLowestOffset = 0;
        float mHighestOffset = 0;
    };

    struct Fronds
    {
        std::optional<std::int32_t> mLevel;
        std::optional<std::int32_t> mType;
        std::optional<std::int32_t> mBladeCount;
        std::optional<Curve> mProfileCurve;
        std::optional<std::int32_t> mHalfProfilePoints;
        std::optional<bool> mEnabled;
        std::vector<FrondTexture> mTextures;
        std::optional<std::int32_t> mLodCount;
        std::optional<float> mFirstLodShare;
        std::optional<float> mLastLodShare;
        std::optional<float> mRandomness;
        std::optional<float> mBigFrondMargin;
        std::optional<std::int32_t> mFewestRows;
        std::optional<std::int32_t> mFewestColumns;
    };

    struct TextureControl
    {
        bool mHasRandomOffset = false;
        float mTwist = 0;
    };

    struct Flares
    {
        float mSectionSpacingExponent = 0;
        std::int32_t mCount = 0;
        float mEvenness = 0;
        float mWidth = 0;
        float mWidthVariance = 0;
        float mExponentAcross = 0;
        float mAmplitude = 0;
        float mAmplitudeVariance = 0;
        float mLength = 0;
        float mLengthVariance = 0;
        float mExponentAlong = 0;
    };

    struct SelfShadow
    {
        std::optional<Vector3> mAxisU;
        std::optional<Vector3> mAxisV;
        std::optional<std::string> mTexture;
    };

    struct TreeFile
    {
        std::optional<TreeProperties> mProperties;
        std::optional<LeafData> mLeaves;
        std::optional<GeneralWind> mWind;

        std::optional<LeafLods> mLeafLods;
        std::optional<LeafLighting> mLeafLighting;
        std::optional<Lod> mLod;
        std::optional<CompositeMap> mCompositeMap;
        std::int32_t mWindLevel = 1;
        std::vector<CollisionObject> mCollisionObjects;
        std::optional<Fronds> mFronds;
        std::vector<TextureControl> mTextureControls;
        std::vector<Flares> mFlares;
        std::int32_t mFlareSeed = 444;
        float mLeafFadeOffset = 0;
        std::optional<SelfShadow> mSelfShadow;
        std::string mUserData;
        std::optional<float> mLeafRustleScale;
        std::optional<float> mLeafRockScale;
        bool mBranchesAboveWindLevelSway = false;

        std::size_t mBytesRead = 0;
    };
}

#endif
