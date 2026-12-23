// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_TREEWIND_HPP
#define LIBSPT_GAMES_TREEWIND_HPP

#include <spt/game.hpp>
#include <spt/wind.hpp>

#include <array>
#include <cstddef>
#include <optional>

namespace Spt
{
    // The defaults are the games'
    struct LeafSwaySettings
    {
        float mRockTimeScale = 2;
        float mRustleTimeScale = 0.5f;
        float mRockSpeedInfluence = 1;
        float mRustleSpeedInfluence = 1;
        float mRockAmountInfluence = 1;
        float mRustleAmountInfluence = 1;
    };

    // The wind of the games' engines: one for all trees
    struct TreeWind
    {
        static constexpr std::size_t sMatrixCount = 4;

        std::array<float, sMatrixCount> mPhases{};
        std::optional<float> mPreviousSpeed;
        std::array<WindMatrix, sMatrixCount> mMatrices{};
        float mRockAmount = 0;
        float mRustleAmount = 0;
        float mRockTime = 0;
        float mRustleTime = 0;
    };

    void advanceTreeWind(
        TreeWind& wind, float speed, float seconds, Game game, const LeafSwaySettings& settings = {});
}

#endif
