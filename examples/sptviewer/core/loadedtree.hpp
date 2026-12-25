// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_LOADEDTREE_HPP
#define SPTVIEWER_CORE_LOADEDTREE_HPP

#include <spt/game.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace SptViewer
{
    struct TreeSettings
    {
        Spt::Game mGame = Spt::Game::Oblivion;
        std::int32_t mSeed = 1; // Spt::sFileSeed
        // The values of most of Oblivion's tree records. Without one, the tree keeps what its file has
        std::optional<float> mBranchDimming = 0.5f;
        std::optional<float> mLeafDimming = 0.7f;
    };

    struct LoadedTree
    {
        Spt::TreeFile mFile; // with the game's setup
        Spt::Tree mTree;
        Spt::Game mGame = Spt::Game::Oblivion;
    };

    // Throws std::runtime_error for a broken file, also when the tree has a corner that isn't a number
    LoadedTree growForGame(std::span<const std::byte> file, const TreeSettings& settings);
    LoadedTree growForGame(Spt::TreeFile file, const TreeSettings& settings);
}

#endif
