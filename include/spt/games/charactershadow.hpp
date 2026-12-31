// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_CHARACTERSHADOW_HPP
#define LIBSPT_GAMES_CHARACTERSHADOW_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <cstdint>

namespace Spt
{
    // Branches only, never leaves
    bool receivesCharacterShadows(std::int32_t shaderPackage);

    struct ShadowLight
    {
        Vector3 mPosition;
        float mRadius = 0;
        Vector3 mColour;
        float mStrength = 1;
    };

    // 0 to 1, with v downward
    struct ShadowMapPlaces
    {
        Vector2 mFirst;
        Vector2 mSecond;
    };

    ShadowMapPlaces getShadowMapPlaces(
        const Vector3& point, const Vector2& placeOnMap, const ShadowLight& light, Game game);

    float getShadowBias(std::int32_t shaderPackage, Game game);

    struct ShadowedPoint
    {
        Vector3 mPosition;
        float mDepth = 0;
        float mFirstTexel = 0;
        float mSecondTexel = 0;
        float mShownShare
            = 1; // of the shadow, by fog in Oblivion, by the light's angle and the bark's alpha in Fallout 3
    };

    // What to multiply the finished picture by
    Vector3 getCharacterShadow(const ShadowedPoint& point, const ShadowLight& light, float bias);
}

#endif
