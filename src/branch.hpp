// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_BRANCH_HPP
#define LIBSPT_BRANCH_HPP

#include "arithmetic.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <vector>

namespace Spt
{
    struct CrossSection
    {
        Vector3 mDirection;
        Vector3 mPosition;
        float mRadius = 0;
        Matrix3 mFrame{};
        float mDistance = 0;
        float mWindWeight = 0;
        float mX = 0;
    };

    struct BranchStart
    {
        std::size_t mLevel = 0;
        std::int32_t mSeed = 0;
        float mX = 0;
        Vector3 mPosition;
        Matrix3 mFrame{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        Vector3 mAxis{ .mX = 0, .mY = 0, .mZ = 1 };
        float mParentRadius = -1;
        float mWindWeight = 1;
        float mPositionFactor = 0;
        float mDepth = 0;
        std::int32_t mWindMatrixInput = 0;
        std::optional<std::size_t> mParent;
    };

    struct Branch
    {
        BranchStart mStart;
        float mLength = 0;
        float mRotation = 0;
        float mRadius = 0;
        float mRadiusBeforeCheck = 0;
        std::int32_t mWindMatrixInput = 0;
        bool mIsFrond = false;
        std::uint32_t mFirstVertex = 0;
        std::pmr::vector<CrossSection> mSections;
    };

    struct Guide
    {
        std::size_t mBranch = 0;
        std::size_t mTexture = 0;
        float mLength = 0;
        float mSize = 0;
        float mOffset = 0;
        float mWeight = 0;
    };

    // A leaf with the values that merging, lighting and the bounds still need
    struct GrownLeaf
    {
        Leaf mLeaf;
        std::uint8_t mShade = 0;
    };
}

#endif
