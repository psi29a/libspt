// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_DISTANTBILLBOARDS_HPP
#define LIBSPT_GAMES_DISTANTBILLBOARDS_HPP

#include <spt/games/shading.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/readtree.hpp> // IWYU pragma: export
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    struct BillboardTree
    {
        Vector3 mPosition;
        Vector3 mRotation;
        float mScalePercent = 100;
    };

    struct BillboardTreeGroup
    {
        std::uint32_t mTreeRecord = 0;
        std::vector<BillboardTree> mTrees;
    };

    std::vector<BillboardTreeGroup> readBillboardTrees(std::span<const std::byte> data);

    struct Billboard
    {
        Quad mCorners;
        Quad mTextureCoordinates;
    };

    std::optional<Billboard> makeBillboard(const Vector2& treeRecordSize);

    // Small trees have one too, unlike in the distance
    Billboard makeLastLodBillboard(float treeRecordHeight);

    // Both are in the tree's space, before the reference's scale
    Vector3 turnLastLodBillboardCorner(const Vector2& corner, const Vector3& camera);
    inline constexpr Vector3 sLastLodBillboardNormal{ .mX = 0, .mY = 0, .mZ = 1 };

    Vector3 lightLastLodBillboard(const Vector3& unitNormalInWorld, const SunLight& sun);

    Vector3 placeBillboardCorner(
        const Vector2& corner, const BillboardTree& tree, const Vector2& horizontalViewDirection);

    Vector3 lightBillboard(const BillboardTree& tree, const SunLight& sun);

    float getBillboardFogAmount(float distance, float fogStart, float fogEnd);

    float getBillboardFade(const Vector3& treePosition, const Vector3& camera, float fadeStart, float fadeLength);

    struct DistantGridSettings
    {
        std::int32_t mGridsToLoad = 5;
        std::int32_t mGridDistantCount = 25;
        std::int32_t mGridDistantTreeRange = 15;
        std::int32_t mGridDistantCountCity = 4;
        std::int32_t mGridDistantTreeRangeCity = 4;
        float mFadeDistance = 12288;
    };

    bool showsBillboards(std::int32_t cellsFromCentreX, std::int32_t cellsFromCentreY, bool worldspaceHasParent,
        const DistantGridSettings& settings = {});

    struct FadeRange
    {
        float mStart = 0;
        float mLength = 0;
    };

    FadeRange getBillboardFadeRange(
        const DistantGridSettings& settings = {}, const std::optional<FogRange>& fog = std::nullopt);

    inline constexpr float sBillboardKeepsAlphaAbove = 0.45f;
    inline constexpr float sBillboardMipmapBias = -0.75f;

    inline constexpr std::uint8_t sStandInBillboardKeepsAlphaAbove = 84;
    inline constexpr float sStandInBillboardMipmapBias = -0.25f;

    ColourWithAlpha shadeBillboard(
        const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount, float fade);
}

#endif
