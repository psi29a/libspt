// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/lamps.hpp>

#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    namespace
    {
        double distanceBetween(const Vector3& from, const Vector3& upTo)
        {
            return std::hypot(static_cast<double>(upTo.mX) - static_cast<double>(from.mX),
                static_cast<double>(upTo.mY) - static_cast<double>(from.mY),
                static_cast<double>(upTo.mZ) - static_cast<double>(from.mZ));
        }

        double distanceToObject(const NearbyLight& lamp, const BoundingSphere& object)
        {
            return distanceBetween(lamp.mPosition, object.mCentre) - static_cast<double>(object.mRadius);
        }

        // A lamp without a radius comes last, where the division gives no number
        double shareOfRadius(const NearbyLight& lamp, const BoundingSphere& object)
        {
            const double share = distanceToObject(lamp, object) / static_cast<double>(lamp.mRadius);
            return std::isnan(share) ? std::numeric_limits<double>::infinity() : share;
        }
    }

    bool isReachedByLamp(const BoundingSphere& object, const NearbyLight& lamp)
    {
        return distanceToObject(lamp, object) < static_cast<double>(lamp.mRadius);
    }

    std::vector<std::size_t> orderLamps(std::span<const NearbyLight> lamps, const BoundingSphere& object)
    {
        std::vector<double> shares;
        shares.reserve(lamps.size());
        for (const NearbyLight& lamp : lamps)
            shares.push_back(shareOfRadius(lamp, object));
        std::vector<std::size_t> order(lamps.size());
        std::iota(order.begin(), order.end(), std::size_t{ 0 });
        std::ranges::stable_sort(order, {}, [&](std::size_t number) { return shares[number]; });
        return order;
    }

    bool isLampInView(const NearbyLight& lamp, std::span<const ViewPlane> planes)
    {
        return std::ranges::all_of(planes, [&](const ViewPlane& plane) {
            const double inside = static_cast<double>(plane.mUnitNormal.mX) * static_cast<double>(lamp.mPosition.mX)
                + static_cast<double>(plane.mUnitNormal.mY) * static_cast<double>(lamp.mPosition.mY)
                + static_cast<double>(plane.mUnitNormal.mZ) * static_cast<double>(lamp.mPosition.mZ)
                - static_cast<double>(plane.mDistance);
            return inside > -static_cast<double>(lamp.mRadius);
        });
    }

    std::optional<float> getLampFade(const NearbyLight& lamp, const Vector3& camera, const LampFadeRange& range)
    {
        const double distance = distanceBetween(camera, lamp.mPosition) - static_cast<double>(lamp.mRadius);
        const double start = range.mStart;
        const double end = range.mEnd;
        if (distance < start || end == 0)
            return 1.f;
        if (distance > end)
            return std::nullopt;
        if (start == end)
            return 0.f;
        return static_cast<float>(1 - (distance - start) / (end - start));
    }

    std::vector<NearbyLight> chooseLamps(
        std::span<const NearbyLight> lamps, const BoundingSphere& object, const LampView& view)
    {
        std::vector<NearbyLight> chosen;
        for (const std::size_t number : orderLamps(lamps, object))
        {
            const NearbyLight& lamp = lamps[number];
            if (!isReachedByLamp(object, lamp) || !isLampInView(lamp, view.mPlanes))
                continue;
            const std::optional<float> fade = getLampFade(lamp, view.mCamera, view.mFadeRange);
            if (!fade.has_value())
                continue;
            NearbyLight& faded = chosen.emplace_back(lamp);
            faded.mColour = faded.mColour * *fade;
        }
        return chosen;
    }
}
