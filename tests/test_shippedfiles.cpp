// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "require.hpp"
#include "shippedfiles.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <span>
#include <string>

namespace
{
    using Spt::readTree;
    using SptTest::OracleCase;
    using SptTest::readOracle;
    using SptTest::require;
    using SptTest::ShippedFiles;

    TEST_F(ShippedFiles, EveryBlockEndsWhereTheOracleSays)
    {
        std::map<std::string, std::size_t> ends;
        for (const OracleCase& oracle : readOracle("spt-blocks"))
        {
            SCOPED_TRACE(oracle.at("file") + " " + oracle.at("tag"));
            const std::size_t end = std::stoul(oracle.at("end"));
            const std::span<const std::byte> data = load(oracle.at("file"));
            ASSERT_LE(end, data.size());
            ASSERT_NO_THROW(EXPECT_EQ(readTree(data.first(end)).mBytesRead, end));
            std::size_t& lastEnd = ends[oracle.at("file")];
            lastEnd = std::max(lastEnd, end);
        }
        EXPECT_EQ(ends.size(), 149u);
        for (const auto& [name, end] : ends)
            EXPECT_EQ(load(name).size(), end) << name;
    }

    TEST_F(ShippedFiles, TreePropertiesAreTheOracles)
    {
        for (const OracleCase& oracle : readOracle("spt-tree-properties"))
        {
            SCOPED_TRACE(oracle.at("file"));
            const Spt::TreeProperties properties = require(readTree(load(oracle.at("file"))).mProperties);
            EXPECT_EQ(properties.mFarLodDistance, std::stof(oracle.at("far_lod")));
            EXPECT_EQ(properties.mNearLodDistance, std::stof(oracle.at("near_lod")));
            EXPECT_EQ(properties.mSeed, std::stoi(oracle.at("seed")));
            EXPECT_EQ(properties.mSize, std::stof(oracle.at("size")));
            EXPECT_EQ(properties.mSizeVariance, std::stof(oracle.at("size_variance")));
        }
    }
}
