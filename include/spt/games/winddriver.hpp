// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_WINDDRIVER_HPP
#define LIBSPT_GAMES_WINDDRIVER_HPP

#include <spt/game.hpp>
#include <spt/wind.hpp>

#include <array>
#include <cstddef>
#include <optional>

namespace Spt
{
    inline constexpr std::size_t sDrivenWindMatrixCount = 4;

    struct WindDriverSettings
    {
        // Each game has its own; empty means the one it has in play
        std::optional<float> mRockTimeScale = std::nullopt;
        std::optional<float> mRustleTimeScale = std::nullopt;
        std::optional<float> mRockAmountSwayInfluence = std::nullopt;
        std::optional<float> mRustleAmountSwayInfluence = std::nullopt;
        std::optional<float> mRockSpeedSwayInfluence = std::nullopt;
        std::optional<float> mRustleSpeedSwayInfluence = std::nullopt;
    };

    struct SwayAngles
    {
        float mYaw = 0;
        float mPitch = 0;
    };

    struct DrivenWind
    {
        std::array<float, sDrivenWindMatrixCount> mPhases{};
        std::optional<float> mLastSpeed;
        std::array<SwayAngles, sDrivenWindMatrixCount> mAngles{};
        float mRockAmount = 0;
        float mRustleAmount = 0;
        float mRockTime = 0;
        float mRustleTime = 0;
    };

    void advanceWind(DrivenWind& wind, float speed, float seconds, const WindDriverSettings& settings, Game game);

    WindMatrix makeWindMatrix(const SwayAngles& angles);
}

#endif
