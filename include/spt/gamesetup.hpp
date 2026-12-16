// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMESETUP_HPP
#define LIBSPT_GAMESETUP_HPP

#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

namespace Spt
{
    struct GameSetup
    {
        float mTreeSizeConversion = 10;
        float mLodMultiplier = 1.2f;
        float mNearDistanceBase = 2048;
        float mFarDistanceBase = 16384;
        float mBranchDimming = -1;
        float mLeafDimming = -1;
    };

    void applyGameSetup(const GameSetup& setup, TreeFile& file, GrowthSettings& settings);
}

#endif
