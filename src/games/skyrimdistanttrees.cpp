// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/skyrimdistanttrees.hpp>

#include "../arithmetic.hpp"
#include "blockdistance.hpp"

#include <spt/games/distanttrees.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace Spt
{
    std::string getSkyrimDistantTreeAtlas(std::string_view worldspace)
    {
        return std::string(R"(Textures\Terrain\)")
            .append(worldspace)
            .append(R"(\Trees\)")
            .append(worldspace)
            .append("TreeLOD.dds");
    }

    bool isSkyrimDistantTreeBlockLoaded(const DistantTreeBlock& block, const Vector2& viewer, float loadDistance)
    {
        return block.mLevel == sLoadedSkyrimDistantTreeBlockLevel
            && getDistanceToBlock(block, viewer) < static_cast<double>(loadDistance);
    }

    Vector3 lightSkyrimDistantTrees(float sunDirectionZ, const Vector3& sunColour, const Vector3& ambientColour)
    {
        return sum(ambientColour, scaled(sunColour, sunDirectionZ));
    }

    float getSkyrimFogAmount(float distance, const SkyrimFog& fog)
    {
        const float share = std::clamp(distance * fog.mScale - fog.mOffset, 0.f, 1.f);
        return std::min(std::pow(share, fog.mPower), fog.mMostAmount);
    }

    Vector3 shadeSkyrimDistantTree(
        const Vector3& textureColour, const Vector3& light, const SkyrimFog& fog, float fogAmount, float brightness)
    {
        const Vector3 fogColour = sum(fog.mNearColour, scaled(difference(fog.mFarColour, fog.mNearColour), fogAmount));
        const Vector3 lit = forEachComponent(textureColour, light, [](float one, float two) { return one * two; });
        return scaled(sum(scaled(lit, 1 - fogAmount), scaled(fogColour, fogAmount)), brightness);
    }
}
