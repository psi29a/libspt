// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LODFADE_HPP
#define LIBSPT_LODFADE_HPP

#include "arithmetic.hpp"

#include <spt/lodchoice.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    inline constexpr float sAlphaTest = 84;
    inline constexpr float sHighestAlphaTest = 255;

    inline constexpr std::int32_t sFadeWithHalfOffset = 2;

    struct LodFade
    {
        float mWidth = 0;
        float mExponent = 0;
        float mOffset = 0;
    };

    inline LodFade makeLodFade(const TreeFile& file)
    {
        const Lod& lod = file.mLod;
        return { .mWidth = lod.mLeafFadeWidth,
            .mExponent = lod.mLeafFadeExponent,
            .mOffset = lod.mChoice == sFadeWithHalfOffset ? 0.5f : file.mLeafFadeOffset };
    }

    template <class Real>
    Real awayFromHighest(float lodLevel)
    {
        return Real(1) - Real(lodLevel);
    }

    template <class Real>
    DrawnLod fadingLod(std::int32_t lod, float shown, float exponent)
    {
        const bool isPartlyShown = shown < 1;
        const float faded = power(isPartlyShown ? 1.f - shown : 0.f, exponent);
        return { .mLod = static_cast<std::size_t>(lod),
            .mAlphaTest = rounded(Real(faded) * (Real(sHighestAlphaTest) - Real(sAlphaTest)) + Real(sAlphaTest)) };
    }

    template <class Real>
    std::vector<DrawnLod> fadeBetweenLods(const LodFade& fade, float lodLevel, std::int32_t count)
    {
        const auto lodCount = static_cast<Real>(count);
        const Real away = awayFromHighest<Real>(lodLevel);
        const float width = fade.mWidth;
        const float exponent = fade.mExponent;
        const float share = rounded(Real(1) / lodCount);
        const float position = rounded(away / Real(share));
        std::int32_t nearest = truncated(position);
        if (rounded(Real(position) - static_cast<Real>(nearest)) >= 0.5f)
            ++nearest;
        const float distance = rounded(away - static_cast<Real>(nearest) * Real(share));
        if (nearest == 0 || nearest == count || width < std::abs(distance))
        {
            const std::int32_t only = std::min(truncated(away * lodCount), count - 1);
            return { { .mLod = static_cast<std::size_t>(only), .mAlphaTest = sAlphaTest } };
        }
        const float progress = rounded(Real(1) - (Real(width) - Real(distance)) / (Real(2) * Real(width)));
        const Real visible = Real(1) - Real(fade.mOffset);
        const float first = rounded(Real(1) - (Real(progress) - Real(fade.mOffset)) / visible);
        const float second = rounded(Real(progress) / visible);
        return { fadingLod<Real>(nearest - 1, first, exponent), fadingLod<Real>(nearest, second, exponent) };
    }
}

#endif
