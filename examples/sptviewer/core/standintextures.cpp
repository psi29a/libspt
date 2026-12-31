// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "standintextures.hpp"

#include "mipmaps.hpp"
#include "renderer.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <utility>

namespace SptViewer
{
    namespace
    {
        constexpr std::uint32_t sSide = 256;

        Image makeSquare()
        {
            Image image{ .mWidth = sSide, .mHeight = sSide, .mPixels = {} };
            image.mPixels.resize(std::size_t{ sSide } * sSide * 4);
            return image;
        }

        void setPixel(Image& image, std::uint32_t x, std::uint32_t y, const std::array<std::uint8_t, 4>& colour)
        {
            std::ranges::copy(
                colour, image.mPixels.begin() + static_cast<std::ptrdiff_t>(4 * (y * std::size_t{ sSide } + x)));
        }

        Texture withAllLevels(Image image)
        {
            Texture texture;
            texture.push_back(std::move(image));
            addMissingLevels(texture);
            return texture;
        }

        struct Range
        {
            float mStart;
            float mLength;
        };

        Range rangeOf(const std::array<float, 4>& values)
        {
            const auto [lowest, highest] = std::ranges::minmax(values);
            const float start = lowest - std::floor(lowest);
            return { .mStart = start * sSide, .mLength = std::min(highest - lowest, 1.f) * sSide };
        }

        void drawLeaf(Image& image, const Range& across, const Range& down)
        {
            const auto width = static_cast<std::uint32_t>(std::ceil(across.mLength));
            const auto height = static_cast<std::uint32_t>(std::ceil(down.mLength));
            const auto left = static_cast<std::uint32_t>(across.mStart);
            const auto top = static_cast<std::uint32_t>(down.mStart);
            for (std::uint32_t y = 0; y < height; ++y)
                for (std::uint32_t x = 0; x < width; ++x)
                {
                    const float sideways = std::abs((static_cast<float>(x) + 0.5f) / across.mLength * 2 - 1);
                    const float along = std::abs((static_cast<float>(y) + 0.5f) / down.mLength * 2 - 1);
                    constexpr float vein = 0.05f;
                    if (sideways > (1 - along * along) * 0.9f)
                        continue;
                    const std::array<std::uint8_t, 4> colour = sideways < vein
                        ? std::array<std::uint8_t, 4>{ 150, 180, 90, 255 }
                        : std::array<std::uint8_t, 4>{ 80, 140, 50, 255 };
                    setPixel(image, (left + x) % sSide, (top + y) % sSide, colour);
                }
        }

        void drawTree(Image& image, const Range& across, const Range& down)
        {
            const auto left = static_cast<std::uint32_t>(across.mStart);
            const auto top = static_cast<std::uint32_t>(down.mStart);
            for (std::uint32_t y = 0; y < static_cast<std::uint32_t>(std::ceil(down.mLength)); ++y)
                for (std::uint32_t x = 0; x < static_cast<std::uint32_t>(std::ceil(across.mLength)); ++x)
                {
                    const float fromMiddle = (static_cast<float>(x) + 0.5f) / across.mLength * 2 - 1;
                    const float fromTop = (static_cast<float>(y) + 0.5f) / down.mLength;
                    constexpr float crownMiddle = 0.4f;
                    constexpr float crownHalfHeight = 0.38f;
                    constexpr float crownHalfWidth = 0.7f;
                    constexpr float trunkHalfWidth = 0.06f;
                    if (std::hypot(fromMiddle / crownHalfWidth, (fromTop - crownMiddle) / crownHalfHeight) < 1)
                        setPixel(image, (left + x) % sSide, (top + y) % sSide, { 80, 140, 50, 255 });
                    else if (fromTop > crownMiddle && std::abs(fromMiddle) < trunkHalfWidth)
                        setPixel(image, (left + x) % sSide, (top + y) % sSide, { 115, 86, 57, 255 });
                }
        }

        Texture makeStandIns(
            std::span<const Spt::Quad> quads, void (*draw)(Image& image, const Range& across, const Range& down))
        {
            Image image = makeSquare();
            for (std::size_t i = 0; i < image.mPixels.size(); i += 4)
            {
                image.mPixels[i] = 80;
                image.mPixels[i + 1] = 140;
                image.mPixels[i + 2] = 50;
            }
            for (const Spt::Quad& quad : quads)
            {
                const Range across = rangeOf({ quad[0].mX, quad[1].mX, quad[2].mX, quad[3].mX });
                const Range down = rangeOf({ quad[0].mY, quad[1].mY, quad[2].mY, quad[3].mY });
                const auto isDrawable = [](const Range& range) { return range.mStart >= 0 && range.mLength > 0; };
                if (isDrawable(across) && isDrawable(down))
                    draw(image, across, down);
            }
            return withAllLevels(std::move(image));
        }
    }

    Texture makeStandInBark()
    {
        Image image = makeSquare();
        for (std::uint32_t y = 0; y < sSide; ++y)
            for (std::uint32_t x = 0; x < sSide; ++x)
            {
                const bool isLight = (x / 16 + y / 64) % 2 == 0;
                const auto grain = static_cast<std::uint8_t>(x * 7 % 16);
                const auto level = static_cast<std::uint8_t>((isLight ? 130 : 95) + grain);
                setPixel(image, x, y,
                    { level, static_cast<std::uint8_t>(level * 3 / 4), static_cast<std::uint8_t>(level / 2), 255 });
            }
        return withAllLevels(std::move(image));
    }

    Texture makeStandInGround()
    {
        Image image = makeSquare();
        std::minstd_rand generator; // NOLINT(bugprone-random-generator-seed): the same each time
        for (std::uint32_t y = 0; y < sSide; ++y)
            for (std::uint32_t x = 0; x < sSide; ++x)
            {
                const auto grain = static_cast<std::uint8_t>(generator() % 24);
                setPixel(image, x, y,
                    { static_cast<std::uint8_t>(128 + grain), static_cast<std::uint8_t>(134 + grain),
                        static_cast<std::uint8_t>(84 + grain), 255 });
            }
        return withAllLevels(std::move(image));
    }

    Texture makeStandInLeafShade()
    {
        Image image = makeSquare();
        std::ranges::fill(image.mPixels, std::uint8_t{ 255 });
        std::minstd_rand generator; // NOLINT(bugprone-random-generator-seed): the same each time
        const auto pick = [&generator](std::uint32_t count) { return static_cast<std::uint32_t>(generator() % count); };
        constexpr int spotCount = 260;
        for (int spot = 0; spot < spotCount; ++spot)
        {
            const std::uint32_t left = pick(sSide);
            const std::uint32_t top = pick(sSide);
            const std::uint32_t width = 10 + pick(18);
            const std::uint32_t height = 10 + pick(18);
            const auto level = static_cast<std::uint8_t>(50 + pick(50));
            for (std::uint32_t y = 0; y < height; ++y)
                for (std::uint32_t x = 0; x < width; ++x)
                {
                    const float across = (static_cast<float>(x) + 0.5f) / static_cast<float>(width) * 2 - 1;
                    const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2 - 1;
                    if (std::hypot(across, down) < 1)
                        setPixel(image, (left + x) % sSide, (top + y) % sSide, { level, level, level, 255 });
                }
        }
        return withAllLevels(std::move(image));
    }

    Texture makeCageBars()
    {
        constexpr std::uint32_t halfBar = sSide / 10;
        const auto isInBar = [](std::uint32_t place) { return place < halfBar || place >= sSide - halfBar; };
        Image image = makeSquare();
        for (std::uint32_t y = 0; y < sSide; ++y)
            for (std::uint32_t x = 0; x < sSide; ++x)
            {
                const auto alpha = static_cast<std::uint8_t>(isInBar(x) || isInBar(y) ? 255 : 0);
                setPixel(image, x, y, { 255, 120, 0, alpha });
            }
        return withAllLevels(std::move(image));
    }

    Texture makeStandInLeaves(std::span<const Spt::Quad> quads)
    {
        return makeStandIns(quads, drawLeaf);
    }

    Texture makeStandInTrees(std::span<const Spt::Quad> quads)
    {
        return makeStandIns(quads, drawTree);
    }
}
