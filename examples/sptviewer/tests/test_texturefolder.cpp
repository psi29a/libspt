// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ddsreader.hpp"
#include "ddswriter.hpp"
#include "files.hpp"
#include "require.hpp"
#include "temporaryfolder.hpp"
#include "texturefolder.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <optional>
#include <string>

namespace
{
    TEST(TextureFolder, FindsFilesInAnyCase)
    {
        const SptViewerTest::TemporaryFolder folder;
        const std::filesystem::path bark = folder.getPath() / "textures" / "TREES" / "Bark.dds";
        std::filesystem::create_directories(bark.parent_path());
        SptViewer::writeFile(bark, SptViewerTest::startDds({ .mCompression = "DXT1" }).number(0).number(0).data());

        const SptViewer::TextureFolder textures(folder.getPath());
        EXPECT_TRUE(std::filesystem::equivalent(SptTest::require(textures.find(R"(Textures\Trees\bark.DDS)")), bark));
        EXPECT_TRUE(std::filesystem::equivalent(SptTest::require(textures.find("Textures/Trees/bark.dds")), bark));
        EXPECT_FALSE(textures.find(R"(Textures\Trees)").has_value());
        EXPECT_FALSE(textures.find(R"(Textures\..\Textures\Trees\bark.dds)").has_value());
        EXPECT_FALSE(textures.find(R"(Textures\Trees\oak.dds)").has_value());

        SptViewer::writeFile(folder.getPath() / "bark:dds", "x");
        EXPECT_FALSE(textures.find("bark:dds").has_value());

        std::string problems;
        const std::optional<SptViewer::DdsTexture> loaded = textures.load(R"(Textures\Trees\bark.dds)", problems);
        EXPECT_EQ(SptTest::require(loaded).mLevels.size(), 3u);
        EXPECT_TRUE(problems.empty());
    }

    TEST(TextureFolder, SaysWhichFileIsBroken)
    {
        const SptViewerTest::TemporaryFolder folder;
        SptViewer::writeFile(folder.getPath() / "broken.dds", "DDS ");
        std::string problems;
        EXPECT_FALSE(SptViewer::TextureFolder(folder.getPath()).load("broken.dds", problems).has_value());
        EXPECT_NE(problems.find("broken.dds: not a DDS file"), std::string::npos);
    }
}
