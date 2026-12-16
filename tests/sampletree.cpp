// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sampletree.hpp"

#include <spt/treefile.hpp>

#include <array>
#include <cstdint>

namespace SptTest
{
    namespace
    {
        Spt::Curve makeCurve(float minimum, float maximum, float variance, float startY, float endY)
        {
            const Spt::Vector2 direction{ .mX = 1, .mY = endY - startY };
            return { .mMinimum = minimum,
                .mMaximum = maximum,
                .mVariance = variance,
                .mPoints
                = { { .mPosition = { .mX = 0, .mY = startY }, .mDirection = direction, .mDirectionLength = 0.3f },
                    { .mPosition = { .mX = 1, .mY = endY }, .mDirection = direction, .mDirectionLength = 0.3f } } };
        }

        Spt::Curve makeConstant(float value, float variance = 0)
        {
            return makeCurve(value, value, variance, 1, 1);
        }

        Spt::Level makeLevel(float length, float radius, std::int32_t segmentsAlong, float childrenPerLength)
        {
            Spt::Level level;
            level.mDisturbanceCurve = makeConstant(0, 4);
            level.mGravityCurve = makeConstant(0.2f, 0.05f);
            level.mFlexibilityCurve = makeConstant(0.5f);
            level.mFlexibilityProfileCurve = makeCurve(0, 1, 0, 0, 1);
            level.mLengthCurve = makeConstant(length, length / 10);
            level.mRadiusCurve = makeConstant(radius);
            level.mRadiusProfileCurve = makeCurve(0.1f, 1, 0, 1, 0);
            level.mStartAngleCurve = makeConstant(50, 5);
            level.mGravityProfileCurve = makeCurve(0, 1, 0, 0, 1);
            level.mSegmentsAround = 5;
            level.mSegmentsAlong = segmentsAlong;
            level.mFirstChildPosition = 0.3f;
            level.mLastChildPosition = 1;
            level.mChildrenPerLength = childrenPerLength;
            level.mTilingAround = 2;
            level.mTilingAlong = 3;
            level.mTilingAroundIsAbsolute = true;
            level.mTilingAlongIsAbsolute = false;
            return level;
        }
    }

    Spt::TreeFile makeSampleTree()
    {
        Spt::TreeFile file;
        Spt::TreeProperties& properties = file.mProperties.emplace();
        properties.mFarLodDistance = 1000;
        properties.mNearLodDistance = 100;
        properties.mSeed = 4321;
        properties.mSize = 50;
        properties.mSizeVariance = 5;
        properties.mLevels = { makeLevel(1, 0.04f, 6, 9), makeLevel(0.4f, 0.02f, 4, 12), makeLevel(0.02f, 0, 1, 0) };
        properties.mLevels.front().mStartAngleCurve = makeConstant(0);

        Spt::LeafData& leaves = file.mLeaves.emplace();
        leaves.mBlossomStart = 0.5f;
        leaves.mOrientationLevelsUp = 1;
        leaves.mBlossomShare = 0.5f;
        leaves.mCollisionReach = 0.3f;
        leaves.mCollisionTest = 2;
        leaves.mShadeByDepth = true;
        leaves.mShadingAmount = 0.6f;
        leaves.mMaps.resize(2);
        leaves.mMaps.back().mIsBlossom = true;

        Spt::GeneralWind& wind = file.mWind.emplace();
        wind.mSettings = Spt::Vector2{ .mX = 0.1f, .mY = 0.5f };
        wind.mStrength = 0.3f;

        Spt::LeafLighting& lighting = file.mLeafLighting.emplace();
        lighting.mMethod = 0;
        lighting.mMaterial = std::array<float, 13>{ 1, 1, 1, 0.5f, 0.5f, 0.5f };
        lighting.mDarkestLevel = 0.4f;
        lighting.mStaticMethods = 1;

        Spt::Lod& lod = file.mLod.emplace();
        lod.mChoice = 1;
        lod.mLeafFadeWidth = 0.1f;
        lod.mLeafFadeExponent = 1;
        lod.mLeafLodCount = 3;
        lod.mLeafMergeThreshold = 0.1f;
        lod.mBranchLodCount = 3;
        lod.mFirstBranchLodShare = 1;
        lod.mLastBranchLodShare = 0.3f;
        lod.mBranchRandomness = 0.2f;
        lod.mBigBranchMargin = 0.1f;

        Spt::Fronds& fronds = file.mFronds.emplace();
        fronds.mEnabled = false;
        fronds.mLevel = 1;
        fronds.mType = 1;
        fronds.mBladeCount = 2;
        fronds.mProfileCurve = makeCurve(0, 0.2f, 0, 0, 1);
        fronds.mHalfProfilePoints = 3;
        fronds.mLodCount = 2;
        fronds.mFirstLodShare = 1;
        fronds.mLastLodShare = 0.5f;
        fronds.mRandomness = 0;
        fronds.mBigFrondMargin = 0;
        fronds.mFewestRows = 1;
        fronds.mFewestColumns = 1;

        Spt::SelfShadow& shadow = file.mSelfShadow.emplace();
        shadow.mAxisU = Spt::Vector3{ .mX = 1, .mY = 0, .mZ = 0 };
        shadow.mAxisV = Spt::Vector3{ .mX = 0, .mY = 0, .mZ = 1 };

        const Spt::Flares flares{ .mSectionSpacingExponent = 1 };
        file.mFlares.assign(properties.mLevels.size(), flares);
        file.mFlares.front() = { .mSectionSpacingExponent = 1.5f,
            .mCount = 2,
            .mEvenness = 0.5f,
            .mWidth = 60,
            .mWidthVariance = 10,
            .mExponentAcross = 1,
            .mAmplitude = 0.5f,
            .mAmplitudeVariance = 0.1f,
            .mLength = 0.3f,
            .mLengthVariance = 0.1f,
            .mExponentAlong = 2 };
        file.mTextureControls.assign(properties.mLevels.size(), {});
        return file;
    }
}
