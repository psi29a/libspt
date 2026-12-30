// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_BLOCKDISTANCE_HPP
#define LIBSPT_GAMES_BLOCKDISTANCE_HPP

#include <spt/games/distanttrees.hpp>
#include <spt/treefile.hpp>

namespace Spt
{
    // 0 inside the block; heights don't count
    double getDistanceToBlock(const DistantTreeBlock& block, const Vector2& viewer);
}

#endif
