// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sptwriter.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using Spt::ReadError;
    using Spt::readTree;
    using Spt::TreeFile;
    using SptTest::SptWriter;

    SptWriter fileStart()
    {
        return SptWriter().number(1000).string("__IdvSpt_02_");
    }

    SptWriter fileWith(const SptWriter& headerBlocks)
    {
        return fileStart().append(headerBlocks).number(1001);
    }

    SptWriter treeProperties(const SptWriter& fields)
    {
        return SptWriter().number(1002).append(fields).number(1003);
    }

    SptWriter leafMaps(const SptWriter& maps, std::int32_t count)
    {
        return SptWriter().number(1004).number(1009).number(1006).number(count).append(maps).number(1010).number(1005);
    }

    SptWriter everyLevelField()
    {
        SptWriter level;
        level.number(1016);
        for (std::int32_t tag = 6000; tag <= 6007; ++tag)
            level.number(tag).string("curve " + std::to_string(tag));
        level.number(6017).string("curve 6017").number(6008).number(8).number(6009).number(9);
        for (std::int32_t tag = 6010; tag <= 6014; ++tag)
            level.number(tag).real(static_cast<float>(tag) + 0.5f);
        return level.number(6015).byte(1).number(6016).byte(0).number(1017);
    }

    SptWriter everyHeaderField()
    {
        SptWriter properties;
        properties.number(2000).string("C:\\bark.tga");
        properties.number(2001).real(1100).number(2002).byte(7).number(2003).real(100).number(2004).number(4);
        properties.number(2005).number(301409).number(2006).real(95).number(2007).real(10);
        properties.number(1014).number(2).append(everyLevelField());
        properties.number(1016).number(6008).number(3).number(1017).number(1015);

        SptWriter leaves;
        leaves.number(1004).number(3000).real(0.25f).number(3001).number(1).number(3002).real(0.5f);
        leaves.number(3003).byte(1).number(3004).real(1).number(3005).real(2).number(3006).byte(1);
        leaves.number(3007).real(0.75f).number(3008).number(2).number(3009).byte(2).number(3010).real(0.3f);
        leaves.number(1009).number(1006).number(1).number(1007);
        leaves.number(4000).byte(1).number(4001).vector(0.1f, 0.2f, 0.3f).number(4002).real(0.4f);
        leaves.number(4003).string("leaf.tga").number(4004).vector(0.6f, 0.7f, 9).number(4005).vector(0.8f, 0.9f, 9);
        leaves.number(4006).vector(1, 2, 3).number(4007).real(1).number(1008).number(1010).number(1005);

        SptWriter wind;
        wind.number(1011);
        for (std::int32_t tag = 5000; tag <= 5003; ++tag)
            wind.number(tag).vector(1, 2, 3);
        wind.number(5004).vector(0.1f, 0.5f, 9).number(5005).real(0.35f).number(5006).byte(1).number(1012);

        return fileWith(treeProperties(properties).append(leaves).append(wind));
    }

    template <class T>
    T require(const std::optional<T>& value)
    {
        if (!value.has_value())
            throw std::logic_error("missing a value");
        return *value;
    }

    std::optional<ReadError> errorFrom(const SptWriter& file)
    {
        try
        {
            readTree(file.data());
        }
        catch (const ReadError& error)
        {
            return error;
        }
        return std::nullopt;
    }

    void expectErrorAt(const SptWriter& file, std::size_t offset, std::optional<std::int32_t> blockTag)
    {
        const ReadError error = require(errorFrom(file));
        EXPECT_EQ(error.getOffset(), offset) << error.what();
        EXPECT_EQ(error.getBlockTag(), blockTag) << error.what();
    }

    SptWriter seedField()
    {
        return SptWriter().number(2005).number(7);
    }

    constexpr std::size_t sBlocksOffset = 4 + 4 + 12;

    TEST(ReadHeader, TreeProperties)
    {
        const SptWriter file = everyHeaderField();
        const TreeFile tree = readTree(file.data());
        EXPECT_EQ(tree.mBytesRead, file.size());
        EXPECT_EQ(require(tree.mProperties).mBranchTexture, "C:\\bark.tga");
        EXPECT_EQ(require(tree.mProperties).mFarLodDistance, 1100.f);
        EXPECT_EQ(require(tree.mProperties).mNearLodDistance, 100.f);
        EXPECT_EQ(require(tree.mProperties).mSeed, 301409);
        EXPECT_EQ(require(tree.mProperties).mSize, 95.f);
        EXPECT_EQ(require(tree.mProperties).mSizeVariance, 10.f);
        EXPECT_EQ(require(tree.mProperties).mLevels.size(), 2u);
    }

    TEST(ReadHeader, Levels)
    {
        const TreeFile tree = readTree(everyHeaderField().data());
        ASSERT_EQ(require(tree.mProperties).mLevels.size(), 2u);
        const Spt::Level trunk = require(tree.mProperties).mLevels.front();
        EXPECT_EQ(trunk.mDisturbanceCurve, "curve 6000");
        EXPECT_EQ(trunk.mGravityCurve, "curve 6001");
        EXPECT_EQ(trunk.mFlexibilityCurve, "curve 6002");
        EXPECT_EQ(trunk.mFlexibilityProfileCurve, "curve 6003");
        EXPECT_EQ(trunk.mLengthCurve, "curve 6004");
        EXPECT_EQ(trunk.mRadiusCurve, "curve 6005");
        EXPECT_EQ(trunk.mRadiusProfileCurve, "curve 6006");
        EXPECT_EQ(trunk.mStartAngleCurve, "curve 6007");
        EXPECT_EQ(trunk.mGravityProfileCurve, "curve 6017");
        EXPECT_EQ(trunk.mSegmentsAround, 8);
        EXPECT_EQ(trunk.mSegmentsAlong, 9);
        EXPECT_EQ(trunk.mFirstChildPosition, 6010.5f);
        EXPECT_EQ(trunk.mLastChildPosition, 6011.5f);
        EXPECT_EQ(trunk.mChildrenPerLength, 6012.5f);
        EXPECT_EQ(trunk.mTilingAround, 6013.5f);
        EXPECT_EQ(trunk.mTilingAlong, 6014.5f);
        EXPECT_EQ(trunk.mTilingAroundIsAbsolute, true);
        EXPECT_EQ(trunk.mTilingAlongIsAbsolute, false);

        const Spt::Level leaves = require(tree.mProperties).mLevels.back();
        EXPECT_EQ(leaves.mSegmentsAround, 3);
        EXPECT_FALSE(leaves.mSegmentsAlong.has_value());
        EXPECT_FALSE(leaves.mLengthCurve.has_value());
    }

    TEST(ReadHeader, LeafData)
    {
        const TreeFile tree = readTree(everyHeaderField().data());
        EXPECT_EQ(require(tree.mLeaves).mBlossomStart, 0.25f);
        EXPECT_EQ(require(tree.mLeaves).mOrientationLevelsUp, 1);
        EXPECT_EQ(require(tree.mLeaves).mBlossomShare, 0.5f);
        EXPECT_EQ(require(tree.mLeaves).mCollisionReach, 0.75f);
        EXPECT_EQ(require(tree.mLeaves).mCollisionTest, 2);
        EXPECT_EQ(require(tree.mLeaves).mShadeByDepth, true);
        EXPECT_EQ(require(tree.mLeaves).mShadingAmount, 0.3f);
        ASSERT_EQ(require(tree.mLeaves).mMaps.size(), 1u);
        const Spt::LeafMap map = require(tree.mLeaves).mMaps.front();
        EXPECT_TRUE(map.mIsBlossom);
        EXPECT_EQ(map.mColour.mX, 0.1f);
        EXPECT_EQ(map.mColour.mY, 0.2f);
        EXPECT_EQ(map.mColour.mZ, 0.3f);
        EXPECT_EQ(map.mColourVariance, 0.4f);
        EXPECT_EQ(map.mTexture, "leaf.tga");
        EXPECT_EQ(map.mOrigin.mX, 0.6f);
        EXPECT_EQ(map.mOrigin.mY, 0.7f);
        EXPECT_EQ(map.mSize.mX, 0.8f);
        EXPECT_EQ(map.mSize.mY, 0.9f);
    }

    TEST(ReadHeader, GeneralWind)
    {
        const TreeFile tree = readTree(everyHeaderField().data());
        EXPECT_EQ(require(require(tree.mWind).mSettings).mX, 0.1f);
        EXPECT_EQ(require(require(tree.mWind).mSettings).mY, 0.5f);
        EXPECT_EQ(require(tree.mWind).mStrength, 0.35f);
    }

    TEST(ReadHeader, BlocksInAnyOrderAndMissing)
    {
        SptWriter blocks;
        blocks.number(1011).number(5005).real(1).number(1012).append(treeProperties(seedField()));
        const TreeFile tree = readTree(fileWith(blocks).data());
        EXPECT_TRUE(tree.mWind.has_value());
        EXPECT_FALSE(tree.mLeaves.has_value());
        EXPECT_EQ(require(tree.mProperties).mSeed, 7);
        EXPECT_FALSE(require(tree.mProperties).mSize.has_value());
    }

    TEST(ReadHeader, LeafMapDefaults)
    {
        const SptWriter map = SptWriter().number(1007).number(4000).byte(0).number(1008);
        const TreeFile tree = readTree(fileWith(leafMaps(map, 1)).data());
        ASSERT_EQ(require(tree.mLeaves).mMaps.size(), 1u);
        const Spt::LeafMap read = require(tree.mLeaves).mMaps.front();
        EXPECT_EQ(read.mColour.mX, 0.8f);
        EXPECT_EQ(read.mColour.mY, 0.8f);
        EXPECT_EQ(read.mColour.mZ, 0.8f);
        EXPECT_EQ(read.mColourVariance, 0.2f);
        EXPECT_EQ(read.mOrigin.mX, 0.5f);
        EXPECT_EQ(read.mOrigin.mY, 1.f);
        EXPECT_EQ(read.mSize.mX, 0.12f);
        EXPECT_EQ(read.mSize.mY, 0.12f);
        EXPECT_TRUE(read.mTexture.empty());
    }

    TEST(ReadHeader, SkippedLeafMapTagsMayHoldAnyNumber)
    {
        SptWriter blocks;
        blocks.number(1004).number(1009).number(-1).number(1).number(-2);
        blocks.number(4003).string("leaf").number(1008).number(-3).number(1005);
        const TreeFile tree = readTree(fileWith(blocks).data());
        ASSERT_EQ(require(tree.mLeaves).mMaps.size(), 1u);
        EXPECT_EQ(require(tree.mLeaves).mMaps.front().mTexture, "leaf");
    }

    TEST(ReadHeader, ZeroOrNegativeStringLengthIsEmptyAndTakesNoBytes)
    {
        for (const std::int32_t length : { 0, -1, std::numeric_limits<std::int32_t>::min() })
        {
            const SptWriter fields = SptWriter().number(2000).number(length).append(seedField());
            const TreeFile tree = readTree(fileWith(treeProperties(fields)).data());
            EXPECT_EQ(require(tree.mProperties).mBranchTexture, "");
            EXPECT_EQ(require(tree.mProperties).mSeed, 7);
        }
    }

    TEST(ReadHeader, LevelCountZero)
    {
        const SptWriter fields = SptWriter().number(1014).number(0).number(1015);
        const TreeFile tree = readTree(fileWith(treeProperties(fields)).data());
        EXPECT_TRUE(require(tree.mProperties).mLevels.empty());
    }

    TEST(ReadHeader, StopsAfterTheHeader)
    {
        SptWriter file = everyHeaderField();
        const std::size_t headerSize = file.size();
        file.number(8000);
        EXPECT_EQ(readTree(file.data()).mBytesRead, headerSize);
    }

    TEST(ReadHeaderErrors, FirstTagIsNotTheFileStart)
    {
        expectErrorAt(SptWriter().number(1002), 0, std::nullopt);
    }

    TEST(ReadHeaderErrors, OtherVersion)
    {
        expectErrorAt(SptWriter().number(1000).string("__IdvSpt_03_").number(1001), 4, std::nullopt);
    }

    TEST(ReadHeaderErrors, UnknownTagInHeader)
    {
        expectErrorAt(fileWith(SptWriter().number(8000)), sBlocksOffset, std::nullopt);
    }

    TEST(ReadHeaderErrors, UnknownTagInBlocks)
    {
        for (const std::int32_t block : { 1002, 1004, 1011 })
            expectErrorAt(fileWith(SptWriter().number(block).number(9999)), sBlocksOffset + 4, block);
    }

    TEST(ReadHeaderErrors, UnknownTagInLevelAndLeafMap)
    {
        const SptWriter level = SptWriter().number(1014).number(1).number(1016).number(9999);
        expectErrorAt(fileWith(treeProperties(level)), sBlocksOffset + 16, 1016);
        expectErrorAt(fileWith(leafMaps(SptWriter().number(1007).number(9999), 1)), sBlocksOffset + 20, 1009);
    }

    TEST(ReadHeaderErrors, BlockWithoutFields)
    {
        for (const std::int32_t block : { 1002, 1004, 1011 })
            expectErrorAt(fileWith(SptWriter().number(block).number(block + 1)), sBlocksOffset + 4, block);
    }

    TEST(ReadHeaderErrors, LevelListNotEndedAfterItsCount)
    {
        const SptWriter level = SptWriter().number(1016).number(6008).number(3).number(1017);
        const SptWriter fields = SptWriter().number(1014).number(1).append(level).append(level).number(1015);
        expectErrorAt(fileWith(treeProperties(fields)), sBlocksOffset + 4 + 8 + level.size(), 1014);
    }

    TEST(ReadHeaderErrors, StringLongerThanTheData)
    {
        const SptWriter fields = SptWriter().number(2000).number(std::numeric_limits<std::int32_t>::max());
        expectErrorAt(fileWith(treeProperties(fields)), sBlocksOffset + 12, 1002);
    }

    TEST(ReadHeaderErrors, HugeCounts)
    {
        constexpr std::int32_t huge = std::numeric_limits<std::int32_t>::max();
        EXPECT_TRUE(errorFrom(fileWith(treeProperties(SptWriter().number(1014).number(huge)))).has_value());
        EXPECT_TRUE(errorFrom(fileWith(leafMaps(SptWriter(), huge))).has_value());
    }

    TEST(ReadHeaderErrors, CasesTheSpecificationLeavesOpenAreRefused)
    {
        const SptWriter level = SptWriter().number(1016).number(6008).number(3).number(1017);
        const SptWriter emptyLevel = SptWriter().number(1014).number(1).number(1016).number(1017).number(1015);
        const SptWriter negativeLevels = SptWriter().number(1014).number(-1).append(level).number(1015);
        const SptWriter emptyMap = SptWriter().number(1007).number(1008);
        const SptWriter properties = treeProperties(seedField());

        EXPECT_TRUE(errorFrom(fileWith(SptWriter())).has_value());
        EXPECT_TRUE(errorFrom(fileWith(treeProperties(seedField().append(seedField())))).has_value());
        EXPECT_TRUE(errorFrom(fileWith(SptWriter(properties).append(properties))).has_value());
        EXPECT_TRUE(errorFrom(fileWith(treeProperties(emptyLevel))).has_value());
        EXPECT_TRUE(errorFrom(fileWith(treeProperties(negativeLevels))).has_value());
        EXPECT_TRUE(errorFrom(fileWith(leafMaps(emptyMap, 1))).has_value());
        EXPECT_TRUE(errorFrom(fileWith(leafMaps(SptWriter(), -1))).has_value());
    }

    TEST(ReadHeaderErrors, DataEndsAtAnyByte)
    {
        const SptWriter file = everyHeaderField();
        for (std::size_t size = 0; size < file.size(); ++size)
            EXPECT_THROW(readTree(file.data().first(size)), ReadError) << "cut to " << size << " bytes";
    }

    TEST(ReadHeaderErrors, AnyChangedByteIsReadOrRefused)
    {
        const SptWriter file = everyHeaderField();
        for (std::size_t i = 0; i < file.size(); ++i)
        {
            for (const std::byte value : { std::byte{ 0x00 }, std::byte{ 0x7f }, std::byte{ 0xff } })
            {
                std::vector<std::byte> changed(file.data().begin(), file.data().end());
                changed[i] = value;
                try
                {
                    EXPECT_LE(readTree(changed).mBytesRead, changed.size());
                }
                catch (const ReadError& error)
                {
                    EXPECT_LE(error.getOffset(), changed.size());
                }
            }
        }
    }
}
