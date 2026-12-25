// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace
{
    using SptTest::OracleCase;

    std::map<std::string, float> describeStartingValues()
    {
        const Spt::TreeFile file;
        const Spt::Level level;
        const Spt::LeafMap map;
        const Spt::FrondTexture frond;
        const Spt::TextureControl control;
        const Spt::Flares flares;
        const Spt::SelfShadow shadow;
        const auto flag = [](bool isOn) { return isOn ? 1.f : 0.f; };
        const auto whole = [](auto value) { return static_cast<float>(value); };

        std::map<std::string, float> values{
            { "2001", file.mProperties.mFarLodDistance },
            { "2003", file.mProperties.mNearLodDistance },
            { "2005", whole(file.mProperties.mSeed) },
            { "2006", file.mProperties.mSize },
            { "2007", file.mProperties.mSizeVariance },
            { "6008", whole(level.mSegmentsAround) },
            { "6009", whole(level.mSegmentsAlong) },
            { "6010", level.mFirstChildPosition },
            { "6011", level.mLastChildPosition },
            { "6012", level.mChildrenPerLength },
            { "6013", level.mTilingAround },
            { "6014", level.mTilingAlong },
            { "6015", flag(level.mTilingAroundIsAbsolute) },
            { "6016", flag(level.mTilingAlongIsAbsolute) },
            { "3000", file.mLeaves.mBlossomStart },
            { "3001", whole(file.mLeaves.mOrientationLevelsUp) },
            { "3002", file.mLeaves.mBlossomShare },
            { "3007", file.mLeaves.mCollisionReach },
            { "3008", whole(file.mLeaves.mCollisionTest) },
            { "3009", flag(file.mLeaves.mShadeByDepth) },
            { "3010", file.mLeaves.mShadingAmount },
            { "4000", flag(map.mIsBlossom) },
            { "4001 0", map.mColour.mX },
            { "4001 1", map.mColour.mY },
            { "4001 2", map.mColour.mZ },
            { "4002", map.mColourVariance },
            { "4004 0", map.mOrigin.mX },
            { "4004 1", map.mOrigin.mY },
            { "4005 0", map.mSize.mX },
            { "4005 1", map.mSize.mY },
            { "4006 0", map.mSizeInTreeWithoutSize.mX },
            { "4006 1", map.mSizeInTreeWithoutSize.mY },
            { "5004 0", file.mWind.mSettings.mX },
            { "5004 1", file.mWind.mSettings.mY },
            { "5005", file.mWind.mStrength },
            { "8004", whole(file.mLeafLighting.mMethod) },
            { "8006", file.mLeafLighting.mDarkestLevel },
            { "8007", whole(file.mLeafLighting.mStaticMethods) },
            { "9002", whole(file.mLod.mChoice) },
            { "9003", file.mLod.mLeafFadeWidth },
            { "9004", file.mLod.mLeafFadeExponent },
            { "9009", file.mLod.mLeafGrowthPerLod },
            { "9007", whole(file.mLod.mBranchLodCount) },
            { "9008", file.mLod.mLastBranchLodShare },
            { "9010", file.mLod.mLeafMergeThreshold },
            { "9011", whole(file.mLod.mLeafLodCount) },
            { "9012", file.mLod.mFirstBranchLodShare },
            { "9013", file.mLod.mBranchRandomness },
            { "9014", file.mLod.mBigBranchMargin },
            { "13002", whole(file.mFronds.mLevel) },
            { "13003", whole(file.mFronds.mType) },
            { "13004", whole(file.mFronds.mBladeCount) },
            { "13006", whole(file.mFronds.mHalfProfilePoints) },
            { "13007", flag(file.mFronds.mEnabled) },
            { "13009", whole(file.mFronds.mLodCount) },
            { "13010", file.mFronds.mFirstLodShare },
            { "13011", file.mFronds.mLastLodShare },
            { "13012", file.mFronds.mRandomness },
            { "13013", file.mFronds.mBigFrondMargin },
            { "14007", whole(file.mFronds.mFewestRows) },
            { "14008", whole(file.mFronds.mFewestColumns) },
            { "14003", frond.mSize },
            { "14004", frond.mSizeFactor },
            { "14005", frond.mLowestOffset },
            { "14006", frond.mHighestOffset },
            { "15002", flag(control.mHasRandomOffset) },
            { "15003", control.mTwist },
            { "16002", flares.mSectionSpacingExponent },
            { "16003", whole(flares.mCount) },
            { "16004", flares.mEvenness },
            { "16005", flares.mWidth },
            { "16006", flares.mWidthVariance },
            { "16007", flares.mExponentAcross },
            { "16008", flares.mAmplitude },
            { "16009", flares.mAmplitudeVariance },
            { "16010", flares.mLength },
            { "16011", flares.mLengthVariance },
            { "16012", flares.mExponentAlong },
            { "18002 0", shadow.mAxisU.mX },
            { "18002 1", shadow.mAxisU.mY },
            { "18002 2", shadow.mAxisU.mZ },
            { "18003 0", shadow.mAxisV.mX },
            { "18003 1", shadow.mAxisV.mY },
            { "18003 2", shadow.mAxisV.mZ },
            { "10006", flag(file.mCompositeMap.mHasFlatBillboard) },
            { "11002", whole(file.mWindLevel) },
            { "16013", whole(file.mFlareSeed) },
            { "16014", file.mLeafFadeOffset },
            { "21000", file.mLeafRustleScale },
            { "21001", file.mLeafRockScale },
        };
        for (std::size_t i = 0; i < file.mLeafLighting.mMaterial.size(); ++i)
            values.emplace("8005 " + std::to_string(i), file.mLeafLighting.mMaterial.at(i));
        return values;
    }

    // Kept by the games without any effect on a tree (docs/spec/spt-format.md)
    bool isLeftOutByTheLibrary(const OracleCase& oracle)
    {
        static const std::set<std::string> tags{ "5002", "8002", "8003", "8008", "8009", "10007", "18004" };
        const std::string& tag = oracle.at("tag");
        const bool isUnusedZ
            = (tag == "4004" || tag == "4005" || tag == "4006" || tag == "5004") && oracle.at("part") == "2";
        return isUnusedZ || tags.contains(tag);
    }

    TEST(StartingValues, AreTheGames)
    {
        const std::map<std::string, float> values = describeStartingValues();
        for (const std::string_view name : { "spt-starting-values", "spt-fo3-starting-values" })
        {
            std::set<std::string> compared;
            for (const OracleCase& oracle : SptTest::readOracle(name))
            {
                if (oracle.at("kept") == "0" || isLeftOutByTheLibrary(oracle))
                    continue;
                const std::string& part = oracle.at("part");
                const std::string field = part.empty() ? oracle.at("tag") : oracle.at("tag") + " " + part;
                SCOPED_TRACE(field);
                ASSERT_TRUE(values.contains(field));
                EXPECT_EQ(values.at(field), SptTest::number(oracle, "starts_as"));
                compared.insert(field);
            }
            EXPECT_EQ(compared.size(), values.size());
        }
    }
}
