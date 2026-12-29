// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_DISTANTTREES_HPP
#define LIBSPT_GAMES_DISTANTTREES_HPP

#include <spt/games/shading.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/readtree.hpp> // IWYU pragma: export
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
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

    // Fallout 3 and the 2011 edition of Skyrim
    inline constexpr std::uint8_t sCrossedQuadsKeepAlphaAbove = 128;

    struct DistantTreeBlock
    {
        std::int32_t mLevel = 8; // the cells along each side: Fallout 3 loads blocks of 8, Skyrim of 4
        std::int32_t mCellX = 0;
        std::int32_t mCellY = 0;
    };

    // From here on Fallout 3 only; skyrimdistanttrees.hpp has what Skyrim does instead

    Vector3 lightCrossedQuads(const SunLight& sun);

    std::string getDistantTreeAtlas(std::string_view worldspace);

    std::uint32_t getDistantTreeReference(std::uint32_t referenceFormId, bool pluginHasMasters);

    inline constexpr std::int32_t sLoadedDistantTreeBlockLevel = 8;

    bool isDistantTreeBlockLoaded(const DistantTreeBlock& block, const Vector2& viewer, float loadDistance);

    float getDistantTreeFogAmount(float distance, float fogStart, float fogEnd, float fogPower);

    ColourWithAlpha shadeDistantTree(
        const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount);
    ColourWithAlpha shadeDistantTreeSilhouette(
        float textureAlpha, const Vector3& light, const Vector3& fogColour, float fogAmount);
}

#endif
