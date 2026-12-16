// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sptwriter.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string>

namespace
{
    // The example in docs/library/reading.md
    std::optional<Spt::TreeFile> loadTree(std::span<const std::byte> bytes, std::string& log)
    {
        try
        {
            return Spt::readTree(bytes);
        }
        catch (const Spt::ReadError& error)
        {
            log = error.what();
            return std::nullopt;
        }
    }

    TEST(ReadingExample, LoadsATree)
    {
        std::string log;
        const std::optional<Spt::TreeFile> tree = loadTree(SptTest::headerWithLevels(2).data(), log);
        EXPECT_TRUE(tree.has_value());
        EXPECT_TRUE(log.empty());
    }

    TEST(ReadingExample, LogsWhatIsWrong)
    {
        std::string log;
        EXPECT_FALSE(loadTree(SptTest::SptWriter().number(5).data(), log).has_value());
        EXPECT_EQ(log, "Can't read tree data: expected tag 1000, found 5 (byte 0)");
    }
}
