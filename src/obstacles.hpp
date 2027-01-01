// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_OBSTACLES_HPP
#define LIBSPT_OBSTACLES_HPP

#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    // The leaves that later ones may not come too near to, in a grid: each is in every cell that it can reach
    template <class Real>
    class Obstacles
    {
    public:
        explicit Obstacles(float longestReach);

        void add(const Vector3& centre);
        void clear();
        bool hasOneNear(const Vector3& centre, float reach) const;

    private:
        struct Entry
        {
            Vector3 mCentre;
            std::uint32_t mNext;
        };

        std::int32_t cellOf(Real coordinate) const;
        static std::size_t slotOf(std::int32_t x, std::int32_t y, std::int32_t z);

        static constexpr double sReachesPerCell = 4; // With 2 it is a little faster, for more memory

        float mLongestReach;
        double mCellsPerLength = 1 / (sReachesPerCell * static_cast<double>(mLongestReach));
        std::array<std::uint32_t, 1024> mFirstBySlot{};
        std::vector<Entry> mEntries;
    };

    extern template class Obstacles<float>;
    extern template class Obstacles<double>;
}

#endif
