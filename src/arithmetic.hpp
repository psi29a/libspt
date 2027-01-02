// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_ARITHMETIC_HPP
#define LIBSPT_ARITHMETIC_HPP

#include "largeangle.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <type_traits>

// The games' arithmetic (docs/spec/spt-growth.md, "Arithmetic"). Formulas are templates on Real, the type
// they are computed in before a result is stored as a float: double for Oblivion, float for Fallout 3.
// The order of operations matters: results are compared with the games' bit for bit.
namespace Spt
{
    static_assert(
        FLT_EVAL_METHOD == 0, "floats and doubles need their own precision; on 32-bit x86 use -msse2 -mfpmath=sse");

    template <class Real>
    inline constexpr bool sIsFallout3 = std::is_same_v<Real, float>;

    // Rounded once: 180 / pi_v<float> is the next lower float
    inline constexpr float sDegreesPerRadian = static_cast<float>(180 / std::numbers::pi);
    static_assert(sDegreesPerRadian == 57.295780181884766f);
    inline constexpr float sPi = std::numbers::pi_v<float>;
    inline constexpr float sTwoPi = 2 * sPi;
    inline constexpr float sHalfPi = sPi / 2;

    // The one x86 gives for an invalid operation, and so the games. Other processors give a positive one.
    inline constexpr float sNotANumber = -std::numeric_limits<float>::quiet_NaN();

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    inline constexpr bool sHasTheGamesNans = true;
#else
    inline constexpr bool sHasTheGamesNans = false;
#endif

    // Growth keeps this processor's NaNs, whose signs are then all the other way around than in the games.
    // That only matters where the bits are used, and in the finished tree.
    inline float withTheGamesNan(float value)
    {
        if constexpr (sHasTheGamesNans)
            return value;
        else
            return std::isnan(value) ? -value : value;
    }

    // For a NaN that growth gets from somewhere else
    inline float withThisProcessorsNan(float gamesValue)
    {
        return withTheGamesNan(gamesValue);
    }

    using Matrix3 = std::array<float, 9>;

    inline float rounded(double value)
    {
        return static_cast<float>(value);
    }

    inline float rounded(float value)
    {
        return value;
    }

    // What x86 gives for a number that doesn't fit, NaN included, is the smallest integer
    inline std::int32_t truncated(double value)
    {
        if (!(value > -2147483649.0 && value < 2147483648.0))
            return std::numeric_limits<std::int32_t>::min();
        return static_cast<std::int32_t>(value);
    }

    inline std::int32_t truncated(float value)
    {
        return truncated(static_cast<double>(value));
    }

    inline std::int32_t wrappingSum(std::int32_t left, std::int32_t right)
    {
        return std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(left) + std::bit_cast<std::uint32_t>(right));
    }

    inline float approximateSquareRoot(float value)
    {
        constexpr std::int32_t halfExponentBias = 532676608;
        return std::bit_cast<float>((std::bit_cast<std::int32_t>(withTheGamesNan(value)) >> 1) + halfExponentBias);
    }

    inline float power(float base, float exponent)
    {
        return rounded(std::pow(static_cast<double>(base), static_cast<double>(exponent)));
    }

    struct SineCosine
    {
        explicit SineCosine(double radians)
            : mSine(rounded(std::sin(radians)))
            , mCosine(rounded(std::cos(radians)))
        {
        }

        float mSine;
        float mCosine;
    };

    inline SineCosine sineCosineOfDegrees(float degrees)
    {
        const float radians = rounded(static_cast<double>(degrees) / static_cast<double>(sDegreesPerRadian));
        if (std::abs(radians) >= sFirstLargeAngle) [[unlikely]]
            return SineCosine(reduceLargeAngle(radians));
        return SineCosine(radians);
    }

    template <class Operation>
    Vector3 forEachComponent(const Vector3& left, const Vector3& right, Operation&& operation)
    {
        return {
            .mX = operation(left.mX, right.mX), .mY = operation(left.mY, right.mY), .mZ = operation(left.mZ, right.mZ)
        };
    }

    template <class Real>
    float dot(const Vector3& left, const Vector3& right)
    {
        return rounded(
            (Real(left.mX) * Real(right.mX) + Real(left.mY) * Real(right.mY)) + Real(left.mZ) * Real(right.mZ));
    }

    template <class Real>
    float differenceOfProducts(float left1, float right1, float left2, float right2)
    {
        return rounded(Real(left1) * Real(right1) - Real(left2) * Real(right2));
    }

    template <class Real>
    Vector3 cross(const Vector3& left, const Vector3& right)
    {
        return { .mX = differenceOfProducts<Real>(left.mY, right.mZ, left.mZ, right.mY),
            .mY = differenceOfProducts<Real>(left.mZ, right.mX, left.mX, right.mZ),
            .mZ = differenceOfProducts<Real>(left.mX, right.mY, left.mY, right.mX) };
    }

    inline Vector3 scaledToLength1(const Vector3& vector, float lengthSquared)
    {
        const float length = std::sqrt(lengthSquared);
        return vector * (1.f / length);
    }

    template <class Real>
    Vector3 normalised(const Vector3& vector)
    {
        return scaledToLength1(vector, dot<Real>(vector, vector));
    }

    template <class Real>
    float interpolated(float from, float upTo, float fraction)
    {
        return rounded(Real(from) + (Real(upTo) - Real(from)) * Real(fraction));
    }

    // Corner 0 is where (1, 1) goes, corner 1 gives the u of 0 and corner 2 the v of 0
    template <class Real>
    Vector2 mappedInto(const Quad& quad, const Vector2& coordinates)
    {
        return { .mX = interpolated<Real>(quad[1].mX, quad[0].mX, coordinates.mX),
            .mY = interpolated<Real>(quad[2].mY, quad[0].mY, coordinates.mY) };
    }

    inline Vector3 rowOf(const Matrix3& matrix, std::size_t row)
    {
        return { .mX = matrix[3 * row], .mY = matrix[3 * row + 1], .mZ = matrix[3 * row + 2] };
    }

    inline Vector3 columnOf(const Matrix3& matrix, std::size_t column)
    {
        return { .mX = matrix[column], .mY = matrix[3 + column], .mZ = matrix[6 + column] };
    }

    template <class Real>
    Matrix3 multiplied(const Matrix3& left, const Matrix3& right)
    {
        Matrix3 result{};
        for (std::size_t row = 0; row < 3; ++row)
            for (std::size_t column = 0; column < 3; ++column)
                result[3 * row + column] = dot<Real>(rowOf(left, row), columnOf(right, column));
        return result;
    }

    template <class Real>
    Vector3 applied(const Matrix3& matrix, const Vector3& vector)
    {
        return { .mX = dot<Real>(rowOf(matrix, 0), vector),
            .mY = dot<Real>(rowOf(matrix, 1), vector),
            .mZ = dot<Real>(rowOf(matrix, 2), vector) };
    }

    // A row vector times the matrix
    template <class Real>
    Vector3 appliedFromLeft(const Vector3& vector, const Matrix3& matrix)
    {
        return { .mX = dot<Real>(columnOf(matrix, 0), vector),
            .mY = dot<Real>(columnOf(matrix, 1), vector),
            .mZ = dot<Real>(columnOf(matrix, 2), vector) };
    }

    template <class Real>
    Vector3 directionOf(const Matrix3& frame)
    {
        return appliedFromLeft<Real>({ .mX = 1, .mY = 0, .mZ = 0 }, frame);
    }

    template <class Real>
    Matrix3 rotationAbout(const Vector3& axis, float degrees)
    {
        const SineCosine angle = sineCosineOfDegrees(degrees);
        const Real x = axis.mX;
        const Real y = axis.mY;
        const Real z = axis.mZ;
        const Real sine = angle.mSine;
        const Real cosine = angle.mCosine;
        const Real rest = 1.f - angle.mCosine;
        const Real restX = rest * x;
        const Real restY = rest * y;
        const Real restZ = rest * z;
        return { rounded(restX * x + cosine), rounded(z * sine + restX * y), rounded(restX * z - y * sine),
            rounded(restX * y - z * sine), rounded(restY * y + cosine), rounded(restY * z + x * sine),
            rounded(restX * z + y * sine), rounded(restY * z - x * sine), rounded(restZ * z + cosine) };
    }

    // Oblivion adds the squares in different orders in different places; the caller names the first two.
    // Fallout 3 always takes x, y, z where this is used.
    enum class FirstSquares : std::uint8_t
    {
        ZThenX,
        ZThenY,
    };

    template <class Real>
    float approximateDistance(const Vector3& from, const Vector3& upTo, FirstSquares order = FirstSquares::ZThenX)
    {
        const Real x = Real(upTo.mX) - Real(from.mX);
        const Real y = Real(upTo.mY) - Real(from.mY);
        const Real z = Real(upTo.mZ) - Real(from.mZ);
        Real squares = (x * x + y * y) + z * z;
        if (!sIsFallout3<Real>)
            squares = order == FirstSquares::ZThenX ? (z * z + x * x) + y * y : (z * z + y * y) + x * x;
        return approximateSquareRoot(rounded(squares));
    }

    inline Matrix3 turn(const SineCosine& first, const SineCosine& second)
    {
        return { first.mCosine * second.mCosine, first.mCosine * second.mSine, -first.mSine, -second.mSine,
            second.mCosine, 0.f, first.mSine * second.mCosine, first.mSine * second.mSine, first.mCosine };
    }
}

#endif
