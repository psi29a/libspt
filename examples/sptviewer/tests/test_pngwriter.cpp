// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pngwriter.hpp"
#include "renderer.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace
{
    TEST(PngWriter, WritesASmallPictureByteForByte)
    {
        const SptViewer::Image red{ .mWidth = 1, .mHeight = 1, .mPixels = { 255, 0, 0, 7 } };
        // Checksums worked out with Python's zlib
        const std::vector<std::uint8_t> expected{
            0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', //
            0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0, 1, 0, 0, 0, 1, 8, 2, 0, 0, 0, 0x90, 0x77, 0x53, 0xde, //
            0, 0, 0, 15, 'I', 'D', 'A', 'T', 0x78, 0x01, 1, 4, 0, 0xfb, 0xff, 0, 255, 0, 0, 0x03, 0x01, 0x01, 0x00,
            0x8d, 0x1d, 0xe5, 0x82, //
            0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82 //
        };
        std::vector<std::uint8_t> written;
        for (const std::byte value : SptViewer::makePng(red))
            written.push_back(std::to_integer<std::uint8_t>(value));
        EXPECT_EQ(written, expected);
    }

    TEST(PngWriter, SplitsLargePicturesIntoBlocks)
    {
        SptViewer::Image image{ .mWidth = 200, .mHeight = 200, .mPixels = {} };
        image.mPixels.resize(std::size_t{ 200 } * 200 * 4, 9);
        constexpr std::size_t rows = 200 * (1 + std::size_t{ 200 } * 3);
        constexpr std::size_t blockHeaders = 10;
        constexpr std::size_t zlibFrame = 2 + 4;
        constexpr std::size_t chunks = 8 + (12 + 13) + 12 + 12;
        EXPECT_EQ(SptViewer::makePng(image).size(), rows + blockHeaders + zlibFrame + chunks);
    }

    TEST(PngWriter, RefusesAPictureWithoutItsPixels)
    {
        EXPECT_THROW(SptViewer::makePng({}), std::invalid_argument);
        EXPECT_THROW(
            SptViewer::makePng({ .mWidth = 2, .mHeight = 2, .mPixels = { 1, 2, 3, 4 } }), std::invalid_argument);
    }
}
