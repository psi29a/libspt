// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_FLARESHAPE_HPP
#define LIBSPT_FLARESHAPE_HPP

#include <spt/treefile.hpp>

#include <cstdint>
#include <vector>

namespace Spt
{
    // The C library's rand of the games' compiler
    class FlareRandom
    {
    public:
        explicit FlareRandom(std::int32_t seed)
            : mState(static_cast<std::uint32_t>(seed))
        {
        }

        template <class Real>
        float drawBetween(float low, float high);

    private:
        std::uint32_t mState;
    };

    template <class Real>
    class FlareShape
    {
    public:
        FlareShape(const Flares& flares, FlareRandom& random);

        float getScale(float angle, float x) const;

    private:
        struct Flare
        {
            float mAngle;
            float mWidth;
            float mLength;
            float mAmplitude;
        };

        float getEffect(const Flare& flare, float angle, float x) const;

        std::vector<Flare> mFlares;
        float mExponentAcross;
        float mExponentAlong;
    };

    extern template class FlareShape<float>;
    extern template class FlareShape<double>;
}

#endif
