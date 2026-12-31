// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_REFERENCEROTATION_HPP
#define LIBSPT_GAMES_REFERENCEROTATION_HPP

#include <spt/treefile.hpp>

#include <array>

namespace Spt
{
    struct ReferenceRotation
    {
        std::array<Vector3, 3> mRows{ {
            { .mX = 1, .mY = 0, .mZ = 0 },
            { .mX = 0, .mY = 1, .mZ = 0 },
            { .mX = 0, .mY = 0, .mZ = 1 },
        } };
    };

    ReferenceRotation makeReferenceRotation(const Vector3& anglesInRadians);

    Vector3 turnFromTreeToWorld(const ReferenceRotation& rotation, const Vector3& vector);

    Vector3 turnFromWorldToTree(const ReferenceRotation& rotation, const Vector3& vector);
}

#endif
