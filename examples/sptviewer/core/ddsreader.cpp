// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ddsreader.hpp"

#include "renderer.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>

namespace SptViewer
{
    namespace
    {
        constexpr std::size_t sTexelsAcrossBlock = 4;
        constexpr std::size_t sChannels = 4;

        std::uint32_t readNumber(std::span<const std::byte> bytes, std::size_t offset, std::size_t size = 4)
        {
            std::uint32_t number = 0;
            for (std::size_t i = 0; i < size; ++i)
                number |= std::to_integer<std::uint32_t>(bytes[offset + i]) << (8 * i);
            return number;
        }

        constexpr std::uint32_t fourLetters(const std::array<char, 4>& letters)
        {
            std::uint32_t number = 0;
            for (std::size_t i = 0; i < letters.size(); ++i)
                number |= static_cast<std::uint32_t>(letters.at(i)) << (8 * i);
            return number;
        }

        using Texel = std::array<std::uint8_t, sChannels>;

        Texel unpack565(std::uint32_t packed)
        {
            const auto widen = [](std::uint32_t value, std::uint32_t most) {
                return static_cast<std::uint8_t>((value * 255 + most / 2) / most);
            };
            return { widen(packed >> 11 & 31, 31), widen(packed >> 5 & 63, 63), widen(packed & 31, 31), 255 };
        }

        Texel mix(const Texel& first, const Texel& second, std::uint32_t firstParts, std::uint32_t secondParts)
        {
            Texel mixed{};
            const std::uint32_t parts = firstParts + secondParts;
            for (std::size_t i = 0; i < sChannels; ++i)
                mixed.at(i) = static_cast<std::uint8_t>(
                    (first.at(i) * firstParts + second.at(i) * secondParts + parts / 2) / parts);
            return mixed;
        }

        enum class AlphaBlock : std::uint8_t
        {
            None,
            FourBits, // DXT3
            Interpolated, // DXT5
        };

        using BlockTexels = std::array<Texel, sTexelsAcrossBlock * sTexelsAcrossBlock>;

        BlockTexels readColours(std::span<const std::byte> block, bool canHaveHoles)
        {
            const std::uint32_t first = readNumber(block, 0, 2);
            const std::uint32_t second = readNumber(block, 2, 2);
            std::array<Texel, 4> palette{ unpack565(first), unpack565(second) };
            if (canHaveHoles && first <= second)
            {
                palette[2] = mix(palette[0], palette[1], 1, 1);
                palette[3] = { 0, 0, 0, 0 };
            }
            else
            {
                palette[2] = mix(palette[0], palette[1], 2, 1);
                palette[3] = mix(palette[0], palette[1], 1, 2);
            }
            const std::uint32_t choices = readNumber(block, 4);
            BlockTexels texels{};
            for (std::size_t i = 0; i < texels.size(); ++i)
                texels.at(i) = palette.at(choices >> (2 * i) & 3);
            return texels;
        }

        void readInterpolatedAlpha(std::span<const std::byte> block, BlockTexels& texels)
        {
            const std::uint32_t first = readNumber(block, 0, 1);
            const std::uint32_t second = readNumber(block, 1, 1);
            std::array<std::uint32_t, 8> palette{ first, second };
            const bool hasExtremes = first <= second;
            const std::uint32_t steps = hasExtremes ? 5 : 7;
            for (std::uint32_t i = 1; i < steps; ++i)
                palette.at(i + 1) = (first * (steps - i) + second * i + steps / 2) / steps;
            if (hasExtremes)
            {
                palette[6] = 0;
                palette[7] = 255;
            }
            const std::uint64_t choices
                = readNumber(block, 2) | static_cast<std::uint64_t>(readNumber(block, 6, 2)) << 32u;
            for (std::size_t i = 0; i < texels.size(); ++i)
                texels.at(i)[3] = static_cast<std::uint8_t>(palette.at(choices >> (3 * i) & 7));
        }

        void readFourBitAlpha(std::span<const std::byte> block, BlockTexels& texels)
        {
            for (std::size_t i = 0; i < texels.size(); ++i)
            {
                const std::uint32_t pair = readNumber(block, i / 2, 1);
                texels.at(i)[3] = static_cast<std::uint8_t>((pair >> (4 * (i % 2)) & 15) * 17);
            }
        }

        void setTexel(Image& image, std::size_t x, std::size_t y, const Texel& texel)
        {
            if (x < image.mWidth && y < image.mHeight)
                std::ranges::copy(
                    texel, image.mPixels.begin() + static_cast<std::ptrdiff_t>((y * image.mWidth + x) * sChannels));
        }

        class BlockFormat
        {
        public:
            explicit BlockFormat(AlphaBlock alpha)
                : mAlpha(alpha)
            {
            }

            std::size_t getSize(std::size_t width, std::size_t height) const
            {
                return blocksFor(width) * blocksFor(height) * getBlockSize();
            }

            void decode(std::span<const std::byte> bytes, Image& image) const
            {
                const std::size_t blocksAcross = blocksFor(image.mWidth);
                for (std::size_t i = 0; i * getBlockSize() < bytes.size(); ++i)
                {
                    const BlockTexels texels = decodeBlock(bytes.subspan(i * getBlockSize(), getBlockSize()));
                    for (std::size_t j = 0; j < texels.size(); ++j)
                        setTexel(image, i % blocksAcross * sTexelsAcrossBlock + j % sTexelsAcrossBlock,
                            i / blocksAcross * sTexelsAcrossBlock + j / sTexelsAcrossBlock, texels.at(j));
                }
            }

        private:
            static std::size_t blocksFor(std::size_t texels)
            {
                return (texels + sTexelsAcrossBlock - 1) / sTexelsAcrossBlock;
            }

            std::size_t getBlockSize() const { return mAlpha == AlphaBlock::None ? 8 : 16; }

            BlockTexels decodeBlock(std::span<const std::byte> block) const
            {
                if (mAlpha == AlphaBlock::None)
                    return readColours(block, true);
                BlockTexels texels = readColours(block.subspan(8), false);
                if (mAlpha == AlphaBlock::FourBits)
                    readFourBitAlpha(block, texels);
                else
                    readInterpolatedAlpha(block, texels);
                return texels;
            }

            AlphaBlock mAlpha;
        };

        class PlainFormat
        {
        public:
            PlainFormat(std::size_t bytesPerTexel, const std::array<std::uint32_t, sChannels>& masks)
                : mBytesPerTexel(bytesPerTexel)
                , mMasks(masks)
            {
            }

            std::size_t getSize(std::size_t width, std::size_t height) const { return width * height * mBytesPerTexel; }

            void decode(std::span<const std::byte> bytes, Image& image) const
            {
                for (std::size_t i = 0; i * mBytesPerTexel < bytes.size(); ++i)
                {
                    const std::uint32_t packed = readNumber(bytes, i * mBytesPerTexel, mBytesPerTexel);
                    for (std::size_t channel = 0; channel < sChannels; ++channel)
                        image.mPixels[i * sChannels + channel] = extract(packed, channel);
                }
            }

        private:
            std::uint8_t extract(std::uint32_t packed, std::size_t channel) const
            {
                const std::uint32_t mask = mMasks.at(channel);
                if (mask == 0)
                    return channel == 3 ? 255 : 0;
                const int shift = std::countr_zero(mask);
                const std::uint64_t most = mask >> shift;
                return static_cast<std::uint8_t>(
                    (static_cast<std::uint64_t>((packed & mask) >> shift) * 255 + most / 2) / most);
            }

            std::size_t mBytesPerTexel;
            std::array<std::uint32_t, sChannels> mMasks;
        };

        template <class Format>
        Texture readLevels(std::span<const std::byte> bytes, std::uint32_t width, std::uint32_t height,
            std::uint32_t levelCount, const Format& format)
        {
            Texture levels;
            for (std::uint32_t level = 0; level < levelCount; ++level)
            {
                const std::size_t size = format.getSize(width, height);
                if (size > bytes.size())
                    break;
                Image image{ .mWidth = width, .mHeight = height, .mPixels = {} };
                image.mPixels.resize(static_cast<std::size_t>(width) * height * sChannels);
                format.decode(bytes.first(size), image);
                levels.push_back(std::move(image));
                if (width == 1 && height == 1)
                    break;
                bytes = bytes.subspan(size);
                width = std::max(width / 2, 1u);
                height = std::max(height / 2, 1u);
            }
            if (levels.empty())
                throw std::runtime_error("the DDS file is cut off");
            return levels;
        }
    }

    DdsTexture readDds(std::span<const std::byte> bytes)
    {
        constexpr std::size_t headerSize = 128;
        constexpr std::uint32_t largestSide = 16384;
        constexpr std::uint32_t hasAlphaFlag = 0x1;
        constexpr std::uint32_t hasFourLettersFlag = 0x4;
        constexpr std::uint32_t isRgbFlag = 0x40;
        if (bytes.size() < headerSize || readNumber(bytes, 0) != fourLetters({ 'D', 'D', 'S', ' ' }))
            throw std::runtime_error("not a DDS file");
        const std::uint32_t height = readNumber(bytes, 12);
        const std::uint32_t width = readNumber(bytes, 16);
        const std::uint32_t levelCount = std::max(readNumber(bytes, 28), 1u);
        if (width == 0 || height == 0 || width > largestSide || height > largestSide)
            throw std::runtime_error("the DDS file has an impossible size");
        const std::uint32_t flags = readNumber(bytes, 80);
        const std::span<const std::byte> texels = bytes.subspan(headerSize);

        if ((flags & hasFourLettersFlag) != 0)
        {
            const auto readBlocks = [&](AlphaBlock alpha) {
                return DdsTexture{ .mLevels = readLevels(texels, width, height, levelCount, BlockFormat(alpha)),
                    .mHasAlphaChannel = alpha != AlphaBlock::None };
            };
            switch (readNumber(bytes, 84))
            {
                case fourLetters({ 'D', 'X', 'T', '1' }):
                    return readBlocks(AlphaBlock::None);
                case fourLetters({ 'D', 'X', 'T', '3' }):
                    return readBlocks(AlphaBlock::FourBits);
                case fourLetters({ 'D', 'X', 'T', '5' }):
                    return readBlocks(AlphaBlock::Interpolated);
                default:
                    throw std::runtime_error("the DDS file has a compression other than DXT1, DXT3 and DXT5");
            }
        }
        const std::uint32_t bits = readNumber(bytes, 88);
        if ((flags & isRgbFlag) == 0 || (bits != 16 && bits != 24 && bits != 32))
            throw std::runtime_error("the DDS file has an unknown pixel format");
        const std::uint32_t alphaMask = (flags & hasAlphaFlag) != 0 ? readNumber(bytes, 104) : 0;
        const PlainFormat format(
            bits / 8, { readNumber(bytes, 92), readNumber(bytes, 96), readNumber(bytes, 100), alphaMask });
        return { .mLevels = readLevels(texels, width, height, levelCount, format), .mHasAlphaChannel = alphaMask != 0 };
    }
}
