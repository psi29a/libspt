// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"
#include "geometrydigest.hpp"
#include "oraclefile.hpp"
#include "oraclelights.hpp"
#include "require.hpp"
#include "shippedfiles.hpp"

#include "../src/arithmetic.hpp"
#include "../src/branch.hpp"
#include "../src/growth.hpp"
#include "../src/lods.hpp"

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/growtree.hpp>
#include <spt/lodchoice.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::Game;
    using Spt::Geometry;
    using Spt::GrowthSettings;
    using Spt::Leaf;
    using Spt::Tree;
    using SptTest::addTo;
    using SptTest::Digest;
    using SptTest::digestOf;
    using SptTest::digestOfCentres;
    using SptTest::digestOfLeaves;
    using SptTest::digestOfStrip;
    using SptTest::edit;
    using SptTest::floatFromBits;
    using SptTest::OracleCase;
    using SptTest::readOracle;

    class ShippedTrees : public SptTest::ShippedFiles
    {
    protected:
        Spt::TreeFile read(const std::string& name) { return Spt::readTree(load(name)); }

        const Tree& grown(const std::string& name, Game game)
        {
            std::map<std::string, Tree>& trees = mTrees[game];
            const auto found = trees.find(name);
            if (found != trees.end())
                return found->second;
            GrowthSettings settings;
            settings.mGame = game;
            return trees.emplace(name, Spt::growTree(read(name), settings)).first->second;
        }

    private:
        std::map<Game, std::map<std::string, Tree>> mTrees;
    };

    void compareBranchArrays(const Geometry& branches, const OracleCase& oracle)
    {
        EXPECT_EQ(std::to_string(branches.mPositions.size()), oracle.at("vertices"));
        EXPECT_EQ(digestOf(branches.mPositions), oracle.at("positions_sha256"));
        EXPECT_EQ(digestOf(branches.mNormals), oracle.at("normals_sha256"));
        EXPECT_EQ(digestOf(branches.mBinormals), oracle.at("binormals_sha256"));
        EXPECT_EQ(digestOf(branches.mTangents), oracle.at("tangents_sha256"));
        EXPECT_EQ(digestOf(branches.mTextureCoordinates), oracle.at("texcoords_sha256"));
    }

    void compareBounds(const Spt::Bounds& bounds, const OracleCase& oracle)
    {
        EXPECT_EQ(bounds.mMinimum.mX, floatFromBits(oracle.at("min_x")));
        EXPECT_EQ(bounds.mMinimum.mY, floatFromBits(oracle.at("min_y")));
        EXPECT_EQ(bounds.mMinimum.mZ, floatFromBits(oracle.at("min_z")));
        EXPECT_EQ(bounds.mMaximum.mX, floatFromBits(oracle.at("max_x")));
        EXPECT_EQ(bounds.mMaximum.mY, floatFromBits(oracle.at("max_y")));
        EXPECT_EQ(bounds.mMaximum.mZ, floatFromBits(oracle.at("max_z")));
        EXPECT_EQ(bounds.mRadius, floatFromBits(oracle.at("radius")));
    }

    void comparePositionsAndCentres(const Tree& tree, const OracleCase& oracle)
    {
        EXPECT_EQ(std::to_string(tree.mBranches.mPositions.size()), oracle.at("vertices"));
        EXPECT_EQ(std::to_string(tree.mLeafLods.at(0).mLeaves.size()), oracle.at("leaves"));
        EXPECT_EQ(digestOf(tree.mBranches.mPositions), oracle.at("positions_sha256"));
        EXPECT_EQ(digestOfCentres(tree.mLeafLods.at(0).mLeaves), oracle.at("centres_sha256"));
    }

    class BothGames : public ShippedTrees, public testing::WithParamInterface<Game>
    {
    protected:
        static std::string_view pick(std::string_view oblivion, std::string_view fallout3)
        {
            return GetParam() == Game::Oblivion ? oblivion : fallout3;
        }

        const Tree& grownFor(const OracleCase& oracle) { return grown(oracle.at("file"), GetParam()); }
    };

    INSTANTIATE_TEST_SUITE_P(
        , BothGames, testing::Values(Game::Oblivion, Game::Fallout3), [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Oblivion ? "Oblivion" : "Fallout3";
        });

    TEST_F(ShippedTrees, HaveNanVectorsWhereTheGamesDo)
    {
        const auto countNans = [](const std::vector<Spt::Vector3>& vectors) {
            return std::to_string(std::ranges::count_if(vectors, [](const Spt::Vector3& vector) {
                return std::isnan(vector.mX) || std::isnan(vector.mY) || std::isnan(vector.mZ);
            }));
        };
        for (const OracleCase& oracle : readOracle("spt-branch-nans"))
        {
            const std::string& name = oracle.at("file");
            SCOPED_TRACE(name);
            const Geometry& branches = grown(name, Game::Oblivion).mBranches;
            EXPECT_EQ(std::to_string(branches.mPositions.size()), oracle.at("vertices"));
            EXPECT_EQ(countNans(branches.mNormals), oracle.at("nan_normals"));
            EXPECT_EQ(countNans(branches.mTangents), oracle.at("nan_tangents"));
            EXPECT_EQ(countNans(branches.mBinormals), oracle.at("nan_binormals"));
        }
    }

    TEST_P(BothGames, BranchArrays)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-branches", "spt-fo3-growth")))
        {
            SCOPED_TRACE(oracle.at("file"));
            compareBranchArrays(grownFor(oracle).mBranches, oracle);
        }
    }

    TEST_P(BothGames, LeafCentres)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-leaves", "spt-fo3-growth")))
        {
            SCOPED_TRACE(oracle.at("file"));
            const std::vector<Leaf>& leaves = grownFor(oracle).mLeafLods.at(0).mLeaves;
            EXPECT_EQ(std::to_string(leaves.size()), oracle.at("leaves"));
            EXPECT_EQ(digestOfCentres(leaves), oracle.at("centres_sha256"));
        }
    }

    // How the games' main thread grows a tree, which libspt doesn't follow (docs/library/README.md)
    TEST_P(BothGames, CountsOnTheMainThread)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-main-thread-growth", "spt-fo3-main-thread-growth")))
        {
            SCOPED_TRACE(oracle.at("file"));
            const Tree& tree = grownFor(oracle);
            const bool hasSameCounts = std::to_string(tree.mBranches.mPositions.size()) == oracle.at("vertices")
                && std::to_string(tree.mLeafLods.at(0).mLeaves.size()) == oracle.at("leaves");
            EXPECT_EQ(hasSameCounts, oracle.at("same_counts_at_53_bits") == "1");
        }
    }

    TEST_P(BothGames, Bounds)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-bounds", "spt-fo3-growth")))
        {
            SCOPED_TRACE(oracle.at("file"));
            compareBounds(grownFor(oracle).mBounds, oracle);
        }
    }

    TEST_P(BothGames, BranchLods)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-branch-lods", "spt-fo3-branch-lods")))
        {
            SCOPED_TRACE(oracle.at("file") + " LOD " + oracle.at("lod"));
            const Spt::TriangleStrip& strip = grownFor(oracle).mBranches.mLodStrips.at(std::stoul(oracle.at("lod")));
            EXPECT_EQ(std::to_string(strip.size()), oracle.at("indices"));
            EXPECT_EQ(digestOfStrip(strip), oracle.at("indices_sha256"));
        }
    }

    TEST_P(BothGames, LeafLods)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-leaf-lods", "spt-fo3-leaf-lods")))
        {
            SCOPED_TRACE(oracle.at("file") + " LOD " + oracle.at("lod"));
            const Tree& tree = grownFor(oracle);
            const Spt::LeafLod& lod = tree.mLeafLods.at(std::stoul(oracle.at("lod")));
            const std::vector<Leaf>& leaves = lod.mLeaves;
            ASSERT_EQ(std::to_string(leaves.size()), oracle.at("leaves"));
            EXPECT_EQ(
                digestOfLeaves(leaves, [](const Leaf& leaf) { return static_cast<std::uint8_t>(leaf.mMapEntry); }),
                oracle.at("entries_sha256"));
            EXPECT_EQ(
                digestOfLeaves(leaves, [&](const Leaf& leaf) { return Spt::getLeafCard(leaf, tree.mLeafGroupCount); }),
                oracle.at("cards_sha256"));
            EXPECT_EQ(digestOfCentres(leaves), oracle.at("centres_sha256"));
            EXPECT_EQ(
                digestOfLeaves(leaves, [](const Leaf& leaf) { return leaf.mColour; }), oracle.at("colours_sha256"));

            Digest textures;
            Digest corners;
            for (const Leaf& leaf : leaves)
            {
                const auto entry = static_cast<std::size_t>(leaf.mMapEntry);
                for (const Spt::Vector2& coordinate : tree.mLeafTextureCoordinatesByMapEntry.at(entry))
                    addTo(textures, coordinate);
                for (const Spt::Vector2& corner : lod.mCornersByMapEntry.at(entry))
                    corners.add(0.f).add(corner.mX).add(corner.mY).add(0.f);
            }
            EXPECT_EQ(textures.get(), oracle.at("texcoords_sha256"));
            EXPECT_EQ(corners.get(), oracle.at("corners_sha256"));

            const std::vector<Leaf>& withNormals = tree.mLeavesAreStaticallyLit ? std::vector<Leaf>() : leaves;
            EXPECT_EQ(digestOfLeaves(withNormals, [](const Leaf& leaf) { return leaf.mNormal; }),
                oracle.at("normals_sha256"));
        }
    }

    constexpr std::int32_t sOracleFirstMatrix = 2;
    constexpr std::int32_t sOracleMatrixCount = 5;

    void compareBranchWind(const Geometry& branches, const OracleCase& oracle)
    {
        EXPECT_EQ(digestOf(branches.mWindWeights), oracle.at("weights_sha256"));
        Digest matrices;
        for (const std::int32_t input : branches.mWindMatrixInputs)
            matrices.add(Spt::getWindMatrix(input, sOracleFirstMatrix, sOracleMatrixCount));
        EXPECT_EQ(matrices.get(), oracle.at("matrices_sha256"));
    }

    void compareLeafWind(const std::vector<Leaf>& leaves, const OracleCase& oracle)
    {
        EXPECT_EQ(
            digestOfLeaves(leaves, [](const Leaf& leaf) { return leaf.mWindWeight; }), oracle.at("weights_sha256"));
        EXPECT_EQ(digestOfLeaves(leaves,
                      [](const Leaf& leaf) {
                          return Spt::getWindMatrix(leaf.mWindMatrixInput, sOracleFirstMatrix, sOracleMatrixCount);
                      }),
            oracle.at("matrices_sha256"));
    }

    TEST_F(ShippedTrees, WindDataInOblivion)
    {
        for (const OracleCase& oracle : readOracle("spt-branch-wind"))
        {
            SCOPED_TRACE(oracle.at("file"));
            compareBranchWind(grown(oracle.at("file"), Game::Oblivion).mBranches, oracle);
        }
        for (const OracleCase& oracle : readOracle("spt-leaf-wind"))
        {
            SCOPED_TRACE(oracle.at("file") + " LOD " + oracle.at("lod"));
            compareLeafWind(
                grown(oracle.at("file"), Game::Oblivion).mLeafLods.at(std::stoul(oracle.at("lod"))).mLeaves, oracle);
        }
    }

    TEST_F(ShippedTrees, WindDataInFallout3)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-wind"))
        {
            SCOPED_TRACE(oracle.at("file") + " LOD " + oracle.at("lod"));
            const Tree& tree = grown(oracle.at("file"), Game::Fallout3);
            if (oracle.at("lod") == "-1")
                compareBranchWind(tree.mBranches, oracle);
            else
                compareLeafWind(tree.mLeafLods.at(std::stoul(oracle.at("lod"))).mLeaves, oracle);
        }
    }

    TEST_P(BothGames, OtherSeeds)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-seeds", "spt-fo3-seeds")))
        {
            SCOPED_TRACE(oracle.at("file") + " seed " + oracle.at("seed"));
            GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mSeed = std::stoi(oracle.at("seed"));
            comparePositionsAndCentres(Spt::growTree(read(oracle.at("file")), settings), oracle);
        }
    }

    TEST_P(BothGames, SelfShadowCoordinates)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-self-shadow", "spt-fo3-self-shadow")))
        {
            SCOPED_TRACE(oracle.at("file"));
            EXPECT_EQ(digestOf(grownFor(oracle).mBranches.mSelfShadowCoordinates), oracle.at("coordinates_sha256"));
        }
    }

    std::string describe(const std::optional<Spt::DrawnLod>& drawn)
    {
        if (!drawn.has_value())
            return "-1 437f0000";
        return std::format("{} {:08x}", drawn->mLod, std::bit_cast<std::uint32_t>(drawn->mAlphaTest));
    }

    std::string describeLeaf(const std::vector<Spt::DrawnLod>& leaves, std::size_t index)
    {
        return index < leaves.size() ? describe(leaves[index]) : " ";
    }

    TEST_P(BothGames, LodChoice)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-lod-choice", "spt-fo3-lod-choice")))
        {
            SCOPED_TRACE(
                oracle.at("file") + " billboard " + oracle.at("billboard") + " level " + oracle.at("lod_level"));
            const Spt::LodChoice choice = Spt::chooseLods(read(oracle.at("file")),
                floatFromBits(oracle.at("lod_level")), oracle.at("billboard") == "1", GetParam());
            EXPECT_EQ(describe(choice.mBranches), oracle.at("branch_lod") + " " + oracle.at("branch_alpha"));
            EXPECT_EQ(describe(choice.mFronds), oracle.at("frond_lod") + " " + oracle.at("frond_alpha"));
            EXPECT_EQ(
                describeLeaf(choice.mLeaves, 0), oracle.at("first_leaf_lod") + " " + oracle.at("first_leaf_alpha"));
            EXPECT_EQ(
                describeLeaf(choice.mLeaves, 1), oracle.at("second_leaf_lod") + " " + oracle.at("second_leaf_alpha"));
        }
    }

    TEST_P(BothGames, BillboardChoice)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-billboard-choice", "spt-fo3-billboard-choice")))
        {
            SCOPED_TRACE(oracle.at("file") + " level " + oracle.at("lod_level"));
            const Spt::LodChoice choice
                = Spt::chooseLods(read(oracle.at("file")), floatFromBits(oracle.at("lod_level")), true, GetParam());
            const std::string& alphaTest = oracle.at("billboard_alpha");
            ASSERT_EQ(choice.mBillboard.has_value(), !alphaTest.empty());
            if (choice.mBillboard.has_value())
            {
                EXPECT_EQ(choice.mBillboard->mAlphaTest, floatFromBits(alphaTest));
            }
        }
    }

    TEST_P(BothGames, WindStrength)
    {
        Spt::WindState wind;
        const auto givenOrOwn = [](const std::string& value) {
            return value == "-1" ? std::nullopt : std::optional<float>(std::stof(value));
        };
        for (const OracleCase& oracle : readOracle(pick("spt-wind-strength", "spt-fo3-wind-strength")))
        {
            SCOPED_TRACE(oracle.at("file") + " call " + oracle.at("call"));
            if (oracle.at("call").empty())
                wind = Spt::makeWindState(read(oracle.at("file")), GetParam());
            else
                Spt::setWindStrength(wind, std::stof(oracle.at("strength")), std::stof(oracle.at("time")), GetParam(),
                    givenOrOwn(oracle.at("previous_strength")), givenOrOwn(oracle.at("previous_phase")));
            EXPECT_EQ(wind.mPhase, floatFromBits(oracle.at("phase")));
            EXPECT_EQ(wind.mStrength, floatFromBits(oracle.at("strength_after")));
            EXPECT_EQ(wind.mSettings.mX, floatFromBits(oracle.at("x")));
            EXPECT_EQ(wind.mSettings.mY, floatFromBits(oracle.at("y")));
            EXPECT_EQ(wind.mRates.mY, floatFromBits(oracle.at("rate_y")));
            EXPECT_EQ(wind.mRates.mX, floatFromBits(oracle.at("rate_x")));
        }
    }

    Tree growInPlay(Spt::TreeFile file, const Spt::GameSetup& setup, Game game)
    {
        GrowthSettings settings;
        settings.mGame = game;
        Spt::applyGameSetup(setup, file, settings);
        return Spt::growTree(file, settings);
    }

    TEST_F(ShippedTrees, GrownAsInPlay)
    {
        for (const OracleCase& oracle : readOracle("spt-in-play"))
        {
            SCOPED_TRACE(oracle.at("file"));
            comparePositionsAndCentres(growInPlay(read(oracle.at("file")), {}, Game::Oblivion), oracle);
        }
    }

    TEST_P(BothGames, ArraysInPlay)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-in-play-arrays", "spt-fo3-in-play-arrays")))
        {
            SCOPED_TRACE(oracle.at("file"));
            const Tree tree
                = growInPlay(read(oracle.at("file")), { .mBranchDimming = 0.5f, .mLeafDimming = 0.7f }, GetParam());
            comparePositionsAndCentres(tree, oracle);
            const std::vector<Leaf>& leaves = tree.mLeafLods.at(0).mLeaves;
            EXPECT_EQ(digestOf(tree.mBranches.mColours), oracle.at("branch_colours_sha256"));
            EXPECT_EQ(
                digestOfLeaves(leaves, [&](const Leaf& leaf) { return Spt::getLeafCard(leaf, tree.mLeafGroupCount); }),
                oracle.at("cards_sha256"));
            EXPECT_EQ(digestOfLeaves(leaves, [](const Leaf& leaf) { return leaf.mColour; }),
                oracle.at("leaf_colours_sha256"));
            EXPECT_EQ(digestOfLeaves(leaves, [](const Leaf& leaf) { return leaf.mNormal; }),
                oracle.at("leaf_normals_sha256"));
        }
    }

    TEST_P(BothGames, TrunkInPlay)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-trunk-measures", "spt-fo3-trunk-measures")))
        {
            SCOPED_TRACE(oracle.at("file"));
            const Spt::Trunk trunk = growInPlay(read(oracle.at("file")), {}, GetParam()).mTrunk;
            EXPECT_EQ(trunk.mBareHeight, floatFromBits(oracle.at("height")));
            EXPECT_EQ(trunk.mThickness, floatFromBits(oracle.at("thickness")));
        }
    }

    TEST_P(BothGames, RecordDimming)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-record-dimming", "spt-fo3-record-dimming")))
        {
            SCOPED_TRACE(oracle.at("file") + " branch dimming " + oracle.at("branch_dimming"));
            Spt::TreeFile file = read(oracle.at("file"));
            GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mBranchDimming = std::stof(oracle.at("branch_dimming"));
            file.mLeaves.mShadingAmount = std::stof(oracle.at("leaf_dimming"));
            const Tree tree = Spt::growTree(file, settings);
            EXPECT_EQ(digestOf(tree.mBranches.mColours), oracle.at("branch_colours_sha256"));
            EXPECT_EQ(digestOfLeaves(tree.mLeafLods.at(0).mLeaves, [](const Leaf& leaf) { return leaf.mColour; }),
                oracle.at("leaf_colours_sha256"));
        }
    }

    void setFrondField(Spt::Fronds& fronds, const std::string& field, const std::string& value)
    {
        if (field == "13002")
            fronds.mLevel = std::stoi(value);
        else if (field == "13003")
            fronds.mType = std::stoi(value);
        else if (field == "13004")
            fronds.mBladeCount = std::stoi(value);
        else if (field == "13006")
            fronds.mHalfProfilePoints = std::stoi(value);
        else if (field == "13007")
            fronds.mEnabled = value == "1";
        else if (field == "13009")
            fronds.mLodCount = std::stoi(value);
        else if (field == "13011")
            fronds.mLastLodShare = std::stof(value);
        else if (field == "13012")
            fronds.mRandomness = std::stof(value);
        else if (field == "13013")
            fronds.mBigFrondMargin = std::stof(value);
        else
            FAIL() << "unknown field " << field;
    }

    void compareGuides(const Spt::TreeFile& file, const GrowthSettings& settings, const OracleCase& oracle)
    {
        if (settings.mGame == Game::Fallout3)
            return;
        // The same steps as growTree
        Spt::Growth<double> growth(file, settings);
        growth.grow();
        Spt::makeBranchLodStrips(file, growth);
        Spt::makeLeafLods(file, settings, growth);
        const Spt::KeptItems lods = Spt::chooseGuides(file, growth);
        const std::vector<std::size_t>& guides = lods.at(std::stoul(oracle.at("lod")));
        EXPECT_EQ(std::to_string(guides.size()), oracle.at("guides"));
        Digest digest;
        for (const std::size_t index : guides)
        {
            const Spt::Guide& guide = growth.getGuides()[index];
            digest.add(guide.mLength).add(guide.mSize).add(static_cast<std::uint32_t>(guide.mTexture));
            digest.add(guide.mOffset).add(guide.mWeight);
        }
        EXPECT_EQ(digest.get(), oracle.at("guides_sha256"));
    }

    TEST_P(BothGames, LeavesLitByTwoLights)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-leaf-lighting", "spt-fo3-leaf-lighting")))
        {
            SCOPED_TRACE(oracle.at("file") + " LOD " + oracle.at("lod"));
            GrowthSettings settings;
            settings.mGame = GetParam();
            settings.mStaticLights = SptTest::makeOracleLights();
            const Tree tree = Spt::growTree(read(oracle.at("file")), settings);
            const std::vector<Leaf>& leaves = tree.mLeafLods.at(std::stoul(oracle.at("lod"))).mLeaves;
            EXPECT_EQ(std::to_string(leaves.size()), oracle.at("leaves"));
            EXPECT_EQ(
                digestOfLeaves(leaves, [](const Leaf& leaf) { return leaf.mColour; }), oracle.at("colours_sha256"));
        }
    }

    // docs/spec/spt-growth.md, "Inputs of the oracles", spt-leaf-cpu-wind
    Spt::WindMatrix oracleWindMatrix(std::uint8_t matrix)
    {
        const double number = matrix;
        const auto inSinglePrecision = [](double value) { return static_cast<float>(value); };
        return { 0.99f, inSinglePrecision(0.05 * number), 0, 0, inSinglePrecision(-0.05 * number), 0.99f, 0, 0, 0, 0,
            1.01f, 0, inSinglePrecision(0.1 * number), -0.2f, inSinglePrecision(0.3 * number), 1 };
    }

    TEST_P(BothGames, LeavesMovedByWind)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-leaf-cpu-wind", "spt-fo3-leaf-cpu-wind")))
        {
            SCOPED_TRACE(oracle.at("file") + " LOD " + oracle.at("lod"));
            const std::vector<Leaf>& leaves = grownFor(oracle).mLeafLods.at(std::stoul(oracle.at("lod"))).mLeaves;
            EXPECT_EQ(std::to_string(leaves.size()), oracle.at("leaves"));
            const auto movedCentre = [&](const Leaf& leaf) {
                const std::uint8_t matrix
                    = Spt::getWindMatrix(leaf.mWindMatrixInput, sOracleFirstMatrix, sOracleMatrixCount);
                return Spt::moveByWind(leaf.mCentre, leaf.mWindWeight, oracleWindMatrix(matrix), GetParam());
            };
            EXPECT_EQ(digestOfLeaves(leaves, movedCentre), oracle.at("centres_sha256"));
        }
    }

    TEST_P(BothGames, Fronds)
    {
        for (const OracleCase& oracle : readOracle(pick("spt-fronds", "spt-fo3-fronds")))
        {
            SCOPED_TRACE(oracle.at("file") + " " + oracle.at("variant") + " LOD " + oracle.at("lod"));
            Spt::TreeFile file = read(oracle.at("file"));
            std::istringstream variant(oracle.at("variant"));
            for (std::string change; std::getline(variant, change, ',');)
                setFrondField(file.mFronds, change.substr(0, 5), change.substr(6));
            GrowthSettings settings;
            settings.mGame = GetParam();
            compareGuides(file, settings, oracle);
            const Tree tree = Spt::growTree(file, settings);
            const Geometry& fronds = tree.mFronds;
            compareBranchArrays(fronds, oracle);
            const Spt::TriangleStrip& strip = fronds.mLodStrips.at(std::stoul(oracle.at("lod")));
            EXPECT_EQ(std::to_string(strip.size()), oracle.at("indices"));
            EXPECT_EQ(digestOfStrip(strip), oracle.at("indices_sha256"));
            if (GetParam() == Game::Fallout3)
                continue;
            EXPECT_EQ(digestOf(fronds.mColours), oracle.at("colours_sha256"));
            EXPECT_EQ(std::to_string(tree.mBranches.mPositions.size()), oracle.at("branch_vertices"));
            EXPECT_EQ(digestOf(tree.mBranches.mPositions), oracle.at("branch_positions_sha256"));
        }
    }

    std::string joinedBits(std::initializer_list<float> values)
    {
        std::string text;
        for (const float value : values)
            text += std::format("{}{:08x}", text.empty() ? "" : ",", std::bit_cast<std::uint32_t>(value));
        return text;
    }

    std::string joinedBits(const Spt::Vector3& vector)
    {
        return joinedBits({ vector.mX, vector.mY, vector.mZ });
    }

    std::string joinedBits(const Spt::Matrix3& matrix)
    {
        return joinedBits(Spt::rowOf(matrix, 0)) + "," + joinedBits(Spt::rowOf(matrix, 1)) + ","
            + joinedBits(Spt::rowOf(matrix, 2));
    }

    struct GrownBranches
    {
        std::vector<Spt::Branch> mBranches;
        float mSize = 0;
    };

    template <class Real>
    GrownBranches growBranches(const Spt::TreeFile& file, const GrowthSettings& settings)
    {
        Spt::Growth<Real> growth(file, settings);
        growth.grow();
        return { .mBranches = growth.getBranches(), .mSize = growth.getSize() };
    }

    TEST_P(BothGames, CrossSections)
    {
        std::string name;
        GrownBranches grown;
        for (const OracleCase& oracle : readOracle(pick("spt-cross-sections", "spt-fo3-cross-sections")))
        {
            SCOPED_TRACE(oracle.at("file") + " branch " + oracle.at("branch"));
            if (name != oracle.at("file"))
            {
                name = oracle.at("file");
                const Spt::TreeFile file = read(name);
                GrowthSettings settings;
                settings.mGame = GetParam();
                grown = GetParam() == Game::Fallout3 ? growBranches<float>(file, settings)
                                                     : growBranches<double>(file, settings);
            }
            const Spt::Branch& branch = grown.mBranches.at(std::stoul(oracle.at("branch")));
            const Spt::BranchStart& start = branch.mStart;
            EXPECT_EQ(std::to_string(start.mLevel), oracle.at("level"));
            EXPECT_EQ(std::to_string(start.mSeed), oracle.at("seed"));
            EXPECT_EQ(joinedBits({ start.mX }), oracle.at("x"));
            EXPECT_EQ(joinedBits({ grown.mSize }), oracle.at("size"));
            EXPECT_EQ(joinedBits({ start.mPositionFactor }), oracle.at("position_factor"));
            EXPECT_EQ(joinedBits({ start.mWindWeight }), oracle.at("wind_weight"));
            EXPECT_EQ(joinedBits({ start.mParentRadius }), oracle.at("parent_radius"));
            EXPECT_EQ(joinedBits(start.mPosition), oracle.at("start"));
            EXPECT_EQ(joinedBits(start.mFrame), oracle.at("parent_frame"));
            EXPECT_EQ(joinedBits(start.mAxis), oracle.at("axis"));
            std::string sections;
            for (const Spt::CrossSection& section : branch.mSections)
                sections += (sections.empty() ? "" : ";") + joinedBits(section.mDirection) + ","
                    + joinedBits(section.mPosition) + "," + joinedBits({ section.mRadius }) + ","
                    + joinedBits(section.mFrame) + "," + joinedBits({ section.mDistance, section.mWindWeight });
            EXPECT_EQ(sections, oracle.at("sections"));
        }
    }

    TEST_P(BothGames, MissingBlocks)
    {
        const std::vector<OracleCase> blocks = readOracle("spt-blocks");
        for (const OracleCase& oracle : readOracle(pick("spt-missing-blocks", "spt-fo3-missing-blocks")))
        {
            // The games keep 22000 from the file read before; libspt has no such state
            if (oracle.at("removed_block") == "22000" && oracle.at("previous_flag_22000") == "1")
                continue;
            SCOPED_TRACE(oracle.at("file") + " without " + oracle.at("removed_block"));
            std::vector<std::byte> data = load(oracle.at("file"));
            if (!oracle.at("removed_block").empty())
            {
                const auto block = std::ranges::find_if(blocks, [&](const OracleCase& candidate) {
                    return candidate.at("file") == oracle.at("file")
                        && candidate.at("tag") == oracle.at("removed_block");
                });
                ASSERT_NE(block, blocks.end());
                data.erase(data.begin() + std::stoi(block->at("start")), data.begin() + std::stoi(block->at("end")));
            }
            const Spt::TreeFile file = Spt::readTree(data);
            EXPECT_EQ(file.mBytesRead, data.size());
            EXPECT_EQ(std::to_string(file.mFlareSeed), oracle.at("flare_seed"));
            EXPECT_EQ(file.mLeafFadeOffset, std::stof(oracle.at("fade_offset")));
            if (GetParam() == Game::Oblivion)
            {
                EXPECT_EQ(std::to_string(file.mWindLevel), oracle.at("wind_level"));
                EXPECT_EQ(file.mBranchesAboveWindLevelSway, oracle.at("flag_22000") == "1");
                continue;
            }
            GrowthSettings settings;
            settings.mGame = GetParam();
            const Geometry branches = Spt::growTree(file, settings).mBranches;
            EXPECT_EQ(std::to_string(branches.mPositions.size()), oracle.at("vertices"));
            EXPECT_EQ(digestOf(branches.mPositions), oracle.at("positions_sha256"));
            EXPECT_EQ(digestOf(branches.mWindWeights), oracle.at("wind_weights_sha256"));
        }
    }
}
