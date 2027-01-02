// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "comparison.hpp"
#include "madeupfile.hpp"
#include "oraclefile.hpp"
#include "shippedfiles.hpp"
#include "sptbridge.hpp"

#include <spt/tree.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{
    using SptBridge::Request;
    using SptBridge::Tree;
    using SptBridgeTest::growWithLibrary;
    using SptBridgeTest::makeRequest;

    std::optional<Spt::Tree> tryWithLibrary(const Request& request)
    {
        try
        {
            return growWithLibrary(request);
        }
        catch (const std::exception&)
        {
            return std::nullopt;
        }
    }

    void expectSameAsLibrary(const Request& request)
    {
        const std::optional<Spt::Tree> expected = tryWithLibrary(request);
        Tree tree;
        ASSERT_EQ(spt_bridge_grow(&request, &tree) == 0, expected.has_value());
        if (expected.has_value())
            SptBridgeTest::expectSameBits(tree, *expected);
        else
            EXPECT_EQ(tree.mOwner, nullptr);
        spt_bridge_free(&tree);
    }

    void expectRefusal(const Request& request)
    {
        Tree tree;
        EXPECT_NE(spt_bridge_grow(&request, &tree), 0);
        EXPECT_EQ(tree.mOwner, nullptr);
    }

    TEST(SptBridge, HasVersion1)
    {
        EXPECT_EQ(spt_bridge_version(), 1u);
    }

    TEST(SptBridge, GrowsWhatTheLibraryGrowsAndRefusesTheRest)
    {
        std::size_t grown = 0;
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-malformed"))
            for (const std::uint32_t game : { 0u, 1u })
            {
                SCOPED_TRACE(oracle.at("case") + ", game " + std::to_string(game));
                const std::vector<std::byte> file = SptTest::madeUpFileWith(oracle.at("edits"));
                const Request request = makeRequest(file, game, 77);
                expectSameAsLibrary(request);
                grown += tryWithLibrary(request).has_value() ? 1u : 0u;
            }
        EXPECT_GT(grown, 600u);
    }

    TEST(SptBridge, PassesTheSeedAndTheDimmingOn)
    {
        const std::vector<std::byte> file = SptTest::madeUpFileWith("");
        for (const std::uint32_t seed : { 1u, 2u, 123456u, 0xffffff00u })
        {
            SCOPED_TRACE(seed);
            Request request = makeRequest(file, 0, seed);
            expectSameAsLibrary(request);
            request.mBranchDimming = 0;
            request.mLeafDimming = 1;
            expectSameAsLibrary(request);
        }
    }

    TEST(SptBridge, TreeWithoutLeavesHasNone)
    {
        const std::vector<std::byte> file = SptTest::madeUpFileWith("2358:4:00000000 2362:111: 2473:111: 2584:112:");
        const Request request = makeRequest(file);
        Tree tree;
        ASSERT_EQ(spt_bridge_grow(&request, &tree), 0);
        EXPECT_GT(tree.mVertexCount, 0u);
        for (const SptBridge::LeafLod& lod : std::span(tree.mLeafLods, tree.mLeafLodCount))
            EXPECT_EQ(lod.mLeafCount, 0u);
        SptBridgeTest::expectSameBits(tree, growWithLibrary(request));
        spt_bridge_free(&tree);
    }

    TEST(SptBridge, TreeWithoutBranchesHasNone)
    {
        const std::vector<std::byte> file = SptTest::madeUpFileWith("698:4:00000000 1423:4:00000000");
        const Request request = makeRequest(file);
        Tree tree;
        ASSERT_EQ(spt_bridge_grow(&request, &tree), 0);
        EXPECT_EQ(tree.mVertexCount, 0u);
        for (const SptBridge::BranchLod& lod : std::span(tree.mBranchLods, tree.mBranchLodCount))
            EXPECT_EQ(lod.mStripCount, 0u);
        SptBridgeTest::expectSameBits(tree, growWithLibrary(request));
        spt_bridge_free(&tree);
    }

    TEST(SptBridge, RefusesWhatIsNoTree)
    {
        const std::vector<std::byte> whole = SptTest::madeUpFileWith("");
        expectRefusal(makeRequest({}));
        expectRefusal(makeRequest(std::span(whole).first(0)));
        for (std::size_t size = 1; size < whole.size() - 8; size += 97)
        {
            SCOPED_TRACE(size);
            const std::vector<std::byte> cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size));
            expectSameAsLibrary(makeRequest(cut));
        }
        expectRefusal(makeRequest(std::span(whole).first(whole.size() / 2)));
        expectRefusal(makeRequest(std::vector<std::byte>(1000, std::byte{ 0x55 })));
    }

    bool isTooLargeForTheGame(const SptTest::OracleCase& oracle)
    {
        constexpr std::size_t most = 65535;
        const auto isTooLarge = [&](const std::string& count) { return !count.empty() && std::stoul(count) > most; };
        return isTooLarge(oracle.at("grown")) || isTooLarge(oracle.at("indices_grown"));
    }

    TEST(SptBridge, RefusesATreeThatTheGameCannotCount)
    {
        std::map<std::string, bool> isRefusedByEdits;
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-too-large"))
        {
            bool& isRefused = isRefusedByEdits[oracle.at("edits")];
            isRefused = isRefused || isTooLargeForTheGame(oracle);
        }
        EXPECT_GT(isRefusedByEdits.size(), 8u);
        for (const auto& [edits, isRefused] : isRefusedByEdits)
        {
            SCOPED_TRACE(edits);
            const std::vector<std::byte> file = SptTest::madeUpFileWith(edits);
            if (isRefused)
                expectRefusal(makeRequest(file));
            else
                expectSameAsLibrary(makeRequest(file));
        }
    }

    TEST(SptBridge, RefusesBadRequests)
    {
        const std::vector<std::byte> file = SptTest::madeUpFileWith("");
        const Request good = makeRequest(file);
        expectRefusal(makeRequest(file, 2));
        expectRefusal(makeRequest(file, 0, 0));
        Request old = good;
        old.mStructureSize = sizeof(Request) - 4;
        expectRefusal(old);

        Tree tree;
        EXPECT_NE(spt_bridge_grow(nullptr, &tree), 0);
        EXPECT_NE(spt_bridge_grow(&good, nullptr), 0);
        tree.mStructureSize = sizeof(Tree) - 4;
        tree.mVertexCount = 7;
        EXPECT_NE(spt_bridge_grow(&good, &tree), 0);
        EXPECT_EQ(tree.mVertexCount, 7u);
    }

    TEST(SptBridge, KeepsTheCallersSizeAndCanFreeTwice)
    {
        const std::vector<std::byte> file = SptTest::madeUpFileWith("");
        const Request request = makeRequest(file);
        Tree tree;
        tree.mStructureSize = sizeof(Tree) + 8;
        ASSERT_EQ(spt_bridge_grow(&request, &tree), 0);
        EXPECT_EQ(tree.mStructureSize, sizeof(Tree) + 8);
        spt_bridge_free(&tree);
        EXPECT_EQ(tree.mOwner, nullptr);
        EXPECT_EQ(tree.mVertexCount, 0u);
        spt_bridge_free(&tree);
        spt_bridge_free(nullptr);
    }

    class SptBridgeShippedFiles : public SptTest::ShippedFiles
    {
    };

    TEST_F(SptBridgeShippedFiles, AreTheLibrarysTrees)
    {
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-branches"))
            for (const std::uint32_t game : { 0u, 1u })
            {
                SCOPED_TRACE(oracle.at("file") + ", game " + std::to_string(game));
                expectSameAsLibrary(makeRequest(load(oracle.at("file")), game, 1234));
            }
    }
}
