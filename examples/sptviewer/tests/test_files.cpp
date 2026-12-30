// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "files.hpp"
#include "temporaryfolder.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <stdexcept>
#include <vector>

namespace
{
    TEST(ListTrees, FindsTheTreesOfAFolderInOrder)
    {
        const SptViewerTest::TemporaryFolder folder;
        for (const char* const name : { "b.SPT", "a.spt", "c.txt", "a.DTL", "c.4.0.0.btt", "TreeTypes.lst" })
            SptViewer::writeFile(folder.getPath() / name, "x");
        std::filesystem::create_directory(folder.getPath() / "folder.spt");
        const std::vector<std::filesystem::path> expected{ folder.getPath() / "a.DTL", folder.getPath() / "a.spt",
            folder.getPath() / "b.SPT", folder.getPath() / "c.4.0.0.btt" };
        EXPECT_EQ(SptViewer::listTrees(folder.getPath()), expected);
        EXPECT_EQ(SptViewer::listTrees(folder.getPath() / "c.txt").size(), 1u);
        EXPECT_THROW(SptViewer::listTrees(folder.getPath() / "missing"), std::runtime_error);
    }

    TEST(ListTrees, RefusesAFolderWithoutTrees)
    {
        const SptViewerTest::TemporaryFolder folder;
        EXPECT_THROW(SptViewer::listTrees(folder.getPath()), std::runtime_error);
    }

    TEST(Files, AreReadBackAndMissingOnesRefused)
    {
        const SptViewerTest::TemporaryFolder folder;
        SptViewer::writeFile(folder.getPath() / "file", "abc");
        EXPECT_EQ(SptViewer::readFile(folder.getPath() / "file").size(), 3u);
        EXPECT_THROW(SptViewer::readFile(folder.getPath()), std::runtime_error);
        EXPECT_THROW(SptViewer::writeFile(folder.getPath() / "no" / "file", "abc"), std::runtime_error);
    }
}
