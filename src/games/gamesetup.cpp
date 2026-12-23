// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/gamesetup.hpp>

#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Spt
{
    namespace
    {
        bool isShare(float value)
        {
            return value >= 0 && value <= 1;
        }

        bool isNotNegative(float value)
        {
            return value >= 0;
        }

        std::optional<float> firstValid(float override, float recordValue, bool (*isValid)(float))
        {
            if (isValid(override))
                return override;
            return isValid(recordValue) ? std::optional(recordValue) : std::nullopt;
        }
    }

    std::int32_t getRecordSeed(
        std::span<const std::int32_t> treeRecordSeeds, std::uint8_t referenceSeedByte, std::uint32_t randomNumber)
    {
        if (treeRecordSeeds.empty())
            return sPickSeed;
        const std::uint32_t number = referenceSeedByte == sNoReferenceSeedByte ? randomNumber : referenceSeedByte;
        return treeRecordSeeds[number % treeRecordSeeds.size()];
    }

    ValidRecordValues chooseRecordValues(const TreeRecordValues& record, const TreeRecordValues& iniOverrides)
    {
        return { .mCornerBend = firstValid(iniOverrides.mCornerBend, record.mCornerBend, isNotNegative),
            .mBranchDimming = firstValid(iniOverrides.mBranchDimming, record.mBranchDimming, isShare),
            .mLeafDimming = firstValid(iniOverrides.mLeafDimming, record.mLeafDimming, isShare) };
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
        settings.mFlipTextures = true;
        if (setup.mBranchDimming.has_value() && isShare(*setup.mBranchDimming))
            settings.mBranchDimming = *setup.mBranchDimming;
        if (setup.mLeafDimming.has_value() && isShare(*setup.mLeafDimming))
            file.mLeaves.mShadingAmount = *setup.mLeafDimming;
    }
}
