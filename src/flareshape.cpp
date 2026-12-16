// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "flareshape.hpp"

#include "arithmetic.hpp"

#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Spt
{
    template <class Real>
    float FlareRandom::drawBetween(float low, float high)
    {
        mState = mState * 214013 + 2531011;
        const std::uint32_t number = (mState >> 16) & 0x7fff;
        const float fraction = static_cast<float>(number) / 32767.f;
        return rounded(Real(fraction) * Real(high - low) + Real(low));
    }

    template <class Real>
    FlareShape<Real>::FlareShape(const Flares& flares, FlareRandom& random)
        : mExponentAcross(flares.mExponentAcross)
        , mExponentAlong(flares.mExponentAlong)
    {
        constexpr std::int32_t mostFlares = 1000;
        if (flares.mCount > mostFlares)
            throw GrowthError("a branch level has too many flares");
        if (flares.mCount <= 0)
            return;
        const float phase = random.drawBetween<Real>(0, sTwoPi);
        const float step = sTwoPi / static_cast<float>(flares.mCount);
        mFlares.reserve(static_cast<std::size_t>(flares.mCount));
        for (std::int32_t i = 0; i < flares.mCount; ++i)
        {
            const float spacing = random.drawBetween<Real>(step * flares.mEvenness, step);
            float angle = rounded(Real(spacing) * static_cast<Real>(i) + Real(phase));
            if (angle > sTwoPi)
                angle -= sTwoPi;
            const float width = random.drawBetween<Real>(
                flares.mWidth - flares.mWidthVariance, flares.mWidthVariance + flares.mWidth);
            const float length = random.drawBetween<Real>(
                flares.mLength - flares.mLengthVariance, flares.mLengthVariance + flares.mLength);
            const float amplitude = random.drawBetween<Real>(
                flares.mAmplitude - flares.mAmplitudeVariance, flares.mAmplitudeVariance + flares.mAmplitude);
            mFlares.push_back(
                { .mAngle = angle, .mWidth = width / sDegreesPerRadian, .mLength = length, .mAmplitude = amplitude });
        }
    }

    template <class Real>
    float FlareShape<Real>::getEffect(const Flare& flare, float angle, float x) const
    {
        float flareAngle = flare.mAngle;
        if (std::abs(angle - flareAngle) > sPi)
        {
            if (flareAngle <= angle)
                flareAngle += sTwoPi;
            else
                angle += sTwoPi;
        }
        const float distance = std::abs(angle - flareAngle);
        const float height = flare.mLength - x;
        if (!(distance < flare.mWidth) || !(height > 0))
            return 0;
        const float along = power(height / flare.mLength, mExponentAlong);
        const float across = power(rounded(Real(1) - Real(distance) / Real(flare.mWidth)), mExponentAcross);
        return rounded(Real(along) * (Real(across) * Real(flare.mAmplitude)));
    }

    template <class Real>
    float FlareShape<Real>::getScale(float angle, float x) const
    {
        float effects = 0;
        for (const Flare& flare : mFlares)
            effects = getEffect(flare, angle, x) + effects;
        return effects + 1;
    }

    template class FlareShape<float>;
    template class FlareShape<double>;
}
