// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_SRC_GAMES_TREEWIND_HPP
#define LIBSPT_SRC_GAMES_TREEWIND_HPP

#include <spt/game.hpp>

#include <cstddef>

namespace Spt
{
    struct WindAngles
    {
        float mYaw = 0;
        float mPitch = 0;
    };

    // As shares of the wind's strongest turn, from -1 to 1
    WindAngles findWindAngles(std::size_t matrix, float phase, float speed, Game game);

    float getStrongestWindTurn(float speed);
}

#endif
