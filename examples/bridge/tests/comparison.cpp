// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "comparison.hpp"

#include "sptbridge.hpp"

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace SptBridgeTest
{
    namespace
    {
        using Bits = std::vector<std::uint32_t>;

        void add(Bits& bits, float value)
        {
            bits.push_back(std::bit_cast<std::uint32_t>(value));
        }

        void add(Bits& bits, const Spt::Vector2& vector)
        {
            add(bits, vector.mX);
            add(bits, vector.mY);
        }

        void add(Bits& bits, const Spt::Vector3& vector)
        {
            add(bits, vector.mX);
            add(bits, vector.mY);
            add(bits, vector.mZ);
        }

        void add(Bits& bits, const Spt::Quad& quad)
        {
            for (const Spt::Vector2& corner : quad)
                add(bits, corner);
        }

        void add(Bits& bits, const Spt::Colour& colour)
        {
            for (std::size_t i = 0; i < 3; ++i)
                bits.push_back(colour.at(i));
        }

        template <class Range>
        Bits bitsOfAll(const Range& values)
        {
            Bits bits;
            for (const auto& value : values)
                add(bits, value);
            return bits;
        }

        template <class Number>
        Bits bitsAt(const Number* numbers, std::size_t count)
        {
            Bits bits;
            for (const Number number : std::span(numbers, count))
            {
                if constexpr (sizeof(Number) == sizeof(float))
                    add(bits, number);
                else
                    bits.push_back(number);
            }
            return bits;
        }

        std::uint32_t matrixOf(std::int32_t input)
        {
            constexpr std::uint32_t matrixCount = 4;
            return static_cast<std::uint32_t>(input & 0xff) % matrixCount;
        }

        void expectSameBranches(const SptBridge::Tree& actual, const Spt::Geometry& expected)
        {
            const std::size_t count = expected.mPositions.size();
            ASSERT_EQ(actual.mVertexCount, count);
            EXPECT_EQ(bitsAt(actual.mPositions, 3 * count), bitsOfAll(expected.mPositions));
            EXPECT_EQ(bitsAt(actual.mNormals, 3 * count), bitsOfAll(expected.mNormals));
            EXPECT_EQ(bitsAt(actual.mBinormals, 3 * count), bitsOfAll(expected.mBinormals));
            EXPECT_EQ(bitsAt(actual.mTangents, 3 * count), bitsOfAll(expected.mTangents));
            EXPECT_EQ(bitsAt(actual.mTextureCoordinates, 2 * count), bitsOfAll(expected.mTextureCoordinates));
            EXPECT_EQ(bitsAt(actual.mColours, 3 * count), bitsOfAll(expected.mColours));
            EXPECT_EQ(bitsAt(actual.mWindWeights, count), bitsOfAll(expected.mWindWeights));
            Bits matrices;
            for (const std::int32_t input : expected.mWindMatrixInputs)
                matrices.push_back(matrixOf(input));
            EXPECT_EQ(bitsAt(actual.mWindMatrices, count), matrices);

            ASSERT_EQ(actual.mBranchLodCount, expected.mLodStrips.size());
            for (std::size_t i = 0; i < expected.mLodStrips.size(); ++i)
            {
                SCOPED_TRACE("branch LOD " + std::to_string(i));
                const Spt::TriangleStrip& strip = expected.mLodStrips[i];
                const SptBridge::BranchLod& lod = std::span(actual.mBranchLods, actual.mBranchLodCount)[i];
                ASSERT_EQ(lod.mStripCount, strip.empty() ? 0u : 1u);
                if (strip.empty())
                    continue;
                ASSERT_EQ(*lod.mStripLengths, strip.size());
                EXPECT_EQ(bitsAt(lod.mIndices, strip.size()), strip);
            }
        }

        void expectSameLeaves(const SptBridge::LeafLod& actual, const Spt::LeafLod& lod, const Spt::Tree& tree)
        {
            Bits positions;
            Bits normals;
            Bits colours;
            Bits cards;
            Bits maps;
            Bits corners;
            Bits textureCoordinates;
            Bits windWeights;
            Bits windMatrices;
            for (const Spt::Leaf& leaf : lod.mLeaves)
            {
                add(positions, leaf.mCentre);
                add(normals, leaf.mNormal);
                add(colours, leaf.mColour);
                cards.push_back(static_cast<std::uint32_t>(tree.mLeafGroupCount * leaf.mMapEntry + leaf.mGroup));
                maps.push_back(static_cast<std::uint32_t>(leaf.mTextureMapEntry));
                add(corners, lod.mCornersByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry)));
                add(textureCoordinates,
                    tree.mLeafTextureCoordinatesByMapEntry.at(static_cast<std::size_t>(leaf.mTextureMapEntry)));
                add(windWeights, leaf.mWindWeight);
                windMatrices.push_back(matrixOf(leaf.mWindMatrixInput));
            }
            const std::size_t count = lod.mLeaves.size();
            ASSERT_EQ(actual.mLeafCount, count);
            EXPECT_EQ(bitsAt(actual.mPositions, 3 * count), positions);
            EXPECT_EQ(bitsAt(actual.mNormals, 3 * count), normals);
            EXPECT_EQ(bitsAt(actual.mColours, 3 * count), colours);
            EXPECT_EQ(bitsAt(actual.mCards, count), cards);
            EXPECT_EQ(bitsAt(actual.mMaps, count), maps);
            EXPECT_EQ(bitsAt(actual.mCorners, 8 * count), corners);
            EXPECT_EQ(bitsAt(actual.mTextureCoordinates, 8 * count), textureCoordinates);
            EXPECT_EQ(bitsAt(actual.mWindWeights, count), windWeights);
            EXPECT_EQ(bitsAt(actual.mWindMatrices, count), windMatrices);
        }
    }

    SptBridge::Request makeRequest(std::span<const std::byte> file, std::uint32_t game, std::uint32_t seed)
    {
        return { .mGame = game,
            .mFile = file.data(),
            .mFileSize = static_cast<std::uint32_t>(file.size()),
            .mSeed = seed,
            .mBranchDimming = 0.5f,
            .mLeafDimming = 0.7f };
    }

    Spt::Tree growWithLibrary(const SptBridge::Request& request)
    {
        Spt::TreeFile file = Spt::readTree(std::span(static_cast<const std::byte*>(request.mFile), request.mFileSize));
        Spt::GrowthSettings settings{ .mGame = request.mGame == 0 ? Spt::Game::Oblivion : Spt::Game::Fallout3,
            .mSeed = static_cast<std::int32_t>(request.mSeed),
            .mStaticLights = {},
            .mLimits = {} };
        Spt::applyGameSetup(
            { .mBranchDimming = request.mBranchDimming, .mLeafDimming = request.mLeafDimming }, file, settings);
        return Spt::growTree(file, settings);
    }

    void expectSameBits(const SptBridge::Tree& actual, const Spt::Tree& expected)
    {
        expectSameBranches(actual, expected.mBranches);
        ASSERT_EQ(actual.mLeafLodCount, expected.mLeafLods.size());
        for (std::size_t i = 0; i < expected.mLeafLods.size(); ++i)
        {
            SCOPED_TRACE("leaf LOD " + std::to_string(i));
            expectSameLeaves(std::span(actual.mLeafLods, actual.mLeafLodCount)[i], expected.mLeafLods[i], expected);
        }
        Bits bounds;
        add(bounds, expected.mBounds.mMinimum);
        add(bounds, expected.mBounds.mMaximum);
        add(bounds, expected.mBounds.mRadius);
        EXPECT_EQ(bitsOfAll(actual.mBounds), bounds);
    }
}
