// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/treelighting.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/games/shading.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace Spt
{
    namespace
    {
        bool startsWithInAnyCase(std::string_view text, std::string_view lowerCaseStart)
        {
            const auto lowered = [](char letter) {
                return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
            };
            return text.size() >= lowerCaseStart.size()
                && std::equal(lowerCaseStart.begin(), lowerCaseStart.end(), text.begin(),
                    [&](char expected, char letter) { return expected == lowered(letter); });
        }

        class Triple
        {
        public:
            Triple(double x, double y, double z)
                : mX(x)
                , mY(y)
                , mZ(z)
            {
            }

            explicit Triple(const Vector3& vector)
                : Triple(vector.mX, vector.mY, vector.mZ)
            {
            }

            Vector3 toFloats() const { return { .mX = rounded(mX), .mY = rounded(mY), .mZ = rounded(mZ) }; }

            double dot(const Triple& other) const { return mX * other.mX + mY * other.mY + mZ * other.mZ; }

            double getLength() const { return std::sqrt(dot(*this)); }

            Triple normalised() const
            {
                const double length = getLength();
                return length > 0 ? *this * (1 / length) : *this;
            }

            Triple limited(double low, double high) const
            {
                return { std::clamp(mX, low, high), std::clamp(mY, low, high), std::clamp(mZ, low, high) };
            }

            Triple operator+(const Triple& other) const { return { mX + other.mX, mY + other.mY, mZ + other.mZ }; }
            Triple operator-(const Triple& other) const { return *this + other * -1; }
            Triple operator*(const Triple& other) const { return { mX * other.mX, mY * other.mY, mZ * other.mZ }; }
            Triple operator*(double factor) const { return { mX * factor, mY * factor, mZ * factor }; }

        private:
            double mX;
            double mY;
            double mZ;
        };

        double limitedTo1(double value)
        {
            return std::clamp(value, 0.0, 1.0);
        }

        Triple inTangentSpace(const BranchPoint& point, const Triple& direction)
        {
            return Triple(Triple(point.mTangent).dot(direction), Triple(point.mBinormal).dot(direction),
                Triple(point.mNormal).dot(direction))
                .normalised();
        }

        struct ArrivingLight
        {
            Triple mUnitVectorToLight;
            Triple mColour;
            double mAttenuation;
        };

        ArrivingLight arriving(const NearbyLight& light, const Vector3& position)
        {
            const Triple offset = Triple(light.mPosition) - Triple(position);
            const double share = offset.getLength() / light.mRadius;
            return { .mUnitVectorToLight = offset.normalised(),
                .mColour = Triple(light.mColour),
                .mAttenuation = std::max(1 - share * share, 0.0) };
        }

        BranchLight lightBranch(const BranchPoint& point, const BranchTexels& texels, const ArrivingLight& light,
            const Triple& shadow, const Vector3& camera, LightRange range, float gloss)
        {
            const Triple normal = (Triple(texels.mNormalMap.mColour) - Triple(0.5, 0.5, 0.5)).normalised();
            const Triple toCamera = (Triple(camera) - Triple(point.mPosition)).normalised();
            const Triple halfway = (light.mUnitVectorToLight + toCamera).normalised();
            const double facing = normal.dot(inTangentSpace(point, light.mUnitVectorToLight));

            Triple diffuse = light.mColour * limitedTo1(facing);
            if (range == LightRange::LimitedTo1)
                diffuse = diffuse.limited(0, 1);

            constexpr double fullShineAbove = 0.2;
            double shine = texels.mNormalMap.mAlpha
                * std::pow(limitedTo1(normal.dot(inTangentSpace(point, halfway))), static_cast<double>(gloss));
            if (facing <= fullShineAbove)
                shine *= std::max(facing + 0.5, 0.0);
            shine *= light.mAttenuation;

            return { .mDiffuse = (diffuse * shadow * light.mAttenuation).toFloats(),
                .mHighlight = (light.mColour * shine).toFloats(),
                .mShine = rounded(shine) };
        }

        Triple lightFromNearby(const Vector3& position, const Vector3& normal, const NearbyLight& light)
        {
            const Triple offset = Triple(light.mPosition) - Triple(position);
            const double share = limitedTo1(offset.getLength() / light.mRadius);
            const double facing = limitedTo1(Triple(normal).dot(offset.normalised()));
            return Triple(light.mColour) * (facing * (1 - share * share));
        }

        Vector3 lightVertex(const Vector3& position, const Vector3& normal, const Triple& vertexColour,
            const TreeLights& lights, float sunFactor)
        {
            const double sunShare = limitedTo1(Triple(normal).dot(Triple(lights.mUnitVectorToSun)));
            Triple light
                = (Triple(lights.mSunColour) * (sunShare * sunFactor) + Triple(lights.mAmbientColour)) * vertexColour;
            if (!lights.mNearby.empty())
                light = light + lightFromNearby(position, normal, lights.mNearby.front());
            return light.toFloats();
        }

        Triple withFog(const Triple& colour, const Vector3& fogColour, double fogAmount)
        {
            return colour + (Triple(fogColour) - colour) * fogAmount;
        }
    }

    std::int32_t chooseShaderPackage(const GraphicsCard& card, const ShaderSettings& settings, Game game)
    {
        if (card.mPixelShaderVersion == 0 || card.mVertexShaderVersion == 0)
            return sNoShaderPackage;
        if (card.mPixelShaderVersion == 1 || card.mVertexShaderVersion == 1 || settings.mForce1XShaders)
            return 1;

        const bool isNvidia = startsWithInAnyCase(card.mDriverFile, "nv");
        if (!isNvidia && !startsWithInAnyCase(card.mDriverFile, "ati"))
            return 2;

        constexpr std::int32_t fewestSlots = 96;
        constexpr std::int32_t slotsOfShortShaders = 255;
        if (card.mPixelShader2Slots <= fewestSlots)
            return isNvidia ? 5 : 8;
        const bool hasLongShaders = game == Game::Fallout3
            ? card.mPixelShaderVersion >= 3 && card.mVertexShaderVersion >= 3
            : card.mPixelShader2Slots > slotsOfShortShaders;
        if (!settings.mHighDynamicRange)
            return (isNvidia ? 3 : 6) + (hasLongShaders ? 1 : 0);
        return (isNvidia ? 10 : 14) + (hasLongShaders ? 2 : 0) + (card.mFiltersHalfFloats ? 1 : 0);
    }

    float getFogAmount(float clipSpaceLength, const Fog& fog)
    {
        const double start = fog.mRange.mStart;
        const double end = fog.mRange.mEnd;
        return rounded(
            std::pow(1 - limitedTo1((end - clipSpaceLength) / (end - start)), static_cast<double>(fog.mPower)));
    }

    FogRange getRoomFogRange(const FogRange& record)
    {
        constexpr float farthest = 163840;
        constexpr float startShare = 0.17000001668930054f;
        const float end = record.mEnd > 0 && record.mEnd <= farthest ? record.mEnd : farthest;
        const float start = record.mStart > 0 && record.mStart <= end ? record.mStart : end * startShare;
        return { .mStart = start, .mEnd = end };
    }

    SunFactors getSunFactors(const SunDimmers& dimmers, Place place, Game game)
    {
        constexpr SunDimmers oblivionSettings{ .mSunlight = 1.3f, .mTrees = 1.2f };
        constexpr SunDimmers fallout3Settings{ .mSunlight = 1.5f, .mTrees = 1 };
        const SunDimmers& settings = game == Game::Fallout3 ? fallout3Settings : oblivionSettings;
        const float sunlight = dimmers.mSunlight > 0 ? dimmers.mSunlight : settings.mSunlight;
        const float trees = dimmers.mTrees > 0 ? dimmers.mTrees : settings.mTrees;
        const float onBranches = place == Place::Outdoors ? sunlight : 1;
        return { .mOnBranches = onBranches, .mOnLeaves = onBranches * trees };
    }

    Vector3 getSunShadow(const BranchTexels& texels)
    {
        return getCanopyShadow(texels.mShadowMap, texels.mShadowMask);
    }

    BranchLight lightBranchFromSun(const BranchPoint& point, const BranchTexels& texels, const TreeLights& lights,
        const Vector3& camera, LightRange range, float gloss)
    {
        const ArrivingLight sun{ .mUnitVectorToLight = Triple(lights.mUnitVectorToSun),
            .mColour = Triple(lights.mSunColour),
            .mAttenuation = 1 };
        return lightBranch(point, texels, sun, Triple(getSunShadow(texels)), camera, range, gloss);
    }

    BranchLight lightBranchFromNearby(const BranchPoint& point, const BranchTexels& texels, const NearbyLight& light,
        const Vector3& camera, LightRange range, float gloss)
    {
        return lightBranch(point, texels, arriving(light, point.mPosition), Triple(1, 1, 1), camera, range, gloss);
    }

    float getDistanceToSphere(const Vector3& from, const Vector3& centre, float radius)
    {
        const Vector3 offset = difference(centre, from);
        return rounded(std::sqrt(static_cast<double>(Spt::dot<float>(offset, offset)))) - radius;
    }

    std::optional<float> getHighlightFade(float distance, const HighlightRange& range)
    {
        const float end = range.mFadeStart + range.mFadeLength;
        if (end != 0 && distance >= end)
            return std::nullopt;
        if (distance < range.mFadeStart || end <= 0)
            return 1.f;
        return 1.f - (distance - range.mFadeStart) / (end - range.mFadeStart);
    }

    bool isDroppedWhileFading(float textureAlpha, float treeFade)
    {
        return treeFade < 1 && textureAlpha < 1;
    }

    ColourWithAlpha shadeBranch(const BranchPoint& point, const BranchTexels& texels, const TreeLights& lights,
        const Vector3& camera, const std::optional<Fog>& fog, const BranchShading& shading)
    {
        const BranchLight sun = lightBranchFromSun(point, texels, lights, camera, shading.mRange, shading.mGloss);
        Triple light = Triple(lights.mAmbientColour) + Triple(sun.mDiffuse);
        Triple highlights
            = (Triple(sun.mHighlight) * shading.mSunHighlightFactor).limited(0, 1) * Triple(getSunShadow(texels));
        for (const NearbyLight& nearby : lights.mNearby)
        {
            const BranchLight lit
                = lightBranchFromNearby(point, texels, nearby, camera, shading.mRange, shading.mGloss);
            light = light + Triple(lit.mDiffuse);
            highlights = highlights + Triple(lit.mHighlight).limited(0, 1);
        }
        light = light.limited(0, shading.mRange == LightRange::LimitedTo1 ? 1 : HUGE_VAL);

        Triple colour = light * Triple(texels.mTexture.mColour) * point.mShade;
        if (shading.mHasHighlights)
            colour = colour + highlights;
        if (fog.has_value())
            colour = withFog(colour, fog->mColour, getFogAmount(point.mClipSpaceLength, *fog));
        return { .mColour = colour.toFloats(), .mAlpha = texels.mTexture.mAlpha * shading.mTreeFade };
    }

    Vector3 bendLeafNormal(const Vector3& leafNormal, const Vector2& cardCorner, float cornerBend)
    {
        const Triple corner(0, cardCorner.mX, cardCorner.mY);
        const double length = corner.getLength();
        const Triple bend = length > 0 ? corner * (cornerBend / length) : corner;
        return (bend + Triple(leafNormal)).normalised().toFloats();
    }

    Vector3 lightLeaf(const LeafPoint& point, const TreeLights& lights, float sunFactor)
    {
        const Triple shade(point.mShade, point.mShade, point.mShade);
        return lightVertex(point.mPosition, point.mNormal, shade, lights, sunFactor);
    }

    // hypothesis: no game draws fronds, and with a nearby light their shaders take the sun from its
    // direction. This lights them as leaves then, as docs/spec/tree-lighting.md suggests
    Vector3 lightFrond(const FrondPoint& point, const TreeLights& lights, float sunFactor)
    {
        return lightVertex(point.mPosition, point.mNormal, Triple(point.mVertexColour), lights, sunFactor);
    }

    ColourWithAlpha shadeLeafOrFrond(
        const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount)
    {
        return { .mColour = withFog(Triple(texel.mColour) * Triple(light), fogColour, fogAmount).toFloats(),
            .mAlpha = texel.mAlpha };
    }

    std::vector<std::uint8_t> makeAttenuationMap()
    {
        constexpr double centre = 63.5;
        const auto squaredShare = [](std::size_t texel) {
            const double share = (static_cast<double>(texel) - centre) / centre;
            return share * share;
        };
        std::vector<std::uint8_t> map;
        map.reserve(sAttenuationMapSide * sAttenuationMapSide);
        for (std::size_t y = 0; y < sAttenuationMapSide; ++y)
            for (std::size_t x = 0; x < sAttenuationMapSide; ++x)
                map.push_back(static_cast<std::uint8_t>(255 * std::min(squaredShare(x) + squaredShare(y), 1.0)));
        return map;
    }
}
