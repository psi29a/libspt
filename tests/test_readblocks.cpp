// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "require.hpp"
#include "sptwriter.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <variant>
#include <vector>

namespace
{
    using Spt::ReadError;
    using Spt::readTree;
    using Spt::TreeFile;
    using SptTest::headerWithLevels;
    using SptTest::require;
    using SptTest::SptWriter;

    constexpr std::int32_t sLevelCount = 2;

    SptWriter fileWith(const SptWriter& blocks)
    {
        return headerWithLevels(sLevelCount).append(blocks);
    }

    TreeFile readBlocks(const SptWriter& blocks)
    {
        const SptWriter file = fileWith(blocks);
        TreeFile tree = readTree(file.data());
        EXPECT_EQ(tree.mBytesRead, file.size());
        return tree;
    }

    void expectRefused(const SptWriter& blocks)
    {
        EXPECT_THROW(readTree(fileWith(blocks).data()), ReadError);
    }

    void expectStopsAt(const SptWriter& readBlocks, const SptWriter& ignored)
    {
        const std::size_t stop = fileWith(readBlocks).size();
        EXPECT_EQ(readTree(fileWith(SptWriter(readBlocks).append(ignored)).data()).mBytesRead, stop);
    }

    SptWriter reals(std::int32_t tag, int count)
    {
        SptWriter values;
        values.number(tag);
        for (int i = 0; i < count; ++i)
            values.real(static_cast<float>(i + 1));
        return values;
    }

    SptWriter leafLods(std::int32_t count)
    {
        SptWriter block;
        block.number(7000).number(count).number(7002);
        block.number(7004).number(7006).byte(1).byte(2).byte(3).byte(4).number(-1);
        block.number(7007).byte(5).number(7008).byte(6).number(7010).vector(1, 2, 3).number(7011).byte(7);
        block.number(7012).byte(51).number(7013).number(8).number(7015).vector(4, 5, 6).number(7016).real(1);
        return block.number(7005).number(7004).number(7007).byte(9).number(7005).number(7003).number(7001);
    }

    SptWriter lighting()
    {
        SptWriter block;
        block.number(8000).number(8002).number(1).append(reals(8003, 13)).number(8004).number(2);
        block.append(reals(8005, 13)).number(8006).real(0.25f).number(8007).number(3).number(8008).number(1);
        return block.append(reals(8009, 13)).number(8001);
    }

    SptWriter lod()
    {
        SptWriter block;
        block.number(9000).number(9002).number(1).number(9003).real(0.1f).number(9004).real(2).number(9009).real(0.75f);
        block.number(9005).number(9007).number(6).number(9008).real(0.2f).number(9010).real(0).number(9011).number(4);
        block.number(9012).real(0.9f).number(9013).real(0.3f).number(9014).real(0.4f).number(9006);
        return block.number(9001);
    }

    SptWriter quads(std::int32_t tag, std::int32_t count)
    {
        SptWriter list;
        list.number(tag).number(count);
        for (std::int32_t i = 0; i < count; ++i)
            for (int k = 0; k < 8; ++k)
                list.real(static_cast<float>(10 * i + k));
        return list;
    }

    SptWriter compositeMap()
    {
        SptWriter block;
        block.number(10000).append(quads(10002, 2)).append(quads(10003, 1)).append(quads(10004, 1));
        return block.number(10005).string("map").number(10006).byte(1).number(10007).byte(1).number(10001);
    }

    SptWriter wind()
    {
        return SptWriter().number(11000).number(11002).number(2).number(11001);
    }

    SptWriter collisionObjects()
    {
        SptWriter block;
        block.number(12000).number(12002).vector(1, 2, 3).real(4).number(12003).vector(5, 6, 7).real(8).real(9);
        return block.number(12004)
            .vector(10, 11, 12)
            .vector(13, 14, 15)
            .number(12002)
            .vector(0, 0, 0)
            .real(1)
            .number(12001);
    }

    SptWriter fronds()
    {
        SptWriter block;
        block.number(13000).number(13002).number(1).number(13003).number(1).number(13004).number(3);
        block.number(13005).string("BezierSpline 1 2 3 { 1 0 0 0 0 0 }").number(13006).number(4).number(13007).byte(1);
        block.number(13008).number(2);
        block.number(14000).number(14002).string("frond").number(14003).real(1).number(14004).real(2);
        block.number(14005).real(3).number(14006).real(4).number(14001);
        block.number(-1).number(14002).string("plain").number(14001);
        block.number(13009).number(5).number(13010).real(0.1f).number(13011).real(0.2f).number(13012).real(0.3f);
        return block.number(13013).real(0.4f).number(14007).number(6).number(14008).number(7).number(13001);
    }

    SptWriter textureControls(int count)
    {
        SptWriter block;
        block.number(15000);
        for (int i = 0; i < count; ++i)
            block.number(15002).byte(1).number(15003).real(static_cast<float>(i) + 0.5f);
        return block.number(15001);
    }

    SptWriter flares(int count)
    {
        SptWriter block;
        block.number(16000);
        for (int i = 0; i < count; ++i)
        {
            block.number(16002).real(2).number(16003).number(3);
            for (std::int32_t tag = 16004; tag <= 16012; ++tag)
                block.number(tag).real(static_cast<float>(tag - 16000));
        }
        return block.number(16001);
    }

    SptWriter selfShadow()
    {
        SptWriter block;
        block.number(18000).number(18002).vector(1, 2, 3).number(18003).vector(4, 5, 6).number(18004).vector(7, 8, 9);
        return block.number(18005).string("shadow").number(18001);
    }

    SptWriter userData()
    {
        return SptWriter().number(19000).number(19002).string("~CF2").number(19001);
    }

    SptWriter globalCompositeMap()
    {
        SptWriter block;
        block.number(20000).number(20002).string("global").number(20003).byte(0).number(20004).byte(0);
        return block.append(reals(20005, 8)).number(20001);
    }

    std::vector<SptWriter> everyBlock()
    {
        return { leafLods(1), lighting(), lod(), wind(), compositeMap(), collisionObjects(), fronds(),
            textureControls(sLevelCount), flares(sLevelCount), SptWriter().number(16013).number(5),
            SptWriter().number(16014).real(0.05f), selfShadow(), userData(), globalCompositeMap(),
            SptWriter().number(21000).real(0.6f), SptWriter().number(21001).real(0.7f),
            SptWriter().number(22000).byte(1) };
    }

    TEST(ReadBlocks, LeafLods)
    {
        const TreeFile tree = readBlocks(leafLods(3));
        const std::vector<Spt::LeafCards> lods = require(tree.mLeafLods);
        EXPECT_EQ(tree.mLod.mLeafLodCount, 3);
        ASSERT_EQ(lods.size(), 1u);
        ASSERT_EQ(lods.front().size(), 2u);
        const Spt::LeafCard& card = lods.front().front();
        EXPECT_EQ(card.mColour, (std::array<std::uint8_t, 4>{ 1, 2, 3, 4 }));
        EXPECT_EQ(card.mGroup, 5);
        EXPECT_EQ(card.mShade, 6);
        EXPECT_EQ(card.mNormal.mZ, 3.f);
        EXPECT_EQ(card.mMapEntry, 7);
        EXPECT_EQ(card.mWindWeight, 0.2f);
        EXPECT_EQ(card.mWindMatrixInput, 8);
        EXPECT_EQ(card.mCentre.mX, 4.f);
        EXPECT_EQ(lods.front().back().mGroup, 9);
    }

    TEST(ReadBlocks, LeafLighting)
    {
        const Spt::LeafLighting read = readBlocks(lighting()).mLeafLighting;
        EXPECT_EQ(read.mMethod, 2);
        EXPECT_EQ(read.mMaterial.front(), 1.f);
        EXPECT_EQ(read.mMaterial.back(), 13.f);
        EXPECT_EQ(read.mDarkestLevel, 0.25f);
        EXPECT_EQ(read.mStaticMethods, 3);
    }

    TEST(ReadBlocks, Lod)
    {
        const Spt::Lod read = readBlocks(lod()).mLod;
        EXPECT_EQ(read.mChoice, 1);
        EXPECT_EQ(read.mLeafFadeWidth, 0.1f);
        EXPECT_EQ(read.mLeafFadeExponent, 2.f);
        EXPECT_EQ(read.mLeafGrowthPerLod, 0.75f);
        EXPECT_EQ(read.mLeafLodCount, 4);
        EXPECT_EQ(read.mLeafMergeThreshold, 0.1f);
        EXPECT_EQ(read.mBranchLodCount, 6);
        EXPECT_EQ(read.mFirstBranchLodShare, 0.9f);
        EXPECT_EQ(read.mLastBranchLodShare, 0.2f);
        EXPECT_EQ(read.mBranchRandomness, 0.3f);
        EXPECT_EQ(read.mBigBranchMargin, 0.4f);
    }

    TEST(ReadBlocks, CompositeMap)
    {
        const Spt::CompositeMap map = readBlocks(compositeMap()).mCompositeMap;
        ASSERT_EQ(map.mLeafQuads.size(), 2u);
        EXPECT_EQ(map.mLeafQuads.back().front().mX, 10.f);
        EXPECT_EQ(map.mLeafQuads.back().back().mY, 17.f);
        ASSERT_EQ(map.mBillboardQuads.size(), 1u);
        EXPECT_EQ(map.mBillboardQuads.front().back().mY, 7.f);
        ASSERT_EQ(map.mFrondQuads.size(), 1u);
        EXPECT_EQ(map.mFrondQuads.front().back().mX, 6.f);
        EXPECT_EQ(map.mTexture, "map");
        EXPECT_TRUE(map.mHasFlatBillboard);
        EXPECT_FALSE(map.mSelfShadowQuad.has_value());
    }

    TEST(ReadBlocks, GlobalCompositeMap)
    {
        const Spt::CompositeMap map = readBlocks(compositeMap().append(globalCompositeMap())).mCompositeMap;
        EXPECT_EQ(map.mTexture, "global");
        EXPECT_FALSE(map.mHasFlatBillboard);
        EXPECT_EQ(require(map.mSelfShadowQuad).back().mY, 8.f);
    }

    TEST(ReadBlocks, FlippedBillboardTextures)
    {
        const TreeFile tree = readTree(fileWith(compositeMap()).data(), { .mFlipTextures = true });
        const Spt::CompositeMap map = tree.mCompositeMap;
        ASSERT_EQ(map.mBillboardQuads.size(), 1u);
        EXPECT_EQ(map.mBillboardQuads.front().back().mX, 6.f);
        EXPECT_EQ(map.mBillboardQuads.front().back().mY, -7.f);
        ASSERT_EQ(map.mLeafQuads.size(), 2u);
        EXPECT_EQ(map.mLeafQuads.front().back().mY, 7.f);
    }

    TEST(ReadBlocks, ZeroOrNegativeQuadCountHasNoQuads)
    {
        for (const std::int32_t count : { 0, -5 })
        {
            const SptWriter block = SptWriter().number(10000).number(10002).number(count).number(10001);
            EXPECT_TRUE(readBlocks(block).mCompositeMap.mLeafQuads.empty());
        }
    }

    TEST(ReadBlocks, CollisionObjects)
    {
        const std::vector<Spt::CollisionObject> objects = readBlocks(collisionObjects()).mCollisionObjects;
        ASSERT_EQ(objects.size(), 4u);
        ASSERT_TRUE(std::holds_alternative<Spt::CollisionSphere>(objects[0]));
        const auto sphere = std::get<Spt::CollisionSphere>(objects[0]);
        EXPECT_EQ(sphere.mPosition.mX, 1.f);
        EXPECT_EQ(sphere.mRadius, 4.f);
        ASSERT_TRUE(std::holds_alternative<Spt::CollisionCapsule>(objects[1]));
        const auto capsule = std::get<Spt::CollisionCapsule>(objects[1]);
        EXPECT_EQ(capsule.mRadius, 8.f);
        EXPECT_EQ(capsule.mLength, 9.f);
        ASSERT_TRUE(std::holds_alternative<Spt::CollisionBox>(objects[2]));
        const auto box = std::get<Spt::CollisionBox>(objects[2]);
        EXPECT_EQ(box.mPosition.mZ, 12.f);
        EXPECT_EQ(box.mSize.mX, 13.f);
    }

    TEST(ReadBlocks, Fronds)
    {
        const Spt::Fronds read = readBlocks(fronds()).mFronds;
        EXPECT_EQ(read.mLevel, 1);
        EXPECT_EQ(read.mType, 1);
        EXPECT_EQ(read.mBladeCount, 3);
        EXPECT_EQ(read.mProfileCurve.mMaximum, 2.f);
        EXPECT_EQ(read.mHalfProfilePoints, 4);
        EXPECT_EQ(read.mEnabled, true);
        EXPECT_EQ(read.mLodCount, 5);
        EXPECT_EQ(read.mFirstLodShare, 0.1f);
        EXPECT_EQ(read.mLastLodShare, 0.2f);
        EXPECT_EQ(read.mRandomness, 0.3f);
        EXPECT_EQ(read.mBigFrondMargin, 0.4f);
        EXPECT_EQ(read.mFewestRows, 6);
        EXPECT_EQ(read.mFewestColumns, 7);
    }

    TEST(ReadBlocks, FrondTexturesAndTheirDefaults)
    {
        const std::vector<Spt::FrondTexture> textures = readBlocks(fronds()).mFronds.mTextures;
        ASSERT_EQ(textures.size(), 2u);
        EXPECT_EQ(textures.front().mTexture, "frond");
        EXPECT_EQ(textures.front().mSize, 1.f);
        EXPECT_EQ(textures.front().mSizeFactor, 2.f);
        EXPECT_EQ(textures.front().mLowestOffset, 3.f);
        EXPECT_EQ(textures.front().mHighestOffset, 4.f);
        EXPECT_EQ(textures.back().mTexture, "plain");
        EXPECT_EQ(textures.back().mSize, 0.5f);
        EXPECT_EQ(textures.back().mSizeFactor, 1.f);
        EXPECT_EQ(textures.back().mLowestOffset, 0.f);
        EXPECT_EQ(textures.back().mHighestOffset, 0.f);
    }

    TEST(ReadBlocks, TextureControls)
    {
        const std::vector<Spt::TextureControl> controls = readBlocks(textureControls(sLevelCount)).mTextureControls;
        ASSERT_EQ(controls.size(), 2u);
        EXPECT_TRUE(controls.back().mHasRandomOffset);
        EXPECT_EQ(controls.back().mTwist, 1.5f);
    }

    TEST(ReadBlocks, Flares)
    {
        const std::vector<Spt::Flares> read = readBlocks(flares(sLevelCount)).mFlares;
        ASSERT_EQ(read.size(), 2u);
        EXPECT_EQ(read.back().mSectionSpacingExponent, 2.f);
        EXPECT_EQ(read.back().mCount, 3);
        EXPECT_EQ(read.back().mEvenness, 4.f);
        EXPECT_EQ(read.back().mWidth, 5.f);
        EXPECT_EQ(read.back().mWidthVariance, 6.f);
        EXPECT_EQ(read.back().mExponentAcross, 7.f);
        EXPECT_EQ(read.back().mAmplitude, 8.f);
        EXPECT_EQ(read.back().mAmplitudeVariance, 9.f);
        EXPECT_EQ(read.back().mLength, 10.f);
        EXPECT_EQ(read.back().mLengthVariance, 11.f);
        EXPECT_EQ(read.back().mExponentAlong, 12.f);
    }

    TEST(ReadBlocks, SelfShadow)
    {
        const Spt::SelfShadow shadow = require(readBlocks(selfShadow()).mSelfShadow);
        EXPECT_EQ(shadow.mAxisU.mX, 1.f);
        EXPECT_EQ(shadow.mAxisV.mX, 4.f);
        EXPECT_EQ(shadow.mTexture, "shadow");
    }

    TEST(ReadBlocks, UserData)
    {
        EXPECT_EQ(readBlocks(userData()).mUserData, "~CF2");
    }

    TEST(ReadBlocks, EmptyUserDataGoesOnToTheNextEndTag)
    {
        const SptWriter block
            = SptWriter().number(19000).number(19001).number(12345).number(19002).string("late").number(19001);
        EXPECT_EQ(readBlocks(block).mUserData, "late");
        EXPECT_EQ(readBlocks(SptWriter().number(19000).number(19001).number(19001)).mUserData, "");
    }

    TEST(ReadBlocks, EveryBlock)
    {
        SptWriter blocks;
        for (const SptWriter& block : everyBlock())
            blocks.append(block);
        const TreeFile tree = readBlocks(blocks);
        EXPECT_EQ(tree.mWindLevel, 2);
        EXPECT_EQ(tree.mFlareSeed, 5);
        EXPECT_EQ(tree.mLeafFadeOffset, 0.05f);
        EXPECT_EQ(tree.mLeafRustleScale, 0.6f);
        EXPECT_EQ(tree.mLeafRockScale, 0.7f);
        EXPECT_TRUE(tree.mBranchesAboveWindLevelSway);
    }

    TEST(ReadBlocks, NoBlocks)
    {
        const TreeFile tree = readBlocks(SptWriter());
        EXPECT_FALSE(tree.mLeafLods.has_value());
        EXPECT_EQ(tree.mWindLevel, 1);
        EXPECT_EQ(tree.mFlareSeed, 444);
        EXPECT_EQ(tree.mLeafFadeOffset, 0.f);
        EXPECT_FALSE(tree.mBranchesAboveWindLevelSway);
    }

    TEST(ReadBlocks, TheLaterOfRepeatedFieldsAndBlocksCounts)
    {
        SptWriter blocks = compositeMap().append(SptWriter().number(10000).append(quads(10002, 1)).number(10001));
        blocks.append(wind()).append(SptWriter().number(11000).number(11002).number(3).number(11002).number(4));
        blocks.number(11001).append(fronds());
        blocks.number(13000).number(13002).number(7).number(13008).number(0).number(13001);
        const TreeFile tree = readTree(fileWith(blocks).data(), { .mFlipTextures = true });
        EXPECT_EQ(tree.mCompositeMap.mLeafQuads.size(), 1u);
        ASSERT_EQ(tree.mCompositeMap.mBillboardQuads.size(), 1u);
        EXPECT_EQ(tree.mCompositeMap.mBillboardQuads.front().back().mY, -7.f);
        EXPECT_EQ(tree.mWindLevel, 4);
        EXPECT_EQ(tree.mFronds.mLevel, 7);
        EXPECT_EQ(tree.mFronds.mBladeCount, 3);
        EXPECT_TRUE(tree.mFronds.mTextures.empty());
    }

    TEST(ReadBlocks, LeafLodCountGivesWayToTheLodBlock)
    {
        EXPECT_EQ(readBlocks(leafLods(3).append(lod())).mLod.mLeafLodCount, 4);
    }

    TEST(ReadBlocks, LeafLodsMayBeEmpty)
    {
        const SptWriter none = SptWriter().number(7000).number(2).number(7001);
        EXPECT_TRUE(require(readBlocks(none).mLeafLods).empty());
        const SptWriter empty = SptWriter().number(7000).number(1).number(7002).number(7003).number(7001);
        ASSERT_EQ(require(readBlocks(empty).mLeafLods).size(), 1u);
        EXPECT_TRUE(require(readBlocks(empty).mLeafLods).front().empty());
    }

    TEST(ReadBlocks, NegativeFrondTextureCountHasNoTextures)
    {
        EXPECT_TRUE(
            readBlocks(SptWriter().number(13000).number(13008).number(-1).number(13001)).mFronds.mTextures.empty());
    }

    TEST(ReadBlocks, EntriesPerLevelOfATreeWithoutLevels)
    {
        const SptWriter file = headerWithLevels(0).append(textureControls(0)).append(flares(0));
        EXPECT_EQ(readTree(file.data()).mBytesRead, file.size());
        EXPECT_THROW(readTree(headerWithLevels(0).append(flares(1)).data()), ReadError);
    }

    TEST(ReadBlocks, UnknownTagStopsReading)
    {
        expectStopsAt(wind(), SptWriter().number(9999).append(userData()));
    }

    TEST(ReadBlocks, LeafLodsAreOnlyReadRightAfterTheHeader)
    {
        expectStopsAt(wind(), leafLods(1));
        expectStopsAt(leafLods(1), leafLods(1));
    }

    TEST(ReadBlocks, GlobalCompositeMapNeedsACompositeMap)
    {
        expectStopsAt(wind(), globalCompositeMap());
        expectStopsAt(SptWriter(compositeMap()).append(globalCompositeMap()), SptWriter().number(9999));
    }

    TEST(ReadBlocksErrors, UnknownTagInABlock)
    {
        for (const std::int32_t block : { 8000, 9000, 10000, 11000, 12000, 13000, 15000, 16000, 18000 })
            expectRefused(SptWriter().number(block).number(9999).number(block + 1));
        expectRefused(SptWriter(compositeMap()).number(20000).number(9999).number(20001));
    }

    TEST(ReadBlocksErrors, BlockWithoutFields)
    {
        for (const std::int32_t block : { 8000, 9000, 10000, 11000, 12000, 13000, 15000, 16000, 18000 })
            expectRefused(SptWriter().number(block).number(block + 1));
        expectRefused(SptWriter(compositeMap()).number(20000).number(20001));
    }

    TEST(ReadBlocksErrors, EntriesPerLevelMustMatchTheLevels)
    {
        for (const int count : { sLevelCount - 1, sLevelCount + 1 })
        {
            expectRefused(textureControls(count));
            expectRefused(flares(count));
        }
    }

    TEST(ReadBlocksErrors, FlareTagsOutOfOrder)
    {
        expectRefused(SptWriter().number(16000).number(16003).number(3).number(16002).real(2));
    }

    TEST(ReadBlocksErrors, MoreLeafLodsThanTheirCount)
    {
        expectRefused(leafLods(0));
    }

    TEST(ReadBlocksErrors, HugeCounts)
    {
        constexpr std::int32_t huge = 0x7fffffff;
        expectRefused(SptWriter().number(10000).number(10002).number(huge));
        expectRefused(SptWriter().number(13000).number(13008).number(huge));
    }

    TEST(ReadBlocksErrors, EntriesWithoutFieldsAndNegativeCounts)
    {
        expectRefused(SptWriter().number(9000).number(9005).number(9006).number(9001));
        expectRefused(SptWriter().number(13000).number(13008).number(1).number(14000).number(14001).number(13001));
        expectRefused(SptWriter().number(7000).number(-1).number(7001));
        expectRefused(SptWriter().number(7000).number(1).number(7002).number(7004).number(7005).number(7003));
    }

    TEST(ReadBlocksErrors, DataEndsInsideABlock)
    {
        SptWriter file = headerWithLevels(sLevelCount);
        std::vector<std::size_t> blockEnds{ file.size() };
        for (const SptWriter& block : everyBlock())
        {
            file.append(block);
            blockEnds.push_back(file.size());
        }
        for (std::size_t size = blockEnds.front(); size <= file.size(); ++size)
        {
            SCOPED_TRACE(size);
            if (std::ranges::find(blockEnds, size) != blockEnds.end())
                EXPECT_EQ(readTree(file.data().first(size)).mBytesRead, size);
            else
                EXPECT_THROW(readTree(file.data().first(size)), ReadError);
        }
    }
}
