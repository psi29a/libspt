// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/growtree.hpp>

#include "arithmetic.hpp"
#include "bounds.hpp"
#include "branch.hpp"
#include "fronds.hpp"
#include "growth.hpp"
#include "leaflighting.hpp"
#include "leafmaps.hpp"
#include "lods.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    namespace
    {
        template <class Real>
        LeafLod finishLeafLod(const std::vector<GrownLeaf>& grown, float sizeFactor, const LeafMaps<Real>& leafMaps)
        {
            LeafLod lod;
            lod.mSizeFactor = sizeFactor;
            lod.mLeaves.reserve(grown.size());
            for (const GrownLeaf& leaf : grown)
            {
                leafMaps.getMap(leaf.mLeaf.mMapEntry);
                Leaf& finished = lod.mLeaves.emplace_back(leaf.mLeaf);
                finished.mWindWeight = 1.f - finished.mWindWeight;
            }
            lod.mCornersByMapEntry.reserve(leafMaps.getEntryCount());
            for (std::size_t entry = 0; entry < leafMaps.getEntryCount(); ++entry)
                lod.mCornersByMapEntry.push_back(leafMaps.getCorners(static_cast<std::int32_t>(entry), sizeFactor));
            return lod;
        }

        template <class Real>
        Trunk measureTrunk(const TreeFile& file, const Branch& trunk)
        {
            const float firstBranches = file.mProperties.mLevels.front().mFirstChildPosition;
            const float radius = trunk.mSections.empty() ? 0 : trunk.mSections.front().mRadius;
            return { .mBareHeight = rounded(Real(firstBranches) * Real(trunk.mLength)), .mThickness = 2 * radius };
        }

        Vector2 withTheGamesNans(const Vector2& vector)
        {
            return { .mX = withTheGamesNan(vector.mX), .mY = withTheGamesNan(vector.mY) };
        }

        Vector3 withTheGamesNans(const Vector3& vector)
        {
            return {
                .mX = withTheGamesNan(vector.mX), .mY = withTheGamesNan(vector.mY), .mZ = withTheGamesNan(vector.mZ)
            };
        }

        template <class Vector>
        void giveTheGamesNans(std::vector<Vector>& vectors)
        {
            for (Vector& vector : vectors)
                vector = withTheGamesNans(vector);
        }

        void giveTheGamesNans(Geometry& geometry)
        {
            giveTheGamesNans(geometry.mPositions);
            giveTheGamesNans(geometry.mNormals);
            giveTheGamesNans(geometry.mBinormals);
            giveTheGamesNans(geometry.mTangents);
            giveTheGamesNans(geometry.mTextureCoordinates);
            giveTheGamesNans(geometry.mSelfShadowCoordinates);
            for (float& weight : geometry.mWindWeights)
                weight = withTheGamesNan(weight);
        }

        void giveTheGamesNans(LeafLod& lod)
        {
            lod.mSizeFactor = withTheGamesNan(lod.mSizeFactor);
            for (Leaf& leaf : lod.mLeaves)
            {
                leaf.mCentre = withTheGamesNans(leaf.mCentre);
                leaf.mNormal = withTheGamesNans(leaf.mNormal);
                leaf.mWindWeight = withTheGamesNan(leaf.mWindWeight);
            }
            for (Quad& corners : lod.mCornersByMapEntry)
                for (Vector2& corner : corners)
                    corner = withTheGamesNans(corner);
        }

        void giveTheGamesNans(Tree& tree)
        {
            if (sHasTheGamesNans)
                return;
            tree.mSize = withTheGamesNan(tree.mSize);
            giveTheGamesNans(tree.mBranches);
            giveTheGamesNans(tree.mFronds);
            for (LeafLod& lod : tree.mLeafLods)
                giveTheGamesNans(lod);
            for (float& phase : tree.mLeafGroupWindPhases)
                phase = withTheGamesNan(phase);
            tree.mBounds.mMinimum = withTheGamesNans(tree.mBounds.mMinimum);
            tree.mBounds.mMaximum = withTheGamesNans(tree.mBounds.mMaximum);
            tree.mBounds.mRadius = withTheGamesNan(tree.mBounds.mRadius);
            tree.mTrunk.mBareHeight = withTheGamesNan(tree.mTrunk.mBareHeight);
            tree.mTrunk.mThickness = withTheGamesNan(tree.mTrunk.mThickness);
        }

        template <class Real>
        Tree growWith(const TreeFile& file, const GrowthSettings& settings)
        {
            Growth<Real> growth(file, settings);
            growth.grow();

            Tree tree;
            tree.mSeed = growth.getSeed();
            tree.mSize = growth.getSize();
            tree.mLeafGroupCount = settings.mLeafGroupCount;
            tree.mLeavesAreStaticallyLit = isStaticallyLit(file);
            tree.mWind = makeWindState(file, settings.mGame);

            tree.mTrunk = measureTrunk<Real>(file, growth.getBranches().front());

            // The order matters: each of these takes draws
            tree.mBranches = growth.makeBranchGeometry();
            tree.mBranches.mLodStrips = makeBranchLodStrips(file, growth);
            std::vector<std::vector<GrownLeaf>> leafLods = makeLeafLods(file, settings, growth);
            const KeptItems guides = chooseGuides(file, growth);
            tree.mFronds = makeFronds(file, settings, guides, growth);
            tree.mLeafGroupWindPhases.reserve(static_cast<std::size_t>(settings.mLeafGroupCount));
            for (std::int32_t i = 0; i < settings.mLeafGroupCount; ++i)
                tree.mLeafGroupWindPhases.push_back(growth.getRandom().drawBetween(0, 10000));

            tree.mLeafTextureCoordinatesByMapEntry
                = growth.getLeafMaps().getTextureCoordinates(file, settings.mFlipTextures);
            tree.mLeafLods.reserve(leafLods.size());
            for (std::size_t i = 0; i < leafLods.size(); ++i)
            {
                if (tree.mLeavesAreStaticallyLit)
                    lightLeaves<Real>(file, settings.mStaticLights, leafLods[i]);
                const float sizeFactor = getLeafSizeFactor<Real>(file.mLod, i);
                tree.mLeafLods.push_back(finishLeafLod(leafLods[i], sizeFactor, growth.getLeafMaps()));
            }

            tree.mBounds = findBounds(tree, growth.getLeafMaps());
            if (file.mSelfShadow.has_value())
            {
                const SelfShadowMap map{ .mShadow = *file.mSelfShadow,
                    .mQuad = file.mCompositeMap.mSelfShadowQuad,
                    .mIsFlipped = settings.mFlipTextures };
                addSelfShadowCoordinates<Real>(map, tree.mBounds, tree.mBranches);
                addSelfShadowCoordinates<Real>(map, tree.mBounds, tree.mFronds);
            }
            giveTheGamesNans(tree);
            return tree;
        }
    }

    Tree growTree(const TreeFile& file, const GrowthSettings& settings)
    {
        if (settings.mLeafGroupCount < 1)
            throw GrowthError("a tree needs at least one leaf group");
        if (settings.mGame == Game::Fallout3)
            return growWith<float>(file, settings);
        return growWith<double>(file, settings);
    }

    std::uint8_t getLeafCard(const Leaf& leaf, std::int32_t leafGroupCount)
    {
        return static_cast<std::uint8_t>(leafGroupCount * leaf.mMapEntry + leaf.mGroup);
    }

    std::uint8_t getWindMatrix(std::int32_t windMatrixInput, std::int32_t firstMatrix, std::int32_t matrixCount)
    {
        if (matrixCount < 1)
            throw GrowthError("wind needs at least one matrix");
        return static_cast<std::uint8_t>((windMatrixInput & 0xff) % matrixCount + firstMatrix);
    }
}
