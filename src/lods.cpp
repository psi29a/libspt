// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lods.hpp"

#include "arithmetic.hpp"
#include "branch.hpp"
#include "branchgeometry.hpp"
#include "colour.hpp"
#include "growth.hpp"
#include "leafmaps.hpp"
#include "levelvalues.hpp"
#include "lodsort.hpp"
#include "tags.hpp"

#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Spt
{
    std::size_t checkedLodCount(std::int32_t count)
    {
        constexpr std::int32_t mostLods = 256;
        if (count > mostLods)
            throw GrowthError("the tree has too many LODs");
        return static_cast<std::size_t>(std::max(count, 0));
    }

    void joinStrip(TriangleStrip& joined, const TriangleStrip& strip)
    {
        if (strip.empty())
            return;
        if (!joined.empty())
            joined.insert(joined.end(), { joined.back(), strip.front() });
        joined.insert(joined.end(), strip.begin(), strip.end());
    }

    namespace
    {
        struct WeightedItems
        {
            std::vector<float> mWeights;
            float mTotal = 0;
            float mHeaviest = 0;

            void add(float weight)
            {
                mWeights.push_back(weight);
                mTotal += weight;
                mHeaviest = std::max(mHeaviest, weight);
            }
        };

        template <class IsBig, class MakeKey>
        std::vector<std::size_t> orderByWeight(const WeightedItems& items, IsBig&& isBig, MakeKey&& makeKey)
        {
            std::vector<std::size_t> order;
            std::vector<KeyedItem> others;
            for (std::size_t i = 0; i < items.mWeights.size(); ++i)
            {
                if (isBig(items.mWeights[i]))
                    order.push_back(i);
                else
                    others.push_back({ .mKey = makeKey(items.mWeights[i]), .mItem = i });
            }
            std::ranges::reverse(order);
            sortByKey(others);
            for (const KeyedItem& other : others)
                order.push_back(other.mItem);
            return order;
        }

        template <class Real>
        float weigh(const Branch& branch)
        {
            float weight = 0;
            for (std::size_t i = 1; i < branch.mSections.size(); ++i)
            {
                const CrossSection& before = branch.mSections[i - 1];
                const CrossSection& after = branch.mSections[i];
                const Real x = Real(after.mPosition.mX) - Real(before.mPosition.mX);
                const Real y = Real(after.mPosition.mY) - Real(before.mPosition.mY);
                const Real z = Real(after.mPosition.mZ) - Real(before.mPosition.mZ);
                const float length = approximateSquareRoot(rounded((y * y + x * x) + z * z));
                weight = rounded((Real(before.mRadius) + Real(after.mRadius)) * Real(length) + Real(weight));
            }
            return weight;
        }

        float shareOfLod(std::size_t lod, std::size_t count, float first, float last, auto real)
        {
            using Real = decltype(real);
            const float position = static_cast<float>(lod) / static_cast<float>(count - 1);
            return rounded((Real(last) - Real(first)) * Real(position) + Real(first));
        }
    }

    template <class Real>
    std::vector<TriangleStrip> makeBranchLodStrips(const TreeFile& file, Growth<Real>& growth)
    {
        const Lod& lod = require(file.mLod, LodStart);
        const float margin = require(lod.mBigBranchMargin, BigBranchMargin);
        const float randomness = require(lod.mBranchRandomness, BranchRandomness);
        const float firstShare = require(lod.mFirstBranchLodShare, FirstBranchLodShare);
        const float lastShare = require(lod.mLastBranchLodShare, LastBranchLodShare);
        const std::size_t count = checkedLodCount(require(lod.mBranchLodCount, BranchLodCount));

        std::vector<const Branch*> branches;
        WeightedItems items;
        for (const Branch& branch : growth.getBranches())
        {
            if (branch.mIsFrond)
                continue;
            branches.push_back(&branch);
            items.add(weigh<Real>(branch));
        }

        const auto isBig = [&](float weight) { return Real(weight) > Real(1 - margin) * Real(items.mHeaviest); };
        const auto makeKey = [&](float weight) {
            const float random = growth.getRandom().drawBetween(0, randomness);
            const float key = rounded((Real(1) - Real(random)) * Real(weight) + Real(random) * Real(items.mHeaviest));
            return key > 0 ? key : 0.f;
        };
        const std::vector<std::size_t> order = orderByWeight(items, isBig, makeKey);

        std::vector<TriangleStrip> strips(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const float share = count < 2 ? 1.f : shareOfLod(i, count, firstShare, lastShare, Real());
            const float target = share * items.mTotal;
            float taken = 0;
            for (const std::size_t item : order)
            {
                if (!(target > taken))
                    break;
                const Branch& branch = *branches[item];
                joinStrip(strips[i],
                    makeBranchStrip(branch, static_cast<std::uint32_t>(growth.getLevel(branch).mSegmentsAround)));
                taken += items.mWeights[item];
            }
        }
        return strips;
    }

    template <class Real>
    KeptItems chooseGuides(const TreeFile& file, Growth<Real>& growth)
    {
        if (growth.getGuides().empty())
            return {};
        const Fronds& fronds = require(file.mFronds, FrondsStart);
        const float margin = require(fronds.mBigFrondMargin, BigFrondMargin);
        const float randomness = require(fronds.mRandomness, FrondRandomness);
        const float firstShare = require(fronds.mFirstLodShare, FirstFrondLodShare);
        const std::size_t count = checkedLodCount(require(fronds.mLodCount, FrondLodCount));

        WeightedItems items;
        for (const Guide& guide : growth.getGuides())
            items.add(guide.mWeight);
        const float heaviestSquared = items.mHeaviest * items.mHeaviest;

        const auto isBig
            = [&](float weight) { return !(Real(weight) <= (Real(1) - Real(margin)) * Real(items.mHeaviest)); };
        const auto makeKey = [&](float weight) {
            const float random = growth.getRandom().drawBetween(0, randomness);
            return rounded((Real(1) - Real(random)) * Real(weight) + Real(heaviestSquared * random));
        };
        const std::vector<std::size_t> order = orderByWeight(items, isBig, makeKey);

        KeptItems kept(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const float share = count < 2
                ? firstShare
                : shareOfLod(i, count, firstShare, require(fronds.mLastLodShare, LastFrondLodShare), Real());
            const Real target = Real(share) * Real(items.mTotal);
            float taken = 0;
            for (const std::size_t item : order)
            {
                if (!(target > 0) || Real(taken) > target)
                    break;
                kept[i].push_back(item);
                taken += items.mWeights[item];
            }
        }
        return kept;
    }

    namespace
    {
        using LeafPair = std::array<std::size_t, 2>;

        template <class Real>
        float pairDistance(const Vector3& from, const Vector3& upTo)
        {
            const Real x = Real(upTo.mX) - Real(from.mX);
            const Real y = Real(upTo.mY) - Real(from.mY);
            const Real z = Real(upTo.mZ) - Real(from.mZ);
            return approximateSquareRoot(rounded((x * x + y * y) + z * z));
        }

        template <class Real>
        std::vector<LeafPair> findPairs(const std::vector<GrownLeaf>& leaves, float reach)
        {
            std::vector<LeafPair> pairs;
            std::vector<bool> isTaken(leaves.size(), false);
            for (std::size_t i = 0; i < leaves.size(); ++i)
            {
                std::optional<std::size_t> partner;
                float nearest = reach;
                for (std::size_t other = i + 1; other < leaves.size() && !isTaken[other]; ++other)
                {
                    const float distance = pairDistance<Real>(leaves[i].mLeaf.mCentre, leaves[other].mLeaf.mCentre);
                    if (!(distance < nearest))
                        continue;
                    nearest = distance;
                    partner = other;
                }
                if (!partner.has_value())
                    continue;
                isTaken[*partner] = true;
                pairs.push_back({ i, *partner });
            }
            return pairs;
        }

        template <class Real>
        GrownLeaf mergeLeaves(
            const GrownLeaf& first, const GrownLeaf& second, float sizeFactor, const LeafMaps<Real>& maps)
        {
            GrownLeaf merged = first;
            const std::int32_t entry = first.mLeaf.mMapEntry;
            const Vector3 centres = sum(second.mLeaf.mCentre, first.mLeaf.mCentre);
            const float rise = rounded(Real(maps.getSize(entry).mY) * Real(sizeFactor) * Real(0.5)
                * (Real(maps.getMap(entry).mOrigin.mY) - Real(0.5)));
            merged.mLeaf.mCentre = scaled(centres, 0.5f);
            merged.mLeaf.mCentre.mZ = rise + merged.mLeaf.mCentre.mZ;
            merged.mLeaf.mColour
                = packColour(scaled(sum(unpackColour(first.mLeaf.mColour), unpackColour(second.mLeaf.mColour)), 0.5f));
            return merged;
        }

        std::vector<std::vector<GrownLeaf>> readLeafLods(const LeafLods& lods, const GrowthSettings& settings)
        {
            std::vector<std::vector<GrownLeaf>> result(checkedLodCount(lods.mCount));
            if (lods.mLods.size() > result.size())
                throw GrowthError("the tree has more leaf LODs than their count");
            std::size_t leafCount = 0;
            for (std::size_t i = 0; i < lods.mLods.size(); ++i)
            {
                leafCount += lods.mLods[i].size();
                if (leafCount > settings.mLimits.mLeaves)
                    throw GrowthError("the tree has more leaves than the limit");
                for (const LeafCard& card : lods.mLods[i])
                {
                    GrownLeaf leaf;
                    leaf.mShade = require(card.mShade, LeafCardShade);
                    leaf.mLeaf.mCentre = require(card.mCentre, LeafCardCentre);
                    leaf.mLeaf.mNormal = require(card.mNormal, LeafCardNormal);
                    leaf.mLeaf.mColour = require(card.mColour, LeafCardColour);
                    leaf.mLeaf.mMapEntry = require(card.mMapEntry, LeafCardMapEntry);
                    leaf.mLeaf.mGroup = require(card.mGroup, LeafCardGroup);
                    leaf.mLeaf.mWindWeight = require(card.mWindWeight, LeafCardWindWeight);
                    leaf.mLeaf.mWindMatrixInput = require(card.mWindMatrixInput, LeafCardWindMatrixInput);
                    result[i].push_back(leaf);
                }
            }
            return result;
        }
    }

    template <class Real>
    std::vector<std::vector<GrownLeaf>> makeLeafLods(
        const TreeFile& file, const GrowthSettings& settings, Growth<Real>& growth)
    {
        if (file.mLeafLods.has_value())
            return readLeafLods(*file.mLeafLods, settings);

        const Lod& lod = require(file.mLod, LodStart);
        std::vector<std::vector<GrownLeaf>> lods(checkedLodCount(require(lod.mLeafLodCount, LeafLodCount)));
        if (lods.empty())
            return lods;
        lods.front() = growth.getLeaves();
        if (growth.getLeaves().empty())
            return lods;

        const float reach = growth.getLeafMaps().getMergeReach(
            require(require(file.mLeaves, LeafDataStart).mCollisionReach, CollisionReach));
        for (std::size_t i = 1; i < lods.size(); ++i)
        {
            const float threshold = require(lod.mLeafMergeThreshold, LeafMergeThreshold);
            const float sizeFactor = getLeafSizeFactor<Real>(lod, i);
            for (const auto& [first, second] : findPairs<Real>(lods[i - 1], reach))
                if (growth.getRandom().drawBetween(0, 1) > threshold)
                    lods[i].push_back(
                        mergeLeaves(lods[i - 1][first], lods[i - 1][second], sizeFactor, growth.getLeafMaps()));
        }
        return lods;
    }

    template std::vector<TriangleStrip> makeBranchLodStrips(const TreeFile&, Growth<float>&);
    template std::vector<TriangleStrip> makeBranchLodStrips(const TreeFile&, Growth<double>&);
    template KeptItems chooseGuides(const TreeFile&, Growth<float>&);
    template KeptItems chooseGuides(const TreeFile&, Growth<double>&);
    template std::vector<std::vector<GrownLeaf>> makeLeafLods(const TreeFile&, const GrowthSettings&, Growth<float>&);
    template std::vector<std::vector<GrownLeaf>> makeLeafLods(const TreeFile&, const GrowthSettings&, Growth<double>&);
}
