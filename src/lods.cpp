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
#include "lodsort.hpp"

#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Spt
{
    std::size_t checkedLodCount(std::int32_t count, std::int32_t fewest)
    {
        constexpr std::int32_t mostLods = 32;
        if (count > mostLods)
            throw GrowthError("the tree has too many LODs");
        if (count < fewest)
            throw GrowthError("the tree has too few LODs");
        return static_cast<std::size_t>(count);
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
            order.reserve(items.mWeights.size());
            std::vector<KeyedItem> others;
            others.reserve(items.mWeights.size());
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
        const Lod& lod = file.mLod;
        const float margin = lod.mBigBranchMargin;
        const float randomness = lod.mBranchRandomness;
        const float firstShare = lod.mFirstBranchLodShare;
        const float lastShare = lod.mLastBranchLodShare;
        const std::size_t count = checkedLodCount(lod.mBranchLodCount, 1);

        std::vector<const Branch*> branches;
        branches.reserve(growth.getBranches().size());
        WeightedItems items;
        items.mWeights.reserve(growth.getBranches().size());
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
            const auto segmentsAround = [&](const Branch& branch) {
                return static_cast<std::uint32_t>(growth.getLevel(branch).mSegmentsAround);
            };
            constexpr std::size_t joint = 2;
            float taken = 0;
            std::size_t keptCount = 0;
            std::size_t size = 0;
            while (keptCount < order.size() && target > taken)
            {
                const std::size_t item = order[keptCount++];
                size += getBranchStripSize(*branches[item], segmentsAround(*branches[item])) + joint;
                taken += items.mWeights[item];
            }
            strips[i].reserve(size);
            for (const std::size_t item : std::span(order).first(keptCount))
                joinBranchStrip(strips[i], *branches[item], segmentsAround(*branches[item]));
        }
        return strips;
    }

    template <class Real>
    KeptItems chooseGuides(const TreeFile& file, Growth<Real>& growth)
    {
        if (growth.getGuides().empty())
            return {};
        const Fronds& fronds = file.mFronds;
        const float margin = fronds.mBigFrondMargin;
        const float randomness = fronds.mRandomness;
        const float firstShare = fronds.mFirstLodShare;
        const std::size_t count = checkedLodCount(fronds.mLodCount, 1);

        WeightedItems items;
        items.mWeights.reserve(growth.getGuides().size());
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
            const float share = count < 2 ? firstShare : shareOfLod(i, count, firstShare, fronds.mLastLodShare, Real());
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
            pairs.reserve(leaves.size());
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
            const Vector3 centres = second.mLeaf.mCentre + first.mLeaf.mCentre;
            const float rise = rounded(Real(maps.getSize(entry).mY) * Real(sizeFactor) * Real(0.5)
                * (Real(maps.getMap(entry).mOrigin.mY) - Real(0.5)));
            merged.mLeaf.mCentre = centres * 0.5f;
            merged.mLeaf.mCentre.mZ = rise + merged.mLeaf.mCentre.mZ;
            merged.mLeaf.mColour
                = packColour((unpackColour(first.mLeaf.mColour) + unpackColour(second.mLeaf.mColour)) * 0.5f);
            return merged;
        }

        GrownLeaf makeLeaf(const LeafCard& card, std::int32_t leafGroupCount)
        {
            GrownLeaf leaf;
            leaf.mShade = card.mShade;
            leaf.mLeaf = { .mCentre = card.mCentre,
                .mNormal = card.mNormal,
                .mColour = card.mColour,
                .mMapEntry = card.mMapEntry + card.mGroup / leafGroupCount,
                .mTextureMapEntry = card.mMapEntry,
                .mGroup = card.mGroup % leafGroupCount,
                .mWindWeight = card.mWindWeight,
                .mWindMatrixInput = card.mWindMatrixInput };
            return leaf;
        }

        std::vector<std::vector<GrownLeaf>> makeLeafLodsFromCards(
            const std::vector<LeafCards>& cards, std::size_t lodCount, const GrowthSettings& settings)
        {
            std::vector<std::vector<GrownLeaf>> lods(lodCount);
            std::size_t leafCount = 0;
            for (std::size_t i = 0; i < std::min(lodCount, cards.size()); ++i)
            {
                leafCount += cards[i].size();
                if (leafCount > settings.mLimits.mLeaves)
                    throw GrowthError("the tree has more leaves than the limit");
                for (const LeafCard& card : cards[i])
                    lods[i].push_back(makeLeaf(card, settings.mLeafGroupCount));
            }
            return lods;
        }
    }

    template <class Real>
    std::vector<std::vector<GrownLeaf>> makeLeafLods(
        const TreeFile& file, const GrowthSettings& settings, Growth<Real>& growth)
    {
        const Lod& lod = file.mLod;
        const std::size_t count = checkedLodCount(lod.mLeafLodCount, 0);
        if (file.mLeafLods.has_value())
            return makeLeafLodsFromCards(*file.mLeafLods, count, settings);

        std::vector<std::vector<GrownLeaf>> lods(count);
        if (lods.empty())
            return lods;
        lods.front() = growth.getLeaves();
        if (growth.getLeaves().empty())
            return lods;

        const float reach = growth.getLeafMaps().getMergeReach(file.mLeaves.mCollisionReach);
        for (std::size_t i = 1; i < lods.size(); ++i)
        {
            const float threshold = lod.mLeafMergeThreshold;
            const float sizeFactor = getLeafSizeFactor<Real>(lod, i);
            const std::vector<LeafPair> pairs = findPairs<Real>(lods[i - 1], reach);
            lods[i].reserve(pairs.size());
            for (const auto& [first, second] : pairs)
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
