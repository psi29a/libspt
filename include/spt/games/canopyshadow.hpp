// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_CANOPYSHADOW_HPP
#define LIBSPT_GAMES_CANOPYSHADOW_HPP

#include <spt/game.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

namespace Spt
{
    // The shadow is one repeating picture of leaf shade, the pattern, and a mask that says where it shows

    inline constexpr std::string_view sCanopyPatternTexture = R"(Textures\Trees\CanopyShadow.dds)";

    // The path is NNAM of Fallout 3's worldspace record
    bool hasCanopyMask(Place place, std::string_view worldspaceCanopyPath, Game game);

    // The size is the tree record's BNAM
    bool marksCanopyMask(const Vector2& billboardSize);

    // From the sixth value of the tree record's CNAM. The result can be one that markCanopyMask replaces
    std::int32_t getCanopyRadius(std::int32_t recordRadius, float referenceScale);

    inline constexpr std::size_t sCanopyMaskSide = 64;

    // One cell of land, from its south-west corner: columns go east, rows north. Starts at 0
    using CanopyMask = std::array<std::uint8_t, sCanopyMaskSide * sCanopyMaskSide>;

    // Three by three cells in the order of CanopyMask, null where none is loaded
    using CanopyMasksAround = std::array<CanopyMask*, 9>;

    // The tree is in the middle cell, at a place counted from that cell's south-west corner.
    // The random numbers are from 0 to 1
    void markCanopyMask(const CanopyMasksAround& masks, const Vector2& placeInCell, std::int32_t radius, Game game,
        const std::function<float()>& getRandomNumber);

    inline constexpr std::size_t sCanopyMapSide = 256;

    // The square of land that the texture with all loaded cells' masks covers
    struct CanopyMapArea
    {
        Vector2 mSouthWestCorner;
        float mSize = 0;
    };

    CanopyMapArea getCanopyMapArea(std::int32_t loadedCellsAcross, std::int32_t centreCellX, std::int32_t centreCellY);

    inline constexpr float sCanopyPatternSize = 512; // iCanopyShadowScale

    bool showsCanopyShadow(std::int32_t shaderPackage, float patternSize = sCanopyPatternSize);

    Vector2 getCanopyPatternOffset(float hourOfDay);

    struct CanopyCoordinates
    {
        Vector2 mPattern;
        Vector2 mMask;
    };

    // The games leave the scale out of the point's place: it is turned and moved with its reference only.
    // With the place in the world and a scale of 1 the shadow is where it should be
    CanopyCoordinates getCanopyCoordinates(const Vector2& point, float referenceScale, const Vector2& patternOffset,
        const CanopyMapArea& area, float patternSize = sCanopyPatternSize);

    // What is left of the sun's light
    Vector3 getCanopyShadow(const Vector3& pattern, float mask);

    struct GrassLights
    {
        Vector3 mAmbientColour;
        Vector3 mSunColour;
        std::optional<Vector3> mNearbyColour = std::nullopt; // what is left of it at the blade
    };

    // Oblivion's only. The setting is bGrassPointLighting
    std::optional<NearbyLight> chooseLampOnGrass(std::span<const NearbyLight> lamps, bool isPointLightingOn = false);

    Vector3 getLampLightOnGrass(const NearbyLight& lamp, const Vector3& bladePoint);

    // The strength is fCanopyShadowGrassMult
    Vector3 lightGrass(
        const GrassLights& lights, const Vector3& pattern, float mask, LightRange range, float strength = 1);
}

#endif
