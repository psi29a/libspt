// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/leafmesh.hpp>

#include "names.hpp"

#include <spt/growtherror.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr std::size_t sCornerCount = 4;
        constexpr std::array<std::size_t, sCornerCount> sCornerOfVertex{ 2, 3, 0, 1 };
        constexpr std::array<std::uint32_t, 6> sTrianglesOfCard{ 3, 1, 2, 0, 1, 3 };

        float greenShareBelow1(std::uint8_t green)
        {
            constexpr float insteadOf1 = 0.99f;
            return green == 255 ? insteadOf1 : static_cast<float>(green) / 255.f;
        }
    }

    bool turnsLeafTextureOver(const TreeFile& file)
    {
        const auto nameOf = [](const LeafMap& map) { return withoutFolders(map.mTexture); };
        const std::vector<LeafMap>& maps = file.mLeaves.mMaps;
        return std::ranges::any_of(maps, [&](const LeafMap& map) { return nameOf(map) != nameOf(maps.front()); });
    }

    LeafMesh makeLeafMesh(
        const Tree& tree, std::size_t leafLod, bool turnTextureOver, const WindMatrixNumbers& matrices)
    {
        if (leafLod >= tree.mLeafLods.size())
            throw GrowthError("the tree has no such leaf LOD");
        const LeafLod& lod = tree.mLeafLods[leafLod];
        LeafMesh mesh;
        const std::size_t vertexCount = sCornerCount * lod.mLeaves.size();
        mesh.mPositions.reserve(vertexCount);
        mesh.mNormals.reserve(vertexCount);
        mesh.mTextureCoordinates.reserve(vertexCount);
        mesh.mWindAndCorners.reserve(vertexCount);
        mesh.mTriangles.reserve(sTrianglesOfCard.size() * lod.mLeaves.size());
        for (const Leaf& leaf : lod.mLeaves)
        {
            const Quad& coordinates
                = tree.mLeafTextureCoordinatesByMapEntry.at(static_cast<std::size_t>(leaf.mTextureMapEntry));
            const auto firstVertex = static_cast<std::uint32_t>(mesh.mPositions.size());
            const auto card = static_cast<std::size_t>(getLeafCard(leaf, tree.mLeafGroupCount));
            const std::uint8_t matrix = getWindMatrix(leaf.mWindMatrixInput, matrices.mFirst, matrices.mCount);
            for (std::size_t vertex = 0; vertex < sCornerCount; ++vertex)
            {
                mesh.mPositions.push_back(leaf.mCentre);
                mesh.mNormals.push_back(leaf.mNormal);
                const std::size_t heightSource = turnTextureOver ? sCornerCount - 1 - vertex : vertex;
                mesh.mTextureCoordinates.push_back(
                    { .mX = coordinates.at(vertex).mX, .mY = coordinates.at(heightSource).mY });
                mesh.mWindAndCorners.push_back({ .mWindWeight = leaf.mWindWeight,
                    .mWindMatrixTimes4 = 4.f * static_cast<float>(matrix),
                    .mCornerAndColour = static_cast<float>(sCornerOfVertex.at(vertex) + sCornerCount * card)
                        + greenShareBelow1(leaf.mColour[1]),
                    .mSizeFactor = lod.mSizeFactor });
            }
            for (const std::uint32_t vertex : sTrianglesOfCard)
                mesh.mTriangles.push_back(firstVertex + vertex);
        }
        return mesh;
    }

    std::array<Vector2, sLeafShaderCornerCount> makeLeafShaderCorners(const Tree& tree)
    {
        std::array<Vector2, sLeafShaderCornerCount> corners{};
        if (tree.mLeafLods.empty() || tree.mLeafGroupCount < 1)
            return corners;
        const std::vector<Quad>& cornersByMapEntry = tree.mLeafLods.front().mCornersByMapEntry;
        const auto groupCount = static_cast<std::size_t>(tree.mLeafGroupCount);
        for (std::size_t i = 0; i < corners.size(); ++i)
        {
            const std::size_t mapEntry = i / sCornerCount / groupCount;
            if (mapEntry < cornersByMapEntry.size())
                corners.at(i) = cornersByMapEntry[mapEntry].at(i % sCornerCount);
        }
        return corners;
    }
}
