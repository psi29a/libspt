// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "largeangle.hpp"

#include <cmath>
#include <cstdint>
#include <limits>

// In whole numbers, so that every compiler and processor gives the same result
namespace Spt
{
    namespace
    {
        struct WideInteger
        {
            std::uint64_t mHigh = 0;
            std::uint64_t mLow = 0;
        };

        bool isLess(const WideInteger& left, const WideInteger& right)
        {
            return left.mHigh != right.mHigh ? left.mHigh < right.mHigh : left.mLow < right.mLow;
        }

        WideInteger doubled(const WideInteger& value)
        {
            return { .mHigh = value.mHigh << 1 | value.mLow >> 63, .mLow = value.mLow << 1 };
        }

        WideInteger difference(const WideInteger& larger, const WideInteger& smaller)
        {
            const std::uint64_t borrowed = larger.mLow < smaller.mLow ? 1 : 0;
            return { .mHigh = larger.mHigh - smaller.mHigh - borrowed, .mLow = larger.mLow - smaller.mLow };
        }

        struct Remainder
        {
            WideInteger mSize;
            bool mIsNegative = false;
        };

        // Of value * 2^exponent less the nearest multiple of the divisor, which is odd
        Remainder findNearestRemainder(WideInteger value, int exponent, const WideInteger& divisor)
        {
            for (int i = 0; i < exponent; ++i)
            {
                value = doubled(value);
                if (!isLess(value, divisor))
                    value = difference(value, divisor);
            }
            const WideInteger upToNextMultiple = difference(divisor, value);
            if (isLess(upToNextMultiple, value))
                return { .mSize = upToNextMultiple, .mIsNegative = true };
            return { .mSize = value, .mIsNegative = false };
        }
    }

    double reduceLargeAngle(double radians)
    {
        if (std::isinf(radians))
            return radians;
        constexpr int digits = std::numeric_limits<double>::digits;
        constexpr WideInteger piTimes2To62{ .mHigh = 0, .mLow = 14488038916154245685u };
        constexpr int fineExponent = 63;
        constexpr WideInteger turnTimes2To63{ .mHigh = 3, .mLow = 2611923443488327891u };

        int exponent = 0;
        const auto mantissa = static_cast<std::uint64_t>(std::ldexp(std::frexp(std::abs(radians), &exponent), digits));
        const Remainder coarse
            = findNearestRemainder({ .mHigh = 0, .mLow = mantissa }, exponent - digits, piTimes2To62);
        const Remainder fine = findNearestRemainder(coarse.mSize, fineExponent, turnTimes2To63);
        const double size = std::ldexp(static_cast<double>(fine.mSize.mHigh), 64 - fineExponent)
            + std::ldexp(static_cast<double>(fine.mSize.mLow), -fineExponent);
        const bool isNegative = (coarse.mIsNegative != fine.mIsNegative) != std::signbit(radians);
        return isNegative ? -size : size;
    }
}
