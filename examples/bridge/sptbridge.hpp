// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTBRIDGE_SPTBRIDGE_HPP
#define SPTBRIDGE_SPTBRIDGE_HPP

#include <array>
#include <cstdint>

// The interface of docs/spec/tree-bridge.md. The order and the types of the members are part of it
namespace SptBridge
{
    inline constexpr std::uint32_t sInterfaceVersion = 1;

    struct Request
    {
        std::uint32_t mStructureSize = sizeof(Request);
        std::uint32_t mGame = 0;
        const void* mFile = nullptr;
        std::uint32_t mFileSize = 0;
        std::uint32_t mSeed = 0;
        float mBranchDimming = 0;
        float mLeafDimming = 0;
    };

    struct BranchLod
    {
        std::uint32_t mStripCount = 0;
        const std::uint16_t* mStripLengths = nullptr;
        const std::uint16_t* mIndices = nullptr;
    };

    struct LeafLod
    {
        std::uint32_t mLeafCount = 0;
        const float* mPositions = nullptr;
        const float* mNormals = nullptr;
        const std::uint8_t* mColours = nullptr;
        const std::uint8_t* mCards = nullptr;
        const std::uint8_t* mMaps = nullptr;
        const float* mCorners = nullptr;
        const float* mTextureCoordinates = nullptr;
        const float* mWindWeights = nullptr;
        const std::uint8_t* mWindMatrices = nullptr;
    };

    struct Tree
    {
        std::uint32_t mStructureSize = sizeof(Tree);
        std::uint32_t mVertexCount = 0;
        const float* mPositions = nullptr;
        const float* mNormals = nullptr;
        const float* mBinormals = nullptr;
        const float* mTangents = nullptr;
        const float* mTextureCoordinates = nullptr;
        const std::uint8_t* mColours = nullptr;
        const float* mWindWeights = nullptr;
        const std::uint8_t* mWindMatrices = nullptr;
        std::uint32_t mBranchLodCount = 0;
        const BranchLod* mBranchLods = nullptr;
        std::uint32_t mLeafLodCount = 0;
        const LeafLod* mLeafLods = nullptr;
        std::array<float, 7> mBounds{};
        void* mOwner = nullptr;
    };

    enum class Result : std::uint8_t
    {
        Grown = 0,
        BadRequest = 1,
        CannotBeGrown = 2,
        OutOfMemory = 3,
        TooLargeForInterface = 4, // whose strips have 16-bit indices and lengths
    };
}

#if defined(_WIN32) && defined(__i386__)
#ifdef SPTBRIDGE_BUILDS_DLL
// The game's stack is only aligned to 4 bytes
#define SPTBRIDGE_FUNCTION [[gnu::dllexport, gnu::force_align_arg_pointer]]
#else
#define SPTBRIDGE_FUNCTION [[gnu::dllimport]]
#endif
#else
#define SPTBRIDGE_FUNCTION
#endif

// NOLINTBEGIN(readability-identifier-naming)
extern "C"
{
    SPTBRIDGE_FUNCTION std::uint32_t spt_bridge_version() noexcept;
    SPTBRIDGE_FUNCTION std::int32_t spt_bridge_grow(const SptBridge::Request* request, SptBridge::Tree* tree) noexcept;
    SPTBRIDGE_FUNCTION void spt_bridge_free(SptBridge::Tree* tree) noexcept;
}
// NOLINTEND(readability-identifier-naming)

#endif
