// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_SKYRIMDISTANTTREES_HPP
#define LIBSPT_GAMES_SKYRIMDISTANTTREES_HPP

#include <spt/games/distanttrees.hpp>
#include <spt/treefile.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace Spt
{
    // The .lst and .btt files are read, and the trees placed, with distanttrees.hpp.
    // Fog is the 2011 edition's; the Special Edition draws the texture times the light.

    std::string getSkyrimDistantTreeAtlas(std::string_view worldspace);

    inline constexpr std::int32_t sLoadedSkyrimDistantTreeBlockLevel = 4;

    // The load distance is fTreeLoadDistance
    bool isSkyrimDistantTreeBlockLoaded(const DistantTreeBlock& block, const Vector2& viewer, float loadDistance);

    Vector3 lightSkyrimDistantTrees(float sunDirectionZ, const Vector3& sunColour, const Vector3& ambientColour);

    struct SkyrimFog
    {
        float mScale = 0;
        float mOffset = 0;
        float mPower = 1;
        float mMostAmount = 1;
        Vector3 mNearColour;
        Vector3 mFarColour;
    };

    float getSkyrimFogAmount(float distance, const SkyrimFog& fog);

    Vector3 shadeSkyrimDistantTree(
        const Vector3& textureColour, const Vector3& light, const SkyrimFog& fog, float fogAmount, float brightness);
}

#endif
