// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/charactershadow.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Spt
{
    namespace
    {
        double getShareOfHalfRadius(const Vector3& point, const ShadowLight& light)
        {
            const Vector3 way = point - light.mPosition;
            const double distance
                = std::hypot(static_cast<double>(way.mX), static_cast<double>(way.mY), static_cast<double>(way.mZ));
            return std::clamp(2 * distance / light.mRadius, 0., 1.);
        }

        float limited(double value)
        {
            return rounded(std::clamp(value, 0., 1.));
        }
    }

    bool receivesCharacterShadows(std::int32_t shaderPackage)
    {
        return shaderPackage >= 3;
    }

    ShadowMapPlaces getShadowMapPlaces(
        const Vector3& point, const Vector2& placeOnMap, const ShadowLight& light, Game game)
    {
        const Vector2 first{ .mX = limited(placeOnMap.mX), .mY = limited(placeOnMap.mY) };
        const double toEdge = 1 - std::sqrt(getShareOfHalfRadius(point, light));
        const Vector2& start = game == Game::Fallout3 ? first : placeOnMap;
        const auto moved = [toEdge](float place) { return toEdge > 0 ? limited(place + 1 / (1500 * toEdge)) : 1.f; };
        return { .mFirst = first, .mSecond = { .mX = moved(start.mX), .mY = moved(start.mY) } };
    }

    float getShadowBias(std::int32_t shaderPackage, Game game)
    {
        constexpr float smallBias = 0.0001953125f;
        constexpr float largeBias = 0.001171875f;
        const bool isLarge = (shaderPackage >= 6 && shaderPackage <= 7) || shaderPackage >= 14;
        return game == Game::Fallout3 && isLarge ? largeBias : smallBias;
    }

    Vector3 getCharacterShadow(const ShadowedPoint& point, const ShadowLight& light, float bias)
    {
        const auto isLit = [&](float texel) { return point.mDepth - texel < bias; };
        if (isLit(point.mFirstTexel) || isLit(point.mSecondTexel))
            return { .mX = 1, .mY = 1, .mZ = 1 };
        constexpr double darkest = 0.6;
        const double share = getShareOfHalfRadius(point.mPosition, light);
        const double shown = darkest * light.mStrength * (1 - share * share) * point.mShownShare;
        const auto left = [shown](float colour) { return rounded(1 - shown * colour); };
        return { .mX = left(light.mColour.mX), .mY = left(light.mColour.mY), .mZ = left(light.mColour.mZ) };
    }
}
