// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "loadedtree.hpp"
#include "meshtext.hpp"
#include "sampletree.hpp"

#include <spt/game.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <map>
#include <sstream>
#include <string>

namespace
{
    TEST(MeshText, HasEveryVertexStripAndLeaf)
    {
        const SptViewer::LoadedTree loaded = SptViewer::growForGame(SptTest::makeSampleTree(), {});
        const Spt::Tree& tree = loaded.mTree;
        std::istringstream text(SptViewer::makeMeshText(loaded));

        std::map<std::string, std::size_t> lineCounts;
        std::string firstVertex;
        for (std::string line; std::getline(text, line);)
        {
            const std::string word = line.substr(0, line.find(' '));
            if (word == "v" && lineCounts[word] == 0)
                firstVertex = line;
            ++lineCounts[word];
        }
        std::size_t leaves = 0;
        for (const Spt::LeafLod& lod : tree.mLeafLods)
            leaves += lod.mLeaves.size();
        ASSERT_GT(leaves, 0u);
        EXPECT_EQ(lineCounts["v"], tree.mBranches.mPositions.size() + tree.mFronds.mPositions.size());
        EXPECT_EQ(lineCounts["strip"], tree.mBranches.mLodStrips.size() + tree.mFronds.mLodStrips.size());
        EXPECT_EQ(lineCounts["leaflod"], tree.mLeafLods.size());
        EXPECT_EQ(lineCounts["leaf"], leaves);

        std::istringstream vertex(firstVertex.substr(2));
        std::size_t numbers = 0;
        for (std::string number; vertex >> number; ++numbers)
            if (numbers < 3)
            {
                const Spt::Vector3& position = tree.mBranches.mPositions.front();
                const float expected = numbers == 0 ? position.mX : numbers == 1 ? position.mY : position.mZ;
                EXPECT_EQ(std::stof(number), expected);
            }
        EXPECT_EQ(numbers, 19u);
    }

    TEST(MeshText, StartsWithTheHeader)
    {
        const SptViewer::LoadedTree loaded
            = SptViewer::growForGame(SptTest::makeSampleTree(), { .mGame = Spt::Game::Fallout3, .mSeed = 7 });
        EXPECT_TRUE(SptViewer::makeMeshText(loaded).starts_with("sptmesh 2\ngame fallout3\nseed 7\nsize "));
    }
}
