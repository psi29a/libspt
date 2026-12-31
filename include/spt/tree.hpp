// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TREE_HPP
#define LIBSPT_TREE_HPP

#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    using Colour = std::array<std::uint8_t, 4>;
    using TriangleStrip = std::vector<std::uint32_t>;

    struct Geometry
    {
        std::vector<Vector3> mPositions;
        std::vector<Vector3> mNormals;
        std::vector<Vector3> mBinormals;
        std::vector<Vector3> mTangents;
        std::vector<Vector2> mTextureCoordinates;
        std::vector<Vector2> mSelfShadowCoordinates;
        std::vector<Colour> mColours;
        std::vector<float> mWindWeights;
        std::vector<std::int32_t> mWindMatrixInputs;
        std::vector<TriangleStrip> mLodStrips;
    };

    struct Leaf
    {
        Vector3 mCentre;
        Vector3 mNormal;
        Colour mColour{};
        std::int32_t mMapEntry = 0;
        std::int32_t mTextureMapEntry = 0; // differs only for a LeafCard with a too large group
        std::int32_t mGroup = 0;
        float mWindWeight = 0;
        std::int32_t mWindMatrixInput = 0;
    };

    struct LeafLod
    {
        std::vector<Leaf> mLeaves;
        float mSizeFactor = 1;
        std::vector<Quad> mCornersByMapEntry;
    };

    struct Bounds
    {
        Vector3 mMinimum;
        Vector3 mMaximum;
        float mRadius = 0;
    };

    struct Trunk
    {
        float mBareHeight = 0; // up to where its first branches may start
        float mThickness = 0;
    };

    struct Tree
    {
        std::int32_t mSeed = 0;
        float mSize = 0;
        Geometry mBranches;
        Geometry mFronds;
        std::vector<LeafLod> mLeafLods;
        std::vector<Quad> mLeafTextureCoordinatesByMapEntry;
        std::int32_t mLeafGroupCount = 0;
        std::vector<float> mLeafGroupWindPhases;
        bool mLeavesAreStaticallyLit = false;
        Bounds mBounds;
        Trunk mTrunk;
        WindState mWind;
    };

    std::uint8_t getLeafCard(const Leaf& leaf, std::int32_t leafGroupCount);
    std::uint8_t getWindMatrix(std::int32_t windMatrixInput, std::int32_t firstMatrix, std::int32_t matrixCount);
}

#endif
