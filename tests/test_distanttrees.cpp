// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "sptwriter.hpp"

#include <spt/games/distanttrees.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace
{
    using Spt::ReadError;
    using SptTest::SptWriter;

    SptWriter twoTypes()
    {
        SptWriter data;
        data.number(2);
        for (const std::int32_t number : { 0, 1 })
            data.number(number).real(100).real(200).real(0.1f).real(0.2f).real(0.3f).real(0.4f).number(0);
        return data;
    }

    SptWriter twoGroups()
    {
        SptWriter data;
        data.number(2).number(5).number(1);
        data.vector(1, 2, 3).real(0.5f).real(1.5f).number(0x1234).number(7).number(0);
        return data.number(6).number(0);
    }

    TEST(DistantTrees, Types)
    {
        const std::vector<Spt::DistantTreeType> types = Spt::readDistantTreeTypes(twoTypes().number(99).data());
        ASSERT_EQ(types.size(), 2u);
        EXPECT_EQ(types.back().mNumber, 1);
        EXPECT_EQ(types.back().mWidth, 100.f);
        EXPECT_EQ(types.back().mHeight, 200.f);
        EXPECT_EQ(types.back().mTopLeft.mX, 0.1f);
        EXPECT_EQ(types.back().mTopLeft.mY, 0.2f);
        EXPECT_EQ(types.back().mBottomRight.mX, 0.3f);
        EXPECT_EQ(types.back().mBottomRight.mY, 0.4f);
    }

    TEST(DistantTrees, Block)
    {
        const std::vector<Spt::DistantTreeGroup> groups = Spt::readDistantTreeBlock(twoGroups().number(99).data());
        ASSERT_EQ(groups.size(), 2u);
        EXPECT_EQ(groups.front().mType, 5);
        ASSERT_EQ(groups.front().mTrees.size(), 1u);
        const Spt::DistantTree& tree = groups.front().mTrees.front();
        EXPECT_EQ(tree.mPosition.mZ, 3.f);
        EXPECT_EQ(tree.mRotation, 0.5f);
        EXPECT_EQ(tree.mScale, 1.5f);
        EXPECT_EQ(tree.mReference, 0x1234u);
        EXPECT_TRUE(groups.back().mTrees.empty());
    }

    TEST(DistantTrees, AlphaTest)
    {
        const std::vector<SptTest::OracleCase> oracles = SptTest::readOracle("spt-fo3-billboard-alpha-test");
        ASSERT_EQ(oracles.size(), 1u);
        EXPECT_EQ(oracles.front().at("comparison"), "greater");
        EXPECT_EQ(std::stoi(oracles.front().at("reference")), Spt::sCrossedQuadsKeepAlphaAbove);
    }

    TEST(DistantTrees, BrokenDataIsRefused)
    {
        const SptWriter types = twoTypes();
        for (std::size_t size = 0; size < types.size(); ++size)
            EXPECT_THROW(Spt::readDistantTreeTypes(types.data().first(size)), ReadError);
        const SptWriter groups = twoGroups();
        for (std::size_t size = 0; size < groups.size(); ++size)
            EXPECT_THROW(Spt::readDistantTreeBlock(groups.data().first(size)), ReadError);
        for (const std::int32_t count : { -1, 0x7fffffff })
        {
            EXPECT_THROW(Spt::readDistantTreeTypes(SptWriter().number(count).data()), ReadError);
            EXPECT_THROW(Spt::readDistantTreeBlock(SptWriter().number(count).data()), ReadError);
        }
    }
}
