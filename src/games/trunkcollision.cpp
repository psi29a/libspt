// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/trunkcollision.hpp>

#include "../arithmetic.hpp"
#include "names.hpp"

#include <spt/game.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/tree.hpp>

#include <string>
#include <string_view>

namespace Spt
{
    namespace
    {
        template <class Real>
        PhysicsCapsule makeCapsule(const Trunk& trunk, float referenceScale, double physicsUnitsPerGameUnit)
        {
            float height = rounded(Real(trunk.mBareHeight) * Real(referenceScale));
            const float radius = rounded(Real(trunk.mThickness) * Real(referenceScale) * Real(0.5));
            if (height <= 2 * radius)
                height = rounded(Real(2) * Real(radius) + Real(1));
            const auto convert = [unit = static_cast<Real>(physicsUnitsPerGameUnit)](
                                     float value) { return rounded(Real(value) * unit); };
            return { .mBottomCentre = { .mX = 0, .mY = 0, .mZ = convert(radius) },
                .mTopCentre = { .mX = 0, .mY = 0, .mZ = convert(height - radius) },
                .mRadius = convert(radius) };
        }
    }

    TrunkCollision chooseTrunkCollision(const Trunk& trunk, float referenceScale, bool hasCollisionNif)
    {
        constexpr float highestWithoutCapsule = 64;
        const bool isHighEnough = trunk.mBareHeight > highestWithoutCapsule;
        if (hasCollisionNif && (!isHighEnough || referenceScale == 1))
            return TrunkCollision::UnscaledNif;
        return isHighEnough ? TrunkCollision::Capsule : TrunkCollision::None;
    }

    PhysicsCapsule makeTrunkCapsule(const Trunk& trunk, float referenceScale, Game game, double physicsUnitsPerGameUnit)
    {
        if (game == Game::Fallout3)
            return makeCapsule<float>(trunk, referenceScale, physicsUnitsPerGameUnit);
        return makeCapsule<double>(trunk, referenceScale, physicsUnitsPerGameUnit);
    }

    std::string getCollisionNif(std::string_view treeFileName)
    {
        const std::string_view name = withoutFolders(treeFileName);
        return std::string(R"(Meshes\Trees\)").append(name.substr(0, name.rfind('.'))).append(".nif");
    }
}
