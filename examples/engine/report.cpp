// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "report.hpp"

#include "enginetree.hpp"

#include <spt/games/leafmesh.hpp>
#include <spt/games/physicsshapes.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/treefile.hpp>
#include <spt/vector.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace EngineExample
{
    namespace
    {
        std::string toText(const Spt::Vector3& vector)
        {
            return std::format("({:.1f}, {:.1f}, {:.1f})", vector.mX, vector.mY, vector.mZ);
        }

        std::string_view getName(Part part)
        {
            switch (part)
            {
                case Part::Branches:
                    return "branches";
                case Part::Fronds:
                    return "fronds";
                case Part::Leaves:
                    return "leaves";
                case Part::Billboard:
                    return "billboard";
            }
            return "";
        }

        std::string describeTextures(const TreeModel& tree)
        {
            std::string text = "textures\n";
            if (tree.mBranchTextures.has_value())
            {
                text += std::format("  branches   {}\n", tree.mBranchTextures->mColour);
                if (tree.mBranchTextures->mNormal.has_value())
                    text += std::format("  normals    {}\n", *tree.mBranchTextures->mNormal);
            }
            text += std::format("  leaves     {}\n", tree.mLeafTexture);
            return text + std::format("  billboard  {}\n", tree.mBillboardTexture);
        }

        std::string describeBuffers(const TreeModel& tree)
        {
            std::string text = "buffers\n";
            const auto add = [&](std::string_view name, std::size_t vertices, std::size_t indices, std::size_t lods) {
                text += std::format("  {:<9}  {} vertices, {} indices, {} LODs\n", name, vertices, indices, lods);
            };
            add("branches", tree.mBranches.mVertices.size(), tree.mBranches.mTriangles.size(),
                tree.mBranches.mLods.size());
            if (!tree.mFronds.mVertices.empty())
                add("fronds", tree.mFronds.mVertices.size(), tree.mFronds.mTriangles.size(), tree.mFronds.mLods.size());
            std::size_t vertices = 0;
            std::size_t indices = 0;
            for (const Spt::LeafMesh& lod : tree.mLeafLods)
            {
                vertices += lod.mPositions.size();
                indices += lod.mTriangles.size();
            }
            add("leaves", vertices, indices, tree.mLeafLods.size());
            return text;
        }

        std::string describeCollision(const TreeModel& tree, const TreeRecord& record, const TreeReference& reference)
        {
            constexpr bool hasCollisionNif = false;
            const Collision collision = makeCollision(tree, reference, hasCollisionNif);
            std::string text = std::format("collision, without {}\n", Spt::getCollisionNif(record.mModel));
            if (!collision.mCapsuleInWorld.has_value())
                return text + "  none, the player walks through\n";
            const Spt::PhysicsCapsule& capsule = *collision.mCapsuleInWorld;
            return text
                + std::format("  capsule from {} to {}, radius {:.1f}\n", toText(capsule.mBottomCentre),
                    toText(capsule.mTopCentre), capsule.mRadius);
        }

        std::string describeDrawCalls(const TreeModel& tree, const TreeReference& reference, float distance)
        {
            const Spt::Vector3 camera = reference.mPosition + Spt::Vector3{ .mX = distance, .mY = 0, .mZ = 0 };
            std::string text = std::format("  {:>7.0f} away:", distance);
            std::string_view separator = " ";
            for (const DrawCall& call : chooseDrawCalls(tree, reference, camera))
            {
                text += std::format("{}{}", separator, getName(call.mPart));
                if (call.mPart != Part::Billboard)
                    text += std::format(" {} with {} triangles", call.mLod, call.mTriangleCount);
                if (call.mAlphaTest.has_value())
                    text += std::format(" above alpha {:.0f}", *call.mAlphaTest);
                separator = ", ";
            }
            return text + "\n";
        }

        std::string describeWind(const TreeModel& tree, const TreeRecord& record, const TreeReference& reference)
        {
            if (tree.mBranches.mVertices.empty())
                return "";
            constexpr float weatherWindSpeed = 0.5f;
            constexpr float secondsPerFrame = 1.f / 60;
            constexpr int framesPerLine = 30;
            constexpr int lineCount = 4;
            const Vertex& mostBlown = *std::ranges::max_element(tree.mBranches.mVertices, {}, &Vertex::mWindWeight);

            std::string text = "wind on one branch corner and the leaves\n";
            Spt::DrivenWind wind;
            for (int line = 1; line <= lineCount; ++line)
            {
                for (int frame = 0; frame < framesPerLine; ++frame)
                    Spt::advanceWind(wind, weatherWindSpeed, secondsPerFrame, {}, tree.mGame);
                const Spt::Vector3 corner = placeInWorld(mostBlown, makeWindMatrices(wind), reference, tree.mGame);
                const LeafMotion leaves = makeLeafMotion(wind, tree, record);
                text += std::format("  {:.1f} s: {}, rock {:.2f} at {:.2f}, rustle {:.2f} at {:.2f}\n",
                    static_cast<float>(line * framesPerLine) * secondsPerFrame, toText(corner), leaves.mRockAmount,
                    leaves.mRockTime, leaves.mRustleAmount, leaves.mRustleTime);
            }
            return text;
        }
    }

    std::string describe(const TreeModel& tree, const TreeRecord& record, const TreeReference& reference)
    {
        std::string text = std::format("{}, seed {}, from {} to {}\n", record.mModel, tree.mSeed,
            toText(tree.mBounds.mMinimum), toText(tree.mBounds.mMaximum));
        text += describeTextures(tree) + describeBuffers(tree) + describeCollision(tree, record, reference);
        text += "drawn\n";
        constexpr int stepCount = 5;
        for (int step = 0; step <= stepCount; ++step)
            text += describeDrawCalls(tree, reference,
                tree.mFile.mProperties.mFarLodDistance * static_cast<float>(step) / static_cast<float>(stepCount));
        return text + describeWind(tree, record, reference);
    }
}
