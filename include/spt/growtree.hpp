// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GROWTREE_HPP
#define LIBSPT_GROWTREE_HPP

#include <spt/game.hpp>
#include <spt/growtherror.hpp> // IWYU pragma: export
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    struct Light
    {
        Vector3 mPositionOrDirection{};
        bool mIsPositional = false;
        Vector3 mDiffuse{};
        Vector3 mSpecular{};
        float mConstantAttenuation = 1;
        float mLinearAttenuation = 0;
        float mQuadraticAttenuation = 0;
    };

    struct GrowthLimits
    {
        std::size_t mVertices = 1'000'000;
        std::size_t mLeaves = 50'000;
        std::size_t mTriedLeaves = 200'000;
    };

    inline constexpr std::int32_t sPickSeed = 0;
    inline constexpr std::int32_t sFileSeed = 1;

    struct GrowthSettings
    {
        Game mGame = Game::Oblivion;
        std::int32_t mSeed = sFileSeed;
        std::int32_t mLeafGroupCount = 3;
        float mBranchDimming = 0;
        bool mFlipTextures = false;
        std::vector<Light> mStaticLights;
        GrowthLimits mLimits;
    };

    Tree growTree(const TreeFile& file, const GrowthSettings& settings = {});
}

#endif
