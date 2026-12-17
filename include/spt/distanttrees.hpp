// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_DISTANTTREES_HPP
#define LIBSPT_DISTANTTREES_HPP

#include <spt/readtree.hpp> // IWYU pragma: export
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    struct DistantTreeType
    {
        std::int32_t mNumber = 0;
        float mWidth = 0;
        float mHeight = 0;
        Vector2 mTopLeft;
        Vector2 mBottomRight;
    };

    struct DistantTree
    {
        Vector3 mPosition;
        float mRotation = 0;
        float mScale = 0;
        std::uint32_t mReference = 0;
    };

    struct DistantTreeGroup
    {
        std::int32_t mType = 0;
        std::vector<DistantTree> mTrees;
    };

    std::vector<DistantTreeType> readDistantTreeTypes(std::span<const std::byte> data);
    std::vector<DistantTreeGroup> readDistantTreeBlock(std::span<const std::byte> data);

    struct CrossedQuads
    {
        std::array<Vector3, 8> mPositions;
        std::array<Vector2, 8> mTextureCoordinates;
    };

    inline constexpr std::array<std::uint16_t, 12> sCrossedQuadsTriangles{ 0, 1, 2, 1, 3, 2, 4, 5, 6, 5, 7, 6 };

    CrossedQuads makeCrossedQuads(const DistantTreeType& type);
    CrossedQuads placeDistantTree(const CrossedQuads& quads, const DistantTree& tree);

    struct OblivionBillboard
    {
        Quad mCorners;
        Quad mTextureCoordinates;
    };

    std::optional<OblivionBillboard> makeOblivionBillboard(const Vector2& treeRecordSize);
}

#endif
