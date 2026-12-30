// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_GAMESETUP_HPP
#define LIBSPT_GAMES_GAMESETUP_HPP

#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <cstdint>
#include <optional>
#include <span>

namespace Spt
{
    struct GameSetup
    {
        float mTreeSizeConversion = 10;
        // Each game has its own; empty means the one it has in play
        std::optional<float> mLodMultiplier = std::nullopt;
        std::optional<float> mNearDistanceBase = std::nullopt;
        std::optional<float> mFarDistanceBase = std::nullopt;

        std::optional<float> mBranchDimming = std::nullopt;
        std::optional<float> mLeafDimming = std::nullopt;
    };

    inline constexpr std::uint8_t sNoReferenceSeedByte = 255;

    std::int32_t getRecordSeed(
        std::span<const std::int32_t> treeRecordSeeds, std::uint8_t referenceSeedByte, std::uint32_t randomNumber);

    struct TreeRecordValues
    {
        float mCornerBend = 0;
        float mBranchDimming = 0;
        float mLeafDimming = 0;
    };

    struct ValidRecordValues
    {
        std::optional<float> mCornerBend;
        std::optional<float> mBranchDimming;
        std::optional<float> mLeafDimming;
    };

    // The games' INI files leave every override at -1, which is out of range
    inline constexpr TreeRecordValues sNoOverrides{ .mCornerBend = -1, .mBranchDimming = -1, .mLeafDimming = -1 };

    ValidRecordValues chooseRecordValues(
        const TreeRecordValues& record, const TreeRecordValues& iniOverrides = sNoOverrides);

    void applyGameSetup(const GameSetup& setup, TreeFile& file, GrowthSettings& settings);
}

#endif
