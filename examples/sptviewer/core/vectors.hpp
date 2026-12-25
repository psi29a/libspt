// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_VECTORS_HPP
#define SPTVIEWER_CORE_VECTORS_HPP

#include <spt/treefile.hpp>

#include <cmath>

namespace SptViewer
{
    inline Spt::Vector3 sum(const Spt::Vector3& left, const Spt::Vector3& right)
    {
        return { .mX = left.mX + right.mX, .mY = left.mY + right.mY, .mZ = left.mZ + right.mZ };
    }

    inline Spt::Vector3 scaled(const Spt::Vector3& vector, float factor)
    {
        return { .mX = vector.mX * factor, .mY = vector.mY * factor, .mZ = vector.mZ * factor };
    }

    inline Spt::Vector3 difference(const Spt::Vector3& left, const Spt::Vector3& right)
    {
        return sum(left, scaled(right, -1));
    }

    inline float dot(const Spt::Vector3& left, const Spt::Vector3& right)
    {
        return left.mX * right.mX + left.mY * right.mY + left.mZ * right.mZ;
    }

    inline float getLength(const Spt::Vector3& vector)
    {
        return std::hypot(vector.mX, vector.mY, vector.mZ);
    }

    inline bool isFinite(const Spt::Vector3& vector)
    {
        return std::isfinite(vector.mX) && std::isfinite(vector.mY) && std::isfinite(vector.mZ);
    }
}

#endif
