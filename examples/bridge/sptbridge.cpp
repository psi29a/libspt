// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sptbridge.hpp"

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#if defined(_WIN32) && defined(__i386__)
#include <cfenv>
#endif

namespace
{
    using SptBridge::Result;

#if defined(_WIN32) && defined(__i386__)
    static_assert(sizeof(SptBridge::Request) == 28);
    static_assert(sizeof(SptBridge::BranchLod) == 12);
    static_assert(sizeof(SptBridge::LeafLod) == 40);
    static_assert(sizeof(SptBridge::Tree) == 88);

    // Direct3D sets the x87 of the game's main thread to 24 bits
    class PrecisionOf53Bits
    {
    public:
        PrecisionOf53Bits()
        {
            std::fegetenv(&mBefore);
            std::fesetenv(FE_PC53_ENV);
        }
        PrecisionOf53Bits(const PrecisionOf53Bits&) = delete;
        PrecisionOf53Bits& operator=(const PrecisionOf53Bits&) = delete;
        ~PrecisionOf53Bits() { std::fesetenv(&mBefore); }

    private:
        std::fenv_t mBefore{};
    };
#else
    struct PrecisionOf53Bits
    {
        PrecisionOf53Bits() {} // NOLINT(modernize-use-equals-default): or its variable counts as unused
    };
#endif

    static_assert(sizeof(Spt::Vector2) == 2 * sizeof(float));
    static_assert(sizeof(Spt::Vector3) == 3 * sizeof(float));

    const float* floatsOf(const std::vector<Spt::Vector2>& vectors)
    {
        return vectors.empty() ? nullptr : &vectors.front().mX;
    }

    const float* floatsOf(const std::vector<Spt::Vector3>& vectors)
    {
        return vectors.empty() ? nullptr : &vectors.front().mX;
    }

    void addColour(const Spt::Colour& colour, std::vector<std::uint8_t>& bytes)
    {
        bytes.insert(bytes.end(), { colour[0], colour[1], colour[2] });
    }

    void addQuad(const Spt::Quad& quad, std::vector<float>& floats)
    {
        for (const Spt::Vector2& corner : quad)
            floats.insert(floats.end(), { corner.mX, corner.mY });
    }

    std::uint8_t windMatrixOf(std::int32_t input)
    {
        return Spt::getWindMatrix(input, 0, static_cast<std::int32_t>(Spt::sDrivenWindMatrixCount));
    }

    struct OwnedStrip
    {
        std::uint16_t mLength = 0;
        std::vector<std::uint16_t> mIndices;
    };

    struct OwnedLeaves
    {
        std::vector<Spt::Vector3> mPositions;
        std::vector<Spt::Vector3> mNormals;
        std::vector<std::uint8_t> mColours;
        std::vector<std::uint8_t> mCards;
        std::vector<std::uint8_t> mMaps;
        std::vector<float> mCorners;
        std::vector<float> mTextureCoordinates;
        std::vector<float> mWindWeights;
        std::vector<std::uint8_t> mWindMatrices;
    };

    struct Owner
    {
        Spt::Geometry mBranches;
        std::vector<std::uint8_t> mColours;
        std::vector<std::uint8_t> mWindMatrices;
        std::vector<OwnedStrip> mStrips;
        std::vector<SptBridge::BranchLod> mBranchLods;
        std::vector<OwnedLeaves> mLeaves;
        std::vector<SptBridge::LeafLod> mLeafLods;
    };

    OwnedLeaves copyLeaves(const Spt::LeafLod& lod, const Spt::Tree& tree)
    {
        OwnedLeaves leaves;
        for (const Spt::Leaf& leaf : lod.mLeaves)
        {
            leaves.mPositions.push_back(leaf.mCentre);
            leaves.mNormals.push_back(leaf.mNormal);
            addColour(leaf.mColour, leaves.mColours);
            leaves.mCards.push_back(Spt::getLeafCard(leaf, tree.mLeafGroupCount));
            leaves.mMaps.push_back(static_cast<std::uint8_t>(leaf.mTextureMapEntry));
            addQuad(lod.mCornersByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry)), leaves.mCorners);
            addQuad(tree.mLeafTextureCoordinatesByMapEntry.at(static_cast<std::size_t>(leaf.mTextureMapEntry)),
                leaves.mTextureCoordinates);
            leaves.mWindWeights.push_back(leaf.mWindWeight);
            leaves.mWindMatrices.push_back(windMatrixOf(leaf.mWindMatrixInput));
        }
        return leaves;
    }

    bool fitsInterface(const Spt::Geometry& branches)
    {
        constexpr std::size_t most = std::numeric_limits<std::uint16_t>::max();
        if (branches.mPositions.size() > most)
            return false;
        for (const Spt::TriangleStrip& strip : branches.mLodStrips)
            if (strip.size() > most)
                return false;
        return true;
    }

    std::unique_ptr<Owner> makeOwner(Spt::Tree grown)
    {
        auto owner = std::make_unique<Owner>();
        for (const Spt::LeafLod& lod : grown.mLeafLods)
            owner->mLeaves.push_back(copyLeaves(lod, grown));
        owner->mBranches = std::move(grown.mBranches);
        for (const Spt::Colour& colour : owner->mBranches.mColours)
            addColour(colour, owner->mColours);
        for (const std::int32_t input : owner->mBranches.mWindMatrixInputs)
            owner->mWindMatrices.push_back(windMatrixOf(input));
        for (const Spt::TriangleStrip& strip : owner->mBranches.mLodStrips)
        {
            OwnedStrip& copy = owner->mStrips.emplace_back();
            copy.mLength = static_cast<std::uint16_t>(strip.size());
            for (const std::uint32_t index : strip)
                copy.mIndices.push_back(static_cast<std::uint16_t>(index));
        }
        for (const OwnedStrip& strip : owner->mStrips)
            owner->mBranchLods.push_back({ .mStripCount = strip.mIndices.empty() ? 0U : 1U,
                .mStripLengths = &strip.mLength,
                .mIndices = strip.mIndices.data() });
        for (const OwnedLeaves& leaves : owner->mLeaves)
            owner->mLeafLods.push_back({ .mLeafCount = static_cast<std::uint32_t>(leaves.mPositions.size()),
                .mPositions = floatsOf(leaves.mPositions),
                .mNormals = floatsOf(leaves.mNormals),
                .mColours = leaves.mColours.data(),
                .mCards = leaves.mCards.data(),
                .mMaps = leaves.mMaps.data(),
                .mCorners = leaves.mCorners.data(),
                .mTextureCoordinates = leaves.mTextureCoordinates.data(),
                .mWindWeights = leaves.mWindWeights.data(),
                .mWindMatrices = leaves.mWindMatrices.data() });
        return owner;
    }

    std::optional<Spt::Game> findGame(std::uint32_t number)
    {
        if (number == 0)
            return Spt::Game::Oblivion;
        if (number == 1)
            return Spt::Game::Fallout3;
        return std::nullopt;
    }

    Result grow(const SptBridge::Request& request, SptBridge::Tree& tree)
    {
        const std::optional<Spt::Game> game = findGame(request.mGame);
        if (!game.has_value() || request.mFile == nullptr || request.mSeed == 0)
            return Result::BadRequest;

        Spt::TreeFile file = Spt::readTree(std::span(static_cast<const std::byte*>(request.mFile), request.mFileSize));
        Spt::GameSetup setup;
        setup.mBranchDimming = request.mBranchDimming;
        setup.mLeafDimming = request.mLeafDimming;
        Spt::GrowthSettings settings;
        settings.mGame = *game;
        settings.mSeed = static_cast<std::int32_t>(request.mSeed);
        Spt::applyGameSetup(setup, file, settings);
        Spt::Tree grown = Spt::growTree(file, settings);
        if (!fitsInterface(grown.mBranches))
            return Result::TooLargeForInterface;

        const Spt::Bounds bounds = grown.mBounds;
        std::unique_ptr<Owner> owner = makeOwner(std::move(grown));
        const Spt::Geometry& branches = owner->mBranches;
        tree = { .mVertexCount = static_cast<std::uint32_t>(branches.mPositions.size()),
            .mPositions = floatsOf(branches.mPositions),
            .mNormals = floatsOf(branches.mNormals),
            .mBinormals = floatsOf(branches.mBinormals),
            .mTangents = floatsOf(branches.mTangents),
            .mTextureCoordinates = floatsOf(branches.mTextureCoordinates),
            .mColours = owner->mColours.data(),
            .mWindWeights = branches.mWindWeights.data(),
            .mWindMatrices = owner->mWindMatrices.data(),
            .mBranchLodCount = static_cast<std::uint32_t>(owner->mBranchLods.size()),
            .mBranchLods = owner->mBranchLods.data(),
            .mLeafLodCount = static_cast<std::uint32_t>(owner->mLeafLods.size()),
            .mLeafLods = owner->mLeafLods.data(),
            .mBounds = { bounds.mMinimum.mX, bounds.mMinimum.mY, bounds.mMinimum.mZ, bounds.mMaximum.mX,
                bounds.mMaximum.mY, bounds.mMaximum.mZ, bounds.mRadius },
            .mOwner = nullptr };
        tree.mOwner = owner.release();
        return Result::Grown;
    }

    Result growWithoutThrowing(const SptBridge::Request& request, SptBridge::Tree& tree) noexcept
    {
        try
        {
            return grow(request, tree);
        }
        catch (const std::bad_alloc&)
        {
            return Result::OutOfMemory;
        }
        catch (...)
        {
            return Result::CannotBeGrown;
        }
    }
}

// NOLINTBEGIN(readability-identifier-naming)
std::uint32_t spt_bridge_version() noexcept
{
    return SptBridge::sInterfaceVersion;
}

std::int32_t spt_bridge_grow(const SptBridge::Request* request, SptBridge::Tree* tree) noexcept
{
    if (tree == nullptr || tree->mStructureSize < sizeof(SptBridge::Tree))
        return static_cast<std::int32_t>(Result::BadRequest);
    const std::uint32_t structureSize = tree->mStructureSize;
    *tree = {};
    tree->mStructureSize = structureSize;
    if (request == nullptr || request->mStructureSize < sizeof(SptBridge::Request))
        return static_cast<std::int32_t>(Result::BadRequest);
    const PrecisionOf53Bits precision;
    const Result result = growWithoutThrowing(*request, *tree);
    tree->mStructureSize = structureSize;
    return static_cast<std::int32_t>(result);
}

void spt_bridge_free(SptBridge::Tree* tree) noexcept
{
    if (tree == nullptr)
        return;
    delete static_cast<Owner*>(tree->mOwner);
    const std::uint32_t structureSize = tree->mStructureSize;
    *tree = {};
    tree->mStructureSize = structureSize;
}
// NOLINTEND(readability-identifier-naming)
