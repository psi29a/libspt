// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_LAMPS_HPP
#define LIBSPT_GAMES_LAMPS_HPP

#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    // Around the branches or the leaves of a tree, which have lamps of their own
    struct BoundingSphere
    {
        Vector3 mCentre;
        float mRadius = 0;
    };

    bool isReachedByLamp(const BoundingSphere& object, const NearbyLight& lamp);

    // The lamps' numbers, the one that counts most first
    std::vector<std::size_t> orderLamps(std::span<const NearbyLight> lamps, const BoundingSphere& object);

    // A point p is inside where dot(mUnitNormal, p) is more than mDistance
    struct ViewPlane
    {
        Vector3 mUnitNormal;
        float mDistance = 0;
    };

    bool isLampInView(const NearbyLight& lamp, std::span<const ViewPlane> planes);

    struct LampFadeRange
    {
        float mStart = 1000;
        float mEnd = 1500;
    };

    // Without a value the games skip the lamp
    std::optional<float> getLampFade(const NearbyLight& lamp, const Vector3& camera, const LampFadeRange& range = {});

    struct LampView
    {
        Vector3 mCamera;
        std::vector<ViewPlane> mPlanes;
        LampFadeRange mFadeRange;
    };

    // For TreeLights::mNearby: in the games' order, with the fade in the colours
    std::vector<NearbyLight> chooseLamps(
        std::span<const NearbyLight> lamps, const BoundingSphere& object, const LampView& view);
}

#endif
