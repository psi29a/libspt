// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pngwriter.hpp"

#include "renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace SptViewer
{
    namespace
    {
        using Bytes = std::vector<std::uint8_t>;

        void addBigEndian(Bytes& bytes, std::uint32_t number)
        {
            for (const unsigned shift : { 24u, 16u, 8u, 0u })
                bytes.push_back(static_cast<std::uint8_t>(number >> shift));
        }

        std::array<std::uint32_t, 256> makeChecksumTable()
        {
            std::array<std::uint32_t, 256> table{};
            for (std::uint32_t i = 0; i < table.size(); ++i)
            {
                std::uint32_t value = i;
                for (int bit = 0; bit < 8; ++bit)
                    value = (value & 1) != 0 ? 0xedb88320u ^ (value >> 1) : value >> 1;
                table.at(i) = value;
            }
            return table;
        }

        std::uint32_t getCrc32(std::span<const std::uint8_t> bytes)
        {
            static const std::array<std::uint32_t, 256> table = makeChecksumTable();
            std::uint32_t checksum = 0xffffffffu;
            for (const std::uint8_t byte : bytes)
                checksum = table.at((checksum ^ byte) & 255) ^ (checksum >> 8);
            return ~checksum;
        }

        std::uint32_t getAdler32(std::span<const std::uint8_t> bytes)
        {
            constexpr std::uint32_t modulus = 65521;
            std::uint32_t low = 1;
            std::uint32_t high = 0;
            for (const std::uint8_t byte : bytes)
            {
                low = (low + byte) % modulus;
                high = (high + low) % modulus;
            }
            return high << 16 | low;
        }

        void addChunk(Bytes& png, std::string_view type, std::span<const std::uint8_t> content)
        {
            addBigEndian(png, static_cast<std::uint32_t>(content.size()));
            const auto start = static_cast<std::ptrdiff_t>(png.size());
            png.insert(png.end(), type.begin(), type.end());
            png.insert(png.end(), content.begin(), content.end());
            addBigEndian(png, getCrc32(std::span(png).subspan(static_cast<std::size_t>(start))));
        }

        Bytes storeInZlib(std::span<const std::uint8_t> bytes)
        {
            constexpr std::size_t largestBlock = 65535;
            Bytes stored{ 0x78, 0x01 };
            for (std::size_t start = 0; start < bytes.size(); start += largestBlock)
            {
                const std::span<const std::uint8_t> block
                    = bytes.subspan(start, std::min(largestBlock, bytes.size() - start));
                const bool isLast = start + block.size() == bytes.size();
                const auto size = static_cast<std::uint32_t>(block.size());
                for (const std::uint32_t value : { isLast ? 1u : 0u, size, size >> 8, ~size, ~size >> 8 })
                    stored.push_back(static_cast<std::uint8_t>(value));
                stored.insert(stored.end(), block.begin(), block.end());
            }
            addBigEndian(stored, getAdler32(bytes));
            return stored;
        }
    }

    std::vector<std::byte> makePng(const Image& image)
    {
        constexpr std::size_t channels = 4;
        const std::size_t texels = static_cast<std::size_t>(image.mWidth) * image.mHeight;
        if (texels == 0 || image.mPixels.size() != texels * channels)
            throw std::invalid_argument("the picture's size doesn't fit its pixels");

        Bytes rows;
        rows.reserve(texels * 3 + image.mHeight);
        for (std::size_t i = 0; i < texels; ++i)
        {
            constexpr std::uint8_t noFilter = 0;
            if (i % image.mWidth == 0)
                rows.push_back(noFilter);
            for (std::size_t channel = 0; channel < 3; ++channel)
                rows.push_back(image.mPixels[i * channels + channel]);
        }

        Bytes header;
        addBigEndian(header, image.mWidth);
        addBigEndian(header, image.mHeight);
        constexpr std::uint8_t bitsPerChannel = 8;
        constexpr std::uint8_t redGreenBlue = 2;
        header.insert(header.end(), { bitsPerChannel, redGreenBlue, 0, 0, 0 });

        Bytes png{ 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
        addChunk(png, "IHDR", header);
        addChunk(png, "IDAT", storeInZlib(rows));
        addChunk(png, "IEND", {});
        std::vector<std::byte> bytes;
        bytes.reserve(png.size());
        std::ranges::transform(png, std::back_inserter(bytes), [](std::uint8_t value) { return std::byte{ value }; });
        return bytes;
    }
}
