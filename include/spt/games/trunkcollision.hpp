// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_TRUNKCOLLISION_HPP
#define LIBSPT_GAMES_TRUNKCOLLISION_HPP

#include <spt/game.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/tree.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace Spt
{
    enum class TrunkCollision : std::uint8_t
    {
        None,
        Capsule,
        UnscaledNif,
    };

    TrunkCollision chooseTrunkCollision(const Trunk& trunk, float referenceScale, bool hasCollisionNif);

    PhysicsCapsule makeTrunkCapsule(
        const Trunk& trunk, float referenceScale, Game game, double physicsUnitsPerGameUnit = 1);

    std::string getCollisionNif(std::string_view treeFileName);
}

#endif
