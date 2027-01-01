// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "curvetable.hpp"

#include "arithmetic.hpp"
#include "randomgenerator.hpp"

#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace Spt
{
    namespace
    {
        // The control points of a Bézier curve
        struct Segment
        {
            std::array<float, 4> mX;
            std::array<float, 4> mY;
        };

        template <class Real>
        Vector2 unitDirection(const Vector2& direction)
        {
            float lengthSquared = direction.mX * direction.mX;
            lengthSquared = rounded(Real(lengthSquared) + Real(direction.mY) * Real(direction.mY));
            const float length = std::sqrt(lengthSquared);
            if (length == 0)
                return direction;
            return { .mX = direction.mX / length, .mY = direction.mY / length };
        }

        template <class Real>
        Segment makeSegment(const CurvePoint& from, const CurvePoint& upTo)
        {
            const Vector2 leave = unitDirection<Real>(from.mDirection);
            const Vector2 arrive = unitDirection<Real>(upTo.mDirection);
            return {
                .mX = { from.mPosition.mX, from.mPosition.mX + leave.mX * from.mDirectionLength,
                    upTo.mPosition.mX - arrive.mX * upTo.mDirectionLength, upTo.mPosition.mX },
                .mY = { from.mPosition.mY, from.mPosition.mY + leave.mY * from.mDirectionLength,
                    upTo.mPosition.mY - arrive.mY * upTo.mDirectionLength, upTo.mPosition.mY },
            };
        }

        template <class Real>
        float evaluate(const std::array<float, 4>& points, float fraction)
        {
            const auto between = [fraction](float from, float upTo) {
                return rounded(Real(from) + Real(fraction) * (Real(upTo) - Real(from)));
            };
            const float first = between(points[0], points[1]);
            const float second = between(points[1], points[2]);
            const float third = between(points[2], points[3]);
            return between(between(first, second), between(second, third));
        }

        using Samples = std::array<Vector2, CurveEntries::sSize>;

        float xOf(std::size_t entry)
        {
            return static_cast<float>(entry) / static_cast<float>(CurveEntries::sSize);
        }

        template <class Real>
        Samples sample(std::span<const CurvePoint> points)
        {
            constexpr std::size_t size = CurveEntries::sSize;
            Samples samples;
            const std::size_t segmentCount = points.size() - 1;
            if (segmentCount == 0)
            {
                samples.fill({ .mX = sNotANumber, .mY = sNotANumber });
                return samples;
            }
            std::array<float, size> positions;
            for (std::size_t i = 0; i < size; ++i)
                positions[i] = rounded(static_cast<Real>(segmentCount) * Real(xOf(i)));

            samples.fill(points.back().mPosition);
            std::array<float, size> samplesX;
            std::array<float, size> samplesY;
            const auto segmentOf = [&](std::size_t entry) { return static_cast<std::size_t>(positions[entry]); };
            for (std::size_t first = 0; first < size && segmentOf(first) < segmentCount;)
            {
                const std::size_t index = segmentOf(first);
                const auto start = static_cast<float>(index);
                std::size_t last = first + 1;
                while (last < size && segmentOf(last) == index)
                    ++last;
                const Segment segment = makeSegment<Real>(points[index], points[index + 1]);
                // Loops this plain let the compiler do several at once
                for (std::size_t i = first; i < last; ++i)
                    samplesX[i] = evaluate<Real>(segment.mX, positions[i] - start);
                for (std::size_t i = first; i < last; ++i)
                    samplesY[i] = evaluate<Real>(segment.mY, positions[i] - start);
                for (std::size_t i = first; i < last; ++i)
                    samples[i] = { .mX = samplesX[i], .mY = samplesY[i] };
                first = last;
            }
            return samples;
        }

        template <class Real>
        CurveEntries makeEntries(std::span<const CurvePoint> points)
        {
            constexpr std::size_t size = CurveEntries::sSize;
            const Samples samples = sample<Real>(points);
            CurveEntries entries;
            entries.mFirstX = points.front().mPosition.mX;
            entries.mLastX = points.back().mPosition.mX;
            entries.mY.front() = points.front().mPosition.mY;
            std::size_t found = 0;
            for (std::size_t i = 1; i + 1 < size; ++i)
            {
                const float x = xOf(i);
                for (std::size_t sample = found; sample + 1 < size; ++sample)
                {
                    if (samples[sample].mX <= x && x < samples[sample + 1].mX)
                    {
                        found = sample;
                        break;
                    }
                }
                const Vector2& before = samples[found];
                const Vector2& after = samples[found + 1];
                const float fraction = rounded((Real(x) - Real(before.mX)) / (Real(after.mX) - Real(before.mX)));
                entries.mY[i] = rounded(Real(before.mY) + Real(fraction) * (Real(after.mY) - Real(before.mY)));
            }
            entries.mY.back() = points.back().mPosition.mY;
            return entries;
        }

        // By their bits: 0 and -0 give different tables
        bool areSame(std::span<const CurvePoint> left, std::span<const CurvePoint> right)
        {
            using Bits = std::array<std::uint32_t, sizeof(CurvePoint) / sizeof(std::uint32_t)>;
            return std::ranges::equal(
                left, right, {}, std::bit_cast<Bits, CurvePoint>, std::bit_cast<Bits, CurvePoint>);
        }
    }

    void requireUsablePoints(const std::optional<Curve>& curve, std::int32_t tag)
    {
        if (curve.has_value() && curve->mPoints.size() == 1)
            throw GrowthError("the curve " + std::to_string(tag) + " has a single point");
    }

    Vector2 CurveEntries::at(std::size_t index) const
    {
        const float x = index == 0 ? mFirstX : index + 1 == sSize ? mLastX : xOf(index);
        return { .mX = x, .mY = mY.at(index) };
    }

    template <class Real>
    std::shared_ptr<const CurveEntries> SharedCurves<Real>::getEntries(std::span<const CurvePoint> points)
    {
        const auto known
            = std::ranges::find_if(mSampled, [&](const Sampled& sampled) { return areSame(sampled.mPoints, points); });
        if (known != mSampled.end())
            return known->mEntries;
        constexpr std::size_t usualCount = 8;
        if (mSampled.empty())
            mSampled.reserve(usualCount);
        mSampled.push_back(
            { .mPoints = points, .mEntries = std::make_shared<const CurveEntries>(makeEntries<Real>(points)) });
        return mSampled.back().mEntries;
    }

    template <class Real>
    CurveTable<Real>::CurveTable(const std::optional<Curve>& curve, std::int32_t tag, MissingCurve missingCurve,
        SharedCurves<Real>& sharedCurves)
        : mTag(tag)
        , mMissingCurve(missingCurve)
    {
        if (!curve.has_value() || curve->mPoints.empty())
            return;
        mMinimum = curve->mMinimum;
        mMaximum = curve->mMaximum;
        mVariance = curve->mVariance;
        mEntries = sharedCurves.getEntries(curve->mPoints);
    }

    template <class Real>
    CurveTable<Real>::CurveTable(const std::optional<Curve>& curve, std::int32_t tag, MissingCurve missingCurve)
        : mTag(tag)
        , mMissingCurve(missingCurve)
    {
        SharedCurves<Real> notShared;
        *this = CurveTable(curve, tag, missingCurve, notShared);
    }

    template <class Real>
    std::size_t CurveTable<Real>::checkedIndex(double index) const
    {
        if (mEntries == nullptr)
            throw GrowthError("the curve " + std::to_string(mTag) + " is missing or has no points");
        // Reading at something that isn't a number gives something that isn't either, whatever the entry
        if (std::isnan(index))
            return 0;
        if (!(index > -1 && index < static_cast<double>(sSize)))
            throw GrowthError("the curve " + std::to_string(mTag) + " is read outside of 0 to 1");
        return static_cast<std::size_t>(index);
    }

    template <class Real>
    float CurveTable<Real>::read(float x, RandomGenerator& random) const
    {
        if (mEntries == nullptr && mMissingCurve == MissingCurve::ReadsAsZero)
            return 0;
        if (DrawObserver* const observer = random.getObserver())
            observer->onCurveReading(this, x);
        constexpr float spacing = 0.0020040080416947603f;
        const std::size_t index = checkedIndex(Real(x) * Real(499));
        float y = mEntries->mY.back();
        if (index + 1 < sSize)
        {
            const float fraction = rounded((Real(x) - static_cast<Real>(index) * Real(spacing)) / Real(spacing));
            const float before = mEntries->mY[index];
            y = rounded(Real(before) + Real(fraction) * (Real(mEntries->mY[index + 1]) - Real(before)));
        }
        const float value = rounded((Real(mMaximum) - Real(mMinimum)) * Real(y) + Real(mMinimum));
        if constexpr (sIsFallout3<Real>)
            return rounded(static_cast<double>(value) + random.drawUnroundedBetween(-mVariance, mVariance));
        else
            return rounded(static_cast<double>(value) + static_cast<double>(random.drawBetween(-mVariance, mVariance)));
    }

    template <class Real>
    float CurveTable<Real>::readSpread(float x, RandomGenerator& random) const
    {
        if (DrawObserver* const observer = random.getObserver())
            observer->onCurveSpread(this, x);
        const std::size_t index = checkedIndex(Real(x) * Real(499) + Real(0.5));
        const float y = mEntries->mY[index];
        return random.drawBetween(-mVariance * y, y * mVariance);
    }

    template class SharedCurves<float>;
    template class SharedCurves<double>;
    template class CurveTable<float>;
    template class CurveTable<double>;
}
