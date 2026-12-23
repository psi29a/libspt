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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    namespace
    {
        template <class Real>
        struct Segment
        {
            std::array<Vector2, 4> mControlPoints;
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
        Vector2 between(const Vector2& from, const Vector2& upTo, float fraction)
        {
            const auto component
                = [&](float one, float two) { return rounded(Real(one) + Real(fraction) * (Real(two) - Real(one))); };
            return { .mX = component(from.mX, upTo.mX), .mY = component(from.mY, upTo.mY) };
        }

        template <class Real>
        std::vector<Segment<Real>> makeSegments(std::span<const CurvePoint> points)
        {
            std::vector<Segment<Real>> segments;
            segments.reserve(points.size() - 1);
            for (std::size_t i = 0; i + 1 < points.size(); ++i)
            {
                const CurvePoint& from = points[i];
                const CurvePoint& upTo = points[i + 1];
                const Vector2 leave = unitDirection<Real>(from.mDirection);
                const Vector2 arrive = unitDirection<Real>(upTo.mDirection);
                segments.push_back({ { from.mPosition,
                    { .mX = from.mPosition.mX + leave.mX * from.mDirectionLength,
                        .mY = from.mPosition.mY + leave.mY * from.mDirectionLength },
                    { .mX = upTo.mPosition.mX - arrive.mX * upTo.mDirectionLength,
                        .mY = upTo.mPosition.mY - arrive.mY * upTo.mDirectionLength },
                    upTo.mPosition } });
            }
            return segments;
        }

        template <class Real>
        Vector2 evaluate(const std::vector<Segment<Real>>& segments, const Vector2& lastPoint, float t)
        {
            const float position = rounded(static_cast<Real>(segments.size()) * Real(std::clamp(t, 0.f, 1.f)));
            const auto index = static_cast<std::size_t>(position);
            if (index >= segments.size())
                return lastPoint;
            const float fraction = position - static_cast<float>(index);
            std::array<Vector2, 4> points = segments[index].mControlPoints;
            for (std::size_t count = points.size() - 1; count > 0; --count)
                for (std::size_t i = 0; i < count; ++i)
                    points[i] = between<Real>(points[i], points[i + 1], fraction);
            return points.front();
        }

        template <class Real>
        std::vector<Vector2> makeEntries(std::span<const CurvePoint> points)
        {
            constexpr std::size_t size = CurveTable<Real>::sSize;
            const std::vector<Segment<Real>> segments = makeSegments<Real>(points);
            const Vector2 lastPoint = points.back().mPosition;
            const auto xOf = [](std::size_t entry) { return static_cast<float>(entry) / static_cast<float>(size); };

            std::vector<Vector2> samples(size, { .mX = sNotANumber, .mY = sNotANumber });
            for (std::size_t i = 0; i < size && !segments.empty(); ++i)
                samples[i] = evaluate(segments, lastPoint, xOf(i));

            std::vector<Vector2> entries(size);
            entries.front() = points.front().mPosition;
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
                entries[i]
                    = { .mX = x, .mY = rounded(Real(before.mY) + Real(fraction) * (Real(after.mY) - Real(before.mY))) };
            }
            entries.back() = lastPoint;
            return entries;
        }
    }

    void requireUsablePoints(const std::optional<Curve>& curve, std::int32_t tag)
    {
        if (curve.has_value() && curve->mPoints.size() == 1)
            throw GrowthError(std::format("the curve {} has a single point", tag));
    }

    template <class Real>
    CurveTable<Real>::CurveTable(const std::optional<Curve>& curve, std::int32_t tag, MissingCurve missingCurve)
        : mTag(tag)
        , mMissingCurve(missingCurve)
    {
        if (!curve.has_value() || curve->mPoints.empty())
            return;
        mMinimum = curve->mMinimum;
        mMaximum = curve->mMaximum;
        mVariance = curve->mVariance;
        mEntries = makeEntries<Real>(curve->mPoints);
    }

    template <class Real>
    std::size_t CurveTable<Real>::checkedIndex(double index) const
    {
        if (mEntries.empty())
            throw GrowthError(std::format("the curve {} is missing or has no points", mTag));
        // Reading at something that isn't a number gives something that isn't either, whatever the entry
        if (std::isnan(index))
            return 0;
        if (!(index > -1 && index < static_cast<double>(sSize)))
            throw GrowthError(std::format("the curve {} is read outside of 0 to 1", mTag));
        return static_cast<std::size_t>(index);
    }

    template <class Real>
    float CurveTable<Real>::read(float x, RandomGenerator& random) const
    {
        if (mEntries.empty() && mMissingCurve == MissingCurve::ReadsAsZero)
            return 0;
        if (DrawObserver* const observer = random.getObserver())
            observer->onCurveReading(this, x);
        constexpr float spacing = 0.0020040080416947603f;
        const std::size_t index = checkedIndex(Real(x) * Real(499));
        float y = mEntries.back().mY;
        if (index + 1 < sSize)
        {
            const float fraction = rounded((Real(x) - static_cast<Real>(index) * Real(spacing)) / Real(spacing));
            const float before = mEntries[index].mY;
            y = rounded(Real(before) + Real(fraction) * (Real(mEntries[index + 1].mY) - Real(before)));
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
        const float y = mEntries[checkedIndex(Real(x) * Real(499) + Real(0.5))].mY;
        return random.drawBetween(-mVariance * y, y * mVariance);
    }

    template class CurveTable<float>;
    template class CurveTable<double>;
}
