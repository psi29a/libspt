// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "enginetree.hpp"

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/textures.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/growtree.hpp>
#include <spt/lodchoice.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/vector.hpp>
#include <spt/wind.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace EngineExample
{
    namespace
    {
        Spt::Vector3 orUpward(const Spt::Vector3& vector)
        {
            const bool isNumber = std::isfinite(vector.mX) && std::isfinite(vector.mY) && std::isfinite(vector.mZ);
            return isNumber ? vector : Spt::Vector3{ .mX = 0, .mY = 0, .mZ = 1 };
        }

        void addTriangles(const Spt::TriangleStrip& strip, std::vector<std::uint32_t>& triangles)
        {
            for (std::size_t i = 2; i < strip.size(); ++i)
            {
                // Every second triangle of a strip runs the other way round
                const std::uint32_t first = strip[i % 2 == 0 ? i - 2 : i - 1];
                const std::uint32_t second = strip[i % 2 == 0 ? i - 1 : i - 2];
                const std::uint32_t third = strip[i];
                if (first != second && second != third && third != first)
                    triangles.insert(triangles.end(), { first, second, third });
            }
        }

        Mesh makeMesh(const Spt::Geometry& geometry)
        {
            constexpr auto matrixCount = static_cast<std::int32_t>(Spt::sDrivenWindMatrixCount);
            Mesh mesh;
            mesh.mVertices.reserve(geometry.mPositions.size());
            for (std::size_t i = 0; i < geometry.mPositions.size(); ++i)
                mesh.mVertices.push_back({
                    .mPosition = geometry.mPositions[i],
                    .mNormal = orUpward(geometry.mNormals[i]),
                    .mBinormal = orUpward(geometry.mBinormals[i]),
                    .mTangent = orUpward(geometry.mTangents[i]),
                    .mTextureCoordinates = geometry.mTextureCoordinates[i],
                    .mColour = geometry.mColours[i],
                    .mWindWeight = geometry.mWindWeights[i],
                    .mWindMatrix = Spt::getWindMatrix(geometry.mWindMatrixInputs[i], 0, matrixCount),
                });
            for (const Spt::TriangleStrip& strip : geometry.mLodStrips)
            {
                const std::size_t first = mesh.mTriangles.size();
                addTriangles(strip, mesh.mTriangles);
                mesh.mLods.push_back({ .mFirst = first, .mCount = mesh.mTriangles.size() - first });
            }
            return mesh;
        }

        Spt::Vector3 turnAndMove(const Spt::Vector3& scaledPosition, const TreeReference& reference)
        {
            const Spt::ReferenceRotation rotation = Spt::makeReferenceRotation(reference.mAnglesInRadians);
            return Spt::turnFromTreeToWorld(rotation, scaledPosition) + reference.mPosition;
        }
    }

    TreeModel loadTree(
        std::span<const std::byte> bytes, const TreeRecord& record, const TreeReference& firstReference, Spt::Game game)
    {
        TreeModel model;
        model.mGame = game;
        model.mFile = Spt::readTree(bytes);

        const Spt::ValidRecordValues values = Spt::chooseRecordValues(record.mValues);
        Spt::GameSetup setup;
        setup.mBranchDimming = values.mBranchDimming;
        setup.mLeafDimming = values.mLeafDimming;
        Spt::GrowthSettings settings;
        settings.mGame = game;
        settings.mSeed = Spt::getRecordSeed(record.mSeeds, firstReference.mSeedByte, std::random_device()());
        Spt::applyGameSetup(setup, model.mFile, settings);
        const Spt::Tree tree = Spt::growTree(model.mFile, settings);

        model.mSeed = tree.mSeed;
        model.mBounds = tree.mBounds;
        model.mTrunk = tree.mTrunk;
        model.mBranches = makeMesh(tree.mBranches);
        model.mFronds = makeMesh(tree.mFronds);
        const bool turnTextureOver = Spt::turnsLeafTextureOver(model.mFile);
        for (std::size_t lod = 0; lod < tree.mLeafLods.size(); ++lod)
            model.mLeafLods.push_back(Spt::makeLeafMesh(tree, lod, turnTextureOver));
        model.mLeafCorners = Spt::makeLeafShaderCorners(tree);
        model.mBranchTextures = Spt::getBranchTextures(model.mFile);
        model.mLeafTexture = Spt::getLeafTexture(record.mIcon);
        model.mBillboardTexture = Spt::getBillboardTexture(record.mModel);
        return model;
    }

    Collision makeCollision(const TreeModel& tree, const TreeReference& reference, bool hasCollisionNif)
    {
        Collision collision;
        collision.mKind = Spt::chooseTrunkCollision(tree.mTrunk, reference.mScale, hasCollisionNif);
        if (collision.mKind != Spt::TrunkCollision::Capsule)
            return collision;
        Spt::PhysicsCapsule capsule = Spt::makeTrunkCapsule(tree.mTrunk, reference.mScale, tree.mGame);
        capsule.mBottomCentre = turnAndMove(capsule.mBottomCentre, reference);
        capsule.mTopCentre = turnAndMove(capsule.mTopCentre, reference);
        collision.mCapsuleInWorld = capsule;
        return collision;
    }

    std::vector<DrawCall> chooseDrawCalls(
        const TreeModel& tree, const TreeReference& reference, const Spt::Vector3& camera)
    {
        constexpr bool countsBillboard = true;
        const float level = Spt::getLodLevel(tree.mFile, reference.mPosition, camera);
        const Spt::LodChoice choice = Spt::chooseLods(tree.mFile, level, countsBillboard, tree.mGame);

        std::vector<DrawCall> calls;
        const auto add = [&](Part part, const Spt::DrawnLod& lod, std::size_t triangleCount) {
            if (!Spt::isVisible(lod) || triangleCount == 0)
                return;
            const std::optional<float> alphaTest
                = part == Part::Branches ? std::nullopt : std::optional<float>(lod.mAlphaTest);
            calls.push_back(
                { .mPart = part, .mLod = lod.mLod, .mTriangleCount = triangleCount, .mAlphaTest = alphaTest });
        };
        const auto addMesh = [&](Part part, const Mesh& mesh, const std::optional<Spt::DrawnLod>& lod) {
            if (lod.has_value() && lod->mLod < mesh.mLods.size())
                add(part, *lod, mesh.mLods[lod->mLod].mCount / 3);
        };
        addMesh(Part::Branches, tree.mBranches, choice.mBranches);
        addMesh(Part::Fronds, tree.mFronds, choice.mFronds);
        for (const Spt::DrawnLod& lod : choice.mLeaves)
            if (lod.mLod < tree.mLeafLods.size())
                add(Part::Leaves, lod, tree.mLeafLods[lod.mLod].mTriangles.size() / 3);
        if (choice.mBillboard.has_value())
            add(Part::Billboard, *choice.mBillboard, 2);
        return calls;
    }

    WindMatrices makeWindMatrices(const Spt::DrivenWind& wind)
    {
        WindMatrices matrices{};
        std::ranges::transform(wind.mAngles, matrices.begin(), Spt::makeWindMatrix);
        return matrices;
    }

    LeafMotion makeLeafMotion(const Spt::DrivenWind& wind, const TreeModel& tree, const TreeRecord& record)
    {
        return { .mRockAmount = wind.mRockAmount * tree.mFile.mLeafRockScale,
            .mRockTime = wind.mRockTime * record.mRockSpeed,
            .mRustleAmount = wind.mRustleAmount * tree.mFile.mLeafRustleScale,
            .mRustleTime = wind.mRustleTime * record.mRustleSpeed };
    }

    Spt::Vector3 placeInWorld(
        const Vertex& vertex, const WindMatrices& matrices, const TreeReference& reference, Spt::Game game)
    {
        const Spt::Vector3 blown
            = Spt::moveByWind(vertex.mPosition, vertex.mWindWeight, matrices.at(vertex.mWindMatrix), game);
        return turnAndMove(blown * reference.mScale, reference);
    }
}
