// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_LEAFMESH_HPP
#define LIBSPT_GAMES_LEAFMESH_HPP

#include <spt/games/winddriver.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    struct LeafWindAndCorner
    {
        float mWindWeight = 0;
        float mWindMatrixTimes4 = 0;
        float mCornerAndColour = 0;
        float mSizeFactor = 1;
    };

    struct LeafMesh
    {
        std::vector<Vector3> mPositions;
        std::vector<Vector3> mNormals;
        std::vector<Vector2> mTextureCoordinates;
        std::vector<LeafWindAndCorner> mWindAndCorners;
        std::vector<std::uint32_t> mTriangles;
    };

    bool turnsLeafTextureOver(const TreeFile& file);

    struct WindMatrixNumbers
    {
        std::int32_t mFirst = 0;
        std::int32_t mCount = static_cast<std::int32_t>(sDrivenWindMatrixCount);
    };

    LeafMesh makeLeafMesh(
        const Tree& tree, std::size_t leafLod, bool turnTextureOver, const WindMatrixNumbers& matrices = {});

    inline constexpr std::size_t sLeafShaderCornerCount = 48;

    std::array<Vector2, sLeafShaderCornerCount> makeLeafShaderCorners(const Tree& tree);
}

#endif
