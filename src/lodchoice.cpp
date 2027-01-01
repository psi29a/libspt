// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/lodchoice.hpp>

#include "arithmetic.hpp"
#include "lodfade.hpp"
#include "lods.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Spt
{
    namespace
    {
        constexpr std::int32_t sFadeBetweenTwo = 1;
        constexpr std::int32_t sAlwaysHighest = 3;

        template <class Real>
        std::optional<DrawnLod> chooseByShare(float lodLevel, std::int32_t count, float alphaTest)
        {
            if (count < 1)
                return std::nullopt;
            std::int32_t lod = truncated(awayFromHighest<Real>(lodLevel) * static_cast<Real>(count));
            if (lod == count)
                --lod;
            return DrawnLod{ .mLod = static_cast<std::size_t>(lod), .mAlphaTest = alphaTest };
        }

        // The billboard is the LOD after the last leaf LOD, so it can only be the last one drawn
        DrawnLods withoutBillboard(const DrawnLods& drawn, std::int32_t leafLods)
        {
            if (std::cmp_less(drawn.back().mLod, leafLods))
                return drawn;
            return std::cmp_less(drawn.front().mLod, leafLods) ? DrawnLods(drawn.front()) : DrawnLods();
        }

        template <class Real>
        LodChoice choose(const TreeFile& file, float lodLevel, bool countsBillboard)
        {
            const Lod& lod = file.mLod;
            const std::int32_t choice = lod.mChoice;
            const LodFade fade = makeLodFade(file);
            const auto leafLods = static_cast<std::int32_t>(checkedLodCount(lod.mLeafLodCount, 0));
            const std::int32_t count = leafLods + (countsBillboard ? 1 : 0);

            const bool leavesFade = choice == sFadeBetweenTwo || choice == sFadeWithHalfOffset;
            const DrawnLods fading = count > 0 && (leavesFade || countsBillboard)
                ? fadeBetweenLods<Real>(fade, lodLevel, count)
                : DrawnLods();

            LodChoice result;
            if (count > 0)
            {
                if (choice == sAlwaysHighest)
                    result.mLeaves = DrawnLods({ .mLod = 0, .mAlphaTest = sAlphaTest });
                else if (leavesFade)
                    result.mLeaves = fading;
                else
                {
                    const Real position = awayFromHighest<Real>(lodLevel) * static_cast<Real>(count);
                    const std::int32_t nearest = std::min(truncated(std::nearbyint(position)), count - 1);
                    result.mLeaves = DrawnLods({ .mLod = static_cast<std::size_t>(nearest), .mAlphaTest = sAlphaTest });
                }
                result.mLeaves = withoutBillboard(result.mLeaves, leafLods);
            }

            float alphaTest = sAlphaTest;
            if (countsBillboard)
            {
                if (std::cmp_equal(fading.back().mLod, leafLods))
                    result.mBillboard = fading.back();
                const DrawnLod& first = fading.front();
                if (std::cmp_equal(first.mLod, leafLods))
                    return result;
                if (std::cmp_equal(first.mLod + 1, leafLods))
                    alphaTest = first.mAlphaTest;
            }
            result.mBranches = chooseByShare<Real>(lodLevel, lod.mBranchLodCount, alphaTest);
            result.mFronds = chooseByShare<Real>(lodLevel, file.mFronds.mLodCount, alphaTest);
            return result;
        }
    }

    // Single precision for Oblivion too: it does this on the main thread, where the x87 rounds each step to that
    float getLodLevel(const TreeFile& file, const Vector3& tree, const Vector3& camera)
    {
        const TreeProperties& properties = file.mProperties;
        const Vector3 offset = tree - camera;
        const float distance = approximateSquareRoot(dot<float>(offset, offset));
        const float range = properties.mFarLodDistance - properties.mNearLodDistance;
        return std::clamp(1.f - (distance - properties.mNearLodDistance) / range, 0.f, 1.f);
    }

    bool isVisible(const DrawnLod& lod)
    {
        return lod.mAlphaTest < sHighestAlphaTest;
    }

    LodChoice chooseLods(const TreeFile& file, float lodLevel, bool countsBillboard, Game game)
    {
        if (!(lodLevel >= 0 && lodLevel <= 1))
            throw GrowthError("a LOD level is from 0 to 1");
        return game == Game::Fallout3 ? choose<float>(file, lodLevel, countsBillboard)
                                      : choose<double>(file, lodLevel, countsBillboard);
    }
}
