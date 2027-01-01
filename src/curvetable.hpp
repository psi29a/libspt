// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_CURVETABLE_HPP
#define LIBSPT_CURVETABLE_HPP

#include "randomgenerator.hpp"

#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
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

    // The entries between the first and the last have evenly spaced x
    struct CurveEntries
    {
        static constexpr std::size_t sSize = 500;

        Vector2 at(std::size_t index) const;

        std::array<float, sSize> mY{};
        float mFirstX = 0;
        float mLastX = 0;
    };

    // Many curves of a tree are equal, and sampling them is slow. The curves have to stay where they are
    template <class Real>
    class SharedCurves
    {
    public:
        std::shared_ptr<const CurveEntries> getEntries(std::span<const CurvePoint> points);

    private:
        struct Sampled
        {
            std::span<const CurvePoint> mPoints;
            std::shared_ptr<const CurveEntries> mEntries;
        };

        std::vector<Sampled> mSampled;
    };

    template <class Real>
    class CurveTable
    {
    public:
        static constexpr std::size_t sSize = CurveEntries::sSize;

        CurveTable(const std::optional<Curve>& curve, std::int32_t tag, MissingCurve missingCurve,
            SharedCurves<Real>& sharedCurves);
        CurveTable(const std::optional<Curve>&& temporary, std::int32_t tag, MissingCurve missingCurve,
            SharedCurves<Real>& sharedCurves) = delete;
        CurveTable(const std::optional<Curve>& curve, std::int32_t tag, MissingCurve missingCurve);

        float read(float x, RandomGenerator& random) const;
        float readSpread(float x, RandomGenerator& random) const;

        const CurveEntries& getEntries() const { return *mEntries; }

    private:
        std::size_t checkedIndex(double index) const;

        std::int32_t mTag;
        MissingCurve mMissingCurve;
        float mMinimum = 0;
        float mMaximum = 0;
        float mVariance = 0;
        std::shared_ptr<const CurveEntries> mEntries; // none without points
    };

    extern template class SharedCurves<float>;
    extern template class SharedCurves<double>;
    extern template class CurveTable<float>;
    extern template class CurveTable<double>;
}

#endif
