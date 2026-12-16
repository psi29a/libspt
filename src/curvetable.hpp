// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_CURVETABLE_HPP
#define LIBSPT_CURVETABLE_HPP

#include "randomgenerator.hpp"

#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Spt
{
    template <class Real>
    class CurveTable
    {
    public:
        static constexpr std::size_t sSize = 500;

        CurveTable(const std::optional<Curve>& curve, std::int32_t tag);

        float read(float x, RandomGenerator& random) const;
        float readSpread(float x, RandomGenerator& random) const;

        const std::vector<Vector2>& getEntries() const { return mEntries; }

    private:
        std::size_t checkedIndex(double index) const;

        std::int32_t mTag;
        float mMinimum = 0;
        float mMaximum = 0;
        float mVariance = 0;
        std::vector<Vector2> mEntries;
    };

    extern template class CurveTable<float>;
    extern template class CurveTable<double>;
}

#endif
