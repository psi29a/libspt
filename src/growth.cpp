// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "growth.hpp"

#include "arithmetic.hpp"
#include "branch.hpp"
#include "branchgeometry.hpp"
#include "colour.hpp"
#include "curvetable.hpp"
#include "flareshape.hpp"
#include "levelvalues.hpp"
#include "randomgenerator.hpp"
#include "seed.hpp"
#include "tags.hpp"

#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Spt
{
    namespace
    {
        // Values of the tag 3008
        constexpr std::int32_t sAgainstSameBranch = 1;
        constexpr std::int32_t sAgainstAll = 2;

        const std::vector<Level>& getLevels(const TreeFile& file)
        {
            constexpr std::size_t mostLevels = 32;
            const std::vector<Level>& levels = file.mProperties.mLevels;
            if (levels.size() < 2 || levels.size() > mostLevels)
                throw GrowthError("a tree needs a trunk, a leaf level and at most 30 levels between them");
            return levels;
        }

        void requireUsableCurves(const TreeFile& file)
        {
            for (const Level& level : file.mProperties.mLevels)
            {
                requireUsablePoints(level.mDisturbanceCurve, DisturbanceCurve);
                requireUsablePoints(level.mGravityCurve, GravityCurve);
                requireUsablePoints(level.mFlexibilityCurve, FlexibilityCurve);
                requireUsablePoints(level.mFlexibilityProfileCurve, FlexibilityProfileCurve);
                requireUsablePoints(level.mLengthCurve, LengthCurve);
                requireUsablePoints(level.mRadiusCurve, RadiusCurve);
                requireUsablePoints(level.mRadiusProfileCurve, RadiusProfileCurve);
                requireUsablePoints(level.mStartAngleCurve, StartAngleCurve);
                requireUsablePoints(level.mGravityProfileCurve, GravityProfileCurve);
            }
        }

        template <class Real>
        std::vector<BranchLevel<Real>> makeBranchLevels(const TreeFile& file, SharedCurves<Real>& sharedCurves)
        {
            const std::size_t count = getLevels(file).size() - 1;
            std::vector<BranchLevel<Real>> levels;
            levels.reserve(count);
            for (std::size_t i = 0; i < count; ++i)
                levels.emplace_back(file, i, sharedCurves);
            return levels;
        }

        template <class Real>
        void bendTowardGravity(Matrix3& frame, float gravity, float profile)
        {
            constexpr Vector3 down{ .mX = 0, .mY = 0, .mZ = -1 };
            constexpr float perRightAngle = 0.011111111380159855f;
            const Vector3 direction = directionOf<Real>(frame);
            const double fromDown = std::acos(std::clamp(static_cast<double>(dot<Real>(direction, down)), -1.0, 1.0));
            const float degrees = rounded(fromDown) * sDegreesPerRadian;
            const float fromHorizontal = std::abs(90.f - degrees);
            const float upright = rounded(Real(1) - Real(fromHorizontal) * Real(perRightAngle));
            const Vector3 axis = cross<Real>(direction, down);
            if constexpr (sIsFallout3<Real>)
            {
                const float angle = upright * (((2.f * (profile - 0.5f)) * -1.f * gravity) * degrees);
                const float lengthSquared = (axis.mY * axis.mY + axis.mX * axis.mX) + axis.mZ * axis.mZ;
                frame = multiplied<Real>(frame, rotationAbout<Real>(scaledToLength1(axis, lengthSquared), angle));
            }
            else
            {
                const float strength = rounded(-2 * (Real(profile) - Real(0.5)));
                const float angle = rounded(((Real(strength) * Real(gravity)) * Real(degrees)) * Real(upright));
                frame = multiplied<Real>(frame, rotationAbout<Real>(normalised<Real>(axis), angle));
            }
        }

        template <class Real>
        SineCosine firstTurnInLoop(float degrees)
        {
            if constexpr (sIsFallout3<Real>)
                return SineCosine(static_cast<double>(degrees) / static_cast<double>(sDegreesPerRadian));
            else
                return sineCosineOfDegrees(degrees);
        }
    }

    template <class Real>
    Growth<Real>::Growth(const TreeFile& file, const GrowthSettings& settings)
        : Growth(file, settings, SharedCurves<Real>())
    {
    }

    template <class Real>
    Growth<Real>::Growth(const TreeFile& file, const GrowthSettings& settings, SharedCurves<Real> sharedCurves)
        : mFile(file)
        , mSettings(settings)
        , mSeed(chooseSeed(file, settings))
        , mLevels(makeBranchLevels<Real>(file, sharedCurves))
        , mLeafLevel(getLevels(file).back(), sharedCurves)
        , mLeafMaps(file)
        , mRandom(settings.mGame)
        , mNextWindMatrixInput(mSeed)
    {
    }

    template <class Real>
    void Growth<Real>::grow()
    {
        requireUsableCurves(mFile);
        const float size = mFile.mProperties.mSize;
        const float variance = mFile.mProperties.mSizeVariance;
        mRandom.seed(mSeed);
        mSize = mRandom.drawBetween(size - variance, size + variance);
        mRandom.seed(mSeed);
        BranchStart trunk;
        trunk.mSeed = mSeed;
        trunk.mWindMatrixInput = mSeed;
        growBranch(trunk);
    }

    template <class Real>
    bool Growth<Real>::isFrondLevel(std::size_t level) const
    {
        return mFile.mFronds.mEnabled && std::cmp_greater_equal(level, mFile.mFronds.mLevel);
    }

    template <class Real>
    float Growth<Real>::sectionWindWeight(const Branch& branch, float flexibility, float x) const
    {
        if (std::cmp_less(branch.mStart.mLevel, mFile.mWindLevel))
            return 1;
        if (std::cmp_equal(branch.mStart.mLevel, mFile.mWindLevel))
            return rounded(Real(1) - Real(flexibility) * Real(x));
        if (!mFile.mBranchesAboveWindLevelSway)
            return 0;
        const float weight = branch.mStart.mWindWeight;
        return rounded(Real(weight) + (Real(0) - Real(weight)) * Real(flexibility));
    }

    template <class Real>
    void Growth<Real>::growBranch(const BranchStart& start)
    {
        const BranchLevel<Real>& level = mLevels[start.mLevel];
        if (level.mSegmentsAround < 0)
            throw GrowthError("a branch level has a negative number of segments around");
        const std::size_t ringSize = static_cast<std::size_t>(level.mSegmentsAround) + 1;
        const std::size_t sectionCount
            = level.mSegmentsAlong > 0 ? static_cast<std::size_t>(level.mSegmentsAlong) + 1 : 0;
        const std::size_t free = mSettings.mLimits.mVertices - mVertexCount;
        if (sectionCount > free / ringSize || mBranches.size() >= mSettings.mLimits.mVertices)
            throw GrowthError("the tree has more vertices than the limit");
        const bool isFrond = isFrondLevel(start.mLevel);
        if (isFrond)
        {
            if (sectionCount > mSettings.mLimits.mVertices - mFrondSectionCount)
                throw GrowthError("the fronds have more cross-sections than the limit");
            mFrondSectionCount += sectionCount;
        }

        const std::size_t index = mBranches.size();
        {
            Branch branch{ .mStart = start, .mSections = std::pmr::vector<CrossSection>(&mSectionMemory) };
            branch.mIsFrond = isFrond;
            branch.mWindMatrixInput = start.mWindMatrixInput;
            if (std::cmp_equal(start.mLevel, mFile.mWindLevel))
            {
                branch.mWindMatrixInput = mNextWindMatrixInput;
                mNextWindMatrixInput = wrappingSum(mNextWindMatrixInput, 1);
            }
            growSections(branch);
            if (!isFrond)
            {
                branch.mFirstVertex = static_cast<std::uint32_t>(mVertexCount);
                mVertexCount += branch.mSections.size() * ringSize;
            }
            mBranches.push_back(std::move(branch));
        }
        if (mBranches[index].mSections.empty())
            return;
        if (mBranches[index].mIsFrond)
            addGuide(index);

        const std::int32_t childCount = countChildren(mBranches[index]);
        if (start.mLevel + 1 < mLevels.size())
            growChildBranches(index, childCount);
        else if (!mFile.mLeafLods.has_value())
            growLeaves(index, childCount);
    }

    template <class Real>
    Geometry Growth<Real>::makeBranchGeometry() const
    {
        Geometry geometry;
        geometry.mPositions.reserve(mVertexCount);
        geometry.mNormals.reserve(mVertexCount);
        geometry.mTangents.reserve(mVertexCount);
        geometry.mBinormals.reserve(mVertexCount);
        geometry.mTextureCoordinates.reserve(mVertexCount);
        geometry.mColours.reserve(mVertexCount);
        geometry.mWindWeights.reserve(mVertexCount);
        geometry.mWindMatrixInputs.reserve(mVertexCount);
        FlareRandom flareRandom(mFile.mFlareSeed);
        for (const Branch& branch : mBranches)
        {
            if (branch.mIsFrond)
                continue;
            const BranchLevel<Real>& level = getLevel(branch);
            const FlareShape<Real> flares(level.mFlares, flareRandom);
            const bool isAboveWindLevel = std::cmp_greater(branch.mStart.mLevel, mFile.mWindLevel);
            const BranchSurface surface{ .mTreeSize = mSize,
                .mDimming = mSettings.mBranchDimming,
                .mUsesWindWeightOfStart = isAboveWindLevel && !mFile.mBranchesAboveWindLevelSway };
            addBranchVertices(branch, level, flares, surface, geometry);
        }
        return geometry;
    }

    template <class Real>
    void Growth<Real>::growSections(Branch& branch)
    {
        const BranchLevel<Real>& level = mLevels[branch.mStart.mLevel];
        const BranchStart& start = branch.mStart;
        const float x = start.mX;
        branch.mLength = level.mLength.read(x, mRandom) * mSize;
        branch.mRotation = mRandom.drawBetween(-180, 180);
        const float startAngle = level.mStartAngle.read(x, mRandom);
        const float gravity = level.mGravity.read(x, mRandom);
        branch.mRadius = level.mRadius.read(x, mRandom) * mSize;
        branch.mRadiusBeforeCheck = branch.mRadius;
        const float flexibility = level.mFlexibility.read(x, mRandom);
        const float baseProfile = level.mRadiusProfile.read(0, mRandom);

        constexpr float mostOfParentRadius = 0.85f;
        const Real mostRadius = Real(start.mParentRadius) * Real(mostOfParentRadius);
        if (start.mParentRadius > 0 && Real(baseProfile * branch.mRadius) > mostRadius)
            branch.mRadius = rounded(mostRadius);

        const float startSpread1 = level.mDisturbance.readSpread(0, mRandom);
        const float startSpread2 = level.mDisturbance.readSpread(0, mRandom);
        Matrix3 frame = multiplied<Real>(
            rotationAbout<Real>(applied<Real>(start.mFrame, start.mAxis), branch.mRotation), start.mFrame);
        frame = multiplied<Real>(
            turn(sineCosineOfDegrees(startSpread2 + startAngle), sineCosineOfDegrees(startSpread1)), frame);

        if (level.mSegmentsAlong <= 0)
            return;
        const auto segments = static_cast<std::size_t>(level.mSegmentsAlong);
        branch.mSections.reserve(segments + 1);
        for (std::size_t i = 0; i <= segments; ++i)
        {
            CrossSection section;
            if (i > 0)
                section.mX = power(
                    static_cast<float>(i) / static_cast<float>(segments), level.mFlares.mSectionSpacingExponent);
            section.mRadius = level.mRadiusProfile.read(section.mX, mRandom) * branch.mRadius;
            const float sectionFlexibility = level.mFlexibilityProfile.read(section.mX, mRandom) * flexibility;
            bendTowardGravity<Real>(frame, gravity, level.mGravityProfile.read(section.mX, mRandom));
            section.mPosition = start.mPosition;
            if (i > 0)
            {
                const CrossSection& previous = branch.mSections.back();
                const float step = rounded(Real(section.mX) * Real(branch.mLength) - Real(previous.mDistance));
                const float spread1 = level.mDisturbance.readSpread(section.mX, mRandom);
                const float spread2 = level.mDisturbance.readSpread(section.mX, mRandom);
                frame = multiplied<Real>(turn(firstTurnInLoop<Real>(spread2), sineCosineOfDegrees(spread1)), frame);
                section.mPosition = previous.mPosition + previous.mDirection * step;
                section.mDistance = previous.mDistance + step;
            }
            section.mFrame = frame;
            section.mDirection = directionOf<Real>(frame);
            section.mWindWeight = sectionWindWeight(branch, sectionFlexibility, section.mX);
            branch.mSections.push_back(section);
        }
    }

    template <class Real>
    std::int32_t Growth<Real>::countChildren(const Branch& branch) const
    {
        return truncated(Real(mLevels[branch.mStart.mLevel].mChildrenPerLength) / Real(mSize) * Real(branch.mLength));
    }

    template <class Real>
    typename Growth<Real>::PlaceOnBranch Growth<Real>::findPlace(const Branch& branch, float position) const
    {
        const float distance = position * branch.mLength;
        std::size_t next = 1;
        while (next < branch.mSections.size() && !(branch.mSections[next].mDistance > distance))
            ++next;
        if (next == branch.mSections.size())
            next = 1;
        const CrossSection& before = branch.mSections[next - 1];
        const CrossSection& after = branch.mSections[next];
        const float fraction
            = rounded((Real(distance) - Real(before.mDistance)) / (Real(after.mDistance) - Real(before.mDistance)));
        const bool usesSectionWeights
            = std::cmp_equal(branch.mStart.mLevel, mFile.mWindLevel) || mFile.mBranchesAboveWindLevelSway;
        return { .mPosition = (after.mPosition - before.mPosition) * fraction + before.mPosition,
            .mFrame = before.mFrame,
            .mAxis = before.mDirection,
            .mRadius = interpolated<Real>(before.mRadius, after.mRadius, fraction),
            .mWindWeight = usesSectionWeights ? interpolated<Real>(before.mWindWeight, after.mWindWeight, fraction)
                                              : branch.mStart.mWindWeight };
    }

    namespace
    {
        template <class Real>
        float positionOnLevel(const BranchLevel<Real>& level, float position)
        {
            const float first = level.mFirstChildPosition;
            const float last = level.mLastChildPosition;
            if (first == last)
                return 1;
            return rounded((Real(position) - Real(first)) / (Real(last) - Real(first)));
        }

        template <class Real>
        float leafDistance(float length, std::int32_t segmentsAlong)
        {
            return rounded(std::max(static_cast<Real>(0.01), Real(length) / static_cast<Real>(segmentsAlong)));
        }
    }

    template <class Real>
    float Growth<Real>::depthAt(const BranchStart& branch, float x) const
    {
        return rounded((Real(1) - Real(branch.mDepth)) * Real(x) + Real(branch.mDepth));
    }

    template <class Real>
    void Growth<Real>::growChildBranches(std::size_t branchIndex, std::int32_t count)
    {
        constexpr float lowestFirst = 0.85f;
        constexpr float highestFirst = 0.95f;
        const BranchLevel<Real>& level = mLevels[mBranches[branchIndex].mStart.mLevel];
        const float first = level.mFirstChildPosition;
        const float last = level.mLastChildPosition;
        const auto along = [&](float share) { return rounded((Real(last) - Real(first)) * Real(share) + Real(first)); };
        std::int32_t seed = mBranches[branchIndex].mStart.mSeed;
        for (std::int32_t i = 0; i < count; ++i)
        {
            const Branch& parent = mBranches[branchIndex];
            seed = wrappingSum(seed, 3);
            mRandom.seed(seed);
            const float position = i == 0 ? mRandom.drawBetween(along(lowestFirst), along(highestFirst))
                                          : mRandom.drawBetween(first, last);
            mRandom.seed(seed);
            mRandom.drawBetween(0, 100);

            const PlaceOnBranch place = findPlace(parent, position);
            BranchStart start;
            start.mLevel = parent.mStart.mLevel + 1;
            start.mSeed = seed;
            start.mX = positionOnLevel(level, position);
            start.mPosition = place.mPosition;
            start.mFrame = place.mFrame;
            start.mAxis = place.mAxis;
            start.mParentRadius = place.mRadius;
            start.mWindWeight = place.mWindWeight;
            const float factor = parent.mStart.mPositionFactor;
            start.mPositionFactor = rounded(Real(factor) + (Real(1) - Real(factor)) * Real(start.mX));
            if (parent.mStart.mLevel == 0)
                start.mPositionFactor *= start.mPositionFactor;
            start.mDepth = depthAt(parent.mStart, start.mX);
            start.mWindMatrixInput = parent.mWindMatrixInput;
            start.mParent = branchIndex;
            growBranch(start);
        }
    }

    template <class Real>
    void Growth<Real>::growLeaves(std::size_t branchIndex, std::int32_t count)
    {
        if (count <= 0)
            return;
        if (std::cmp_greater(count, mSettings.mLimits.mTriedLeaves - mTriedLeafCount))
            throw GrowthError("the tree tries more leaves than the limit");
        mTriedLeafCount += static_cast<std::size_t>(count);
        if (mFile.mLeaves.mCollisionTest == sAgainstSameBranch)
            mObstaclesByX.clear();
        for (std::int32_t i = 0; i < count; ++i)
            growLeaf(branchIndex);
    }

    template <class Real>
    void Growth<Real>::growLeaf(std::size_t branchIndex)
    {
        const Branch& branch = mBranches[branchIndex];
        const BranchLevel<Real>& level = mLevels[branch.mStart.mLevel];
        const float position = mRandom.drawBetween(level.mFirstChildPosition, level.mLastChildPosition);
        const float x = positionOnLevel(level, position);
        const float reading = mLeafLevel.mDistance.read(x, mRandom);
        const float rotation = mRandom.drawBetween(-180, 180);

        const bool usesOwnX = mFile.mLeaves.mOrientationLevelsUp != 0;
        const std::optional<std::int32_t> mapEntry = mLeafMaps.pickEntry(usesOwnX ? x : branch.mStart.mX, mRandom);
        if (!mapEntry.has_value())
            return;

        const PlaceOnBranch place = findPlace(branch, position);
        const float distance = leafDistance<Real>(reading * mSize, mLeafLevel.mSegmentsAlong);
        static const SineCosine tilt = sineCosineOfDegrees(60);
        const Matrix3 tilted{ tilt.mCosine, 0, -tilt.mSine, 0, 1, 0, tilt.mSine, 0, tilt.mCosine };
        const Matrix3 frame = multiplied<Real>(tilted,
            multiplied<Real>(rotationAbout<Real>(applied<Real>(place.mFrame, place.mAxis), rotation), place.mFrame));
        const Vector3 centre = place.mPosition + directionOf<Real>(frame) * distance;
        if (collides(centre, *mapEntry))
            return;
        if (mLeaves.size() >= mSettings.mLimits.mLeaves)
            throw GrowthError("the tree has more leaves than the limit");

        const LeafMap& map = mLeafMaps.getMap(*mapEntry);
        GrownLeaf leaf;
        leaf.mLeaf.mCentre = centre;
        leaf.mLeaf.mMapEntry = *mapEntry;
        leaf.mLeaf.mTextureMapEntry = *mapEntry;
        leaf.mLeaf.mGroup = std::max(truncated(mRandom.drawBetween(0, 10000)), 0) % mSettings.mLeafGroupCount;
        leaf.mShade = static_cast<std::uint8_t>(truncated(Real(shadeOf(branch, x)) * Real(255)));
        leaf.mLeaf.mNormal = leafNormal(branchIndex, centre, place.mPosition, map.mColourVariance);
        const float variance = mRandom.drawBetween(-map.mColourVariance, map.mColourVariance);
        leaf.mLeaf.mColour
            = packShadedColour(map.mColour + Vector3{ .mX = variance, .mY = variance, .mZ = variance }, leaf.mShade);
        leaf.mLeaf.mWindWeight = place.mWindWeight;
        leaf.mLeaf.mWindMatrixInput = branch.mWindMatrixInput;
        mLeaves.push_back(leaf);
        rememberForCollision(centre);
    }

    template <class Real>
    void Growth<Real>::rememberForCollision(const Vector3& centre)
    {
        const std::int32_t test = mFile.mLeaves.mCollisionTest;
        const bool isTested = test == sAgainstSameBranch || test == sAgainstAll;
        if (!isTested || std::isnan(centre.mX))
            return;
        mObstaclesByX.insert(std::ranges::upper_bound(mObstaclesByX, centre.mX, {}, &Vector3::mX), centre);
    }

    template <class Real>
    bool Growth<Real>::collides(const Vector3& centre, std::int32_t mapEntry) const
    {
        if (mObstaclesByX.empty())
            return false;
        const float reach = mFile.mLeaves.mCollisionReach * mLeafMaps.getLargerSize(mapEntry);
        const auto startsBefore = [&](float other, float own) { return Real(other) - Real(reach) < Real(own); };
        const auto endsAfter = [&](float other, float own) { return Real(own) < Real(other) + Real(reach); };
        const auto isNear = [&](float other, float own) { return startsBefore(other, own) && endsAfter(other, own); };
        const auto firstNear = std::ranges::partition_point(
            mObstaclesByX, [&](const Vector3& other) { return !endsAfter(other.mX, centre.mX); });
        for (auto other = firstNear; other != mObstaclesByX.end() && startsBefore(other->mX, centre.mX); ++other)
            if (isNear(other->mY, centre.mY) && isNear(other->mZ, centre.mZ))
                return true;
        return false;
    }

    template <class Real>
    float Growth<Real>::shadeOf(const Branch& branch, float x) const
    {
        if (!mFile.mLeaves.mShadeByDepth)
            return 1;
        const float depth = depthAt(branch.mStart, x);
        const float cubed = rounded(Real(depth) * Real(depth) * Real(depth));
        const float lightest = 1 - mFile.mLeaves.mShadingAmount;
        return rounded(Real(cubed) + Real(lightest) * (Real(1) - Real(cubed)));
    }

    template <class Real>
    Vector3 Growth<Real>::leafNormal(
        std::size_t branchIndex, const Vector3& centre, const Vector3& place, float variance) const
    {
        const std::int32_t levelsUp = mFile.mLeaves.mOrientationLevelsUp;
        std::size_t origin = branchIndex;
        for (std::int32_t i = 0; i < levelsUp; ++i)
        {
            const std::optional<std::size_t>& parent = mBranches[origin].mStart.mParent;
            if (!parent.has_value())
            {
                origin = branchIndex;
                break;
            }
            origin = *parent;
        }
        const Vector3 outward = normalised<Real>(centre - place);
        Vector3 normal = normalised<Real>(centre - mBranches[origin].mSections.front().mPosition);
        if (!(static_cast<double>(approximateSquareRoot(dot<Real>(outward, outward))) < 0.0001))
            normal = normal + (outward - normal) * variance;
        return normalised<Real>(normal);
    }

    template <class Real>
    void Growth<Real>::addGuide(std::size_t branchIndex)
    {
        const Branch& branch = mBranches[branchIndex];
        Guide guide;
        guide.mBranch = branchIndex;
        for (std::size_t i = 1; i < branch.mSections.size(); ++i)
            guide.mLength
                += approximateDistance<Real>(branch.mSections[i - 1].mPosition, branch.mSections[i].mPosition);
        const std::vector<FrondTexture>& textures = mFile.mFronds.mTextures;
        if (textures.empty())
        {
            guide.mSize = guide.mLength * 0.5f;
        }
        else
        {
            const auto number = static_cast<std::size_t>(std::max(truncated(mRandom.drawBetween(0, 100000)), 0));
            guide.mTexture = number % textures.size();
            const FrondTexture& texture = textures[guide.mTexture];
            guide.mSize = rounded(Real(texture.mSize) * Real(guide.mLength) * Real(0.5));
            guide.mSize = texture.mSizeFactor * guide.mSize;
            guide.mOffset = mRandom.drawBetween(texture.mLowestOffset, texture.mHighestOffset);
            if (mGuides.size() % 2 == 0)
                guide.mOffset = -guide.mOffset;
        }
        guide.mWeight = branch.mRadius * guide.mLength;
        mGuides.push_back(guide);
    }

    template class Growth<float>;
    template class Growth<double>;
}
