// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_WIND_HPP
#define LIBSPT_WIND_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <optional>

namespace Spt
{
    struct WindState
    {
        float mPhase = 0;
        float mStrength = 0.25f;
        Vector2 mSettings;
        Vector2 mRates;
    };

    WindState makeWindState(const TreeFile& file, Game game);

    void setWindStrength(WindState& wind, float strength, float time, Game game,
        std::optional<float> previousStrength = std::nullopt, std::optional<float> previousPhase = std::nullopt);

    using WindMatrix = std::array<float, 16>;

    Vector3 moveByWind(const Vector3& position, float handedOutWeight, const WindMatrix& matrix, Game game);
}

#endif
