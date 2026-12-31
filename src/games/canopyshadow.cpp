// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/canopyshadow.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>

namespace Spt
{
    namespace
    {
        constexpr double sCellSize = 4096;
        constexpr double sTexelSize = sCellSize / sCanopyMaskSide;

        std::int32_t getRadiusInTexels(std::int32_t radius)
        {
            constexpr std::int32_t largest = 1024;
            constexpr std::int32_t replacement = 300;
            const bool isUsable = radius > 0 && radius <= largest;
            return (isUsable ? radius : replacement) / static_cast<std::int32_t>(sTexelSize);
        }

        struct TexelRange
        {
            std::int32_t mBegin = 0;
            std::int32_t mEnd = 0;
        };

        TexelRange findTexels(double centre, std::int32_t radius, Game game)
        {
            if (game == Game::Oblivion)
                return { .mBegin = truncated(centre - radius), .mEnd = truncated(std::ceil(centre + radius)) };
            const std::int32_t middle = truncated(centre);
            if (middle < radius)
                return {};
            return { .mBegin = middle - radius, .mEnd = middle + radius };
        }

        // Null when the texel is in a cell that isn't loaded
        std::uint8_t* findTexel(const CanopyMasksAround& masks, std::int32_t column, std::int32_t row)
        {
            constexpr std::size_t side = sCanopyMaskSide;
            const auto fromWest = side + static_cast<std::size_t>(column);
            const auto fromSouth = side + static_cast<std::size_t>(row);
            CanopyMask* const mask = masks.at(fromSouth / side * 3 + fromWest / side);
            if (mask == nullptr)
                return nullptr;
            return &mask->at(fromSouth % side * side + fromWest % side);
        }

        bool isInCell(float place)
        {
            return place >= 0 && static_cast<double>(place) <= sCellSize;
        }
    }

    bool hasCanopyMask(Place place, std::string_view worldspaceCanopyPath, Game game)
    {
        return place == Place::Outdoors && (game == Game::Oblivion || !worldspaceCanopyPath.empty());
    }

    bool showsCanopyShadow(std::int32_t shaderPackage, float patternSize)
    {
        return shaderPackage >= 2 && std::trunc(patternSize) != 0;
    }

    bool marksCanopyMask(const Vector2& billboardSize)
    {
        constexpr float largestWithout = 200;
        return billboardSize.mX > largestWithout && billboardSize.mY > largestWithout;
    }

    std::int32_t getCanopyRadius(std::int32_t recordRadius, float referenceScale)
    {
        return truncated(rounded(static_cast<double>(recordRadius) * static_cast<double>(referenceScale)));
    }

    void markCanopyMask(const CanopyMasksAround& masks, const Vector2& placeInCell, std::int32_t radius, Game game,
        const std::function<float()>& getRandomNumber)
    {
        if (!isInCell(placeInCell.mX) || !isInCell(placeInCell.mY))
            return;
        const std::int32_t reach = getRadiusInTexels(radius);
        const double x = static_cast<double>(placeInCell.mX) / sTexelSize;
        const double y = static_cast<double>(placeInCell.mY) / sTexelSize;
        const TexelRange columns = findTexels(x, reach, game);
        const TexelRange rows = findTexels(y, reach, game);
        for (std::int32_t row = rows.mBegin; row < rows.mEnd; ++row)
            for (std::int32_t column = columns.mBegin; column < columns.mEnd; ++column)
            {
                const double distance = std::hypot(column - x, row - y);
                std::uint8_t* const texel = distance > reach ? nullptr : findTexel(masks, column, row);
                if (texel == nullptr)
                    continue;
                if (*texel != 0)
                    *texel = 255;
                else
                    *texel = static_cast<std::uint8_t>(
                        255 - 55 * static_cast<double>(getRandomNumber()) - 60 * distance / reach);
            }
    }

    CanopyMapArea getCanopyMapArea(std::int32_t loadedCellsAcross, std::int32_t centreCellX, std::int32_t centreCellY)
    {
        const double size = loadedCellsAcross * sCellSize;
        const auto findEdge = [&](std::int32_t cell) { return rounded((cell + 0.5) * sCellSize - size / 2); };
        return { .mSouthWestCorner = { .mX = findEdge(centreCellX), .mY = findEdge(centreCellY) },
            .mSize = rounded(size) };
    }

    Vector2 getCanopyPatternOffset(float hourOfDay)
    {
        constexpr double farthest = 15;
        const double angle = static_cast<double>(hourOfDay) * 15 * 2 * std::numbers::pi;
        return { .mX = rounded(farthest * std::sin(angle)), .mY = rounded(farthest * std::cos(0.7 * angle)) };
    }

    CanopyCoordinates getCanopyCoordinates(const Vector2& point, float referenceScale, const Vector2& patternOffset,
        const CanopyMapArea& area, float patternSize)
    {
        const auto onPattern = [&](float place, float offset) {
            return rounded(
                (static_cast<double>(place) / static_cast<double>(referenceScale) + static_cast<double>(offset))
                / static_cast<double>(patternSize));
        };
        const auto onMap = [&](float place, float edge) {
            return (static_cast<double>(place) - static_cast<double>(edge)) / static_cast<double>(area.mSize);
        };
        return { .mPattern
            = { .mX = onPattern(point.mX, patternOffset.mX), .mY = onPattern(point.mY, patternOffset.mY) },
            .mMask = { .mX = rounded(onMap(point.mX, area.mSouthWestCorner.mX)),
                .mY = rounded(1 - onMap(point.mY, area.mSouthWestCorner.mY)) } };
    }

    Vector3 getCanopyShadow(const Vector3& pattern, float mask)
    {
        const auto shade = [mask](float colour) {
            return rounded(1 + static_cast<double>(mask) * (static_cast<double>(colour) - 1));
        };
        return { .mX = shade(pattern.mX), .mY = shade(pattern.mY), .mZ = shade(pattern.mZ) };
    }

    std::optional<NearbyLight> chooseLampOnGrass(std::span<const NearbyLight> lamps, bool isPointLightingOn)
    {
        if (!isPointLightingOn || lamps.empty())
            return std::nullopt;
        return lamps.front();
    }

    Vector3 getLampLightOnGrass(const NearbyLight& lamp, const Vector3& bladePoint)
    {
        constexpr double strength = 0.4;
        const double share = std::hypot(static_cast<double>(lamp.mPosition.mX) - bladePoint.mX,
                                 static_cast<double>(lamp.mPosition.mY) - bladePoint.mY,
                                 static_cast<double>(lamp.mPosition.mZ) - bladePoint.mZ)
            / lamp.mRadius;
        return scaled(lamp.mColour, rounded(strength * std::max(0.0, 1 - share * share)));
    }

    Vector3 lightGrass(const GrassLights& lights, const Vector3& pattern, float mask, LightRange range, float strength)
    {
        const Vector3 shadow = getCanopyShadow(pattern, mask * std::clamp(strength, 0.f, 1.f));
        const auto shaded = [](float sun, float left) { return sun * left; };
        Vector3 light = sum(lights.mAmbientColour, forEachComponent(lights.mSunColour, shadow, shaded));
        if (!lights.mNearbyColour.has_value())
            return light;
        light = sum(light, *lights.mNearbyColour);
        if (range == LightRange::High)
            return light;
        return { .mX = std::min(light.mX, 1.f), .mY = std::min(light.mY, 1.f), .mZ = std::min(light.mZ, 1.f) };
    }
}
