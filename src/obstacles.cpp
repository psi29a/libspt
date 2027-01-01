// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "obstacles.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <tuple>

namespace Spt
{
    namespace
    {
        constexpr std::uint32_t sNone = 0xffffffff;
        constexpr double sReachesPerCell = 4; // With 2 it is a little faster, for more memory

        bool isFinite(const Vector3& vector)
        {
            return std::isfinite(vector.mX) && std::isfinite(vector.mY) && std::isfinite(vector.mZ);
        }

        template <class Real>
        bool isNear(float other, float own, float reach)
        {
            return Real(other) - Real(reach) < Real(own) && Real(own) < Real(other) + Real(reach);
        }
    }

    template <class Real>
    Obstacles<Real>::Obstacles(float longestReach)
        : mLongestReach(longestReach)
        , mCellsPerLength(1 / (sReachesPerCell * static_cast<double>(longestReach)))
    {
        mFirstBySlot.fill(sNone);
    }

    template <class Real>
    std::int32_t Obstacles<Real>::cellOf(Real coordinate) const
    {
        constexpr double largest = std::numeric_limits<float>::max();
        constexpr double middleCell = 1 << 29; // keeps cells positive, so that the conversion rounds down
        const double cells = std::clamp(static_cast<double>(coordinate), -largest, largest) * mCellsPerLength;
        return static_cast<std::int32_t>(std::clamp(cells + middleCell, 0.0, 2 * middleCell));
    }

    template <class Real>
    std::size_t Obstacles<Real>::slotOf(std::int32_t x, std::int32_t y, std::int32_t z)
    {
        const std::uint32_t mixed = static_cast<std::uint32_t>(x) * 73856093u
            ^ static_cast<std::uint32_t>(y) * 19349663u ^ static_cast<std::uint32_t>(z) * 83492791u;
        return (mixed ^ (mixed >> 16)) % std::tuple_size_v<decltype(mFirstBySlot)>;
    }

    template <class Real>
    void Obstacles<Real>::add(const Vector3& centre)
    {
        if (!(mLongestReach > 0) || !isFinite(centre))
            return;
        if (mEntries.empty())
            mEntries.reserve(32);
        // Rounding keeps the order of numbers, so whatever isNear accepts is in one of these cells
        struct Cells
        {
            std::int32_t mFirst;
            std::int32_t mLast;
        };
        const auto cellsOf = [&](float value) {
            return Cells{ .mFirst = cellOf(Real(value) - Real(mLongestReach)),
                .mLast = cellOf(Real(value) + Real(mLongestReach)) };
        };
        const Cells cellsX = cellsOf(centre.mX);
        const Cells cellsY = cellsOf(centre.mY);
        const Cells cellsZ = cellsOf(centre.mZ);
        for (std::int32_t x = cellsX.mFirst; x <= cellsX.mLast; ++x)
            for (std::int32_t y = cellsY.mFirst; y <= cellsY.mLast; ++y)
                for (std::int32_t z = cellsZ.mFirst; z <= cellsZ.mLast; ++z)
                {
                    std::uint32_t& slot = mFirstBySlot[slotOf(x, y, z)];
                    mEntries.push_back({ .mCentre = centre, .mNext = slot });
                    slot = static_cast<std::uint32_t>(mEntries.size() - 1);
                }
    }

    template <class Real>
    void Obstacles<Real>::clear()
    {
        if (mEntries.empty())
            return;
        mEntries.clear();
        mFirstBySlot.fill(sNone);
    }

    template <class Real>
    bool Obstacles<Real>::hasOneNear(const Vector3& centre, float reach) const
    {
        if (mEntries.empty() || !isFinite(centre))
            return false;
        std::uint32_t index
            = mFirstBySlot[slotOf(cellOf(Real(centre.mX)), cellOf(Real(centre.mY)), cellOf(Real(centre.mZ)))];
        while (index != sNone)
        {
            const Entry& entry = mEntries[index];
            if (isNear<Real>(entry.mCentre.mX, centre.mX, reach) && isNear<Real>(entry.mCentre.mY, centre.mY, reach)
                && isNear<Real>(entry.mCentre.mZ, centre.mZ, reach))
                return true;
            index = entry.mNext;
        }
        return false;
    }

    template class Obstacles<float>;
    template class Obstacles<double>;
}
