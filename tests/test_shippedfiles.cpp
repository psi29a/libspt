// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "require.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::readTree;
    using Spt::TreeFile;
    using SptTest::OracleCase;
    using SptTest::readOracle;
    using SptTest::require;

    class ShippedFiles : public testing::Test
    {
    protected:
        void SetUp() override
        {
            const char* const folder = std::getenv("LIBSPT_TEST_DATA"); // NOLINT(concurrency-mt-unsafe)
            if (folder == nullptr || std::string_view(folder).empty())
                GTEST_SKIP() << "LIBSPT_TEST_DATA doesn't name a folder with the games' .spt files";
            mFolder = folder;
        }

        const std::vector<std::byte>& load(const std::string& name)
        {
            const auto [found, isNew] = mFiles.try_emplace(name);
            if (isNew)
            {
                std::ifstream file(mFolder / name, std::ios::binary);
                if (!file)
                    throw std::runtime_error("can't open " + (mFolder / name).string());
                std::transform(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>(),
                    std::back_inserter(found->second), [](char value) { return static_cast<std::byte>(value); });
            }
            return found->second;
        }

    private:
        std::filesystem::path mFolder;
        std::map<std::string, std::vector<std::byte>> mFiles;
    };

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
