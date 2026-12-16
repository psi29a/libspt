// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/lodchoice.hpp>

#include "arithmetic.hpp"
#include "levelvalues.hpp"
#include "lods.hpp"
#include "tags.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr float sAlphaTest = 84;
        constexpr float sHighestAlphaTest = 255;

        constexpr std::int32_t sFadeBetweenTwo = 1;
        constexpr std::int32_t sFadeWithHalfOffset = 2;
        constexpr std::int32_t sAlwaysHighest = 3;

        template <class Real>
        Real awayFromHighest(float lodLevel)
        {
            return Real(1) - Real(lodLevel);
        }

        template <class Real>
        DrawnLod fadingLod(std::int32_t lod, float shown, float exponent)
        {
            const float faded = power(1.f - std::min(shown, 1.f), exponent);
            return { .mLod = static_cast<std::size_t>(lod),
                .mAlphaTest = rounded(Real(faded) * (Real(sHighestAlphaTest) - Real(sAlphaTest)) + Real(sAlphaTest)) };
        }

        template <class Real>
        std::vector<DrawnLod> fade(const Lod& lod, float fadeOffset, float lodLevel, std::int32_t count)
        {
            const auto lodCount = static_cast<Real>(count);
            const Real away = awayFromHighest<Real>(lodLevel);
            const float width = require(lod.mLeafFadeWidth, LeafFadeWidth);
            const float exponent = require(lod.mLeafFadeExponent, LeafFadeExponent);
            if (!(width > 0 && exponent >= 0 && fadeOffset >= 0 && fadeOffset < 1) || std::isinf(width)
                || std::isinf(exponent))
                throw GrowthError("the leaf LODs have no valid fade width, exponent or offset");
            const float share = rounded(Real(1) / lodCount);
            const float position = rounded(away / Real(share));
            std::int32_t nearest = truncated(position);
            if (rounded(Real(position) - static_cast<Real>(nearest)) >= 0.5f)
                ++nearest;
            const float distance = rounded(away - static_cast<Real>(nearest) * Real(share));
            if (nearest == 0 || nearest == count || width < std::abs(distance))
            {
                const std::int32_t only = std::min(truncated(away * lodCount), count - 1);
                return { { .mLod = static_cast<std::size_t>(only), .mAlphaTest = sAlphaTest } };
            }
            const float progress = rounded(Real(1) - (Real(width) - Real(distance)) / (Real(2) * Real(width)));
            const Real visible = Real(1) - Real(fadeOffset);
            const float first = rounded(Real(1) - (Real(progress) - Real(fadeOffset)) / visible);
            const float second = rounded(Real(progress) / visible);
            return { fadingLod<Real>(nearest - 1, first, exponent), fadingLod<Real>(nearest, second, exponent) };
        }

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

        template <class Real>
        LodChoice choose(const TreeFile& file, float lodLevel, bool countsBillboard)
        {
            const Lod& lod = require(file.mLod, LodStart);
            const std::int32_t choice = require(lod.mChoice, LodChoiceMethod);
            const float fadeOffset = choice == sFadeWithHalfOffset ? 0.5f : file.mLeafFadeOffset;
            const auto leafLods = static_cast<std::int32_t>(checkedLodCount(
                file.mLeafLods.has_value() ? file.mLeafLods->mCount : require(lod.mLeafLodCount, LeafLodCount)));
            const std::int32_t count = leafLods + (countsBillboard ? 1 : 0);

            LodChoice result;
            if (count > 0)
            {
                if (choice == sAlwaysHighest)
                {
                    result.mLeaves = { { .mLod = 0, .mAlphaTest = sAlphaTest } };
                }
                else if (choice == sFadeBetweenTwo || choice == sFadeWithHalfOffset)
                {
                    result.mLeaves = fade<Real>(lod, fadeOffset, lodLevel, count);
                }
                else
                {
                    const double position = awayFromHighest<Real>(lodLevel) * static_cast<Real>(count);
                    const std::int32_t nearest = std::min(truncated(std::nearbyint(position)), count - 1);
                    result.mLeaves = { { .mLod = static_cast<std::size_t>(nearest), .mAlphaTest = sAlphaTest } };
                }
                std::erase_if(result.mLeaves,
                    [&](const DrawnLod& drawn) { return std::cmp_greater_equal(drawn.mLod, leafLods); });
            }

            float alphaTest = sAlphaTest;
            if (countsBillboard)
            {
                const DrawnLod first = fade<Real>(lod, fadeOffset, lodLevel, leafLods + 1).front();
                if (std::cmp_equal(first.mLod, leafLods))
                    return result;
                if (std::cmp_equal(first.mLod + 1, leafLods))
                    alphaTest = first.mAlphaTest;
            }
            result.mBranches = chooseByShare<Real>(lodLevel, require(lod.mBranchLodCount, BranchLodCount), alphaTest);
            if (file.mFronds.has_value())
                result.mFronds
                    = chooseByShare<Real>(lodLevel, require(file.mFronds->mLodCount, FrondLodCount), alphaTest);
            return result;
        }

        template <class Real>
        float findLevel(const Vector3& offset, float nearest, float farthest)
        {
            const float distance = approximateSquareRoot(dot<Real>(offset, offset));
            const float level = rounded(Real(1) - (Real(distance) - Real(nearest)) / (Real(farthest) - Real(nearest)));
            return std::clamp(level, 0.f, 1.f);
        }
    }

    float getLodLevel(const TreeFile& file, const Vector3& tree, const Vector3& camera, Game game)
    {
        const TreeProperties& properties = require(file.mProperties, TreePropertiesStart);
        const float nearest = require(properties.mNearLodDistance, NearLodDistance);
        const float farthest = require(properties.mFarLodDistance, FarLodDistance);
        const Vector3 offset = difference(tree, camera);
        return game == Game::Fallout3 ? findLevel<float>(offset, nearest, farthest)
                                      : findLevel<double>(offset, nearest, farthest);
    }

    LodChoice chooseLods(const TreeFile& file, float lodLevel, bool countsBillboard, Game game)
    {
        if (!(lodLevel >= 0 && lodLevel <= 1))
            throw GrowthError("a LOD level is from 0 to 1");
        return game == Game::Fallout3 ? choose<float>(file, lodLevel, countsBillboard)
                                      : choose<double>(file, lodLevel, countsBillboard);
    }
}
