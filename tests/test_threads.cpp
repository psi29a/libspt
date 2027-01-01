// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"
#include "geometrydigest.hpp"
#include "madeupfile.hpp"

#include <spt/game.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <future>
#include <latch>
#include <string>
#include <vector>

namespace
{
    constexpr std::array sGames{ Spt::Game::Oblivion, Spt::Game::Fallout3 };

    std::string digestOfTree(const Spt::TreeFile& file, Spt::Game game, std::int32_t seed)
    {
        Spt::GrowthSettings settings;
        settings.mGame = game;
        settings.mSeed = seed;
        const Spt::Tree tree = Spt::growTree(file, settings);
        std::string digest = SptTest::digestOf(tree.mBranches.mPositions) + SptTest::digestOf(tree.mBranches.mNormals);
        for (std::size_t lod = 0; lod < tree.mLeafLods.size(); ++lod)
            digest += SptTest::digestOf(Spt::makeLeafMesh(tree, lod, false).mPositions);

        Spt::DrivenWind wind;
        Spt::advanceWind(wind, 0.5f, 0.1f, {}, game);
        SptTest::Digest matrices;
        for (const Spt::SwayAngles& angles : wind.mAngles)
            for (const float value : Spt::makeWindMatrix(angles))
                matrices.add(value);
        return digest + matrices.get();
    }

    std::vector<std::string> growAll(const Spt::TreeFile& shared, const std::vector<std::byte>& bytes)
    {
        constexpr std::int32_t seedCount = 5;
        std::vector<std::string> digests;
        for (std::int32_t seed = 1; seed <= seedCount; ++seed)
            for (const Spt::Game game : sGames)
            {
                digests.push_back(digestOfTree(shared, game, seed));
                digests.push_back(digestOfTree(Spt::readTree(bytes), game, seed));
            }
        return digests;
    }

    // The threads go first: they also have to get along when the library prepares something on first use
    TEST(Threads, GrowTheSameTreesAsOne)
    {
        constexpr std::ptrdiff_t threadCount = 8;
        const std::vector<std::byte> bytes = SptTest::madeUpFileWith("");
        const Spt::TreeFile file = Spt::readTree(bytes);
        std::latch start(threadCount);
        std::vector<std::future<std::vector<std::string>>> threads;
        threads.reserve(threadCount);
        for (std::ptrdiff_t i = 0; i < threadCount; ++i)
            threads.push_back(std::async(std::launch::async, [&] {
                start.arrive_and_wait();
                return growAll(file, bytes);
            }));
        std::vector<std::vector<std::string>> grown;
        grown.reserve(threads.size());
        for (std::future<std::vector<std::string>>& thread : threads)
            grown.push_back(thread.get());

        const std::vector<std::string> expected = growAll(file, bytes);
        for (const std::vector<std::string>& digests : grown)
            EXPECT_EQ(digests, expected);
    }
}
