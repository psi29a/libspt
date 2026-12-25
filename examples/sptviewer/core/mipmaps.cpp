// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mipmaps.hpp"

#include "renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace SptViewer
{
    namespace
    {
        Image halved(const Image& image)
        {
            Image half{
                .mWidth = std::max(image.mWidth / 2, 1u), .mHeight = std::max(image.mHeight / 2, 1u), .mPixels = {}
            };
            half.mPixels.reserve(static_cast<std::size_t>(half.mWidth) * half.mHeight * 4);
            const auto rowOf = [&](std::uint32_t y) {
                return static_cast<std::size_t>(std::min(y, image.mHeight - 1)) * image.mWidth;
            };
            const auto columnOf = [&](std::uint32_t x) { return std::min(x, image.mWidth - 1); };
            for (std::uint32_t y = 0; y < half.mHeight; ++y)
                for (std::uint32_t x = 0; x < half.mWidth; ++x)
                {
                    const std::array<std::size_t, 4> texels{ rowOf(2 * y) + columnOf(2 * x),
                        rowOf(2 * y) + columnOf(2 * x + 1), rowOf(2 * y + 1) + columnOf(2 * x),
                        rowOf(2 * y + 1) + columnOf(2 * x + 1) };
                    for (std::size_t channel = 0; channel < 4; ++channel)
                    {
                        std::uint32_t total = 2;
                        for (const std::size_t texel : texels)
                            total += image.mPixels[texel * 4 + channel];
                        half.mPixels.push_back(static_cast<std::uint8_t>(total / 4));
                    }
                }
            return half;
        }
    }

    void addMissingLevels(Texture& texture)
    {
        while (!texture.empty() && (texture.back().mWidth > 1 || texture.back().mHeight > 1))
        {
            Image next = halved(texture.back());
            texture.push_back(std::move(next));
        }
    }
}
