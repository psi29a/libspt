// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_TESTS_DDSWRITER_HPP
#define SPTVIEWER_TESTS_DDSWRITER_HPP

#include "sptwriter.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace SptViewerTest
{
    struct DdsHeader
    {
        std::int32_t mWidth = 4;
        std::int32_t mHeight = 4;
        std::int32_t mLevels = 1;
        std::string_view mCompression = {}; // empty for plain colours
        std::int32_t mBits = 0;
        std::array<std::uint32_t, 4> mMasks = {};
    };

    inline SptTest::SptWriter startDds(const DdsHeader& header)
    {
        SptTest::SptWriter writer;
        const auto letters = [&](std::string_view text) {
            for (const char letter : text)
                writer.byte(static_cast<std::uint8_t>(letter));
        };
        const auto zeros = [&](int count) {
            for (int i = 0; i < count; ++i)
                writer.number(0);
        };
        letters("DDS ");
        writer.number(124).number(0).number(header.mHeight).number(header.mWidth);
        zeros(2);
        writer.number(header.mLevels);
        zeros(11);
        writer.number(32);
        if (header.mCompression.empty())
            writer.number(header.mMasks[3] != 0 ? 0x41 : 0x40).number(0);
        else
        {
            writer.number(4);
            letters(header.mCompression);
        }
        writer.number(header.mBits);
        for (const std::uint32_t mask : header.mMasks)
            writer.number(static_cast<std::int32_t>(mask));
        zeros(5);
        return writer;
    }
}

#endif
