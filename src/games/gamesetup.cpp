// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/gamesetup.hpp>

#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

namespace Spt
{
    namespace
    {
        bool isShare(float value)
        {
            return value >= 0 && value <= 1;
        }
    }

    std::int32_t getRecordSeed(std::span<const std::int32_t> treeRecordSeeds, std::uint32_t referenceByteOrRandom)
    {
        if (treeRecordSeeds.empty())
            return sPickSeed;
        return treeRecordSeeds[referenceByteOrRandom % treeRecordSeeds.size()];
    }

    void applyGameSetup(const GameSetup& setup, TreeFile& file, GrowthSettings& settings)
    {
        constexpr std::size_t mostMapsForTwoGroups = 3;
        TreeProperties& properties = file.mProperties;
        properties.mSize = setup.mTreeSizeConversion * properties.mSize;
        properties.mSizeVariance = setup.mTreeSizeConversion * properties.mSizeVariance;
        properties.mNearLodDistance = setup.mLodMultiplier * setup.mNearDistanceBase;
        properties.mFarLodDistance = setup.mLodMultiplier * setup.mFarDistanceBase;
        file.mLeafLighting.mMethod = 0;

        settings.mLeafGroupCount = file.mLeaves.mMaps.size() <= mostMapsForTwoGroups ? 2 : 1;
        if (isShare(setup.mBranchDimming))
            settings.mBranchDimming = setup.mBranchDimming;
        if (isShare(setup.mLeafDimming))
            file.mLeaves.mShadingAmount = setup.mLeafDimming;
    }
}
