// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ENGINEEXAMPLE_ENGINETREE_HPP
#define ENGINEEXAMPLE_ENGINETREE_HPP

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/textures.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace EngineExample
{
    // What an engine reads from the game's data files, for a kind of tree and for one that stands in the world
    struct TreeRecord
    {
        std::string mModel;
        std::string mIcon;
        std::vector<std::int32_t> mSeeds;
        Spt::TreeRecordValues mValues;
        float mRockSpeed = 1;
        float mRustleSpeed = 1;
    };

    struct TreeReference
    {
        Spt::Vector3 mPosition;
        Spt::Vector3 mAnglesInRadians;
        float mScale = 1;
        std::uint8_t mSeedByte = Spt::sNoReferenceSeedByte;
    };

    struct Vertex
    {
        Spt::Vector3 mPosition;
        Spt::Vector3 mNormal;
        Spt::Vector3 mBinormal;
        Spt::Vector3 mTangent;
        Spt::Vector2 mTextureCoordinates;
        Spt::Colour mColour{};
        float mWindWeight = 0;
        std::uint8_t mWindMatrix = 0;
    };

    struct IndexRange
    {
        std::size_t mFirst = 0;
        std::size_t mCount = 0;
    };

    // One vertex buffer and one index buffer for all LODs
    struct Mesh
    {
        std::vector<Vertex> mVertices;
        std::vector<std::uint32_t> mTriangles;
        std::vector<IndexRange> mLods;
    };

    struct TreeModel
    {
        Spt::Game mGame = Spt::Game::Oblivion;
        Spt::TreeFile mFile;
        std::int32_t mSeed = 0;
        Spt::Bounds mBounds;
        Spt::Trunk mTrunk;
        Mesh mBranches;
        Mesh mFronds;
        std::vector<Spt::LeafMesh> mLeafLods;
        std::array<Spt::Vector2, Spt::sLeafShaderCornerCount> mLeafCorners{};
        std::optional<Spt::BranchTextures> mBranchTextures;
        std::string mLeafTexture;
        std::string mBillboardTexture;
    };

    // Once per tree record, on any thread. Throws std::runtime_error for a broken file
    TreeModel loadTree(std::span<const std::byte> bytes, const TreeRecord& record, const TreeReference& firstReference,
        Spt::Game game);

    struct Collision
    {
        Spt::TrunkCollision mKind = Spt::TrunkCollision::None;
        std::optional<Spt::PhysicsCapsule> mCapsuleInWorld;
    };

    Collision makeCollision(const TreeModel& tree, const TreeReference& reference, bool hasCollisionNif);

    enum class Part : std::uint8_t
    {
        Branches,
        Fronds,
        Leaves,
        Billboard,
    };

    struct DrawCall
    {
        Part mPart = Part::Branches;
        std::size_t mLod = 0;
        std::size_t mTriangleCount = 0;
        std::optional<float> mAlphaTest; // draw every pixel without one
    };

    std::vector<DrawCall> chooseDrawCalls(
        const TreeModel& tree, const TreeReference& reference, const Spt::Vector3& camera);

    using WindMatrices = std::array<Spt::WindMatrix, Spt::sDrivenWindMatrixCount>;

    WindMatrices makeWindMatrices(const Spt::DrivenWind& wind);

    // The leaf shader turns a leaf by amount * sin(pi * (its mCornerAndColour / 48 + time))
    struct LeafMotion
    {
        float mRockAmount = 0;
        float mRockTime = 0;
        float mRustleAmount = 0;
        float mRustleTime = 0;
    };

    LeafMotion makeLeafMotion(const Spt::DrivenWind& wind, const TreeModel& tree, const TreeRecord& record);

    // The vertex shader's work for a branch, on the CPU
    Spt::Vector3 placeInWorld(
        const Vertex& vertex, const WindMatrices& matrices, const TreeReference& reference, Spt::Game game);
}

#endif
