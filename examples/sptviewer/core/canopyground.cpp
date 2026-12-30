// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "canopyground.hpp"

#include "renderer.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace SptViewer
{
    namespace
    {
        constexpr float sCellSize = 4096;
        constexpr float sMiddle = sCellSize / 2;

        std::vector<std::uint8_t> withNorthFirst(const Spt::CanopyMask& mask)
        {
            std::vector<std::uint8_t> pixels;
            pixels.reserve(mask.size() * 4);
            for (std::size_t row = Spt::sCanopyMaskSide; row-- > 0;)
                for (std::size_t column = 0; column < Spt::sCanopyMaskSide; ++column)
                    pixels.insert(pixels.end(), 4, mask.at(row * Spt::sCanopyMaskSide + column));
            return pixels;
        }
    }

    Texture makeCanopyMaskTexture(Spt::Game game, const Spt::Vector2& billboardSize, std::int32_t radius)
    {
        Spt::CanopyMask mask{};
        if (Spt::marksCanopyMask(billboardSize))
        {
            constexpr std::size_t treesCell = 4;
            Spt::CanopyMasksAround masks{};
            masks.at(treesCell) = &mask;
            std::minstd_rand generator; // NOLINT(bugprone-random-generator-seed): the same each time
            const auto getRandomNumber = [&generator] {
                return static_cast<float>(generator() - std::minstd_rand::min())
                    / static_cast<float>(std::minstd_rand::max() - std::minstd_rand::min());
            };
            Spt::markCanopyMask(masks, { .mX = sMiddle, .mY = sMiddle }, radius, game, getRandomNumber);
        }
        constexpr auto side = static_cast<std::uint32_t>(Spt::sCanopyMaskSide);
        Texture texture;
        texture.push_back({ .mWidth = side, .mHeight = side, .mPixels = withNorthFirst(mask) });
        return texture;
    }

    Spt::CanopyCoordinates getCanopyCoordinatesAroundTree(
        const Spt::Vector3& position, const Spt::Vector2& patternOffset)
    {
        constexpr float ownScaleIsInThePosition = 1;
        Spt::CanopyCoordinates coordinates
            = Spt::getCanopyCoordinates({ .mX = position.mX + sMiddle, .mY = position.mY + sMiddle },
                ownScaleIsInThePosition, patternOffset, Spt::getCanopyMapArea(1, 0, 0));
        // The renderers repeat every texture
        coordinates.mMask
            = { .mX = std::clamp(coordinates.mMask.mX, 0.f, 1.f), .mY = std::clamp(coordinates.mMask.mY, 0.f, 1.f) };
        return coordinates;
    }

    std::vector<Vertex> makeGroundVertices(const std::optional<Spt::Vector2>& canopyPatternOffset)
    {
        constexpr float unitsPerTexture = 256;
        std::vector<Vertex> vertices;
        for (const auto& [x, y] : { std::pair{ -sMiddle, -sMiddle }, std::pair{ sMiddle, -sMiddle },
                 std::pair{ sMiddle, sMiddle }, std::pair{ -sMiddle, sMiddle } })
        {
            Vertex vertex;
            vertex.mPosition = { .mX = x, .mY = y, .mZ = 0 };
            vertex.mNormal = { .mX = 0, .mY = 0, .mZ = 1 };
            vertex.mTangent = { .mX = 1, .mY = 0, .mZ = 0 };
            vertex.mBinormal = { .mX = 0, .mY = 1, .mZ = 0 };
            vertex.mTextureCoordinates = { .mX = x / unitsPerTexture, .mY = -y / unitsPerTexture };
            if (canopyPatternOffset.has_value())
                vertex.mCanopy = getCanopyCoordinatesAroundTree(vertex.mPosition, *canopyPatternOffset);
            vertices.push_back(vertex);
        }
        return vertices;
    }
}
