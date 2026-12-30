// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "loadedtree.hpp"

#include "vectors.hpp"

#include <spt/games/gamesetup.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cstddef>
#include <new>
#include <span>
#include <stdexcept>
#include <utility>

namespace SptViewer
{
    namespace
    {
        bool hasFinitePlaces(const Spt::Tree& tree)
        {
            return isFinite(tree.mBounds.mMinimum) && isFinite(tree.mBounds.mMaximum)
                && std::ranges::all_of(tree.mBranches.mPositions, isFinite)
                && std::ranges::all_of(tree.mFronds.mPositions, isFinite)
                && std::ranges::all_of(tree.mLeafLods, [](const Spt::LeafLod& lod) {
                       return std::ranges::all_of(lod.mLeaves, isFinite, &Spt::Leaf::mCentre);
                   });
        }
    }

    LoadedTree growForGame(std::span<const std::byte> file, const TreeSettings& settings)
    {
        return growForGame(Spt::readTree(file), settings);
    }

    LoadedTree growForGame(Spt::TreeFile file, const TreeSettings& settings)
    {
        LoadedTree loaded{ .mFile = std::move(file), .mTree = {}, .mGame = settings.mGame };
        Spt::GameSetup setup;
        setup.mBranchDimming = settings.mBranchDimming;
        setup.mLeafDimming = settings.mLeafDimming;
        Spt::GrowthSettings growth;
        growth.mGame = settings.mGame;
        growth.mSeed = settings.mSeed;
        Spt::applyGameSetup(setup, loaded.mFile, growth);
        try
        {
            loaded.mTree = Spt::growTree(loaded.mFile, growth);
        }
        catch (const std::bad_alloc&)
        {
            throw std::runtime_error("the tree is too large for this computer's memory");
        }
        if (!hasFinitePlaces(loaded.mTree))
            throw std::runtime_error("the tree has corners that aren't numbers");
        return loaded;
    }
}
