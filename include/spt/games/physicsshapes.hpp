// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_PHYSICSSHAPES_HPP
#define LIBSPT_GAMES_PHYSICSSHAPES_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <variant>
#include <vector>

namespace Spt
{
    struct PhysicsSphere
    {
        Vector3 mCentre;
        float mRadius = 0;
    };

    struct PhysicsCapsule
    {
        Vector3 mBottomCentre;
        Vector3 mTopCentre;
        float mRadius = 0;
    };

    struct PhysicsBox
    {
        Vector3 mCentre;
        Vector3 mHalfSize;
    };

    using PhysicsShape = std::variant<PhysicsSphere, PhysicsCapsule, PhysicsBox>;

    std::vector<PhysicsShape> makePhysicsShapes(
        const TreeFile& file, float referenceScale, Game game, float treeSizeConversion = 10);
}

#endif
