// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_SUNLIGHT_HPP
#define LIBSPT_GAMES_SUNLIGHT_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <cstdint>
#include <optional>

namespace Spt
{
    struct SunLight
    {
        Vector3 mTravelDirection;
        Vector3 mColour;
        Vector3 mAmbientColour;
    };

    // These directions are the way the light travels, of length 1: x is east, y north and z up

    // The room's record holds whole degrees, which the games read as unsigned. The light comes from above when
    // degreesUp is from 181 to 359
    Vector3 getRoomLightDirection(std::uint32_t degreesAround, std::uint32_t degreesUp);

    // TNAM of the climate's record, in tens of minutes
    struct ClimateTimes
    {
        std::uint8_t mSunriseBegin = 0;
        std::uint8_t mSunriseEnd = 0;
        std::uint8_t mSunsetBegin = 0;
        std::uint8_t mSunsetEnd = 0;
    };

    struct SunPathSettings
    {
        // Each game has its own; empty means the one it has in play
        std::optional<Vector3> mExtremes = std::nullopt;
        std::optional<float> mFadingHours = std::nullopt;
    };

    // By night too, when the light goes back from west to east
    Vector3 getSunlightDirection(
        float hourOfDay, const ClimateTimes& climate, const SunPathSettings& settings, Game game);
}

#endif
