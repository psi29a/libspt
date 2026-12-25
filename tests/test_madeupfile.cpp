// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"
#include "geometrydigest.hpp"
#include "madeupfile.hpp"
#include "oraclefile.hpp"
#include "oraclelights.hpp"
#include "require.hpp"
#include "sptwriter.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Leaf;
    using Spt::Tree;
    using SptTest::addTo;
    using SptTest::Digest;
    using SptTest::digestOf;
    using SptTest::madeUpFileWith;
    using SptTest::OracleCase;
    using SptTest::readOracle;

    std::uint8_t matrixOf(std::int32_t input)
    {
        constexpr std::int32_t firstMatrix = 2;
        constexpr std::int32_t matrixCount = 5;
        return Spt::getWindMatrix(input, firstMatrix, matrixCount);
    }

    template <class Get>
    std::string digestOfAllLods(const Tree& tree, Get&& addLeaf)
    {
        Digest digest;
        for (const Spt::LeafLod& lod : tree.mLeafLods)
            for (const Leaf& leaf : lod.mLeaves)
                addLeaf(digest, lod, leaf);
        return digest.get();
    }

    template <class T, class GetSize>
    std::string sizesOf(const std::vector<T>& lods, GetSize&& getSize)
    {
        std::string sizes;
        for (const T& lod : lods)
            sizes += (sizes.empty() ? "" : " ") + std::to_string(getSize(lod));
        return sizes;
    }

    OracleCase describeBranches(const Tree& tree)
    {
        const Spt::Geometry& branches = tree.mBranches;
        Digest matrices;
        for (const std::int32_t input : branches.mWindMatrixInputs)
            matrices.add(matrixOf(input));
        Digest indices;
        for (const Spt::TriangleStrip& strip : branches.mLodStrips)
            for (const std::uint32_t index : strip)
                indices.add(static_cast<std::uint16_t>(index));
        return {
            { "vertices", std::to_string(branches.mPositions.size()) },
            { "positions_sha256", digestOf(branches.mPositions) },
            { "normals_sha256", digestOf(branches.mNormals) },
            { "colours_sha256", digestOf(branches.mColours) },
            { "texcoords_sha256", digestOf(branches.mTextureCoordinates) },
            { "wind_weights_sha256", digestOf(branches.mWindWeights) },
            { "wind_matrices_sha256", matrices.get() },
            { "branch_lod_indices", sizesOf(branches.mLodStrips, [](const auto& strip) { return strip.size(); }) },
            { "branch_indices_sha256", indices.get() },
            { "frond_vertices", std::to_string(tree.mFronds.mPositions.size()) },
            { "frond_positions_sha256", digestOf(tree.mFronds.mPositions) },
        };
    }

    OracleCase describeLeaves(const Tree& tree)
    {
        const auto addTextures = [&](Digest& digest, const Spt::LeafLod&, const Leaf& leaf) {
            for (const Spt::Vector2& coordinate :
                tree.mLeafTextureCoordinatesByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry)))
                addTo(digest, coordinate);
        };
        const auto addCorners = [](Digest& digest, const Spt::LeafLod& lod, const Leaf& leaf) {
            for (const Spt::Vector2& corner : lod.mCornersByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry)))
                digest.add(0.f).add(corner.mX).add(corner.mY).add(0.f);
        };
        const auto describe = [&](auto&& get) {
            return digestOfAllLods(
                tree, [&](Digest& digest, const Spt::LeafLod&, const Leaf& leaf) { addTo(digest, get(leaf)); });
        };
        return {
            { "leaves", sizesOf(tree.mLeafLods, [](const Spt::LeafLod& lod) { return lod.mLeaves.size(); }) },
            { "leaf_centres_sha256", describe([](const Leaf& leaf) { return leaf.mCentre; }) },
            { "leaf_cards_sha256",
                describe([&](const Leaf& leaf) { return Spt::getLeafCard(leaf, tree.mLeafGroupCount); }) },
            { "leaf_texcoords_sha256", digestOfAllLods(tree, addTextures) },
            { "leaf_corners_sha256", digestOfAllLods(tree, addCorners) },
            { "leaf_colours_sha256", describe([](const Leaf& leaf) { return leaf.mColour; }) },
            { "leaf_normals_sha256", describe([](const Leaf& leaf) { return leaf.mNormal; }) },
            { "leaf_wind_weights_sha256", describe([](const Leaf& leaf) { return leaf.mWindWeight; }) },
            { "leaf_wind_matrices_sha256", describe([](const Leaf& leaf) { return matrixOf(leaf.mWindMatrixInput); }) },
        };
    }

    void compareWhatTheOracleGives(const OracleCase& found, const OracleCase& oracle)
    {
        for (const auto& [column, value] : found)
        {
            if (!oracle.at(column).empty())
            {
                EXPECT_EQ(value, oracle.at(column)) << column;
            }
        }
    }

    // The games read past the end of the file or of the text for these
    bool isCutShort(const std::string& name)
    {
        static const std::set<std::string> names{ "the file ends inside a float", "the file ends inside an int",
            "the file ends inside the last flag", "the file ends inside the last tag",
            "6004 of level 1: 2 points promised, 1 given", "6004 of level 1: 2 points promised, 1 and a half given" };
        return names.contains(name);
    }

    bool isRefusedByTheLibraryOnly(const OracleCase& oracle)
    {
        const std::string& name = oracle.at("case");
        return name.find(": 1 point") != std::string::npos || oracle.at("leaves") == "crash"
            || name.starts_with("7000: a map entry past the maps") || name.starts_with("14008 = -1")
            || name.starts_with("2005 = -1");
    }

    bool isGrownByTheLibraryOnly(const OracleCase& oracle)
    {
        const std::string& name = oracle.at("case");
        const bool hasNoFrondTextures = name.starts_with("0 frond textures, fronds on") || name.starts_with("-1 frond");
        // Fallout 3 can't take fewer LODs in 7000 than 9011 says
        const bool hasTooFewLeafLods
            = name.starts_with("7000: ") && !name.ends_with("no 9011") && oracle.at("growth") == "crash";
        return hasNoFrondTextures || hasTooFewLeafLods;
    }

    class MadeUpFile : public testing::TestWithParam<Game>
    {
    protected:
        static std::vector<OracleCase> oracleCases(const std::string& name)
        {
            return readOracle((GetParam() == Game::Fallout3 ? "spt-fo3-" : "spt-") + name);
        }

        static Tree grow(const Spt::TreeFile& file, bool flipsTextures = false)
        {
            Spt::GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mFlipTextures = flipsTextures;
            return Spt::growTree(file, settings);
        }
    };

    INSTANTIATE_TEST_SUITE_P(Oracles, MadeUpFile, testing::Values(Game::Oblivion, Game::Fallout3),
        [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Fallout3 ? "Fallout3" : "Oblivion";
        });

    TEST_P(MadeUpFile, WithChanges)
    {
        for (const OracleCase& oracle : oracleCases("malformed"))
        {
            SCOPED_TRACE(oracle.at("case"));
            const std::vector<std::byte> bytes = madeUpFileWith(oracle.at("edits"));
            if (oracle.at("loading") != "ok" || isCutShort(oracle.at("case")))
            {
                EXPECT_THROW(Spt::readTree(bytes), Spt::ReadError);
                continue;
            }
            const Spt::TreeFile file = Spt::readTree(bytes);
            const bool growsInTheGame = oracle.at("growth") == "ok" || oracle.at("growth").empty();
            if (isRefusedByTheLibraryOnly(oracle) || (!growsInTheGame && !isGrownByTheLibraryOnly(oracle)))
            {
                EXPECT_THROW(grow(file), Spt::GrowthError);
                continue;
            }
            Tree tree;
            ASSERT_NO_THROW(tree = grow(file));
            if (!growsInTheGame)
                continue;
            OracleCase leaves = describeLeaves(tree);
            // The specification and the oracle disagree on which map's texture this is
            // (docs/library/research-todo.md)
            if (oracle.at("case").starts_with("7000: a group of 7"))
            {
                EXPECT_NE(leaves.at("leaf_texcoords_sha256"), oracle.at("leaf_texcoords_sha256"))
                    << "they agree now: compare them like the others, and remove the question";
                leaves.erase("leaf_texcoords_sha256");
            }
            compareWhatTheOracleGives(describeBranches(tree), oracle);
            compareWhatTheOracleGives(leaves, oracle);
        }
    }

    // Two LODs of two and one leaves
    std::string twoLeafLods()
    {
        for (const OracleCase& oracle : readOracle("spt-malformed"))
            if (oracle.at("case") == "7000: two LODs")
                return oracle.at("edits");
        return {};
    }

    std::string hexOf(const std::vector<Spt::Vector2>& coordinates)
    {
        std::string text;
        for (const Spt::Vector2& coordinate : coordinates)
            for (const float value : { coordinate.mX, coordinate.mY })
                for (const std::byte byte : std::as_bytes(std::span(&value, 1)))
                    text += std::format("{:02x}", std::to_integer<int>(byte));
        return text;
    }

    TEST_P(MadeUpFile, SelfShadowRectangle)
    {
        for (const OracleCase& oracle : oracleCases("self-shadow-rectangle"))
        {
            SCOPED_TRACE(oracle.at("case") + " " + oracle.at("flip"));
            const Tree tree = grow(Spt::readTree(madeUpFileWith(oracle.at("edits"))), oracle.at("flip") == "1");
            EXPECT_EQ(digestOf(tree.mBranches.mSelfShadowCoordinates), oracle.at("coordinates_sha256"));
        }
    }

    TEST_P(MadeUpFile, FrondTextureCoordinates)
    {
        const std::array<Spt::Quad, 2> quads = [] {
            const Spt::Quad first{ { { .mX = 0.75f, .mY = 0.875f }, { .mX = 0.25f, .mY = 0.8125f },
                { .mX = 0.3125f, .mY = 0.125f }, { .mX = 0.6875f, .mY = 0.0625f } } };
            Spt::Quad second = first;
            for (Spt::Vector2& corner : second)
                corner = { .mX = corner.mX + 1, .mY = corner.mY + 1 };
            return std::array{ first, second };
        }();
        for (const OracleCase& oracle : oracleCases("frond-quads"))
        {
            SCOPED_TRACE(oracle.at("10004") + " quads, flip " + oracle.at("flip"));
            Spt::TreeFile file = Spt::readTree(madeUpFileWith(""));
            file.mFronds.mEnabled = true;
            file.mFronds.mTextures.push_back(file.mFronds.mTextures.at(0));
            file.mCompositeMap.mFrondQuads.assign(quads.begin(), quads.begin() + std::stoi(oracle.at("10004")));
            const Tree tree = grow(file, oracle.at("flip") == "1");
            EXPECT_EQ(std::to_string(tree.mFronds.mPositions.size()), oracle.at("vertices"));
            EXPECT_EQ(hexOf(tree.mFronds.mTextureCoordinates), oracle.at("texcoords"));
        }
    }

    // The oracle's quads: number c of quad q is q + c / 16
    std::vector<std::byte> fileWithBillboards(const OracleCase& oracle)
    {
        const std::int32_t quadCount = std::stoi(oracle.at("10003"));
        SptTest::SptWriter blocks;
        blocks.number(10000).number(10003).number(quadCount);
        for (std::int32_t quad = 1; quad <= quadCount; ++quad)
            for (std::int32_t i = 1; i <= 8; ++i)
                blocks.real(static_cast<float>(quad) + static_cast<float>(i) / 16);
        blocks.number(10001).number(20000);
        blocks.number(20003).byte(oracle.at("20003") == "1" ? 1 : 0);
        blocks.number(20004).byte(oracle.at("20004") == "1" ? 1 : 0).number(20001);

        std::vector<std::byte> bytes = madeUpFileWith("");
        bytes.insert(bytes.end(), blocks.data().begin(), blocks.data().end());
        return bytes;
    }

    std::vector<float> numbersOf(const Spt::Quad& quad)
    {
        std::vector<float> numbers;
        for (const Spt::Vector2& corner : quad)
            numbers.insert(numbers.end(), { corner.mX, corner.mY });
        return numbers;
    }

    std::vector<float> numbersIn(const std::string& text)
    {
        std::istringstream stream(text);
        return { std::istream_iterator<float>(stream), {} };
    }

    std::vector<float> floatsFromBitsIn(const std::string& text)
    {
        std::istringstream stream(text);
        std::vector<float> floats;
        for (std::string bits; stream >> bits;)
            floats.push_back(SptTest::floatFromBits(bits));
        return floats;
    }

    // Not compared: the corners and the fading of the billboard that faces the camera, and the quads of its
    // views from several sides (docs/library/research-todo.md)
    TEST_P(MadeUpFile, BillboardsOfSpeedTreesOwn)
    {
        const std::vector<OracleCase> oracles = oracleCases("library-billboards");
        EXPECT_FALSE(oracles.empty());
        const Tree tree = grow(Spt::readTree(madeUpFileWith("")));
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("10003") + " quads, 20003 " + oracle.at("20003") + ", flip " + oracle.at("flip"));
            const Spt::TreeFile file
                = Spt::readTree(fileWithBillboards(oracle), { .mFlipTextures = oracle.at("flip") == "1" });
            const std::vector<Spt::Quad>& quads = file.mCompositeMap.mBillboardQuads;
            if (oracle.at("quad") == "none")
            {
                EXPECT_TRUE(quads.empty());
            }
            else if (oracle.at("views") == "0")
            {
                EXPECT_EQ(numbersOf(quads.at(0)), numbersIn(oracle.at("quad")));
            }

            const bool hasFlatBillboard = !oracle.at("flat_corners").empty();
            EXPECT_EQ(file.mCompositeMap.mHasFlatBillboard, hasFlatBillboard);
            if (!hasFlatBillboard)
                continue;
            if (oracle.at("flat_quad") == "outside the list")
            {
                EXPECT_TRUE(quads.empty());
            }
            else
            {
                EXPECT_EQ(numbersOf(quads.at(quads.size() - 1)), numbersIn(oracle.at("flat_quad")));
            }
            const Spt::Vector3& low = tree.mBounds.mMinimum;
            const Spt::Vector3& high = tree.mBounds.mMaximum;
            const float middle = (low.mZ + high.mZ) / 2;
            EXPECT_EQ(floatsFromBitsIn(oracle.at("flat_corners")),
                (std::vector{ high.mX, high.mY, middle, low.mX, high.mY, middle, low.mX, low.mY, middle, high.mX,
                    low.mY, middle }));
        }
    }

    TEST_P(MadeUpFile, CardShades)
    {
        for (const OracleCase& oracle : oracleCases("card-shades"))
        {
            SCOPED_TRACE(oracle.at("7008"));
            Spt::TreeFile file = Spt::readTree(madeUpFileWith(twoLeafLods()));
            file.mLod.mLeafLodCount = 2;
            file.mLeafLighting.mMethod = 1;
            file.mLeafLighting.mDarkestLevel = 1;
            file.mLeafLighting.mStaticMethods = 2;
            Spt::LeafCard& card = SptTest::edit(file.mLeafLods).at(0).at(0);
            card.mShade = oracle.at("7008") == "none" ? Spt::LeafCard().mShade
                                                      : static_cast<std::uint8_t>(std::stoi(oracle.at("7008")));
            const Spt::Colour colour = grow(file).mLeafLods.at(0).mLeaves.at(0).mColour;
            EXPECT_EQ(std::format("{:02x}{:02x}{:02x}{:02x}", colour[0], colour[1], colour[2], colour[3]),
                oracle.at("first_card_colour"));
        }
    }

    TEST_P(MadeUpFile, KeptSeeds)
    {
        for (const OracleCase& oracle : oracleCases("kept-seeds"))
        {
            SCOPED_TRACE(oracle.at("file_seed") + " " + oracle.at("growth_seed"));
            Spt::TreeFile file = Spt::readTree(madeUpFileWith(""));
            file.mProperties.mSeed = std::stoi(oracle.at("file_seed"));
            Spt::GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mSeed = std::stoi(oracle.at("growth_seed"));
            const Tree tree = Spt::growTree(file, settings);
            if (oracle.at("positions_sha256") == "by the clock")
                EXPECT_TRUE(tree.mSeed >= 2 && tree.mSeed <= 1000000);
            else
                EXPECT_EQ(digestOf(tree.mBranches.mPositions), oracle.at("positions_sha256"));
        }
    }

    TEST_P(MadeUpFile, FieldEffects)
    {
        OracleCase base;
        for (const OracleCase& oracle : oracleCases("field-effects"))
        {
            SCOPED_TRACE(oracle.at("case"));
            const Spt::TreeFile file = Spt::readTree(madeUpFileWith(oracle.at("edits")));
            Spt::GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mStaticLights = SptTest::makeOracleLights();
            const Tree tree = Spt::growTree(file, settings);
            OracleCase found = describeBranches(tree);
            found.merge(describeLeaves(tree));
            found["frond_texcoords"] = digestOf(tree.mFronds.mTextureCoordinates);
            found["composite_name"] = file.mCompositeMap.mTexture;
            found["shadow_name"] = file.mSelfShadow.has_value() ? file.mSelfShadow->mTexture : "";
            if (oracle.at("case") == "base")
            {
                base = found;
                continue;
            }
            const std::set<std::string> changed = [&] {
                std::istringstream stream(oracle.at("changed"));
                return std::set<std::string>(std::istream_iterator<std::string>(stream), {});
            }();
            const std::map<std::string, std::string> names{ { "frond_texcoords", "frond_texcoords" },
                { "composite_name", "composite_name" }, { "shadow_name", "shadow_name" },
                { "leaf_colours_sha256", "leaf_colours" } };
            for (const auto& [column, value] : found)
            {
                const auto name = names.find(column);
                const bool changes = name != names.end() && changed.contains(name->second);
                EXPECT_EQ(value != base.at(column), changes) << column;
            }
        }
    }
}
