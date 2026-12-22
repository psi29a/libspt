// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAME_HPP
#define LIBSPT_GAME_HPP

#include <cstdint>

namespace Spt
{
    // SpeedTree's runtime was built differently into each game, and the builds grow slightly different trees
    enum class Game : std::uint8_t
    {
        Oblivion,
        Fallout3,
    };
}

#endif
