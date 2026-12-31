// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_VECTOR_HPP
#define LIBSPT_VECTOR_HPP

namespace Spt
{
    struct Vector2
    {
        float mX = 0;
        float mY = 0;
    };

    struct Vector3
    {
        float mX = 0;
        float mY = 0;
        float mZ = 0;
    };

    constexpr Vector3 operator+(const Vector3& left, const Vector3& right)
    {
        return { .mX = left.mX + right.mX, .mY = left.mY + right.mY, .mZ = left.mZ + right.mZ };
    }

    constexpr Vector3 operator-(const Vector3& left, const Vector3& right)
    {
        return { .mX = left.mX - right.mX, .mY = left.mY - right.mY, .mZ = left.mZ - right.mZ };
    }

    constexpr Vector3 operator*(const Vector3& vector, float factor)
    {
        return { .mX = vector.mX * factor, .mY = vector.mY * factor, .mZ = vector.mZ * factor };
    }
}

#endif
