// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/referencerotation.hpp>

#include "../arithmetic.hpp"

#include <spt/treefile.hpp>

namespace Spt
{
    ReferenceRotation makeReferenceRotation(const Vector3& anglesInRadians)
    {
        const auto turned = [&](Vector3 vector) {
            const SineCosine x(anglesInRadians.mX);
            const SineCosine y(anglesInRadians.mY);
            const SineCosine z(anglesInRadians.mZ);
            vector = { .mX = z.mCosine * vector.mX + z.mSine * vector.mY,
                .mY = z.mCosine * vector.mY - z.mSine * vector.mX,
                .mZ = vector.mZ };
            vector = { .mX = y.mCosine * vector.mX - y.mSine * vector.mZ,
                .mY = vector.mY,
                .mZ = y.mCosine * vector.mZ + y.mSine * vector.mX };
            return Vector3{ .mX = vector.mX,
                .mY = x.mCosine * vector.mY + x.mSine * vector.mZ,
                .mZ = x.mCosine * vector.mZ - x.mSine * vector.mY };
        };
        const Vector3 east = turned({ .mX = 1, .mY = 0, .mZ = 0 });
        const Vector3 north = turned({ .mX = 0, .mY = 1, .mZ = 0 });
        const Vector3 upward = turned({ .mX = 0, .mY = 0, .mZ = 1 });
        return { .mRows = { {
                     { .mX = east.mX, .mY = north.mX, .mZ = upward.mX },
                     { .mX = east.mY, .mY = north.mY, .mZ = upward.mY },
                     { .mX = east.mZ, .mY = north.mZ, .mZ = upward.mZ },
                 } } };
    }

    Vector3 turnFromTreeToWorld(const ReferenceRotation& rotation, const Vector3& vector)
    {
        const auto& [first, second, third] = rotation.mRows;
        return {
            .mX = dot<double>(first, vector), .mY = dot<double>(second, vector), .mZ = dot<double>(third, vector)
        };
    }

    Vector3 turnFromWorldToTree(const ReferenceRotation& rotation, const Vector3& vector)
    {
        const auto& [first, second, third] = rotation.mRows;
        return sum(sum(scaled(first, vector.mX), scaled(second, vector.mY)), scaled(third, vector.mZ));
    }
}
