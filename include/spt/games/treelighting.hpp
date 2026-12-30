// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_TREELIGHTING_HPP
#define LIBSPT_GAMES_TREELIGHTING_HPP

#include <spt/game.hpp>
#include <spt/games/shading.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace Spt
{
    struct GraphicsCard
    {
        std::string_view mDriverFile;
        std::int32_t mPixelShaderVersion = 0;
        std::int32_t mVertexShaderVersion = 0;
        std::int32_t mPixelShader2Slots = 0;
        bool mFiltersHalfFloats = false;
    };

    struct ShaderSettings
    {
        bool mForce1XShaders = false;
        bool mHighDynamicRange = false;
    };

    inline constexpr std::int32_t sNoShaderPackage = 0;

    std::int32_t chooseShaderPackage(const GraphicsCard& card, const ShaderSettings& settings, Game game);

    enum class LightRange : std::uint8_t
    {
        LimitedTo1, // shader packages 2 to 9
        High, // shader packages 10 to 19
    };

    struct NearbyLight
    {
        Vector3 mPosition;
        float mRadius = 0;
        Vector3 mColour;
    };

    // Positions and directions are in the tree's space
    struct TreeLights
    {
        Vector3 mAmbientColour;
        Vector3 mUnitVectorToSun;
        Vector3 mSunColour;
        std::vector<NearbyLight> mNearby;
    };

    float getFogAmount(float clipSpaceLength, const Fog& fog);

    // From the two distances in the room's record
    FogRange getRoomFogRange(const FogRange& record);

    enum class Place : std::uint8_t
    {
        Outdoors,
        Room,
    };

    // From the weather's record, or Fallout 3's image space. The game's setting replaces one that isn't above 0
    struct SunDimmers
    {
        float mSunlight = 0;
        float mTrees = 0;
    };

    // What to multiply the sun's colour by in the high range
    struct SunFactors
    {
        float mOnBranches = 1;
        float mOnLeaves = 1;
    };

    SunFactors getSunFactors(const SunDimmers& dimmers, Place place, Game game);

    struct BranchPoint
    {
        Vector3 mPosition;
        Vector3 mTangent;
        Vector3 mBinormal;
        Vector3 mNormal;
        float mShade = 1;
        float mClipSpaceLength = 0; // the fog's distance
    };

    inline constexpr ColourWithAlpha sFlatNormalMap{ .mColour = { .mX = 128.f / 255, .mY = 128.f / 255, .mZ = 1 },
        .mAlpha = 0 };

    struct BranchTexels
    {
        ColourWithAlpha mTexture;
        ColourWithAlpha mNormalMap = sFlatNormalMap;
        Vector3 mShadowMap{ .mX = 1, .mY = 1, .mZ = 1 };
        float mShadowMask = 0;
    };

    struct BranchLight
    {
        Vector3 mDiffuse;
        Vector3 mHighlight;
        float mShine = 0;
    };

    inline constexpr float sBranchGloss = 4;

    Vector3 getSunShadow(const BranchTexels& texels);

    BranchLight lightBranchFromSun(const BranchPoint& point, const BranchTexels& texels, const TreeLights& lights,
        const Vector3& camera, LightRange range, float gloss = sBranchGloss);

    BranchLight lightBranchFromNearby(const BranchPoint& point, const BranchTexels& texels, const NearbyLight& light,
        const Vector3& camera, LightRange range, float gloss = sBranchGloss);

    struct HighlightRange
    {
        float mFadeStart = 500;
        float mFadeLength = 300;
    };

    // Negative inside the sphere
    float getDistanceToSphere(const Vector3& from, const Vector3& centre, float radius);

    // Without a value the games draw no highlights at all
    std::optional<float> getHighlightFade(float distance, const HighlightRange& range = {});

    // Fallout 3 only
    bool isDroppedWhileFading(float textureAlpha, float treeFade);

    struct BranchShading
    {
        LightRange mRange = LightRange::High;
        bool mHasHighlights = true;
        float mGloss = sBranchGloss;
        float mSunHighlightFactor = 1;
        float mTreeFade = 1;
    };

    ColourWithAlpha shadeBranch(const BranchPoint& point, const BranchTexels& texels, const TreeLights& lights,
        const Vector3& camera, const std::optional<Fog>& fog = std::nullopt, const BranchShading& shading = {});

    Vector3 bendLeafNormal(const Vector3& leafNormal, const Vector2& cardCorner, float cornerBend);

    struct LeafPoint
    {
        Vector3 mPosition;
        Vector3 mNormal;
        float mShade = 1;
    };

    Vector3 lightLeaf(const LeafPoint& point, const TreeLights& lights, float sunFactor);

    struct FrondPoint
    {
        Vector3 mPosition;
        Vector3 mNormal;
        Vector3 mVertexColour{ .mX = 1, .mY = 1, .mZ = 1 };
    };

    Vector3 lightFrond(const FrondPoint& point, const TreeLights& lights, float sunFactor);

    ColourWithAlpha shadeLeafOrFrond(
        const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount);

    inline constexpr std::size_t sAttenuationMapSide = 128;

    std::vector<std::uint8_t> makeAttenuationMap();
}

#endif
