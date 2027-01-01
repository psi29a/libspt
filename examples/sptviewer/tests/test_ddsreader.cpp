// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ddsreader.hpp"
#include "ddswriter.hpp"
#include "mipmaps.hpp"
#include "oraclefile.hpp"
#include "renderer.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using SptViewer::DdsTexture;
    using SptViewer::readDds;
    using SptViewerTest::startDds;
    using Texel = std::array<int, 4>;

    Texel texelOf(const SptViewer::Image& image, std::size_t x, std::size_t y)
    {
        Texel texel{};
        for (std::size_t i = 0; i < texel.size(); ++i)
            texel.at(i) = image.mPixels.at((y * image.mWidth + x) * 4 + i);
        return texel;
    }

    constexpr std::int32_t sRedThenBlue = 0x001ff800; // the first colour is the larger number
    constexpr std::int32_t sBlueThenRed = static_cast<std::int32_t>(0xf800001fu);
    constexpr std::int32_t sFirstRowTakesEachColour = 0b11'10'01'00;

    TEST(DdsReader, ReadsTheFourColoursOfDxt1)
    {
        const DdsTexture texture = readDds(
            startDds({ .mCompression = "DXT1" }).number(sRedThenBlue).number(sFirstRowTakesEachColour).data());
        ASSERT_EQ(texture.mLevels.size(), 1u);
        EXPECT_FALSE(texture.mHasAlphaChannel);
        const SptViewer::Image& image = texture.mLevels.front();
        EXPECT_EQ(texelOf(image, 0, 0), (Texel{ 255, 0, 0, 255 }));
        EXPECT_EQ(texelOf(image, 1, 0), (Texel{ 0, 0, 255, 255 }));
        EXPECT_EQ(texelOf(image, 2, 0), (Texel{ 170, 0, 85, 255 }));
        EXPECT_EQ(texelOf(image, 3, 0), (Texel{ 85, 0, 170, 255 }));
        EXPECT_EQ(texelOf(image, 3, 3), (Texel{ 255, 0, 0, 255 }));
    }

    TEST(DdsReader, ReadsTheHolesOfDxt1)
    {
        const DdsTexture texture = readDds(
            startDds({ .mCompression = "DXT1" }).number(sBlueThenRed).number(sFirstRowTakesEachColour).data());
        EXPECT_EQ(texelOf(texture.mLevels.front(), 2, 0), (Texel{ 128, 0, 128, 255 }));
        EXPECT_EQ(texelOf(texture.mLevels.front(), 3, 0), (Texel{ 0, 0, 0, 0 }));
    }

    TEST(DdsReader, ReadsTheAlphaOfDxt3)
    {
        const DdsTexture texture = readDds(startDds({ .mCompression = "DXT3" })
                .number(0x000000f8)
                .number(0)
                .number(sBlueThenRed)
                .number(sFirstRowTakesEachColour)
                .data());
        EXPECT_TRUE(texture.mHasAlphaChannel);
        EXPECT_EQ(texelOf(texture.mLevels.front(), 0, 0), (Texel{ 0, 0, 255, 136 }));
        EXPECT_EQ(texelOf(texture.mLevels.front(), 1, 0), (Texel{ 255, 0, 0, 255 }));
        EXPECT_EQ(texelOf(texture.mLevels.front(), 3, 0), (Texel{ 170, 0, 85, 0 })) << "DXT3 has no holes";
    }

    TEST(DdsReader, ReadsTheAlphaOfDxt5)
    {
        const auto readWithAlphaEnds = [](std::uint8_t first, std::uint8_t second) {
            constexpr std::int32_t choices0To7 = 0b111'110'101'100'011'010'001'000;
            SptTest::SptWriter dds = startDds({ .mCompression = "DXT5" });
            dds.byte(first).byte(second).number(choices0To7).byte(0).byte(0);
            const DdsTexture texture = readDds(dds.number(0).number(0).data());
            std::array<int, 8> alphas{};
            for (std::size_t i = 0; i < alphas.size(); ++i)
                alphas.at(i) = texelOf(texture.mLevels.front(), i % 4, i / 4).at(3);
            return alphas;
        };
        EXPECT_EQ(readWithAlphaEnds(210, 0), (std::array{ 210, 0, 180, 150, 120, 90, 60, 30 }));
        EXPECT_EQ(readWithAlphaEnds(0, 200), (std::array{ 0, 200, 40, 80, 120, 160, 0, 255 }));
    }

    TEST(DdsReader, FindsAnAlphaChannelWhereTheGamesDo)
    {
        const std::map<std::string, SptViewerTest::DdsHeader> readable{
            { "DXT1", { .mCompression = "DXT1" } },
            { "DXT3", { .mCompression = "DXT3" } },
            { "DXT5", { .mCompression = "DXT5" } },
            { "R8G8B8", { .mBits = 24, .mMasks = { 0xff0000u, 0xff00u, 0xffu, 0 } } },
            { "A8R8G8B8", { .mBits = 32, .mMasks = { 0xff0000u, 0xff00u, 0xffu, 0xff000000u } } },
            { "X8R8G8B8", { .mBits = 32, .mMasks = { 0xff0000u, 0xff00u, 0xffu, 0 } } },
            { "A8B8G8R8", { .mBits = 32, .mMasks = { 0xffu, 0xff00u, 0xff0000u, 0xff000000u } } },
            { "X8B8G8R8", { .mBits = 32, .mMasks = { 0xffu, 0xff00u, 0xff0000u, 0 } } },
            { "R5G6B5", { .mBits = 16, .mMasks = { 0xf800u, 0x7e0u, 0x1fu, 0 } } },
            { "A1R5G5B5", { .mBits = 16, .mMasks = { 0x7c00u, 0x3e0u, 0x1fu, 0x8000u } } },
            { "X1R5G5B5", { .mBits = 16, .mMasks = { 0x7c00u, 0x3e0u, 0x1fu, 0 } } },
            { "A4R4G4B4", { .mBits = 16, .mMasks = { 0xf00u, 0xf0u, 0xfu, 0xf000u } } },
            { "X4R4G4B4", { .mBits = 16, .mMasks = { 0xf00u, 0xf0u, 0xfu, 0 } } },
        };
        for (const std::string_view name : { "spt-highlight-formats", "spt-fo3-highlight-formats" })
        {
            std::size_t compared = 0;
            for (const SptTest::OracleCase& oracle : SptTest::readOracle(name))
            {
                SCOPED_TRACE(oracle.at("normal_map_format"));
                const auto header = readable.find(oracle.at("normal_map_format"));
                if (header == readable.end())
                    continue;
                SptTest::SptWriter dds = startDds(header->second);
                for (int i = 0; i < 16; ++i)
                    dds.number(0);
                EXPECT_EQ(readDds(dds.data()).mHasAlphaChannel, oracle.at("highlights") == "1");
                ++compared;
            }
            EXPECT_EQ(compared, readable.size()) << name;
        }
    }

    TEST(DdsReader, ReadsPlainColours)
    {
        const DdsTexture blueFirst = readDds(
            startDds({ .mWidth = 1, .mHeight = 1, .mBits = 32, .mMasks = { 0xff0000u, 0xff00u, 0xffu, 0xff000000u } })
                .number(0x40302010)
                .data());
        EXPECT_TRUE(blueFirst.mHasAlphaChannel);
        EXPECT_EQ(texelOf(blueFirst.mLevels.front(), 0, 0), (Texel{ 0x30, 0x20, 0x10, 0x40 }));

        const DdsTexture without
            = readDds(startDds({ .mWidth = 2, .mHeight = 1, .mBits = 24, .mMasks = { 0xff0000u, 0xff00u, 0xffu, 0 } })
                    .byte(1)
                    .byte(2)
                    .byte(3)
                    .byte(4)
                    .byte(5)
                    .byte(6)
                    .data());
        EXPECT_FALSE(without.mHasAlphaChannel);
        EXPECT_EQ(texelOf(without.mLevels.front(), 1, 0), (Texel{ 6, 5, 4, 255 }));

        const DdsTexture smallTexture = readDds(
            startDds({ .mWidth = 1, .mHeight = 1, .mBits = 16, .mMasks = { 0x7c00u, 0x3e0u, 0x1fu, 0x8000u } })
                .byte(0x1f)
                .byte(0x80)
                .data());
        EXPECT_EQ(texelOf(smallTexture.mLevels.front(), 0, 0), (Texel{ 0, 0, 255, 255 }));
    }

    TEST(DdsReader, KeepsTheFilesLevelsAndMakesTheRest)
    {
        SptTest::SptWriter dds = startDds(
            { .mWidth = 4, .mHeight = 2, .mLevels = 2, .mBits = 32, .mMasks = { 0xffu, 0xff00u, 0xff0000u, 0 } });
        for (int i = 0; i < 8; ++i)
            dds.number(100);
        dds.number(10).number(21);
        SptViewer::Texture levels = readDds(dds.data()).mLevels;
        ASSERT_EQ(levels.size(), 2u);
        SptViewer::addMissingLevels(levels);
        ASSERT_EQ(levels.size(), 3u);
        EXPECT_EQ(texelOf(levels[1], 0, 0)[0], 10);
        EXPECT_EQ(levels[2].mWidth, 1u);
        EXPECT_EQ(levels[2].mHeight, 1u);
        EXPECT_EQ(texelOf(levels[2], 0, 0)[0], 16);
    }

    TEST(DdsReader, LeavesOutLevelsThatAreCutOff)
    {
        SptTest::SptWriter dds = startDds({ .mWidth = 8, .mHeight = 8, .mLevels = 4, .mCompression = "DXT1" });
        for (int i = 0; i < 8; ++i)
            dds.number(0);
        EXPECT_EQ(readDds(dds.byte(0).data()).mLevels.size(), 1u);
    }

    TEST(DdsReader, RefusesEveryTruncation)
    {
        for (const std::string_view compression : { "DXT1", "DXT3", "DXT5" })
        {
            SptTest::SptWriter dds = startDds({ .mWidth = 5, .mHeight = 3, .mCompression = compression });
            const std::size_t header = dds.size();
            while (dds.size() < header + (compression == "DXT1" ? 16u : 32u))
                dds.number(-1);
            EXPECT_NO_THROW(readDds(dds.data()));
            for (std::size_t size = 0; size < dds.size(); ++size)
                EXPECT_THROW(readDds(dds.data().first(size)), std::runtime_error) << compression << " " << size;
        }
    }

    TEST(DdsReader, RefusesWhatItDoesNotKnow)
    {
        EXPECT_THROW(readDds(startDds({ .mCompression = "DX10" }).data()), std::runtime_error);
        EXPECT_THROW(readDds(startDds({ .mWidth = 0, .mCompression = "DXT1" }).data()), std::runtime_error);
        EXPECT_THROW(
            readDds(startDds({ .mWidth = -1, .mHeight = -1, .mCompression = "DXT1" }).data()), std::runtime_error);
        EXPECT_THROW(readDds(startDds({ .mWidth = 16384, .mHeight = 16384, .mCompression = "DXT1" }).data()),
            std::runtime_error);
        EXPECT_THROW(readDds(startDds({ .mBits = 7 }).data()), std::runtime_error);
    }

    TEST(DdsReader, SurvivesDamagedHeaders)
    {
        SptTest::SptWriter dds = startDds({ .mWidth = 8, .mHeight = 8, .mLevels = 4, .mCompression = "DXT5" });
        for (int i = 0; i < 40; ++i)
            dds.number(i * 1234567);
        std::mt19937 random(1); // NOLINT(bugprone-random-generator-seed): the same damage every time
        for (int round = 0; round < 20000; ++round)
        {
            std::vector<std::byte> bytes(dds.data().begin(), dds.data().end());
            for (int i = 0; i < 3; ++i)
                bytes.at(4 + random() % 124) = static_cast<std::byte>(random() % 256);
            try
            {
                for (const SptViewer::Image& level : readDds(bytes).mLevels)
                    EXPECT_EQ(level.mPixels.size(), std::size_t{ level.mWidth } * level.mHeight * 4);
            }
            catch (const std::runtime_error&) // NOLINT(bugprone-empty-catch): refusing is fine
            {
            }
        }
    }
}
