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
        std::int32_t mSegmentsAround = 6;
        std::int32_t mSegmentsAlong = 3;
        float mFirstChildPosition = 0.3f;
        float mLastChildPosition = 1;
        float mChildrenPerLength = 0.3f;
        float mTilingAround = 1;
        float mTilingAlong = 1;
        bool mTilingAroundIsAbsolute = true;
        bool mTilingAlongIsAbsolute = false;
    };

    struct TreeProperties
    {
        static constexpr std::int32_t sStartingSeed = 1200;

        std::string mBranchTexture;
        float mFarLodDistance = 1100;
        float mNearLodDistance = 100;
        std::int32_t mSeed = sStartingSeed;
        float mSize = 50;
        float mSizeVariance = 0;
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
        Vector2 mSizeInTreeWithoutSize{ .mX = 10, .mY = 10 };
    };

    struct LeafData
    {
        float mBlossomStart = 0.75f;
        std::int32_t mOrientationLevelsUp = 1;
        float mBlossomShare = 0.8f;
        float mCollisionReach = 0.5f;
        std::int32_t mCollisionTest = 2;
        bool mShadeByDepth = true;
        float mShadingAmount = 1;
        std::vector<LeafMap> mMaps;
    };

    struct GeneralWind
    {
        Vector2 mSettings{ .mX = 0.5f, .mY = 0.5f };
        float mStrength = 0.25f;
    };

    struct LeafCard
    {
        std::array<std::uint8_t, 4> mColour{ 255, 255, 255, 255 };
        std::uint8_t mGroup = 0;
        std::uint8_t mShade = 0;
        Vector3 mNormal;
        std::uint8_t mMapEntry = 0;
        float mWindWeight = 0;
        std::int32_t mWindMatrixInput = 0;
        Vector3 mCentre;
    };

    using LeafCards = std::vector<LeafCard>;

    struct LeafLighting
    {
        std::int32_t mMethod = 0;
        std::array<float, 13> mMaterial{ 1, 1, 1, 0.5f, 0.5f, 0.5f };
        float mDarkestLevel = 0.5f;
        std::int32_t mStaticMethods = 0;
    };

    struct Lod
    {
        std::int32_t mChoice = 1;
        float mLeafFadeWidth = 0.07f;
        float mLeafFadeExponent = 0.7f;
        float mLeafGrowthPerLod = 0.5f;
        std::int32_t mLeafLodCount = 4;
        float mLeafMergeThreshold = 0.3f;
        std::int32_t mBranchLodCount = 6;
        float mFirstBranchLodShare = 1;
        float mLastBranchLodShare = 0.5f;
        float mBranchRandomness = 0;
        float mBigBranchMargin = 0.05f;
    };

    using Quad = std::array<Vector2, 4>;

    struct CompositeMap
    {
        std::vector<Quad> mLeafQuads;
        std::vector<Quad> mBillboardQuads;
        bool mHasFlatBillboard = false;
        std::vector<Quad> mFrondQuads;
        std::string mTexture;
        std::optional<Quad> mSelfShadowQuad;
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
        std::int32_t mLevel = 1;
        std::int32_t mType = 1;
        std::int32_t mBladeCount = 2;
        Curve mProfileCurve{ .mMinimum = 0,
            .mMaximum = 1,
            .mVariance = 0,
            .mPoints = { { .mPosition = { .mX = 0, .mY = 0.00138887f },
                             .mDirection = { .mX = 0.337009f, .mY = 0.941501f },
                             .mDirectionLength = 0.132767f },
                { .mPosition = { .mX = 0.493215f, .mY = 0.998903f },
                    .mDirection = { .mX = 1, .mY = 0.00102074f },
                    .mDirectionLength = 0.23702f },
                { .mPosition = { .mX = 1, .mY = -6.24607e-08f },
                    .mDirection = { .mX = 0.307222f, .mY = -0.951638f },
                    .mDirectionLength = 0.126974f } } };
        std::int32_t mHalfProfilePoints = 4;
        bool mEnabled = false;
        std::vector<FrondTexture> mTextures;
        std::int32_t mLodCount = 4;
        float mFirstLodShare = 1;
        float mLastLodShare = 0;
        float mRandomness = 0;
        float mBigFrondMargin = 0.05f;
        std::int32_t mFewestRows = 2;
        std::int32_t mFewestColumns = 1;
    };

    struct TextureControl
    {
        bool mHasRandomOffset = false;
        float mTwist = 0;
    };

    struct Flares
    {
        float mSectionSpacingExponent = 1;
        std::int32_t mCount = 0;
        float mEvenness = 1;
        float mWidth = 30;
        float mWidthVariance = 10;
        float mExponentAcross = 1;
        float mAmplitude = 0.5f;
        float mAmplitudeVariance = 0.25f;
        float mLength = 0.3f;
        float mLengthVariance = 0.1f;
        float mExponentAlong = 1;
    };

    struct SelfShadow
    {
        Vector3 mAxisU;
        Vector3 mAxisV;
        std::string mTexture;
    };

    struct TreeFile
    {
        TreeProperties mProperties;
        LeafData mLeaves;
        GeneralWind mWind;

        std::optional<std::vector<LeafCards>> mLeafLods;
        LeafLighting mLeafLighting;
        Lod mLod;
        CompositeMap mCompositeMap;
        std::int32_t mWindLevel = 1;
        std::vector<CollisionObject> mCollisionObjects;
        Fronds mFronds;
        std::vector<TextureControl> mTextureControls;
        std::vector<Flares> mFlares;
        std::int32_t mFlareSeed = 444;
        float mLeafFadeOffset = 0;
        std::optional<SelfShadow> mSelfShadow;
        std::string mUserData;
        float mLeafRustleScale = 1;
        float mLeafRockScale = 1;
        bool mBranchesAboveWindLevelSway = false;

        std::size_t mBytesRead = 0;
    };
}

#endif
