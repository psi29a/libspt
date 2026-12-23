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
    enum class MissingCurve : std::uint8_t
    {
        ReadsAsZero,
        IsAnError,
    };

    // A curve with one point has a table of values that aren't numbers
    void requireUsablePoints(const std::optional<Curve>& curve, std::int32_t tag);

    template <class Real>
    class CurveTable
    {
    public:
        static constexpr std::size_t sSize = 500;

        CurveTable(const std::optional<Curve>& curve, std::int32_t tag, MissingCurve missingCurve);

        float read(float x, RandomGenerator& random) const;
        float readSpread(float x, RandomGenerator& random) const;

        const std::vector<Vector2>& getEntries() const { return mEntries; }

    private:
        std::size_t checkedIndex(double index) const;

        std::int32_t mTag;
        MissingCurve mMissingCurve;
        float mMinimum = 0;
        float mMaximum = 0;
        float mVariance = 0;
        std::vector<Vector2> mEntries;
    };

    extern template class CurveTable<float>;
    extern template class CurveTable<double>;
}

#endif
