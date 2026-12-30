// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_CANOPYGROUND_HPP
#define SPTVIEWER_CORE_CANOPYGROUND_HPP

#include "renderer.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace SptViewer
{
    // From the tree record, which a .spt file doesn't have
    struct CanopyRecordValues
    {
        std::int32_t mRadius = 0; // CNAM's sixth value
        std::optional<Spt::Vector2> mBillboardSize; // BNAM; without it, the grown tree's size
    };

    // The ground is one flat cell of land with the tree in its middle, at 0, 0, 0
    inline constexpr float sCellSize = 4096;

    // Has one level only, as the games' mask. The same arguments always give the same mask
    Texture makeCanopyMaskTexture(Spt::Game game, const Spt::Vector2& billboardSize, std::int32_t radius);

    Spt::CanopyCoordinates getCanopyCoordinatesAroundTree(
        const Spt::Vector3& position, const Spt::Vector2& patternOffset);

    std::vector<Vertex> makeGroundVertices(const std::optional<Spt::Vector2>& canopyPatternOffset);

    inline constexpr std::array<std::uint32_t, 6> sGroundTriangles{ 0, 1, 2, 0, 2, 3 };
}

#endif
